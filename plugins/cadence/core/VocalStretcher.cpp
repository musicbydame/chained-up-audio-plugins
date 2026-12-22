#include "VocalStretcher.h"
#include "Fft.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cadence {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline float princarg(float x) {
    x = std::fmod(x + (float) kPi, (float) kTwoPi);
    if (x < 0.0f) x += (float) kTwoPi;
    return x - (float) kPi;
}

inline double clampd(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

inline float sampleLinear(const std::vector<float>& buf, double pos) {
    const int n = (int) buf.size();
    if (n == 0 || pos < 0.0 || pos >= (double) (n - 1)) return 0.0f;
    const int i0 = (int) pos;
    const float f = (float) (pos - (double) i0);
    return buf[(size_t) i0] * (1.0f - f) + buf[(size_t) (i0 + 1)] * f;
}

inline float sampleCubic(const std::vector<float>& buf, double pos) {
    const int n = (int) buf.size();
    if (n < 4 || pos < 1.0 || pos >= (double) (n - 2)) return sampleLinear(buf, pos);
    const int i = (int) pos;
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

// Compute smooth spectral envelope (in log-magnitude domain) for formant preservation.
void computeSpectralEnvelope(const std::vector<float>& mag, std::vector<float>& env, int halfWin) {
    const int K = (int) mag.size();
    env.resize((size_t) K);
    std::vector<float> logM((size_t) K);
    for (int k = 0; k < K; ++k) logM[(size_t) k] = std::log(mag[(size_t) k] + 1e-6f);

    // Prefix sum for O(K) boxcar smoothing (two passes = triangular smoothing)
    std::vector<double> pref((size_t) K + 1, 0.0);
    std::vector<float> tmp((size_t) K, 0.0f);
    for (int pass = 0; pass < 2; ++pass) {
        const auto& src = (pass == 0) ? logM : tmp;
        auto& dst = (pass == 0) ? tmp : env;
        pref[0] = 0.0;
        for (int k = 0; k < K; ++k) pref[(size_t) (k + 1)] = pref[(size_t) k] + (double) src[(size_t) k];
        for (int k = 0; k < K; ++k) {
            const int lo = std::max(0, k - halfWin);
            const int hi = std::min(K - 1, k + halfWin);
            dst[(size_t) k] = (float) ((pref[(size_t) (hi + 1)] - pref[(size_t) lo]) / (double) (hi - lo + 1));
        }
    }
    for (int k = 0; k < K; ++k) env[(size_t) k] = std::exp(env[(size_t) k]);
}

// Peak-Phase-Locked STFT time-stretcher (VOCAL PRO / COMPLEX)
AudioData stretchPhaseLocked(const AudioData& src,
                             const WarpMap& map,
                             double outLenSamples,
                             double pitchRatio,
                             const StretchConfig& cfg,
                             const std::atomic<bool>* cancelFlag) {
    const double fs = src.sampleRate;
    const bool isComplex = (cfg.engine == StretchEngine::Complex);
    int fftN = (fs > 64000.0) ? 4096 : 2048;
    if (isComplex && fftN < 4096) fftN = 4096;

    const int hs = fftN / 8; // 8x overlap (exact Hann^2 COLA = 3.0)
    const int dA = hs;       // fixed instantaneous-frequency analysis step
    const int numBins = fftN / 2 + 1;
    const float colaNorm = 1.0f / 3.0f;

    // Pre-resample output length if pitch shifting (we stretch by pitchRatio, then resample back by 1/pitchRatio)
    const int preOutSamples = std::max(fftN, (int) std::llround(outLenSamples * pitchRatio));
    const int numFrames = (preOutSamples + hs - 1) / hs + 1;

    AudioData out;
    out.sampleRate = fs;
    out.left.assign((size_t) preOutSamples + (size_t) fftN, 0.0f);
    out.right.assign((size_t) preOutSamples + (size_t) fftN, 0.0f);

    const bool hasRight = src.right.size() == src.left.size();
    const auto& srcL = src.left;
    const auto& srcR = hasRight ? src.right : src.left;

    // Hann window
    std::vector<float> win((size_t) fftN);
    for (int i = 0; i < fftN; ++i)
        win[(size_t) i] = 0.5f * (1.0f - std::cos((float) kTwoPi * (float) i / (float) fftN));

    velvet::Fft fft;
    fft.prepare(fftN);
    fft.setSize(fftN);

    std::vector<float> timeBuf((size_t) fftN);
    std::vector<float> reL((size_t) numBins), imL((size_t) numBins);
    std::vector<float> reR((size_t) numBins), imR((size_t) numBins);
    std::vector<float> rePrevL((size_t) numBins), imPrevL((size_t) numBins);
    std::vector<float> rePrevR((size_t) numBins), imPrevR((size_t) numBins);

    std::vector<float> magL((size_t) numBins), phL((size_t) numBins);
    std::vector<float> magR((size_t) numBins), phR((size_t) numBins);
    std::vector<float> prevPhL((size_t) numBins), prevPhR((size_t) numBins);
    std::vector<float> midMag((size_t) numBins), prevMidMag((size_t) numBins, 0.0f);

    std::vector<float> synthPhL((size_t) numBins, 0.0f);
    std::vector<float> synthPhR((size_t) numBins, 0.0f);
    std::vector<float> nextSynthPhL((size_t) numBins, 0.0f);
    std::vector<float> nextSynthPhR((size_t) numBins, 0.0f);

    std::vector<float> omega((size_t) numBins);
    for (int k = 0; k < numBins; ++k) omega[(size_t) k] = (float) kTwoPi * (float) k / (float) fftN;

    std::vector<int> peaks;
    peaks.reserve((size_t) numBins / 4);

    // Formant correction parameters
    const bool doFormant = (std::abs(cfg.pitchSemitones) > 0.01f && cfg.preserveFormants) || std::abs(cfg.formantShift) > 0.01f;
    const double formantScale = (cfg.preserveFormants ? (1.0 / pitchRatio) : 1.0) * std::pow(2.0, (double) cfg.formantShift / 12.0);
    const int envHalfWin = std::max(4, (int) std::round(320.0 * fftN / fs));
    std::vector<float> envL, envR;

    const float transSens = clampd((double) cfg.transientPreservation, 0.0, 1.0);
    const float transThresh = isComplex ? 0.55f : (0.62f - 0.34f * transSens);
    int framesSinceReset = 100;

    auto readWindowed = [&](const std::vector<float>& buf, double centerSample, std::vector<float>& dst) {
        const double start = centerSample - 0.5 * (double) fftN;
        const int iStart = (int) std::floor(start);
        const float frac = (float) (start - (double) iStart);
        const int n = (int) buf.size();
        for (int i = 0; i < fftN; ++i) {
            const int idx = iStart + i;
            float s = 0.0f;
            if (idx >= 0 && idx + 1 < n) {
                s = buf[(size_t) idx] * (1.0f - frac) + buf[(size_t) (idx + 1)] * frac;
            } else if (idx >= 0 && idx < n) {
                s = buf[(size_t) idx];
            }
            dst[(size_t) i] = s * win[(size_t) i];
        }
    };

    for (int m = 0; m < numFrames; ++m) {
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) return {};

        const double outCenter = (double) m * (double) hs / pitchRatio;
        const double srcCenter = map.srcSampleForOutSample(outCenter);
        if (srcCenter >= (double) src.numSamples() + (double) fftN) break;

        // Current analysis frame at srcCenter
        readWindowed(srcL, srcCenter, timeBuf);
        fft.forward(timeBuf.data(), reL.data(), imL.data());
        readWindowed(srcR, srcCenter, timeBuf);
        fft.forward(timeBuf.data(), reR.data(), imR.data());

        // Reference analysis frame at srcCenter - dA (exact instantaneous frequency even across warp markers!)
        readWindowed(srcL, srcCenter - (double) dA, timeBuf);
        fft.forward(timeBuf.data(), rePrevL.data(), imPrevL.data());
        readWindowed(srcR, srcCenter - (double) dA, timeBuf);
        fft.forward(timeBuf.data(), rePrevR.data(), imPrevR.data());

        double flux = 0.0, magSum = 1e-7;
        for (int k = 0; k < numBins; ++k) {
            magL[(size_t) k] = std::hypot(reL[(size_t) k], imL[(size_t) k]);
            phL[(size_t) k] = std::atan2(imL[(size_t) k], reL[(size_t) k]);
            magR[(size_t) k] = std::hypot(reR[(size_t) k], imR[(size_t) k]);
            phR[(size_t) k] = std::atan2(imR[(size_t) k], reR[(size_t) k]);
            prevPhL[(size_t) k] = std::atan2(imPrevL[(size_t) k], rePrevL[(size_t) k]);
            prevPhR[(size_t) k] = std::atan2(imPrevR[(size_t) k], rePrevR[(size_t) k]);

            const float mm = 0.5f * (magL[(size_t) k] + magR[(size_t) k]);
            midMag[(size_t) k] = mm;
            const float diff = mm - prevMidMag[(size_t) k];
            if (diff > 0.0f) flux += (double) diff;
            magSum += (double) mm;
            prevMidMag[(size_t) k] = mm;
        }

        const float normFlux = (float) (flux / magSum);
        const bool isTransient = (m == 0) || (transSens > 0.05f && normFlux > transThresh && framesSinceReset >= 3);

        if (isTransient) {
            // Crisp transient / consonant phase reset: zero pre-echo, razor-sharp plosives!
            nextSynthPhL = phL;
            nextSynthPhR = phR;
            framesSinceReset = 0;
        } else {
            ++framesSinceReset;
            // Find spectral harmonic peaks in midMag
            peaks.clear();
            for (int k = 2; k + 2 < numBins; ++k) {
                const float v = midMag[(size_t) k];
                if (v > 1e-7f &&
                    v >= midMag[(size_t) (k - 1)] && v >= midMag[(size_t) (k + 1)] &&
                    v >= midMag[(size_t) (k - 2)] && v >= midMag[(size_t) (k + 2)]) {
                    peaks.push_back(k);
                }
            }

            if (peaks.empty()) {
                for (int k = 0; k < numBins; ++k) {
                    const float dPhiL = princarg(phL[(size_t) k] - prevPhL[(size_t) k] - omega[(size_t) k] * (float) dA);
                    const float instL = omega[(size_t) k] + dPhiL / (float) dA;
                    nextSynthPhL[(size_t) k] = princarg(synthPhL[(size_t) k] + instL * (float) hs);

                    const float dPhiR = princarg(phR[(size_t) k] - prevPhR[(size_t) k] - omega[(size_t) k] * (float) dA);
                    const float instR = omega[(size_t) k] + dPhiR / (float) dA;
                    nextSynthPhR[(size_t) k] = princarg(synthPhR[(size_t) k] + instR * (float) hs);
                }
            } else {
                // Rigid Identity Phase Locking (Laroche & Dolson):
                // Propagate each harmonic peak's exact instantaneous frequency, then lock its neighborhood!
                const int nPeaks = (int) peaks.size();
                for (int pi = 0; pi < nPeaks; ++pi) {
                    const int p = peaks[(size_t) pi];
                    const int lo = (pi == 0) ? 0 : (peaks[(size_t) (pi - 1)] + p) / 2;
                    const int hi = (pi + 1 == nPeaks) ? (numBins - 1) : (p + peaks[(size_t) (pi + 1)]) / 2;

                    // Propagate L and R peak phases coherently (use stronger channel's frequency if stereo linked)
                    const float dPhiL = princarg(phL[(size_t) p] - prevPhL[(size_t) p] - omega[(size_t) p] * (float) dA);
                    const float dPhiR = princarg(phR[(size_t) p] - prevPhR[(size_t) p] - omega[(size_t) p] * (float) dA);
                    const float instFreq = omega[(size_t) p] + (magL[(size_t) p] >= magR[(size_t) p] ? dPhiL : dPhiR) / (float) dA;

                    const float newPeakL = princarg(synthPhL[(size_t) p] + instFreq * (float) hs);
                    const float rotL = newPeakL - phL[(size_t) p];

                    // Keep exact stereo inter-channel phase difference at the peak!
                    const float rotR = isComplex
                        ? (princarg(synthPhR[(size_t) p] + (omega[(size_t) p] + dPhiR / (float) dA) * (float) hs) - phR[(size_t) p])
                        : rotL;

                    for (int k = lo; k <= hi; ++k) {
                        nextSynthPhL[(size_t) k] = princarg(phL[(size_t) k] + rotL);
                        nextSynthPhR[(size_t) k] = princarg(phR[(size_t) k] + rotR);
                    }
                }
            }
        }

        synthPhL = nextSynthPhL;
        synthPhR = nextSynthPhR;

        // Optional spectral-envelope formant preservation
        if (doFormant) {
            computeSpectralEnvelope(magL, envL, envHalfWin);
            computeSpectralEnvelope(magR, envR, envHalfWin);
            for (int k = 1; k < numBins; ++k) {
                const double srcK = clampd((double) k / formantScale, 1.0, (double) (numBins - 1));
                const int k0 = (int) srcK;
                const int k1 = std::min(numBins - 1, k0 + 1);
                const float frac = (float) (srcK - (double) k0);

                const float targetEnvL = envL[(size_t) k0] * (1.0f - frac) + envL[(size_t) k1] * frac;
                const float gainL = (float) clampd((double) targetEnvL / ((double) envL[(size_t) k] + 1e-6), 0.125, 8.0);
                magL[(size_t) k] *= gainL;

                const float targetEnvR = envR[(size_t) k0] * (1.0f - frac) + envR[(size_t) k1] * frac;
                const float gainR = (float) clampd((double) targetEnvR / ((double) envR[(size_t) k] + 1e-6), 0.125, 8.0);
                magR[(size_t) k] *= gainR;
            }
        }

        // Reconstruct L and R
        for (int k = 0; k < numBins; ++k) {
            reL[(size_t) k] = magL[(size_t) k] * std::cos(synthPhL[(size_t) k]);
            imL[(size_t) k] = magL[(size_t) k] * std::sin(synthPhL[(size_t) k]);
            reR[(size_t) k] = magR[(size_t) k] * std::cos(synthPhR[(size_t) k]);
            imR[(size_t) k] = magR[(size_t) k] * std::sin(synthPhR[(size_t) k]);
        }
        imL[0] = imL[(size_t) (numBins - 1)] = 0.0f;
        imR[0] = imR[(size_t) (numBins - 1)] = 0.0f;

        const int outBase = m * hs - fftN / 2;

        fft.inverse(reL.data(), imL.data(), timeBuf.data());
        for (int i = 0; i < fftN; ++i) {
            const int oi = outBase + i;
            if (oi >= 0 && oi < preOutSamples) out.left[(size_t) oi] += timeBuf[(size_t) i] * win[(size_t) i] * colaNorm;
        }

        fft.inverse(reR.data(), imR.data(), timeBuf.data());
        for (int i = 0; i < fftN; ++i) {
            const int oi = outBase + i;
            if (oi >= 0 && oi < preOutSamples) out.right[(size_t) oi] += timeBuf[(size_t) i] * win[(size_t) i] * colaNorm;
        }
    }

    out.left.resize((size_t) preOutSamples);
    out.right.resize((size_t) preOutSamples);

    // If pitch-shifted, resample cleanly back to exact outLenSamples
    if (std::abs(pitchRatio - 1.0) > 1e-5) {
        const int finalN = std::max(1, (int) std::llround(outLenSamples));
        AudioData resampled;
        resampled.sampleRate = fs;
        resampled.left.resize((size_t) finalN);
        resampled.right.resize((size_t) finalN);
        for (int i = 0; i < finalN; ++i) {
            const double pos = (double) i * pitchRatio;
            resampled.left[(size_t) i] = sampleCubic(out.left, pos);
            resampled.right[(size_t) i] = sampleCubic(out.right, pos);
        }
        return resampled;
    }

    const int finalN = std::max(1, (int) std::llround(outLenSamples));
    out.left.resize((size_t) finalN, 0.0f);
    out.right.resize((size_t) finalN, 0.0f);
    return out;
}

// Pitch-Period-Aware WSOLA time-stretcher (SOLO mode: zero frequency-domain phasiness!)
AudioData stretchWsola(const AudioData& src,
                       const WarpMap& map,
                       double outLenSamples,
                       double pitchRatio,
                       const std::atomic<bool>* cancelFlag) {
    const double fs = src.sampleRate;
    const int winLen = ((int) std::round(0.032 * fs) / 2) * 2; // even ~32ms window
    const int hs = winLen / 2;                                 // 2x overlap (exact Hann COLA = 1.0)
    const int delta = std::max(64, (int) std::round(0.013 * fs)); // ±13ms pitch-period search window

    const int preOutSamples = std::max(winLen, (int) std::llround(outLenSamples * pitchRatio));
    const int numFrames = (preOutSamples + hs - 1) / hs + 1;

    AudioData out;
    out.sampleRate = fs;
    out.left.assign((size_t) preOutSamples + (size_t) winLen, 0.0f);
    out.right.assign((size_t) preOutSamples + (size_t) winLen, 0.0f);

    const bool hasRight = src.right.size() == src.left.size();
    const auto& srcL = src.left;
    const auto& srcR = hasRight ? src.right : src.left;
    const int nSrc = src.numSamples();

    // Mono guide for fast normalized cross-correlation
    std::vector<float> mono((size_t) nSrc);
    for (int i = 0; i < nSrc; ++i) mono[(size_t) i] = 0.5f * (srcL[(size_t) i] + srcR[(size_t) i]);

    std::vector<float> win((size_t) winLen);
    for (int i = 0; i < winLen; ++i)
        win[(size_t) i] = 0.5f * (1.0f - std::cos((float) kTwoPi * (float) i / (float) winLen));

    auto nccScore = [&](int refStart, int candStart, int step) -> double {
        double num = 0.0, eA = 1e-9, eB = 1e-9;
        for (int i = 0; i < hs; i += step) {
            const int ia = refStart + i;
            const int ib = candStart + i;
            const double a = (ia >= 0 && ia < nSrc) ? (double) mono[(size_t) ia] : 0.0;
            const double b = (ib >= 0 && ib < nSrc) ? (double) mono[(size_t) ib] : 0.0;
            num += a * b;
            eA += a * a;
            eB += b * b;
        }
        return num / std::sqrt(eA * eB);
    };

    int prevSrcStart = 0;
    for (int m = 0; m < numFrames; ++m) {
        if (cancelFlag && cancelFlag->load(std::memory_order_relaxed)) return {};

        const double outCenter = (double) m * (double) hs / pitchRatio;
        const int targetStart = (int) std::llround(map.srcSampleForOutSample(outCenter)) - winLen / 2;
        if (targetStart >= nSrc) break;

        int bestStart = targetStart;
        if (m > 0) {
            const int refStart = prevSrcStart + hs;
            if (std::abs(targetStart - refStart) <= 2) {
                bestStart = refStart;
            } else {
                // Coarse search (step 4) then fine search around best
                double bestScore = -2.0;
                int coarseBest = targetStart;
                for (int off = -delta; off <= delta; off += 4) {
                    const int cand = targetStart + off;
                    const double sc = nccScore(refStart, cand, 4);
                    if (sc > bestScore) {
                        bestScore = sc;
                        coarseBest = cand;
                    }
                }
                bestScore = -2.0;
                for (int off = -4; off <= 4; ++off) {
                    const int cand = coarseBest + off;
                    const double sc = nccScore(refStart, cand, 2);
                    if (sc > bestScore) {
                        bestScore = sc;
                        bestStart = cand;
                    }
                }
            }
        }
        prevSrcStart = bestStart;

        const int outBase = m * hs - winLen / 2;
        for (int i = 0; i < winLen; ++i) {
            const int oi = outBase + i;
            const int si = bestStart + i;
            if (oi >= 0 && oi < preOutSamples && si >= 0 && si < nSrc) {
                const float w = win[(size_t) i];
                out.left[(size_t) oi] += srcL[(size_t) si] * w;
                out.right[(size_t) oi] += srcR[(size_t) si] * w;
            }
        }
    }

    out.left.resize((size_t) preOutSamples);
    out.right.resize((size_t) preOutSamples);

    if (std::abs(pitchRatio - 1.0) > 1e-5) {
        const int finalN = std::max(1, (int) std::llround(outLenSamples));
        AudioData resampled;
        resampled.sampleRate = fs;
        resampled.left.resize((size_t) finalN);
        resampled.right.resize((size_t) finalN);
        for (int i = 0; i < finalN; ++i) {
            const double pos = (double) i * pitchRatio;
            resampled.left[(size_t) i] = sampleCubic(out.left, pos);
            resampled.right[(size_t) i] = sampleCubic(out.right, pos);
        }
        return resampled;
    }

    const int finalN = std::max(1, (int) std::llround(outLenSamples));
    out.left.resize((size_t) finalN, 0.0f);
    out.right.resize((size_t) finalN, 0.0f);
    return out;
}

} // namespace

WarpMap::WarpMap(const std::vector<WarpMarker>& markers, double targetBpm, double sampleRate, double sourceDurationSec)
    : markers_(markers),
      bpm_(clampd(targetBpm > 0.0 ? targetBpm : 128.0, 40.0, 240.0)),
      fs_(sampleRate > 0.0 ? sampleRate : 48000.0),
      srcDur_(std::max(0.01, sourceDurationSec)) {
    if (markers_.size() < 2) {
        markers_.clear();
        const double beats = std::max(4.0, std::ceil((srcDur_ * bpm_ / 60.0) / 4.0) * 4.0);
        markers_.push_back({ 0.0, 0.0, true, false });
        markers_.push_back({ srcDur_, beats, true, false });
    }
    totalBeats_ = std::max(4.0, markers_.back().targetBeat);
}

double WarpMap::srcSecForOutBeat(double beat) const {
    if (markers_.size() < 2) return beat * 60.0 / bpm_;

    if (beat <= markers_.front().targetBeat) {
        const double db = std::max(1e-6, markers_[1].targetBeat - markers_[0].targetBeat);
        const double dt = markers_[1].srcSec - markers_[0].srcSec;
        return markers_.front().srcSec + (beat - markers_.front().targetBeat) * (dt / db);
    }
    if (beat >= markers_.back().targetBeat) {
        const size_t n = markers_.size();
        const double db = std::max(1e-6, markers_[n - 1].targetBeat - markers_[n - 2].targetBeat);
        const double dt = markers_[n - 1].srcSec - markers_[n - 2].srcSec;
        return markers_.back().srcSec + (beat - markers_.back().targetBeat) * (dt / db);
    }

    auto it = std::upper_bound(markers_.begin(), markers_.end(), beat,
                               [](double b, const WarpMarker& m) { return b < m.targetBeat; });
    const size_t hi = (size_t) (it - markers_.begin());
    const size_t lo = hi - 1;
    const double frac = (beat - markers_[lo].targetBeat) / std::max(1e-9, markers_[hi].targetBeat - markers_[lo].targetBeat);
    return markers_[lo].srcSec + frac * (markers_[hi].srcSec - markers_[lo].srcSec);
}

double WarpMap::srcSampleForOutSample(double outSample) const {
    const double outBeat = (outSample / fs_) * (bpm_ / 60.0);
    return srcSecForOutBeat(outBeat) * fs_;
}

double WarpMap::outBeatForSrcSec(double srcSec) const {
    if (markers_.size() < 2) return srcSec * bpm_ / 60.0;
    if (srcSec <= markers_.front().srcSec) return markers_.front().targetBeat;
    if (srcSec >= markers_.back().srcSec) return markers_.back().targetBeat;

    auto it = std::upper_bound(markers_.begin(), markers_.end(), srcSec,
                               [](double s, const WarpMarker& m) { return s < m.srcSec; });
    const size_t hi = (size_t) (it - markers_.begin());
    const size_t lo = hi - 1;
    const double frac = (srcSec - markers_[lo].srcSec) / std::max(1e-9, markers_[hi].srcSec - markers_[lo].srcSec);
    return markers_[lo].targetBeat + frac * (markers_[hi].targetBeat - markers_[lo].targetBeat);
}

AudioData stretchVocal(const AudioData& src,
                       const std::vector<WarpMarker>& markers,
                       double totalBeats,
                       const StretchConfig& cfg,
                       const std::atomic<bool>* cancelFlag) {
    if (src.empty() || src.sampleRate <= 0.0) return {};

    const double targetBpm = clampd(cfg.targetBpm > 0.0 ? cfg.targetBpm : 128.0, 40.0, 240.0);
    WarpMap map(markers, targetBpm, src.sampleRate, src.durationSeconds());

    const double beats = cfg.trimToExactBars
        ? std::max(4.0, std::ceil((std::max(totalBeats, map.totalBeats()) - 0.05) / 4.0) * 4.0)
        : std::max(1.0, std::max(totalBeats, map.totalBeats()));

    const double outLenSamples = beats * (60.0 / targetBpm) * src.sampleRate;
    const double pitchRatio = std::pow(2.0, clampd((double) cfg.pitchSemitones, -12.0, 12.0) / 12.0);

    AudioData out;
    if (cfg.engine == StretchEngine::Solo && std::abs(cfg.formantShift) < 0.01f &&
        (!cfg.preserveFormants || std::abs(cfg.pitchSemitones) < 0.01f)) {
        out = stretchWsola(src, map, outLenSamples, pitchRatio, cancelFlag);
    } else {
        out = stretchPhaseLocked(src, map, outLenSamples, pitchRatio, cfg, cancelFlag);
    }

    if (out.empty()) return out;

    // Gentle 2ms fade-in/out at boundaries to prevent any edge click on loop wrap
    const int fadeN = std::min((int) out.left.size() / 4, std::max(16, (int) std::round(0.002 * src.sampleRate)));
    for (int i = 0; i < fadeN; ++i) {
        const float g = (float) i / (float) fadeN;
        out.left[(size_t) i] *= g;
        out.right[(size_t) i] *= g;
        const size_t tail = out.left.size() - 1 - (size_t) i;
        out.left[tail] *= g;
        out.right[tail] *= g;
    }

    return out;
}

} // namespace cadence
