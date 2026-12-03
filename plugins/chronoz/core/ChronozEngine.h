#pragma once

#include "VocalAnalyzer.h"

#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace chronoz {

struct WarpedClip {
    AudioData audio;
    double bpm = 128.0;
    double totalBeats = 16.0;
    int serial = 0;
};

struct PlayParams {
    bool bypassed = false;
    bool dawSync = true;
    bool loop = true;
    bool metronomeOn = false;
    float metronomeGain = 0.45f; // linear
    float outputGain = 1.0f;     // linear
    bool hostPlaying = false;
    double hostPpq = 0.0;
    double hostBpm = 128.0;
};

class ChronozEngine {
public:
    ChronozEngine() = default;
    ~ChronozEngine() = default;

    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    // Audio thread: renders warped vocal + optional metronome click into left/right buffers.
    void process(float* left, float* right, int numSamples, const PlayParams& p);

    // Message thread: install newly rendered warped clip (caller manages old clip lifetime via retired list).
    void setClip(const WarpedClip* clip);

    // Transport preview controls (thread-safe)
    void startPreview(double startBeat = 0.0);
    void stopPreview();
    void togglePreview();
    void seekBeat(double beat);
    bool isPreviewPlaying() const { return previewPlaying_.load(std::memory_order_relaxed); }

    // UI readouts (lock-free, updated on audio thread)
    struct UiState {
        std::atomic<double> playheadBeat { -1.0 };
        std::atomic<bool> playing { false };
        std::atomic<float> peakLevel { 0.0f };
        std::atomic<int> metronomeBeat { -1 }; // 0..3 for visual flash on click
    } ui;

private:
    double fs_ = 48000.0;
    std::atomic<const WarpedClip*> activeClip_ { nullptr };

    std::atomic<bool> previewPlaying_ { false };
    std::atomic<bool> seekPending_ { false };
    std::atomic<double> seekBeatVal_ { 0.0 };

    double previewSamplePos_ = 0.0;
    int lastClickBeatIndex_ = -1;
    int clickSamplesRem_ = 0;
    bool clickAccented_ = false;
    double clickPhase_ = 0.0;
    float smoothOutGain_ = 1.0f;
};

} // namespace chronoz
