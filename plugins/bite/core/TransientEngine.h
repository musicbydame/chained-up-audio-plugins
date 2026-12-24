#pragma once
// Bite: an adaptive, spectral transient processor.
//
//   in -> [encode L/R | M/S] -> STFT -> per-bin onset detector -> cut / boost mask -> ISTFT -> [decode] -> mix/delta -> out
//
// Every frequency bin has its own detector, so a transient is only cut (or boosted) at the
// frequencies that actually carry it, and there are no crossovers. The detector works on levels
// in dB relative to that bin's own recent past, so it reacts the same at any input level.
//
//   onset   = level now - a slowly rising reference of the same bin (falls fast, rises slowly)
//   excess  = onset - threshold(sensitivity)
//   amount  = depth * range(f) * (1 - e^(-excess / knee))     range(f): fades inward from lo..hi cut
//   the amount jumps on at once and then decays with "decay" (scaled per frequency by lf/hf)
//
// Sharpness sets the bandwidth of each cut/boost: it smooths the detector and the mask across
// frequency (low = broad, classic transient shaping; high = narrow, picks single partials).
// Latency is exactly N samples (the window size). Nothing in process() allocates or locks.

#include "AnalysisTap.h"
#include "Fft.h"
#include "SpectralOps.h"

#include <cmath>
#include <vector>

namespace bite {

enum class Mode { Cut = 0, Boost = 1 };
enum class StereoMode { LR = 0, MS = 1 };
enum class Window { Short = 0, Medium = 1, Long = 2 };

// Same inward fade as Velvet's default "24" range, for both the audio and the deck graph.
inline double rangeWeight(double hz, double lo, double hi) {
    return velvet::rangeWeight(hz, lo, hi > 0 ? hi : 1e9, 0.18);
}

struct Params {
    Mode  mode        = Mode::Cut;
    float depth       = 0.0f;   // dB, 0..20 (0 = nothing happens; the plug-in loads neutral)
    float sensitivity = 5.0f;   // 0..10, higher catches more (and quieter) transients
    float sharpness   = 3.0f;   // 0..10, bandwidth of each cut / boost
    float decay       = 2.0f;   // 0..10, 0 = only the very onset is touched
    float decayTilt   = 5.0f;   // 0..10, < 5 lows decay longer, > 5 highs decay longer
    StereoMode stereo = StereoMode::LR;
    float link        = 1.0f;   // 0..1
    float balanceA    = 1.0f;   // amount on mid (or left), 0..1
    float balanceB    = 1.0f;   // amount on side (or right), 0..1
    float loCutHz     = 0.0f;   // no processing below this (0 = no low cut)
    float hiCutHz     = 0.0f;   // ... and above this (0 = no high cut)
    float mix         = 1.0f;   // 0..1
    float trimDb      = 0.0f;   // wet only, -12..12
    bool  delta       = false;
};

// Window size per setting. Doubles at 88.2/96 kHz and quadruples at 176.4/192 kHz, so a preset
// sounds the same at every rate.
inline int windowSizeFor(Window w, double sampleRate) {
    const int base = w == Window::Short ? 512 : w == Window::Long ? 2048 : 1024;
    const int mult = sampleRate > 150000.0 ? 4 : sampleRate > 75000.0 ? 2 : 1;
    return base * mult;
}

// Display data: everything the editor draws, published about every 6 ms.
struct Frame {
    static constexpr int kPoints = velvet::AnalysisFrame::kPoints, kHist = 32;
    float inputDb[kPoints];   // input spectrum (peak over the interval)
    float outputDb[kPoints];  // output spectrum
    float gainDb[kPoints];    // applied gain per frequency: < 0 cut, > 0 boost (largest over the interval)
    // activity history, one entry per interval: newest last. histEnd counts every entry ever made.
    float histGain[kHist], histLevel[kHist];
    int histEnd = 0;
    int seq = 0;
    static float pointHz(int i) { return velvet::AnalysisFrame::pointHz(i); }
};

class TransientEngine {
public:
    static constexpr int kMaxChannels = 2;

    // Allocates for the largest window at this rate. Not real-time safe.
    void prepare(double sampleRate, int numChannels, Window window, bool hiRes);
    // Switches window / resolution without allocating. Resets state.
    void setWindow(Window w, bool hiRes);
    Window window() const { return window_; }
    bool hiRes() const { return hiRes_; }
    int latencySamples() const { return N_; }
    int hopSize() const { return H_; }

    void setParams(const Params& p);
    void reset();

    // In place, any block size; the output does not depend on how the audio is split into blocks.
    void process(float* const* io, int numChannels, int numSamples);

    velvet::TripleBuffer<Frame>& analysis() { return tap_; }

private:
    struct Channel {
        std::vector<float> inFifo, outAcc, outBuf, dry, re, im;
        std::vector<double> P, Pl, ref, amt;
        bool primed = false;
    };
    struct Smoother {
        double cur = 0, target = 0, step = 0; int left = 0;
        void set(double v) { cur = target = v; left = 0; }
        void to(double v, int steps) {
            if (std::abs(v - target) < 1e-12) return;
            target = v; left = steps; step = (target - cur) / steps;
        }
        double next() { if (left > 0) { cur += step; if (--left == 0) cur = target; } return cur; }
    };

    void configureForSize();
    void updateMapping();
    void processFrame();
    void publishIfDue();

    double fs_ = 48000.0;
    int numCh_ = 2, maxN_ = 0, N_ = 1024, H_ = 256, K_ = 512, pos_ = 0, dryPos_ = 0;
    Window window_ = Window::Medium;
    bool hiRes_ = false;
    float olaScale_ = 0.5f;

    Params params_, mappedFrom_;
    bool mappingDirty_ = true, rangeDirty_ = true;
    double theta_ = 6.0, knee_ = 5.0, aRise_ = 0, aFall_ = 0;

    velvet::Fft fft_;
    Channel ch_[kMaxChannels];
    std::vector<float> window_v_, frame_;
    std::vector<double> prefix_, weight_, rel_, L_, tgt_, tgtS_;
    std::vector<velvet::BinWindow> detWin_, maskWin_;
    double spectrumNorm_ = 1.0;

    // analysis
    struct PointMap { int k0, k1; double frac; bool interp; };
    std::vector<PointMap> pointMap_;
    std::vector<double> anaIn_, anaOut_, anaG_;
    double histG_ = 0.0, histL_ = -120.0;
    float histRingG_[Frame::kHist] {}, histRingL_[Frame::kHist] {};
    int histEnd_ = 0, hopsSincePublish_ = 0, hopsPerPublish_ = 1, seq_ = 0;
    velvet::TripleBuffer<Frame> tap_;

    Smoother mix_, delta_, trim_;
};

} // namespace bite
