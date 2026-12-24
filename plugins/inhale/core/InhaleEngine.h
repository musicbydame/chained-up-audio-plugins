#pragma once
// Inhale's real-time side.
//
// The output is the input delayed by a fixed lookahead L (the host compensates it), so the
// engine hears every hit L samples before it plays. When a hit is detected (or a MIDI note marks
// one) the hit's first `source` seconds are copied to a job slot and a background thread renders
// its reverse-reverb riser (RiserRender). The riser comes back through a lock-free queue and is
// scheduled on the delayed timeline so it ends exactly on the hit (minus the gap). The audio
// thread never allocates, frees or waits; risers that finish playing go back to the worker to be
// freed.
//
// Sample mode: a riser rendered from a dropped sample (made outside, on a background thread) is
// played from MIDI notes, landing on the note with the sample after it, or previewed at once.

#include "RiserRender.h"

#include <array>
#include <cmath>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace inhale {

// Single-producer single-consumer queue of small values.
template <typename T, int N>
class Spsc {
public:
    bool push(const T& v) {
        const int w = wpos.load(std::memory_order_relaxed), next = (w + 1) % N;
        if (next == rpos.load(std::memory_order_acquire)) return false;
        buf[(size_t) w] = v;
        wpos.store(next, std::memory_order_release);
        return true;
    }
    bool pop(T& v) {
        const int r = rpos.load(std::memory_order_relaxed);
        if (r == wpos.load(std::memory_order_acquire)) return false;
        v = buf[(size_t) r];
        rpos.store((r + 1) % N, std::memory_order_release);
        return true;
    }
private:
    std::array<T, N> buf {};
    std::atomic<int> rpos { 0 }, wpos { 0 };
};

struct LiveParams {
    bool sampleMode = false;
    bool midiTrigger = false;   // live mode: hits marked by MIDI notes instead of detected
    float thresholdDb = -24.0f;
    float spacingSec = 0.5f;    // minimum time between risers
    float sourceSec = 0.25f;    // how much of the hit feeds the reverb
    double riserSec = 1.0;
    float gapMs = 0.0f;         // the riser ends this long before the hit
    bool dry = true;            // let the input (the hits) through
    bool risers = true;         // false: risers fade out (bypass keeps the delay so timing holds)
    float outputDb = 0.0f;
};

// A dropped sample at the session's rate (two channels).
struct SampleAudio {
    std::vector<float> ch[2];
    int length() const { return (int) ch[0].size(); }
};

// A riser rendered from a dropped sample, with the sample, ready to play. The sample itself is
// shared with the owner (and with every riser rendered from it), not copied per render. The audio
// thread only reads through it; the reference count changes on the message thread only.
struct SampleSource {
    Riser riser;
    std::shared_ptr<const SampleAudio> hit;
    double fs = 48000.0;
    float gapMs = 0.0f;
    int hitLength() const { return hit != nullptr ? hit->length() : 0; }
};

class Engine {
public:
    static constexpr double kSourceMax = 1.0, kMargin = 0.5, kPreroll = 0.002; // margin: time the renderer has
    static constexpr double kMaxRiserCap = 8.0; // the buffers allow up to this
    static constexpr double kMinSpacing = 0.05; // the Spacing control's floor

    Engine() = default;
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Allocates and (re)starts the render thread. Not concurrent with process().
    void prepare(double sampleRate, int numChannels);
    void reset();
    // Lookahead = maxRiser + kSourceMax + kMargin, live mode only: sample mode needs none. Audio thread; no allocation.
    void setMaxRiser(double seconds);
    double maxRiserSeconds() const { return maxRiser; }
    int latencySamples() const { return latency; }
    void setParams(const LiveParams& lp, const RenderParams& rp);

    // Exports run far faster than real time: wait for the render thread there, or its risers come too
    // late. Audio thread, before process(). Never set it for live playback.
    void setOffline(bool o) { offline = o; }

    // midiNotes: sample positions in this block of note-ons (hits in live MIDI mode, sample triggers)
    void process(float* const* io, int numCh, int n, const int* midiNotes, int numMidi);

    // sample mode (the owner keeps the SampleSource alive; see sampleInUse())
    void setSample(const SampleSource* s) { sample.store(s); } // seq_cst, with blockRunning: see inBlock()
    void togglePreview() { previewRequest.store(true, std::memory_order_release); }
    bool inBlock() const { return blockRunning.load(); }

    // ---- for the UI (any thread) ----
    struct Ui {
        std::atomic<int> risers { 0 };          // risers made (live)
        std::atomic<int> dropped { 0 };         // hits skipped because the renderer was busy
        std::atomic<float> inputDb { -120.0f };
        std::atomic<float> progress { -1.0f };  // 0..1 through the riser playing now, -1 none
        std::atomic<float> hitProgress { -1.0f };
        std::atomic<bool> samplePlaying { false }; // stays true through the gap before the hit
    } ui;
    struct Shown {
        std::vector<float> riserLo, riserHi, hitLo, hitHi;
        std::vector<float> specDb;         // the riser's average spectrum (kSpecPoints, dBFS)
        std::vector<uint8_t> spectro;      // its spectrogram: kSpecCols time slices x kSpecPoints, 0..255
        double riserSec = 0.0, hitSec = 0.0;
        int serial = 0;
    };
    Shown shown() const;
    int shownSerial() const { std::lock_guard<std::mutex> g(shownLock); return shownData.serial; } // cheap "is there a new riser?"

private:
    struct Job {
        int64_t onset = 0;
        int len = 0, preroll = 0, riserLen = 0, gap = 0;
        RenderParams params;
        std::vector<float> ch[2];
    };
    struct Result { Riser* riser = nullptr; int64_t start = 0; };
    struct Voice { Riser* riser = nullptr; const SampleSource* src = nullptr; int64_t start = 0, hitAt = 0, end = 0, fadeAt = INT64_MAX; };
    struct Pending { int64_t onset = 0, readyAt = 0; int sourceLen = 0; bool used = false; };

    void worker();
    void stopWorker();
    void trigger(int64_t at);
    void dispatch(Pending&);
    void finish(Voice&);
    void collectResults();

    double fs = 48000.0;
    int channels = 2;
    double maxRiser = 4.0;
    int lookahead = 0, latency = 0;
    LiveParams live;
    RenderParams render;

    // delayed timeline
    std::vector<float> ring[2];
    int64_t ringLen = 1, pos = 0;
    // detector
    double fastEnv = 0, slowEnv = 0, fastA = 0, fastR = 0, slowA = 0, slowR = 0;
    bool armed = true;
    int64_t lastTrigger = INT64_MIN / 2;
    // hits still being captured: one per kMinSpacing over the longest capture, plus one
    std::array<Pending, (int) (kSourceMax / kMinSpacing) + 4> pending {};
    // jobs and results
    // Live risers hold a voice from the moment they are rendered until they play, a whole lookahead later.
    // At the densest settings that is (lookahead / kMinSpacing) of them: 9.5 s / 50 ms = 190.
    static constexpr int kJobs = 6, kVoices = 256;
    // The job buffers (kJobs x 2 x jobCap) are only needed in live mode, so sample mode (the
    // default) never allocates them: the render thread does, the first time live mode asks.
    std::array<Job, kJobs> jobs;
    int jobCap = 0;
    std::atomic<bool> jobsReady { false }, wantJobs { false };
    bool offline = false;
    std::atomic<int> inFlight { 0 }; // jobs handed to the render thread and not yet back
    void waitForRenderer();
    void allocateJobs(); // render thread (or prepare, with the thread stopped)
    Spsc<int, 16> freeJobs, readyJobs;
    Spsc<Result, 16> results;
    Spsc<Riser*, kVoices + 64> done; // larger than kVoices
    std::array<Voice, kVoices> voices {};
    // sample mode
    std::atomic<const SampleSource*> sample { nullptr };
    const SampleSource* lastSample = nullptr;
    std::atomic<bool> previewRequest { false }, blockRunning { false };
    double gainOut = 1.0, dryGain = 1.0, riserGain = 1.0;

    std::thread thread;
    std::atomic<bool> running { false };
    std::atomic<double> renderFs { 48000.0 };
    mutable std::mutex shownLock;
    Shown shownData;
};

// Min/max columns of a signal (for displays).
void overview(const float* const* x, int numCh, int len, int columns, std::vector<float>& lo, std::vector<float>& hi);

// For displays: a signal's average spectrum (kSpecPoints log-spaced points, 20 Hz-20 kHz, in dBFS)
// and its spectrogram (kSpecCols time slices from start to end, each kSpecPoints levels 0..255).
// Runs on the render thread or the message thread, never the audio thread.
inline constexpr int kSpecPoints = 256, kSpecCols = 128;
inline float specPointHz(int i) { return 20.0f * std::pow(1000.0f, (float) i / (float) (kSpecPoints - 1)); }
void spectrum(const float* const* x, int numCh, int len, double fs, std::vector<float>& avgDb, std::vector<uint8_t>& spectro);

} // namespace inhale
