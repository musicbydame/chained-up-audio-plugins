#pragma once

#include <atomic>
#include <vector>

namespace vaultz {

struct AuditionClip {
    std::vector<float> L;
    std::vector<float> R;
    double sampleRate = 48000.0;
    double detectedBpm = 0.0;
    bool isLoop = false;

    std::vector<float> waveLo;
    std::vector<float> waveHi;
    std::vector<float> waveRms;

    int numFrames() const noexcept { return static_cast<int>(L.size()); }
    bool empty() const noexcept { return L.empty(); }
};

class AuditionEngine {
public:
    struct PlayParams {
        bool bypassed = false;
        bool tempoSync = true;
        int loopMode = 0;         // 0 = Auto (clip->isLoop), 1 = Force Loop, 2 = Force One-Shot
        double targetBpm = 128.0;
        float pitchSemitones = 0.0f;
        float auditionGainDb = -3.0f;
        float outputGainDb = 0.0f;
    };

    struct UiState {
        std::atomic<bool> playing { false };
        std::atomic<float> playheadNorm { 0.0f };
        std::atomic<float> peakL { 0.0f };
        std::atomic<float> peakR { 0.0f };
    };

    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    /// Lock-free handoff. Returns this handoff's generation: the clip it replaces may still be read by
    /// the audio thread until clipAdopted(generation) is true, so keep the old clip alive until then.
    unsigned setClip(const AuditionClip* clip, bool startNow);
    bool clipAdopted(unsigned generation) const noexcept {
        return static_cast<int>(adoptedClipGen_.load(std::memory_order_acquire) - generation) >= 0;
    }
    void trigger();
    void stop();
    void seekNormalized(double norm01);

    bool isPlaying() const noexcept { return ui.playing.load(std::memory_order_relaxed); }

    /// Real-time audio callback: preserves incoming `outL`/`outR` at unity and mixes audition playback on top.
    void process(float* outL, float* outR, int numSamples, const PlayParams& params);

    /// Helper to compute normalized min/max/RMS waveform bins for studio UI rendering.
    static void buildWaveform(const std::vector<float>& L,
                              const std::vector<float>& R,
                              int numBins,
                              std::vector<float>& outLo,
                              std::vector<float>& outHi,
                              std::vector<float>& outRms);

    UiState ui;

private:
    float sampleCubic(const std::vector<float>& buf, double idx) const noexcept;
    double computeEffectiveRatio(const AuditionClip& clip, const PlayParams& params, bool effectiveLoop) const noexcept;

    double hostSampleRate_ = 48000.0;

    // Lock-free command counters (message thread writes, audio thread polls)
    std::atomic<const AuditionClip*> pendingClip_ { nullptr };
    std::atomic<bool> pendingStartNow_ { false };
    std::atomic<unsigned> clipGen_ { 0 };
    std::atomic<unsigned> adoptedClipGen_ { 0 }; // audio thread: last generation it switched to
    std::atomic<unsigned> triggerGen_ { 0 };
    std::atomic<unsigned> stopGen_ { 0 };
    std::atomic<unsigned> seekGen_ { 0 };
    std::atomic<float> seekNorm_ { 0.0f };

    // Audio-thread-only playback state
    const AuditionClip* activeClip_ = nullptr;
    unsigned seenClipGen_ = 0;
    unsigned seenTriggerGen_ = 0;
    unsigned seenStopGen_ = 0;
    unsigned seenSeekGen_ = 0;

    bool playing_ = false;
    bool stoppingFade_ = false;
    double playPos_ = 0.0; // source frame cursor

    // Dual-grain overlap-add time-stretch state (no heap allocation on audio thread)
    double grainPhase_ = 0.0;
    double grainStartA_ = 0.0;
    double grainStartB_ = 0.0;

    int fadeInRemain_ = 0;
    int fadeInTotal_ = 96;
    int fadeOutRemain_ = 0;
    int fadeOutTotal_ = 96;
};

} // namespace vaultz
