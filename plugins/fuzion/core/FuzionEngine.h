#pragma once
// FUZION: glues a sub and a mid/top bass into one sound.
//
//  BUS mode (one input, the bass group): the input is split at the crossover (Linkwitz-Riley,
//  24 dB/oct, so the bands add back flat). "sub" is below the crossover, "top" above.
//  LAYERS mode: the main input is the sub layer and the sidechain is the mid/top layer, so each
//  layer is heard on its own (this is what makes ALIGN possible).
//
//  per band:   linked compression (a shared, weighted detector; LINK blends from independent to
//              fully linked)  ->  FOLLOW (the sub's level follows the top's envelope)
//  sub:        ALIGN (phase rotation, layers mode)  ->  mono (optional)
//  top:        stereo taper (width grows above the crossover instead of switching on)
//  then:       BRIDGE (harmonics of the sub in the crossover gap, plus light saturation of the sum)
//              -> GLUE (gentle bus compressor on the sum) -> mix -> output / auto gain
//
// Zero latency. No allocation in process().

#include "Filters.h"

#include <atomic>
#include <vector>

namespace fuzion {

enum class Listen { Both = 0, Sub = 1, Top = 2 };

struct Params {
    bool layers = false;
    float xoverHz = 110.0f;
    // compressor
    float thresholdDb = 0.0f;
    float ratio = 3.0f;
    float attackMs = 10.0f;
    float releaseMs = 120.0f;
    bool autoRelease = true;
    float link = 0.7f;   // 0 independent bands .. 1 both bands get the same gain change
    float focus = 0.0f;  // -1 the sub drives the linked detector .. +1 the top does
    // follow
    float follow = 0.0f;   // 0..1
    float smoothMs = 20.0f;
    // align (layers mode)
    float alignDeg = 0.0f;
    // bind
    float bridge = 0.0f;   // 0..1
    float glue = 0.0f;     // 0..1
    // stereo
    bool monoSub = false;
    float taperOct = 0.0f; // 0 = off
    // output
    float mix = 1.0f;
    float outputDb = 0.0f;
    bool autoGain = true;
    Listen listen = Listen::Both;
};

// One column of the display: what happened over kScopeStride samples.
struct ScopeFrame {
    float subMin = 0, subMax = 0, topMin = 0, topMax = 0;         // output bands (mono)
    float subInMin = 0, subInMax = 0, topInMin = 0, topInMax = 0; // input bands
    float subGainDb = 0, topGainDb = 0, glueDb = 0;               // gain changes (<= 0)
};

// Band audio for the editor's spectrum: copies of the mono sub, top and output, written once per
// sample after the output is computed. The UI only reads it; writing it does not change the sound.
struct BandTap {
    static constexpr int kSize = 32768, kMask = kSize - 1; // ~0.7 s at 48 kHz
    std::vector<float> sub = std::vector<float>(kSize), top = std::vector<float>(kSize), out = std::vector<float>(kSize);
    std::atomic<long long> written { 0 };
};

// Meters for the UI (written by the audio thread).
struct Meters {
    std::atomic<float> cohesionIn { 0.0f }, cohesionOut { 0.0f }; // 0..1, -1 = not enough signal yet
    std::atomic<float> phase { 0.0f };          // correlation of the layers at the crossover (layers mode), -1..1
    std::atomic<float> suggestedAlign { 0.0f }; // degrees that would line the layers up best
    std::atomic<float> alignConfidence { 0.0f };// 0..1
    std::atomic<float> subGainDb { 0.0f }, topGainDb { 0.0f }, glueDb { 0.0f }, autoGainDb { 0.0f };
    std::atomic<bool> sidechainSignal { false };
};

class Engine {
public:
    static constexpr int kScopeStride = 48, kScopeCapacity = 8192;

    void prepare(double sampleRate, int numChannels);
    void reset();
    void setParams(const Params& p) { target = p; }
    const Params& params() const { return target; }

    // main: in/out (numCh 1 or 2). side: the top layer in layers mode (nullptr if absent).
    void process(float* const* main, int numCh, const float* const* side, int numSide, int n);

    int popScope(ScopeFrame* out, int maxFrames);
    const BandTap& bandTap() const { return tap; }
    Meters meters;

private:
    void updateFilters();
    void controlTick();
    double gainComputer(double levelDb, double threshDb, double ratio) const;
    void pushCohesion(double subInDb, double topInDb, double subOutDb, double topOutDb);

    double fs = 48000.0;
    int channels = 2;
    Params target, cur;
    float lastXover = -1.0f;

    // split (bus mode)
    Biquad lp1[2], lp2[2], hp1[2], hp2[2], dryAp[2];
    // layers mode
    Hilbert hilSub[2], hilTop[2];
    double alignCos = 1.0, alignSin = 0.0;
    // detectors
    double powSub = 0, powTop = 0, subDetC = 0, topDetC = 0;
    double grSub = 0, grTop = 0, slowRelSub = 0, slowRelTop = 0; // smoothed gain changes (dB, <= 0)
    double followEnv = -120, followPeak = -120;
    double followGain = 0;
    // bridge
    Biquad bridgeHp, bridgeLp, bridgeHp2;
    double bridgePeak = 0;
    // stereo taper
    OnePoleHp taperHp;
    // detector-only filters: the top as the follow / cohesion detectors hear it (4 more poles of
    // high-pass, so a loud sub leaking through the split's slope doesn't fill the top's gaps)
    Biquad detHp1, detHp2;
    double followPow = 0, cohPowSub = 0, cohPowTop = 0, cohC = 0;
    // glue
    Biquad glueScHp[2], glueScHp2[2];
    double gluePow = 0, glueSlowDb = -60, glueGr = 0, glueSlowRel = 0;
    // auto gain
    double agIn = 0, agOut = 0, agGain = 1.0;
    // smoothed amounts
    double sMix = 1, sOut = 1, sBridge = 0, sGlue = 0, sFollow = 0;
    // layers: the crossover-band signals for align / phase
    Biquad bpI, bpQ, bpTop, bpI2, bpQ2, bpTop2;
    double eIH = 0, eQH = 0, eII = 0, eHH = 0, eYH = 0, eYY = 0;
    double sideEnv = 0, sideQuietSeconds = 1e9, followActive = 1.0;

    // control rate work (every kControl samples); the applied gains ramp in between
    static constexpr int kControl = 16;
    int ctrl = 0;
    double gSub = 1, gTop = 1, gGlue = 1, dSub = 0, dTop = 0, dGlue = 0;

    // cohesion: band levels every 5 ms, correlated over a 1.5 s window
    int cohStride = 240, cohCount = 0;
    static constexpr int kCohLen = 300;
    struct Corr {
        double a[kCohLen] {}, b[kCohLen] {};
        int pos = 0, count = 0;
        double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
        void reset() { *this = Corr {}; }
        void push(double x, double y);
        double value() const; // -1 = not enough data
    };
    Corr corrIn, corrOut;
    int cohRecalc = 0;

    // scope
    ScopeFrame acc;
    int accN = 0;
    std::vector<ScopeFrame> scope = std::vector<ScopeFrame>(kScopeCapacity);
    BandTap tap;
    std::atomic<int> scopeWrite { 0 }, scopeRead { 0 };
    std::atomic<bool> scopeOverflow { false }; // filled up with nobody reading: what's in it is stale
};

// Correlation of the two bands' level contours in dB (exposed for tests).
double envelopeCorrelation(const double* a, const double* b, int n);

} // namespace fuzion
