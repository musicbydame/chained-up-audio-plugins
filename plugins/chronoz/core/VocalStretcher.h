#pragma once

#include "VocalAnalyzer.h"

#include <atomic>
#include <vector>

namespace chronoz {

enum class StretchEngine {
    VocalPro = 0, // Transient-preserving peak-phase-locked STFT + formant lock (default)
    Solo = 1,     // Pitch-period-aware WSOLA (zero phasiness on dry monophonic vocals)
    Complex = 2   // Wideband multi-voice phase-locked STFT (vocal stacks / reverb stems)
};

struct StretchConfig {
    StretchEngine engine = StretchEngine::VocalPro;
    double targetBpm = 128.0;
    float pitchSemitones = 0.0f;       // -12 .. +12 (0 = key untouched)
    float formantShift = 0.0f;         // -12 .. +12
    bool preserveFormants = true;
    float transientPreservation = 0.85f; // 0 .. 1
    bool trimToExactBars = true;
};

class WarpMap {
public:
    WarpMap(const std::vector<WarpMarker>& markers, double targetBpm, double sampleRate, double sourceDurationSec);

    double targetBpm() const { return bpm_; }
    double sampleRate() const { return fs_; }
    double totalBeats() const { return totalBeats_; }
    double outputDurationSec() const { return totalBeats_ * 60.0 / bpm_; }
    int outputNumSamples() const { return (int) std::llround(outputDurationSec() * fs_); }

    double srcSecForOutBeat(double beat) const;
    double srcSampleForOutSample(double outSample) const;
    double outBeatForSrcSec(double srcSec) const;

private:
    std::vector<WarpMarker> markers_;
    double bpm_ = 128.0;
    double fs_ = 48000.0;
    double srcDur_ = 0.0;
    double totalBeats_ = 4.0;
};

// Renders the warped stereo audio according to markers and StretchConfig.
// Optional cancelFlag allows background worker threads to abort promptly when settings change.
AudioData stretchVocal(const AudioData& src,
                       const std::vector<WarpMarker>& markers,
                       double totalBeats,
                       const StretchConfig& cfg,
                       const std::atomic<bool>* cancelFlag = nullptr);

} // namespace chronoz
