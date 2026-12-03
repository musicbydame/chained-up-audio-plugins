#include "ChronozEngine.h"

#include <algorithm>
#include <cmath>

namespace chronoz {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;

inline float sampleHermite(const std::vector<float>& buf, double pos) {
    const int n = (int) buf.size();
    if (n == 0 || pos < 0.0 || pos >= (double) n) return 0.0f;
    const int i = (int) pos;
    if (i < 1 || i + 2 >= n) {
        const int i1 = std::min(n - 1, i + 1);
        const float f = (float) (pos - (double) i);
        return buf[(size_t) i] * (1.0f - f) + buf[(size_t) i1] * f;
    }
    const float t = (float) (pos - (double) i);
    const float y0 = buf[(size_t) (i - 1)];
    const float y1 = buf[(size_t) i];
    const float y2 = buf[(size_t) (i + 1)];
    const float y3 = buf[(size_t) (i + 2)];
    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + c0;
}
} // namespace

void ChronozEngine::prepare(double sampleRate, int /*maxBlockSize*/) {
    fs_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    reset();
}

void ChronozEngine::reset() {
    previewSamplePos_ = 0.0;
    lastClickBeatIndex_ = -1;
    clickSamplesRem_ = 0;
    clickPhase_ = 0.0;
    ui.playheadBeat.store(-1.0, std::memory_order_relaxed);
    ui.playing.store(false, std::memory_order_relaxed);
    ui.peakLevel.store(0.0f, std::memory_order_relaxed);
}

void ChronozEngine::setClip(const WarpedClip* clip) {
    activeClip_.store(clip, std::memory_order_release);
}

void ChronozEngine::startPreview(double startBeat) {
    seekBeatVal_.store(std::max(0.0, startBeat), std::memory_order_relaxed);
    seekPending_.store(true, std::memory_order_release);
    previewPlaying_.store(true, std::memory_order_release);
}

void ChronozEngine::stopPreview() {
    previewPlaying_.store(false, std::memory_order_release);
}

void ChronozEngine::togglePreview() {
    if (previewPlaying_.load(std::memory_order_relaxed)) {
        stopPreview();
    } else {
        startPreview(0.0);
    }
}

void ChronozEngine::seekBeat(double beat) {
    seekBeatVal_.store(std::max(0.0, beat), std::memory_order_relaxed);
    seekPending_.store(true, std::memory_order_release);
}

void ChronozEngine::process(float* left, float* right, int numSamples, const PlayParams& p) {
    if (numSamples <= 0) return;

    if (p.bypassed) {
        ui.playing.store(false, std::memory_order_relaxed);
        return;
    }

    const WarpedClip* clip = activeClip_.load(std::memory_order_acquire);
    const bool hasClip = (clip != nullptr && !clip->audio.empty() && clip->bpm > 0.0 && clip->totalBeats > 0.0);

    const bool useDaw = p.dawSync && p.hostPlaying;
    const bool usePreview = !useDaw && previewPlaying_.load(std::memory_order_acquire);
    const bool isPlaying = hasClip && (useDaw || usePreview);

    if (!isPlaying) {
        ui.playing.store(false, std::memory_order_relaxed);
        if (!useDaw && !usePreview) lastClickBeatIndex_ = -1;
        return;
    }

    const double clipFs = clip->audio.sampleRate > 0.0 ? clip->audio.sampleRate : fs_;
    const double clipBpm = clip->bpm;
    const double totalBeats = clip->totalBeats;
    const double playBpm = (useDaw && p.hostBpm > 0.0) ? p.hostBpm : clipBpm;
    const double beatsPerSample = playBpm / (60.0 * fs_);
    const double clipSamplesPerBeat = (60.0 / clipBpm) * clipFs;
    const bool hasRight = clip->audio.right.size() == clip->audio.left.size();

    // Handle seek for manual preview
    if (usePreview && seekPending_.exchange(false, std::memory_order_acquire)) {
        const double sb = seekBeatVal_.load(std::memory_order_relaxed);
        previewSamplePos_ = (sb / std::max(1e-9, beatsPerSample));
        lastClickBeatIndex_ = -1;
    }

    const float gainCoeff = 1.0f - std::exp(-1.0f / (float) (0.008 * fs_));
    float peak = 0.0f;
    double curBeat = 0.0;

    for (int i = 0; i < numSamples; ++i) {
        smoothOutGain_ += gainCoeff * (p.outputGain - smoothOutGain_);

        double beatPos = 0.0;
        if (useDaw) {
            beatPos = p.hostPpq + (double) i * beatsPerSample;
            if (beatPos < 0.0) continue;
        } else {
            beatPos = previewSamplePos_ * beatsPerSample;
            previewSamplePos_ += 1.0;
        }

        if (p.loop) {
            beatPos = std::fmod(beatPos, totalBeats);
            if (beatPos < 0.0) beatPos += totalBeats;
        } else if (beatPos >= totalBeats) {
            if (usePreview) previewPlaying_.store(false, std::memory_order_release);
            break;
        }

        curBeat = beatPos;

        // Read warped stereo vocal sample
        const double clipSamplePos = beatPos * clipSamplesPerBeat;
        const float vL = sampleHermite(clip->audio.left, clipSamplePos) * smoothOutGain_;
        const float vR = (hasRight ? sampleHermite(clip->audio.right, clipSamplePos) : vL) * smoothOutGain_;

        // Built-in sample-accurate metronome click
        float clickSample = 0.0f;
        if (p.metronomeOn) {
            const int beatIdx = (int) std::floor(beatPos + 1e-6);
            if (beatIdx != lastClickBeatIndex_) {
                lastClickBeatIndex_ = beatIdx;
                clickAccented_ = ((beatIdx % 4) == 0);
                clickSamplesRem_ = (int) std::round(0.022 * fs_); // crisp 22ms woodblock click
                clickPhase_ = 0.0;
                ui.metronomeBeat.store(beatIdx % 4, std::memory_order_relaxed);
            }
            if (clickSamplesRem_ > 0) {
                const int totalClick = (int) std::round(0.022 * fs_);
                const double t = (double) (totalClick - clickSamplesRem_) / fs_;
                const double freq = clickAccented_ ? 1680.0 : 1080.0;
                const double env = std::exp(-t * 165.0) * std::min(1.0, t * 2500.0);
                clickPhase_ += kTwoPi * freq / fs_;
                clickSample = (float) (std::sin(clickPhase_) * env * (clickAccented_ ? 1.0 : 0.72) * (double) p.metronomeGain);
                --clickSamplesRem_;
            }
        }

        left[i] += vL + clickSample;
        if (right != nullptr) right[i] += vR + clickSample;

        peak = std::max(peak, std::max(std::abs(vL), std::abs(vR)));
    }

    ui.playheadBeat.store(curBeat, std::memory_order_relaxed);
    ui.playing.store(true, std::memory_order_relaxed);
    ui.peakLevel.store(peak, std::memory_order_relaxed);
}

} // namespace chronoz
