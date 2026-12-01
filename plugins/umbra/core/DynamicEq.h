#pragma once
// Zero-latency parametric EQ with optional dynamic gain per band.
//
// Filters are trapezoidal (TPT) state-variable filters, which are the bilinear transform of
// the analog prototypes, so magnitudeDb() below gives exactly what the audio path does.
// Detection for a dynamic band reads the EQ's *input* through a filter matched to that band
// (band-pass for bells, low-/high-pass for shelves). Above threshold the band's gain moves
// toward gain + range along the same saturating curve the suppressor uses: it starts at
// 2:1 and never goes past range.

#include <atomic>
#include <cmath>

namespace umbra {

enum class BandType { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch };
enum class CutSlope { dB12 = 0, dB24, dB48 };

struct BandParams {
    bool     on          = false;
    BandType type        = BandType::Bell;
    float    freqHz      = 1000.0f;
    float    gainDb      = 0.0f;     // static gain, -24..24
    float    q           = 0.707f;   // 0.1..18
    CutSlope slope       = CutSlope::dB24;
    bool     dynamic     = false;
    float    thresholdDb = -30.0f;   // detector level (dBFS peak) where dynamics begin
    float    rangeDb     = -6.0f;    // how far dynamics may move the gain (sign = direction)
    float    attackMs    = 10.0f;
    float    releaseMs   = 120.0f;
    bool     autoRelease = false;   // program-dependent release: short hits let go fast,
                                    // sustained notes let go slowly (the release knob is unused)
};

inline bool bandHasGain(BandType t) { return t == BandType::Bell || t == BandType::LowShelf || t == BandType::HighShelf; }

class DynamicEq {
public:
    static constexpr int kNumBands = 8, kMaxStages = 4, kMaxChannels = 2, kControlInterval = 16;

    void prepare(double sampleRate, int numChannels);
    void reset();
    void setBand(int index, const BandParams& p) { bands_[index].target = p; }
    void process(float* const* io, int numChannels, int numSamples);

    // Live dynamic gain offset of a band, for the UI. Safe to call from any thread.
    float dynamicGainDb(int index) const { return bands_[index].uiDyn.load(std::memory_order_relaxed); }

    // Exact magnitude response of one band with the given total gain (static + dynamic).
    static double magnitudeDb(const BandParams& p, double totalGainDb, double freqHz, double sampleRate);
    // Dynamic gain offset for a detector level.
    static double dynamicCurve(double levelDb, double thresholdDb, double rangeDb);

    struct Stage { double a1 = 0, a2 = 0, a3 = 0, m0 = 1, m1 = 0, m2 = 0, k = 1, g = 0; };
    // Designs the filter cascade for the given settings; returns the number of stages.
    static int design(BandType type, CutSlope slope, double freqHz, double q, double gainDb, double sampleRate, Stage* out);

private:
    struct Band {
        BandParams target;
        double lf = 0, gain = 0, lq = 0;   // smoothed log-freq, gain dB, log-Q
        bool primed = false;
        double amt = 0, dynAmt = 0, env = 0, sustain = 0; // sustain: seconds spent above threshold (auto release)
        int nStages = 0;
        Stage st[kMaxStages];
        double ic1[kMaxChannels][kMaxStages] {}, ic2[kMaxChannels][kMaxStages] {};
        Stage det;
        double dic1[kMaxChannels] {}, dic2[kMaxChannels] {};
        BandType activeType = BandType::Bell;
        CutSlope activeSlope = CutSlope::dB24;
        std::atomic<float> uiDyn { 0.0f };
    };

    void controlTick(Band& b);
    void clearState(Band& b);

    double shortRelease_ = 0, longRelease_ = 0;
    double fs_ = 48000.0, aSmooth_ = 0, aAmt_ = 0;
    int numCh_ = 2, ctrl_ = 0;
    Band bands_[kNumBands];
    float scratch_[kMaxChannels][kControlInterval] {};
};

} // namespace umbra
