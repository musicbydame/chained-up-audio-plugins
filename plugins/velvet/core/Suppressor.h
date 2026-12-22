#pragma once
// The resonance suppressor: a multichannel STFT engine (§3, §5 of the write-up).
//
//   in -> [encode L/R | M/S] -> STFT -> detector -> gain mask -> ISTFT -> [decode] -> mix/delta -> out
//
// Latency is exactly N samples (the FFT size). The dry path is delayed by the same amount so
// Mix is a true parallel blend. Nothing in process() allocates, locks or makes system calls.

#include "AnalysisTap.h"
#include "Fft.h"
#include "Params.h"
#include "SpectralOps.h"

#include <atomic>
#include <cmath>
#include <vector>

namespace velvet {

class Suppressor {
public:
    static constexpr int kMaxChannels = 2;

    // Allocates everything for the largest FFT size at this sample rate. Not real-time safe.
    void prepare(double sampleRate, int numChannels, Quality quality);

    // Switches FFT size without allocating (buffers are sized for the largest). Resets state.
    void setQuality(Quality q);
    Quality quality() const { return quality_; }
    int latencySamples() const { return N_; }
    int fftSize() const { return N_; }

    void setParams(const SuppressorParams& p);
    void reset();

    // io: numChannels main channels, processed in place. sc: optional sidechain (may be null,
    // 1 or 2 channels). Works for any block size; output is identical for any block split.
    void process(float* const* io, int numChannels, const float* const* sc, int numScChannels, int numSamples);

    void setAnalysisEnabled(bool enabled) { analysisEnabled_.store(enabled, std::memory_order_relaxed); }
    TripleBuffer<AnalysisFrame>& analysis() { return tap_; }

private:
    // State that must persist per channel between frames (or across the channel loop).
    struct Channel {
        std::vector<float> inFifo, scFifo, outAcc, outBuf, dry;
        std::vector<float> re, im;
        std::vector<double> P, Pl, G;
    };
    // Intermediate mask buffers, fully rewritten for each channel inside processFrame(), so one
    // set is shared by all channels.
    struct Scratch {
        std::vector<double> envelope, targetGain;
    };

    struct Smoother {
        double cur = 0, target = 0, step = 0; int left = 0;
        void set(double v) { cur = target = v; left = 0; }
        void to(double v, int steps) {
            if (std::abs(v - target) < 1e-12) return;
            target = v; left = steps; step = (target - cur) / steps;
        }
        double next() {
            if (left > 0) { cur += step; if (--left == 0) cur = target; }
            return cur;
        }
    };

    void configureForSize();
    void updateMapping();
    void processFrame();
    void computeTarget(Channel& ch);
    void publishAnalysis();

    double fs_ = 48000.0;
    int numCh_ = 2, maxN_ = 0, N_ = 2048, H_ = 512, K_ = 1024, pos_ = 0, dryPos_ = 0;
    Quality quality_ = Quality::Standard;

    SuppressorParams params_, mappedFrom_;
    bool mappingDirty_ = true, scActive_ = false;
    MappedParams mp_ {};
    double aDet_ = 0, aAtt_ = 0, aRel_ = 0;

    Fft fft_;
    Channel ch_[kMaxChannels];
    Scratch sx_;
    std::vector<float> window_, frame_, scRe_, scIm_;
    std::vector<double> prefix_, focus_, anaIn_, anaOut_, anaG_;
    std::vector<int> deque_;
    std::vector<BinWindow> envWin_, maskWin_;
    double spectrumNorm_ = 1.0;

    // analysis point -> bin mapping
    struct PointMap { int k0, k1; double frac; bool interp; };
    std::vector<PointMap> pointMap_;
    TripleBuffer<AnalysisFrame> tap_;
    std::atomic<bool> analysisEnabled_ { true };
    int seq_ = 0;

    Smoother mix_, delta_, outGain_;
};

} // namespace velvet
