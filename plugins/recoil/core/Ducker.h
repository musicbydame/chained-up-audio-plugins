#pragma once
// Recoil's ducker: cuts the bass only at the frequencies where the kick has energy, only
// while it has it.
//
// Signal path (per channel, stereo-linked):
//
//   main ──► lookahead delay ──► 16 dynamic bell cuts (1/3 octave, 20..640 Hz) ──► mix ──► phase ──► out
//   sidechain (kick) ──► 16 band-pass detectors ──► threshold/range ──► attack/hold/release ─┘
//
// The cuts are TPT bells, the same filters Velvet's EQ uses. A bell at 0 dB is an exact
// identity, so while the kick is silent the output is bit-identical to the (delayed) input:
// no crossover, no phase shift, no latency beyond the lookahead you choose. The phase stage
// (PhaseAlign.h) is an exact bypass at 0 degrees too.

#include "CurveShape.h"
#include "PhaseAlign.h"

#include <array>
#include <atomic>
#include <vector>

namespace recoil {

// One column of the waveform view: what happened over kScopeStride output samples.
struct ScopeFrame {
    float inMin = 0, inMax = 0;    // bass before ducking (the delayed dry signal)
    float outMin = 0, outMax = 0;  // bass after ducking
    float kickMin = 0, kickMax = 0; // kick (mono), delayed to line up with the output
    float cutDb = 0;               // deepest cut across the bands (<= 0)
    double ppq = 0;                // timeline position in beats at the end of the column
    bool playing = false;
    PhaseAlign::Local phase;       // how kick and bass meet right here (in this struct's padding: no extra memory)
    float bpm = 120;
    float bassHz = 0;              // rough pitch of the bass (0 when silent), for colouring
    float curvePhase = 2;          // 0..1 position along the curve since the last trigger (>= 1: past it)
    float kickDetDb = -120;        // what the threshold is compared with: the kick's loudest band
};

enum class Trigger { Audio = 0, Sync };

// Ducking shapes. Follow tracks the kick band by band (attack/hold/release apply); the others
// play a drawn curve once per trigger, Kickstart-style, still limited to the focus range and
// (in Audio mode) weighted by the kick's spectrum. Custom is a curve drawn in the editor.
enum class Curve { Follow = 0, Pump, Smooth, Tight, Linear, Short, Long, Swell, Gate, Custom, Count };

struct DuckerParams {
    float depthDb     = 12.0f;  // deepest cut, 0..24 dB
    float thresholdDb = -18.0f; // kick band level that gives the full depth
    float rangeDb     = 18.0f;  // ducking starts this far below the threshold, 1..48 dB
    float precision   = 0.5f;   // 0..1: how strictly the cut follows the kick's own spectrum.
                                // Each band's kick level is pushed down by this fraction of its
                                // distance from the kick's loudest band, so filter leakage and
                                // weak kick harmonics stop pulling the bass down.
    // Split: only frequencies below splitHz are ducked; above it the signal passes untouched
    // (fading over half an octave). With the split off the whole signal is ducked.
    bool  split       = true;
    float splitHz     = 320.0f;
    float attackMs    = 1.0f;
    float holdMs      = 15.0f;
    float releaseMs   = 90.0f;
    float lookaheadMs = 10.0f;  // changes the latency; the host must be told
    float mix         = 1.0f;   // 0..1
    bool  delta       = false;  // output only what is removed
    bool  listenSc    = false;  // output the sidechain (to check routing)
    float outputDb    = 0.0f;
    Trigger trigger   = Trigger::Audio;
    Curve curve       = Curve::Follow;  // Follow falls back to Pump in Sync mode
    float lengthBeats = 1.0f;           // curve length (and, in Sync mode, the repeat rate)
    float phaseDeg    = 0.0f;           // 0..360: turns the bass against the kick (180 = polarity flip)
    bool  phaseAuto   = false;          // look for the best phaseDeg: PhaseAlign::takeSuggestion()
    bool  phaseWaits  = false;          // but not now
};

class Ducker {
public:
    static constexpr int kBands = 16, kMaxChannels = 2, kControlInterval = 16;
    static constexpr float kMaxLookaheadMs = 20.0f;
    static constexpr double kBellQ = 2.0, kDetectQ = 2.0;

    void prepare(double sampleRate, int numChannels);
    void reset();
    void setParams(const DuckerParams& p) { target_ = p; }

    // sc may be null / numSc 0 (no sidechain connected): the ducker then only delays.
    void process(float* const* io, int numChannels, const float* const* sc, int numSc, int numSamples);

    int latencySamples() const { return delay_; }

    // Host transport for the waveform view. When the host is stopped the position keeps
    // running at the last tempo, so the view still scrolls.
    void setTransport(double ppqAtBlockStart, double bpm, bool playing);
    // UI thread: copies up to maxFrames waiting columns into out and returns how many.
    int popScope(ScopeFrame* out, int maxFrames);
    static constexpr int kScopeStride = 32, kScopeCapacity = 8192; // ~5.5 s at 48 kHz: the open editor drains it every frame
    static int lookaheadSamples(float ms, double sampleRate);

    // ---- UI (any thread) ----
    static double bandHz(int i);
    float cutDb(int i) const { return ui_[i].cut.load(std::memory_order_relaxed); }       // applied, <= 0
    float kickDb(int i) const { return ui_[i].kick.load(std::memory_order_relaxed); }     // sidechain band level
    float bassDb(int i) const { return ui_[i].bass.load(std::memory_order_relaxed); }     // main band level
    bool sidechainActive() const { return scActive_.load(std::memory_order_relaxed); }

    // Exact magnitude (dB) of the cut filters at freqHz for the given per-band cuts (dB, <= 0).
    static double responseDb(const float* cutDb, double freqHz, double sampleRate);
    // Weight of band i for a focus range (1 inside, raised-cosine fade over half an octave).
    static double focusWeight(double hz, double loHz, double hiHz);
    // How much of the ducking applies at hz: 1 below the split, fading to 0 over half an octave
    // above it; 1 everywhere with the split off.
    static double splitWeight(double hz, const DuckerParams& p);
    // With the split off, a high shelf above the top band ducks everything up there too.
    static constexpr double kShelfHz = 820.0;
    const PhaseAlign& phase() const { return phase_; }
    PhaseAlign& phase() { return phase_; }
    // Ducking amount 0..1 for a kick level, threshold and range.
    static double amountFor(double levelDb, double thresholdDb, double rangeDb);
    // Duck amount 0..1 of a preset curve at t = 0..1 of its length (t >= 1 gives 0).
    static double curveShape(Curve c, double t);
    // The curve played on each trigger, as CurveShape::kTableSize values over its length.
    // Safe to call from any thread; the audio thread picks it up on its next control tick.
    void setCurveTable(const float* table);

private:
    struct Svf { double a1 = 0, a2 = 0, a3 = 0, k = 1, m1 = 0; };
    static void designBell(Svf& s, double hz, double q, double gainDb, double fs);
    static void designBandpass(Svf& s, double hz, double q, double fs);
    static double overlapComp(double fs);
    static double bellDb(double hz, double gainDb, double tanW, double fs);

    void controlTick();

    DuckerParams target_;
    double fs_ = 48000.0;
    int numCh_ = 2, ctrl_ = 0;
    double comp_ = 1.0; // overlap compensation: bell gain = cut / comp_

    // detection
    Svf det_[kBands];

    double scIc1_[kMaxChannels][kBands] {}, scIc2_[kMaxChannels][kBands] {};
    double mnIc1_[kMaxChannels][kBands] {}, mnIc2_[kMaxChannels][kBands] {};
    double scPeak_[kBands] {}, mnPeak_[kBands] {};      // per-control-interval peaks
    double scEnv_[kBands] {}, mnEnv_[kBands] {}, envRel_[kBands] {};
    double amount_[kBands] {}, holdLeft_[kBands] {};
    // curve modes
    double curveT_ = 1e9;          // seconds since the last kick trigger (Audio mode)
    double curvePhase_ = 2.0;      // for the view
    double loudestDb_ = -120.0;
    std::array<std::atomic<float>, CurveShape::kTableSize> table_ {};
    double tableAt(double t) const;
    double latch_[kBands] {};      // per-band weights caught from the kick at the trigger
    double floor_[kBands] {};      // the duck held at a retrigger while the new kick is caught
    double smooth_[kBands] {}, smooth1_[kBands] {}; // de-click: two one-poles (0.35 ms each) on each band's amount
    double aDeclick_ = 0.0;
    bool armed_ = true;
    // bass pitch estimate for the view
    double pitchLp1_ = 0, pitchLp2_ = 0, pitchPk_ = 0, pitchA_ = 0, pitchDecay_ = 0, pitchHz_ = 0;
    int pitchSign_ = 0, pitchSince_ = 0;
    bool scSeen_ = false;
    int scQuiet_ = 0;

    // cut filters
    // Coefficients glide from cutFrom_ to cut_ over each control interval, so a cut never steps.
    Svf cut_[kBands], cutFrom_[kBands];
    bool ramping_ = false;
    double cutDb_[kBands] {};
    double ic1_[kMaxChannels][kBands] {}, ic2_[kMaxChannels][kBands] {};
    struct Shelf { double a1 = 0, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0; } shelf_, shelfFrom_;
    double shelfDb_ = 0.0;
    double shIc1_[kMaxChannels] {}, shIc2_[kMaxChannels] {};
    static void designShelf(Shelf& s, double gainDb, double fs);

    // lookahead + dry path
    std::vector<float> ring_[kMaxChannels];
    int ringPos_ = 0, delay_ = 0;
    double mix_ = 1.0, out_ = 1.0, aSmooth_ = 0.0;
    PhaseAlign phase_;

    // waveform view
    std::vector<float> scRing_;
    std::vector<float> scopePhases_;
    int phaseWrite_ = 0;
    ScopeFrame acc_;
    int accN_ = 0;
    double ppq_ = 0.0, bpm_ = 120.0;
    bool playing_ = false;
    std::vector<ScopeFrame> scope_ = std::vector<ScopeFrame>(kScopeCapacity);
    std::atomic<int> scopeWrite_ { 0 }, scopeRead_ { 0 };
    std::atomic<bool> scopeOverflow_ { false }; // filled up with nobody reading: what's in it is stale
    void pushScope();

    struct Ui { std::atomic<float> cut { 0.0f }, kick { -120.0f }, bass { -120.0f }; };
    Ui ui_[kBands];
    std::atomic<bool> scActive_ { false };
};

} // namespace recoil
