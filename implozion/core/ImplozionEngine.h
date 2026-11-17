#pragma once
// IMPLOZION's real-time side.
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
#include <atomic>
#include <cstdint>
#include <mutex>
#include <thread>
#include <vector>

namespace implozion {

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

// A riser rendered from a dropped sample, with the sample, ready to play.
struct SampleSource {
    Riser riser;
    std::vector<float> hit[2];
    double fs = 48000.0;
    float gapMs = 0.0f;
};

class Engine {
public:
    static constexpr double kSourceMax = 1.0, kMargin = 0.5, kPreroll = 0.002; // margin: time the renderer has
    static constexpr double kMaxRiserCap = 8.0; // the buffers allow up to this

    Engine() = default;
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    // Allocates and (re)starts the render thread. Not concurrent with process().
    void prepare(double sampleRate, int numChannels);
    void reset();
    // Lookahead = maxRiser + kSourceMax + kMargin. Audio thread; no allocation.
    void setMaxRiser(double seconds);
    double maxRiserSeconds() const { return maxRiser; }
    int latencySamples() const { return latency; }
    void setParams(const LiveParams& lp, const RenderParams& rp) { live = lp; render = rp; }

    // midiNotes: sample positions in this block of note-ons (hits in live MIDI mode, sample triggers)
    void process(float* const* io, int numCh, int n, const int* midiNotes, int numMidi);

    // sample mode (the owner keeps the SampleSource alive; see sampleInUse())
    void setSample(const SampleSource* s) { sample.store(s, std::memory_order_release); }
    void previewSample() { previewRequest.store(true, std::memory_order_release); }
    bool inBlock() const { return blockRunning.load(); }

    // ---- for the UI (any thread) ----
    struct Ui {
        std::atomic<int> risers { 0 };          // risers made (live)
        std::atomic<int> dropped { 0 };         // hits skipped because the renderer was busy
        std::atomic<float> inputDb { -120.0f };
        std::atomic<float> progress { -1.0f };  // 0..1 through the riser playing now, -1 none
        std::atomic<float> hitProgress { -1.0f };
    } ui;
    struct Shown {
        std::vector<float> riserLo, riserHi, hitLo, hitHi;
        double riserSec = 0.0, hitSec = 0.0;
        int serial = 0;
    };
    Shown shown() const;

private:
    struct Job {
        int64_t onset = 0;
        int len = 0, preroll = 0, riserLen = 0, gap = 0;
        RenderParams params;
        std::vector<float> ch[2];
    };
    struct Result { Riser* riser = nullptr; int64_t start = 0; };
    struct Voice { Riser* riser = nullptr; const SampleSource* src = nullptr; int64_t start = 0, hitAt = 0, end = 0; };
    struct Pending { int64_t onset = 0, readyAt = 0; int sourceLen = 0; bool used = false; };

    void worker();
    void stopWorker();
    void trigger(int64_t at);
    void dispatch(Pending&);
    void finish(Voice&);

    double fs = 48000.0;
    int channels = 2;
    double maxRiser = 4.0;
    int latency = 0;
    LiveParams live;
    RenderParams render;

    // delayed timeline
    std::vector<float> ring[2];
    int64_t ringLen = 1, pos = 0;
    // detector
    double fastEnv = 0, slowEnv = 0, fastA = 0, fastR = 0, slowA = 0, slowR = 0;
    bool armed = true;
    int64_t lastTrigger = INT64_MIN / 2;
    std::array<Pending, 8> pending {};
    // jobs and results
    static constexpr int kJobs = 6, kVoices = 8;
    std::array<Job, kJobs> jobs;
    Spsc<int, 16> freeJobs, readyJobs;
    Spsc<Result, 16> results;
    Spsc<Riser*, 32> done;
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

} // namespace implozion
