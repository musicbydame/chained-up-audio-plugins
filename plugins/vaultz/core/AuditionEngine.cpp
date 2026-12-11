#include "AuditionEngine.h"

#include <algorithm>
#include <cmath>

namespace vaultz {
namespace {

constexpr double kPi = 3.14159265358979323846;

inline float dbToGain(float db) noexcept {
    if (db <= -80.0f) return 0.0f;
    return std::pow(10.0f, db * 0.05f);
}

inline float clampf(float x, float lo, float hi) noexcept {
    return x < lo ? lo : (x > hi ? hi : x);
}

} // namespace

void AuditionEngine::prepare(double sampleRate, int /*maxBlockSize*/) {
    hostSampleRate_ = sampleRate > 1000.0 ? sampleRate : 48000.0;
    fadeInTotal_ = std::max(16, static_cast<int>(std::llround(hostSampleRate_ * 0.002)));  // 2 ms
    fadeOutTotal_ = fadeInTotal_;
    reset();
}

void AuditionEngine::reset() {
    playing_ = false;
    stoppingFade_ = false;
    playPos_ = 0.0;
    grainPhase_ = 0.0;
    grainStartA_ = 0.0;
    grainStartB_ = 0.0;
    fadeInRemain_ = 0;
    fadeOutRemain_ = 0;
    ui.playing.store(false, std::memory_order_relaxed);
    ui.playheadNorm.store(0.0f, std::memory_order_relaxed);
    ui.peakL.store(0.0f, std::memory_order_relaxed);
    ui.peakR.store(0.0f, std::memory_order_relaxed);
}

unsigned AuditionEngine::setClip(const AuditionClip* clip, bool startNow) {
    pendingClip_.store(clip, std::memory_order_release);
    pendingStartNow_.store(startNow, std::memory_order_release);
    return clipGen_.fetch_add(1, std::memory_order_acq_rel) + 1;
}

void AuditionEngine::trigger() {
    triggerGen_.fetch_add(1, std::memory_order_acq_rel);
}

void AuditionEngine::stop() {
    stopGen_.fetch_add(1, std::memory_order_acq_rel);
}

void AuditionEngine::seekNormalized(double norm01) {
    seekNorm_.store(clampf(static_cast<float>(norm01), 0.0f, 0.9999f), std::memory_order_release);
    seekGen_.fetch_add(1, std::memory_order_acq_rel);
}

float AuditionEngine::sampleCubic(const std::vector<float>& buf, double idx) const noexcept {
    const int n = static_cast<int>(buf.size());
    if (n <= 0) return 0.0f;
    if (idx <= 0.0) return buf[0];
    if (idx >= static_cast<double>(n - 1)) return buf[static_cast<std::size_t>(n - 1)];

    const int i1 = static_cast<int>(idx);
    const float f = static_cast<float>(idx - static_cast<double>(i1));
    const float y0 = buf[static_cast<std::size_t>(std::max(0, i1 - 1))];
    const float y1 = buf[static_cast<std::size_t>(i1)];
    const float y2 = buf[static_cast<std::size_t>(std::min(n - 1, i1 + 1))];
    const float y3 = buf[static_cast<std::size_t>(std::min(n - 1, i1 + 2))];

    const float c0 = y1;
    const float c1 = 0.5f * (y2 - y0);
    const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
    const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * f + c2) * f + c1) * f + c0;
}

double AuditionEngine::computeEffectiveRatio(const AuditionClip& clip, const PlayParams& params, bool effectiveLoop) const noexcept {
    if (!params.tempoSync || !effectiveLoop || clip.detectedBpm < 50.0 || params.targetBpm < 40.0)
        return 1.0;

    double r = params.targetBpm / clip.detectedBpm;
    // Fold half/double-time differences into natural pocket [0.68, 1.45]
    while (r > 1.45) r *= 0.5;
    while (r < 0.68) r *= 2.0;
    return std::min(2.0, std::max(0.5, r));
}

void AuditionEngine::process(float* outL, float* outR, int numSamples, const PlayParams& params) {
    // Poll lock-free clip handoff
    const unsigned cg = clipGen_.load(std::memory_order_acquire);
    if (cg != seenClipGen_) {
        seenClipGen_ = cg;
        activeClip_ = pendingClip_.load(std::memory_order_acquire);
        // release: every earlier read of the previous clip happens before the message thread frees it
        adoptedClipGen_.store(cg, std::memory_order_release);
        const bool startNow = pendingStartNow_.load(std::memory_order_acquire);
        playPos_ = 0.0;
        grainPhase_ = 0.0;
        grainStartA_ = 0.0;
        grainStartB_ = 0.0;
        stoppingFade_ = false;
        fadeOutRemain_ = 0;

        if (activeClip_ != nullptr && !activeClip_->empty() && startNow) {
            playing_ = true;
            fadeInRemain_ = fadeInTotal_;
        } else {
            playing_ = false;
            fadeInRemain_ = 0;
        }
    }

    const unsigned tg = triggerGen_.load(std::memory_order_acquire);
    if (tg != seenTriggerGen_) {
        seenTriggerGen_ = tg;
        if (activeClip_ != nullptr && !activeClip_->empty()) {
            playPos_ = 0.0;
            grainPhase_ = 0.0;
            grainStartA_ = 0.0;
            grainStartB_ = 0.0;
            playing_ = true;
            stoppingFade_ = false;
            fadeOutRemain_ = 0;
            fadeInRemain_ = fadeInTotal_;
        }
    }

    const unsigned sg = stopGen_.load(std::memory_order_acquire);
    if (sg != seenStopGen_) {
        seenStopGen_ = sg;
        if (playing_ && !stoppingFade_) {
            stoppingFade_ = true;
            fadeOutRemain_ = fadeOutTotal_;
        }
    }

    const unsigned sk = seekGen_.load(std::memory_order_acquire);
    if (sk != seenSeekGen_) {
        seenSeekGen_ = sk;
        if (activeClip_ != nullptr && !activeClip_->empty()) {
            const float norm = seekNorm_.load(std::memory_order_acquire);
            playPos_ = static_cast<double>(norm) * static_cast<double>(activeClip_->numFrames() - 1);
            grainPhase_ = 0.0;
            grainStartA_ = playPos_;
            grainStartB_ = playPos_;
            fadeInRemain_ = fadeInTotal_;
        }
    }

    if (params.bypassed || activeClip_ == nullptr || activeClip_->empty() || !playing_) {
        if (params.bypassed) {
            ui.playing.store(false, std::memory_order_relaxed);
            ui.peakL.store(0.0f, std::memory_order_relaxed);
            ui.peakR.store(0.0f, std::memory_order_relaxed);
        } else {
            ui.playing.store(playing_, std::memory_order_relaxed);
            ui.peakL.store(0.0f, std::memory_order_relaxed);
            ui.peakR.store(0.0f, std::memory_order_relaxed);
        }
        return;
    }

    const AuditionClip& clip = *activeClip_;
    const int nFrames = clip.numFrames();
    const double srcSr = clip.sampleRate > 1000.0 ? clip.sampleRate : 48000.0;
    const double pitchRatio = std::pow(2.0, static_cast<double>(params.pitchSemitones) / 12.0);
    const double srPitchStep = (srcSr / hostSampleRate_) * pitchRatio;

    const bool effectiveLoop = (params.loopMode == 1) ? true
                             : (params.loopMode == 2) ? false
                             : clip.isLoop;

    const double tempoRatio = computeEffectiveRatio(clip, params, effectiveLoop);
    const bool useStretcher = std::abs(tempoRatio - 1.0) > 0.005;
    const float gain = dbToGain(params.auditionGainDb + params.outputGainDb);

    // 22 ms Hann grain in source-sample coordinates
    const double grainLenSrc = std::max(256.0, 0.022 * srcSr);
    const double grainAdvanceHost = 1.0 / (0.5 * grainLenSrc / std::max(0.25, srPitchStep));

    float blockPeakL = 0.0f;
    float blockPeakR = 0.0f;

    const bool hasStereoR = clip.R.size() == clip.L.size();
    const auto& bufL = clip.L;
    const auto& bufR = hasStereoR ? clip.R : clip.L;

    auto wrapOrEnd = [&](double pos) -> double {
        if (effectiveLoop) {
            while (pos >= static_cast<double>(nFrames)) pos -= static_cast<double>(nFrames);
            while (pos < 0.0) pos += static_cast<double>(nFrames);
        }
        return pos;
    };

    for (int i = 0; i < numSamples; ++i) {
        if (!playing_) break;

        if (!effectiveLoop && playPos_ >= static_cast<double>(nFrames - 1)) {
            playing_ = false;
            stoppingFade_ = false;
            playPos_ = 0.0;
            break;
        }

        float sL = 0.0f, sR = 0.0f;
        if (!useStretcher) {
            const double p = wrapOrEnd(playPos_);
            sL = sampleCubic(bufL, p);
            sR = sampleCubic(bufR, p);
            playPos_ += srPitchStep;
            if (effectiveLoop && playPos_ >= static_cast<double>(nFrames))
                playPos_ = wrapOrEnd(playPos_);
        } else {
            // Dual-grain Hann overlap-add (phase-offset 0.5 for constant-power unity sum)
            const double pA = grainPhase_;
            const double pB = pA >= 0.5 ? (pA - 0.5) : (pA + 0.5);

            const double idxA = wrapOrEnd(grainStartA_ + pA * grainLenSrc);
            const double idxB = wrapOrEnd(grainStartB_ + pB * grainLenSrc);

            const float wA = static_cast<float>(0.5 * (1.0 - std::cos(2.0 * kPi * pA)));
            const float wB = static_cast<float>(0.5 * (1.0 - std::cos(2.0 * kPi * pB)));

            sL = wA * sampleCubic(bufL, idxA) + wB * sampleCubic(bufL, idxB);
            sR = wA * sampleCubic(bufR, idxA) + wB * sampleCubic(bufR, idxB);

            const double prevPhase = grainPhase_;
            grainPhase_ += grainAdvanceHost;
            playPos_ += srPitchStep * tempoRatio;
            if (effectiveLoop && playPos_ >= static_cast<double>(nFrames))
                playPos_ = wrapOrEnd(playPos_);

            if (prevPhase < 0.5 && grainPhase_ >= 0.5) {
                // Grain B just passed 0 -> reset its start anchor to current analysis cursor
                grainStartB_ = playPos_;
            }
            if (grainPhase_ >= 1.0) {
                grainPhase_ -= 1.0;
                grainStartA_ = playPos_;
            }
        }

        // Apply click-free fade-in / fade-out envelope + tail fade on one-shots
        float env = 1.0f;
        if (fadeInRemain_ > 0) {
            const float t = 1.0f - static_cast<float>(fadeInRemain_) / static_cast<float>(fadeInTotal_);
            env *= 0.5f * (1.0f - std::cos(static_cast<float>(kPi) * t));
            --fadeInRemain_;
        }
        if (stoppingFade_) {
            if (fadeOutRemain_ > 0) {
                const float t = static_cast<float>(fadeOutRemain_) / static_cast<float>(fadeOutTotal_);
                env *= 0.5f * (1.0f - std::cos(static_cast<float>(kPi) * t));
                --fadeOutRemain_;
            } else {
                env = 0.0f;
                playing_ = false;
                stoppingFade_ = false;
                playPos_ = 0.0;
            }
        } else if (!effectiveLoop) {
            const double remain = static_cast<double>(nFrames - 1) - playPos_;
            if (remain < static_cast<double>(fadeOutTotal_) && remain >= 0.0) {
                const float t = static_cast<float>(remain / static_cast<double>(fadeOutTotal_));
                env *= 0.5f * (1.0f - std::cos(static_cast<float>(kPi) * t));
            }
        }

        const float outSampleL = sL * gain * env;
        const float outSampleR = sR * gain * env;
        if (outL != nullptr) outL[i] += outSampleL;
        if (outR != nullptr) outR[i] += outSampleR;

        blockPeakL = std::max(blockPeakL, std::abs(outSampleL));
        blockPeakR = std::max(blockPeakR, std::abs(outSampleR));
    }

    ui.playing.store(playing_, std::memory_order_relaxed);
    const float norm = nFrames > 1 ? clampf(static_cast<float>(playPos_ / static_cast<double>(nFrames - 1)), 0.0f, 1.0f) : 0.0f;
    ui.playheadNorm.store(playing_ ? norm : 0.0f, std::memory_order_relaxed);
    ui.peakL.store(blockPeakL, std::memory_order_relaxed);
    ui.peakR.store(blockPeakR, std::memory_order_relaxed);
}

void AuditionEngine::buildWaveform(const std::vector<float>& L,
                                   const std::vector<float>& R,
                                   int numBins,
                                   std::vector<float>& outLo,
                                   std::vector<float>& outHi,
                                   std::vector<float>& outRms) {
    outLo.assign(static_cast<std::size_t>(std::max(1, numBins)), 0.0f);
    outHi.assign(static_cast<std::size_t>(std::max(1, numBins)), 0.0f);
    outRms.assign(static_cast<std::size_t>(std::max(1, numBins)), 0.0f);
    if (L.empty() || numBins <= 0) return;

    const std::size_t n = L.size();
    const bool stereo = R.size() == n;

    for (int b = 0; b < numBins; ++b) {
        const std::size_t i0 = (static_cast<std::size_t>(b) * n) / static_cast<std::size_t>(numBins);
        std::size_t i1 = (static_cast<std::size_t>(b + 1) * n) / static_cast<std::size_t>(numBins);
        if (i1 <= i0) i1 = std::min(n, i0 + 1);

        float mn = 1.0f, mx = -1.0f;
        double sumSq = 0.0;
        for (std::size_t i = i0; i < i1; ++i) {
            float v = stereo ? 0.5f * (L[i] + R[i]) : L[i];
            mn = std::min(mn, v);
            mx = std::max(mx, v);
            sumSq += static_cast<double>(v) * static_cast<double>(v);
        }
        outLo[static_cast<std::size_t>(b)] = clampf(mn, -1.0f, 1.0f);
        outHi[static_cast<std::size_t>(b)] = clampf(mx, -1.0f, 1.0f);
        outRms[static_cast<std::size_t>(b)] = clampf(static_cast<float>(std::sqrt(sumSq / static_cast<double>(i1 - i0))), 0.0f, 1.0f);
    }
}

} // namespace vaultz
