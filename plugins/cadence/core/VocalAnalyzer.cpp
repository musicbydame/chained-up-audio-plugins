#include "VocalAnalyzer.h"
#include "Fft.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <limits>
#include <numeric>

namespace cadence {

namespace {

constexpr double kPi = 3.14159265358979323846;

inline double clampd(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

// Parabolic peak interpolation around index i in array v
inline double parabolicPeak(const std::vector<double>& v, int i) {
    if (i <= 0 || i + 1 >= (int) v.size()) return (double) i;
    const double a = v[(size_t) i - 1], b = v[(size_t) i], c = v[(size_t) i + 1];
    const double denom = a - 2.0 * b + c;
    if (std::abs(denom) < 1e-12) return (double) i;
    return (double) i + clampd(0.5 * (a - c) / denom, -0.5, 0.5);
}

// Distance to nearest integer multiple of gridStep, normalized to [0, 0.5 * gridStep]
inline double distToGrid(double beat, double gridStep) {
    const double q = std::round(beat / gridStep) * gridStep;
    return std::abs(beat - q);
}

// Apply 16th-note swing to a beat position: delays odd 16ths (0.25, 0.75) slightly
inline double applySwing(double beat, double swingAmt) {
    if (swingAmt <= 1e-4) return beat;
    const double halfBeat = std::floor(beat * 2.0);
    const double rem = beat * 2.0 - halfBeat; // [0, 1) within an 8th note
    // rem == 0.5 is an odd 16th note; delay up to +0.165 of an 8th (classic 66% triplet swing)
    const double tri = 1.0 - std::abs(rem - 0.5) * 2.0; // peaks at 1.0 at rem=0.5, 0 at 0 and 1
    if (tri <= 0.0) return beat;
    return beat + 0.5 * (0.165 * swingAmt * tri);
}

// Compute vocal-band P-center novelty curve and syllable onsets using STFT.
void extractVocalNovelty(const AudioData& audio,
                         std::vector<float>& noveltyOut,
                         double& hopSecOut,
                         std::vector<SyllableOnset>& onsetsOut) {
    noveltyOut.clear();
    onsetsOut.clear();

    const int nSamp = audio.numSamples();
    if (nSamp < 1024 || audio.sampleRate <= 0.0) return;

    const double fs = audio.sampleRate;
    const int fftN = fs > 64000.0 ? 2048 : 1024;
    const int hop = fftN / 4; // ~5.3ms at 48kHz
    hopSecOut = (double) hop / fs;

    // Mix to mono with simple DC blocker
    std::vector<float> mono((size_t) nSamp, 0.0f);
    const bool hasRight = audio.right.size() == audio.left.size();
    double dcX = 0.0, dcY = 0.0;
    const double dcR = 0.995;
    for (int i = 0; i < nSamp; ++i) {
        const double x = hasRight ? 0.5 * ((double) audio.left[(size_t) i] + (double) audio.right[(size_t) i])
                                  : (double) audio.left[(size_t) i];
        dcY = x - dcX + dcR * dcY;
        dcX = x;
        mono[(size_t) i] = (float) dcY;
    }

    const int numFrames = std::max(1, (nSamp - fftN) / hop + 1);
    const int numBins = fftN / 2 + 1;

    // Hann window
    std::vector<float> win((size_t) fftN);
    for (int i = 0; i < fftN; ++i)
        win[(size_t) i] = 0.5f * (1.0f - std::cos(2.0f * (float) kPi * (float) i / (float) fftN));

    velvet::Fft fft;
    fft.prepare(fftN);
    fft.setSize(fftN);

    std::vector<float> frame((size_t) fftN);
    std::vector<float> re((size_t) numBins), im((size_t) numBins);
    std::vector<float> prevLogMag((size_t) numBins, 0.0f);

    // Vocal formant/presence band: 180 Hz .. 4200 Hz
    // Sibilance band: 4500 Hz .. 12000 Hz
    const int vocLo = std::max(1, (int) std::floor(180.0 * fftN / fs));
    const int vocHi = std::min(numBins - 1, (int) std::ceil(4200.0 * fftN / fs));
    const int sibLo = std::min(numBins - 1, (int) std::floor(4500.0 * fftN / fs));
    const int sibHi = std::min(numBins - 1, (int) std::ceil(12000.0 * fftN / fs));

    std::vector<double> vocalFlux((size_t) numFrames, 0.0);
    std::vector<double> vocalEnergy((size_t) numFrames, 0.0);
    std::vector<double> sibEnergy((size_t) numFrames, 0.0);
    std::vector<double> totalRms((size_t) numFrames, 0.0);

    for (int f = 0; f < numFrames; ++f) {
        const int base = f * hop;
        double rmsAcc = 0.0;
        for (int i = 0; i < fftN; ++i) {
            const float s = (base + i < nSamp) ? mono[(size_t) (base + i)] : 0.0f;
            frame[(size_t) i] = s * win[(size_t) i];
            rmsAcc += (double) s * (double) s;
        }
        totalRms[(size_t) f] = std::sqrt(rmsAcc / (double) fftN);

        fft.forward(frame.data(), re.data(), im.data());

        double flux = 0.0;
        double vE = 0.0;
        double sE = 0.0;
        for (int k = 1; k < numBins; ++k) {
            const double mag2 = (double) re[(size_t) k] * re[(size_t) k] + (double) im[(size_t) k] * im[(size_t) k];
            const double mag = std::sqrt(mag2);
            const float logM = (float) std::log1p(12.0 * mag);
            if (k >= vocLo && k <= vocHi) {
                const double diff = (double) logM - (double) prevLogMag[(size_t) k];
                if (diff > 0.0) flux += diff;
                vE += mag2;
            } else if (k >= sibLo && k <= sibHi) {
                sE += mag2;
            }
            prevLogMag[(size_t) k] = logM;
        }
        vocalFlux[(size_t) f] = flux;
        vocalEnergy[(size_t) f] = std::sqrt(vE / (double) std::max(1, vocHi - vocLo + 1));
        sibEnergy[(size_t) f] = std::sqrt(sE / (double) std::max(1, sibHi - sibLo + 1));
    }

    // Compute log-energy positive derivative in vocal band (captures vowel-nucleus P-center!)
    std::vector<double> logVocE((size_t) numFrames, 0.0);
    double peakVocE = 1e-9;
    for (double e : vocalEnergy) peakVocE = std::max(peakVocE, e);
    const double floorE = peakVocE * 0.008; // -42 dB noise floor

    for (int f = 0; f < numFrames; ++f) {
        logVocE[(size_t) f] = std::log(vocalEnergy[(size_t) f] + floorE);
    }

    // Smooth logVocE slightly (3-frame triangle) before taking derivative
    std::vector<double> smoothLogE((size_t) numFrames, 0.0);
    for (int f = 0; f < numFrames; ++f) {
        const double a = logVocE[(size_t) std::max(0, f - 1)];
        const double b = logVocE[(size_t) f];
        const double c = logVocE[(size_t) std::min(numFrames - 1, f + 1)];
        smoothLogE[(size_t) f] = 0.25 * a + 0.5 * b + 0.25 * c;
    }

    // Combine vocal spectral flux + voiced log-energy slope, down-weighting pure sibilant noise
    std::vector<double> rawNov((size_t) numFrames, 0.0);
    double maxFlux = 1e-9, maxSlope = 1e-9;
    std::vector<double> slope((size_t) numFrames, 0.0);
    for (int f = 1; f < numFrames; ++f) {
        const double d = smoothLogE[(size_t) f] - smoothLogE[(size_t) f - 1];
        slope[(size_t) f] = d > 0.0 ? d : 0.0;
        maxSlope = std::max(maxSlope, slope[(size_t) f]);
        maxFlux = std::max(maxFlux, vocalFlux[(size_t) f]);
    }

    for (int f = 1; f < numFrames; ++f) {
        // Voicing weight: suppress pure unvoiced sibilant hiss ('s', 'sh', 'f')
        const double vRatio = vocalEnergy[(size_t) f] / (vocalEnergy[(size_t) f] + 0.85 * sibEnergy[(size_t) f] + 1e-9);
        const double voiceWeight = 0.25 + 0.75 * vRatio;
        const double gate = vocalEnergy[(size_t) f] > floorE * 1.5 ? 1.0 : 0.0;
        const double nFlux = vocalFlux[(size_t) f] / maxFlux;
        const double nSlope = slope[(size_t) f] / maxSlope;
        rawNov[(size_t) f] = gate * voiceWeight * (0.55 * nSlope + 0.45 * nFlux);
    }

    // Adaptive local mean subtraction (window ~250ms) so quiet phrases still get crisp peaks
    const int winHalf = std::max(3, (int) std::round(0.125 / hopSecOut));
    std::vector<double> nov((size_t) numFrames, 0.0);
    double maxNov = 1e-9;
    for (int f = 0; f < numFrames; ++f) {
        const int lo = std::max(0, f - winHalf);
        const int hi = std::min(numFrames - 1, f + winHalf);
        double sum = 0.0;
        for (int j = lo; j <= hi; ++j) sum += rawNov[(size_t) j];
        const double mean = sum / (double) (hi - lo + 1);
        const double val = std::max(0.0, rawNov[(size_t) f] - 0.85 * mean);
        nov[(size_t) f] = val;
        maxNov = std::max(maxNov, val);
    }

    noveltyOut.resize((size_t) numFrames);
    for (int f = 0; f < numFrames; ++f) {
        nov[(size_t) f] /= maxNov;
        noveltyOut[(size_t) f] = (float) nov[(size_t) f];
    }

    // Peak-pick syllable P-centers with minimum 80ms spacing
    const int minSpacing = std::max(2, (int) std::round(0.080 / hopSecOut));
    const double peakThresh = 0.12;
    const double frameCenterOffset = 0.5 * (double) fftN / fs;

    int lastPeak = -minSpacing;
    for (int f = 2; f + 2 < numFrames; ++f) {
        const double v = nov[(size_t) f];
        if (v < peakThresh) continue;
        if (v < nov[(size_t) f - 1] || v < nov[(size_t) f + 1]) continue;
        if (v < nov[(size_t) f - 2] || v < nov[(size_t) f + 2]) continue;

        if (f - lastPeak < minSpacing) {
            // Keep the stronger peak if two are within 80ms
            if (!onsetsOut.empty() && v > onsetsOut.back().strength) {
                const double pf = parabolicPeak(nov, f);
                const double pSec = pf * hopSecOut + frameCenterOffset;
                onsetsOut.back().pCenterSec = pSec;
                onsetsOut.back().strength = v;
                onsetsOut.back().voiced = vocalEnergy[(size_t) f] >= 0.7 * sibEnergy[(size_t) f];
                lastPeak = f;
            }
            continue;
        }

        const double pf = parabolicPeak(nov, f);
        const double pSec = pf * hopSecOut + frameCenterOffset;

        // Walk back up to 65ms to find consonant start (where RMS drops below 25% of peak RMS)
        const int maxBack = std::max(1, (int) std::round(0.065 / hopSecOut));
        const double refRms = totalRms[(size_t) f];
        int cFrame = f;
        for (int b = 1; b <= maxBack && f - b >= 0; ++b) {
            cFrame = f - b;
            if (totalRms[(size_t) cFrame] < 0.25 * refRms) break;
        }
        const double cSec = std::max(0.0, (double) cFrame * hopSecOut + frameCenterOffset * 0.5);

        SyllableOnset on;
        on.consonantSec = std::min(cSec, pSec);
        on.pCenterSec = pSec;
        on.strength = v;
        on.voiced = vocalEnergy[(size_t) f] >= 0.7 * sibEnergy[(size_t) f];
        onsetsOut.push_back(on);
        lastPeak = f;
    }
}

// Estimate exact BPM using combined autocorrelation + direct P-center comb alignment.
void estimateTempo(const std::vector<float>& novelty,
                   double hopSec,
                   const std::vector<SyllableOnset>& onsets,
                   double bpmHint,
                   double& bpmOut,
                   double& confidenceOut) {
    bpmOut = 120.0;
    confidenceOut = 0.0;

    const int N = (int) novelty.size();
    if (N < 32 || hopSec <= 0.0 || onsets.size() < 2) {
        if (bpmHint >= 60.0 && bpmHint <= 190.0) {
            bpmOut = bpmHint;
            confidenceOut = 0.35;
        }
        return;
    }

    // 1) Autocorrelation of novelty curve up to lag = 4.2 seconds
    const int maxLag = std::min(N - 1, (int) std::ceil(4.2 / hopSec));
    std::vector<double> ac((size_t) maxLag + 1, 0.0);
    double e0 = 1e-9;
    for (int i = 0; i < N; ++i) e0 += (double) novelty[(size_t) i] * novelty[(size_t) i];

    for (int lag = 1; lag <= maxLag; ++lag) {
        double sum = 0.0;
        const int lim = N - lag;
        for (int i = 0; i < lim; ++i) sum += (double) novelty[(size_t) i] * novelty[(size_t) (i + lag)];
        // Mild overlap normalization
        ac[(size_t) lag] = sum / (e0 * std::sqrt((double) lim / (double) N) + 1e-9);
    }

    auto acAtSec = [&](double sec) -> double {
        const double idx = sec / hopSec;
        const int i0 = (int) std::floor(idx);
        if (i0 < 1 || i0 + 1 > maxLag) return 0.0;
        const double frac = idx - (double) i0;
        return ac[(size_t) i0] * (1.0 - frac) + ac[(size_t) (i0 + 1)] * frac;
    };

    // Helper: direct P-center comb score at a given BPM (best over 16 phases)
    auto combScore = [&](double bpm) -> double {
        const double T = 60.0 / bpm;
        const double invSigma2 = 1.0 / (2.0 * (0.048 * T) * (0.048 * T));
        double best = 0.0;
        double totalW = 1e-9;
        for (const auto& o : onsets) totalW += o.strength;
        for (int p = 0; p < 16; ++p) {
            const double phi = (double) p / 16.0 * T;
            double sc = 0.0;
            for (const auto& o : onsets) {
                const double b = (o.pCenterSec - phi) / T;
                const double d4 = distToGrid(b, 1.0) * T;
                const double d8 = distToGrid(b, 0.5) * T;
                const double d16 = distToGrid(b, 0.25) * T;
                const double hit = std::max({ std::exp(-d4 * d4 * invSigma2),
                                              0.62 * std::exp(-d8 * d8 * invSigma2),
                                              0.30 * std::exp(-d16 * d16 * invSigma2) });
                sc += o.strength * hit;
            }
            if (sc > best) best = sc;
        }
        return best / totalW;
    };

    // Coarse scan: 68 .. 176 BPM at 0.25 BPM resolution
    const double minBpm = 68.0, maxBpm = 176.0, step = 0.25;
    const int nSteps = (int) std::round((maxBpm - minBpm) / step) + 1;
    std::vector<double> scores((size_t) nSteps, 0.0);

    double bestScore = -1.0;
    double secondBest = -1.0;
    int bestIdx = 0;

    for (int i = 0; i < nSteps; ++i) {
        const double bpm = minBpm + i * step;
        const double T = 60.0 / bpm;

        // Harmonic autocorrelation comb (1 beat, 2 beats, 4 beats, + half-beat)
        const double acScore = 1.00 * acAtSec(T)
                             + 0.70 * acAtSec(2.0 * T)
                             + 0.45 * acAtSec(4.0 * T)
                             + 0.30 * acAtSec(0.5 * T);

        const double cScore = combScore(bpm);

        // Soft vocal/electronic tempo prior centered around 122 BPM (wide sigma = 42 BPM)
        // Keeps 75 BPM and 174 BPM fully viable while breaking 64 vs 128 octave ties
        const double z = (bpm - 122.0) / 42.0;
        const double prior = 0.88 + 0.12 * std::exp(-0.5 * z * z);

        // Gentle tie-breaker if filename had an explicit BPM hint
        double hintBoost = 1.0;
        if (bpmHint >= 50.0 && bpmHint <= 220.0) {
            const double rel = std::abs(bpm - bpmHint) / bpmHint;
            if (rel < 0.025) hintBoost = 1.18;
            else if (std::abs(bpm - 2.0 * bpmHint) / (2.0 * bpmHint) < 0.025) hintBoost = 1.06;
            else if (std::abs(bpm - 0.5 * bpmHint) / (0.5 * bpmHint) < 0.025) hintBoost = 1.06;
        }

        const double total = (0.55 * acScore + 0.45 * cScore) * prior * hintBoost;
        scores[(size_t) i] = total;
        if (total > bestScore) {
            bestScore = total;
            bestIdx = i;
        }
    }

    // Fine scan around bestIdx (±0.75 BPM at 0.02 BPM resolution)
    double bestFineBpm = minBpm + bestIdx * step;
    double bestFineScore = -1.0;
    for (double b = bestFineBpm - 0.75; b <= bestFineBpm + 0.75; b += 0.02) {
        const double T = 60.0 / b;
        const double acScore = 1.00 * acAtSec(T) + 0.70 * acAtSec(2.0 * T) + 0.45 * acAtSec(4.0 * T) + 0.30 * acAtSec(0.5 * T);
        const double cScore = combScore(b);
        const double total = 0.55 * acScore + 0.45 * cScore;
        if (total > bestFineScore) {
            bestFineScore = total;
            bestFineBpm = b;
        }
    }

    // Check second-best non-adjacent peak for confidence estimation
    for (int i = 0; i < nSteps; ++i) {
        if (std::abs(i - bestIdx) > 12) secondBest = std::max(secondBest, scores[(size_t) i]);
    }

    // Snap very close integer BPMs (within 0.15 BPM) if comb score is essentially equal —
    // studio acapellas are almost always recorded to an integer BPM!
    const double nearestInt = std::round(bestFineBpm);
    if (std::abs(bestFineBpm - nearestInt) < 0.18 && combScore(nearestInt) >= 0.97 * combScore(bestFineBpm)) {
        bestFineBpm = nearestInt;
    }

    bpmOut = bestFineBpm;
    const double margin = bestScore > 1e-6 ? clampd((bestScore - secondBest) / bestScore, 0.0, 1.0) : 0.0;
    confidenceOut = clampd(0.45 * combScore(bestFineBpm) + 0.55 * std::min(1.0, margin * 3.0), 0.0, 1.0);
}

// Find optimal Bar 1 Beat 1 (downbeatSec) given source BPM and P-center onsets.
double findDownbeat(const std::vector<SyllableOnset>& onsets, double sourceBpm, double durationSec) {
    if (onsets.empty() || sourceBpm <= 0.0) return 0.0;
    const double T = 60.0 / sourceBpm;

    // 1) Sweep beat phase phi in [0, T) at 1ms steps
    const int nPhi = std::max(60, (int) std::round(T * 1000.0));
    const double invSigma2 = 1.0 / (2.0 * (0.042 * T) * (0.042 * T));

    double bestPhi = 0.0;
    double bestScore = -1.0;
    for (int i = 0; i < nPhi; ++i) {
        const double phi = (double) i / (double) nPhi * T;
        double sc = 0.0;
        for (const auto& o : onsets) {
            const double b = (o.pCenterSec - phi) / T;
            const double d4 = distToGrid(b, 1.0) * T;
            const double d8 = distToGrid(b, 0.5) * T;
            const double d16 = distToGrid(b, 0.25) * T;
            const double hit = std::max({ 1.00 * std::exp(-d4 * d4 * invSigma2),
                                          0.55 * std::exp(-d8 * d8 * invSigma2),
                                          0.25 * std::exp(-d16 * d16 * invSigma2) });
            sc += o.strength * hit;
        }
        if (sc > bestScore) {
            bestScore = sc;
            bestPhi = phi;
        }
    }

    // 2) Find the first strong syllable and anchor Bar 1 Beat 1 cleanly at or just before it
    double maxStr = 0.0;
    for (const auto& o : onsets) maxStr = std::max(maxStr, o.strength);
    double firstStrongSec = onsets.front().pCenterSec;
    double firstConsonantSec = onsets.front().consonantSec;
    for (const auto& o : onsets) {
        if (o.strength >= 0.22 * maxStr) {
            firstStrongSec = o.pCenterSec;
            firstConsonantSec = o.consonantSec;
            break;
        }
    }

    // Find the beat grid line k*T + bestPhi closest to firstStrongSec
    const double kApprox = std::round((firstStrongSec - bestPhi) / T);
    double downbeat = kApprox * T + bestPhi;

    // If a consonant pickup starts significantly before that beat (> 65ms), step back 1 beat
    // so we never clip a leading pickup phrase while staying 100% phase-locked to the metronome!
    while (downbeat > firstConsonantSec + 0.065 && downbeat - T >= -0.02) {
        downbeat -= T;
    }

    // Clamp cleanly to [0, durationSec)
    if (downbeat < 0.0) {
        // If phase is slightly negative (audio starts right on beat 1), keep 0.0
        if (downbeat > -0.045) downbeat = 0.0;
        else downbeat += T * std::ceil(-downbeat / T);
    }
    return clampd(downbeat, 0.0, std::max(0.0, durationSec - 0.05));
}

// Measure average distance of strong P-centers to the nearest 1/16 grid line (in ms)
double measureGridErrorMs(const std::vector<SyllableOnset>& onsets,
                          const std::vector<WarpMarker>& markers,
                          double targetBpm) {
    if (onsets.empty() || markers.size() < 2 || targetBpm <= 0.0) return 0.0;

    double maxStr = 0.0;
    for (const auto& o : onsets) maxStr = std::max(maxStr, o.strength);

    auto beatAtSrc = [&](double srcSec) -> double {
        if (srcSec <= markers.front().srcSec) {
            const double dt = markers[1].srcSec - markers[0].srcSec;
            const double db = markers[1].targetBeat - markers[0].targetBeat;
            return markers.front().targetBeat + (srcSec - markers.front().srcSec) * (db / std::max(1e-6, dt));
        }
        if (srcSec >= markers.back().srcSec) {
            const size_t n = markers.size();
            const double dt = markers[n - 1].srcSec - markers[n - 2].srcSec;
            const double db = markers[n - 1].targetBeat - markers[n - 2].targetBeat;
            return markers.back().targetBeat + (srcSec - markers.back().srcSec) * (db / std::max(1e-6, dt));
        }
        auto it = std::upper_bound(markers.begin(), markers.end(), srcSec,
                                   [](double s, const WarpMarker& m) { return s < m.srcSec; });
        const size_t hi = (size_t) (it - markers.begin());
        const size_t lo = hi - 1;
        const double frac = (srcSec - markers[lo].srcSec) / std::max(1e-9, markers[hi].srcSec - markers[lo].srcSec);
        return markers[lo].targetBeat + frac * (markers[hi].targetBeat - markers[lo].targetBeat);
    };

    double weightedErr = 0.0;
    double totalW = 0.0;
    const double secPerBeat = 60.0 / targetBpm;
    for (const auto& o : onsets) {
        if (o.strength < 0.25 * maxStr) continue;
        if (o.pCenterSec < markers.front().srcSec - 0.02 || o.pCenterSec > markers.back().srcSec + 0.02) continue;
        const double b = beatAtSrc(o.pCenterSec);
        const double errBeats = distToGrid(b, 0.25); // distance to nearest 16th
        weightedErr += o.strength * (errBeats * secPerBeat * 1000.0);
        totalW += o.strength;
    }
    return totalW > 1e-9 ? weightedErr / totalW : 0.0;
}

} // namespace

double parseBpmHintFromFilename(const std::string& filename) {
    // Lowercase copy
    std::string s = filename;
    for (char& c : s) c = (char) std::tolower((unsigned char) c);

    // Search for "<number>bpm" or "bpm<number>"
    auto parseNumBefore = [&](size_t pos) -> double {
        while (pos > 0 && (s[pos - 1] == ' ' || s[pos - 1] == '_' || s[pos - 1] == '-')) --pos;
        size_t end = pos;
        while (pos > 0 && (std::isdigit((unsigned char) s[pos - 1]) || s[pos - 1] == '.')) --pos;
        if (pos == end) return 0.0;
        try {
            const double v = std::stod(s.substr(pos, end - pos));
            return (v >= 55.0 && v <= 210.0) ? v : 0.0;
        } catch (...) {
            return 0.0;
        }
    };

    size_t idx = s.find("bpm");
    if (idx != std::string::npos) {
        double v = parseNumBefore(idx);
        if (v > 0.0) return v;
        // Try after "bpm"
        size_t p = idx + 3;
        while (p < s.size() && (s[p] == ' ' || s[p] == '_' || s[p] == '-')) ++p;
        size_t start = p;
        while (p < s.size() && (std::isdigit((unsigned char) s[p]) || s[p] == '.')) ++p;
        if (p > start) {
            try {
                v = std::stod(s.substr(start, p - start));
                if (v >= 55.0 && v <= 210.0) return v;
            } catch (...) {}
        }
    }
    return 0.0;
}

void sanitizeMarkers(std::vector<WarpMarker>& markers, double durationSec, double sourceBpm, double& totalBeats) {
    const double safeBpm = clampd(sourceBpm > 0.0 ? sourceBpm : 120.0, 40.0, 240.0);
    const double T = 60.0 / safeBpm;

    if (markers.empty()) {
        const double beats = std::max(4.0, std::ceil((durationSec / T) / 4.0) * 4.0);
        markers.push_back({ 0.0, 0.0, true, false });
        markers.push_back({ std::max(0.05, durationSec), beats, true, false });
        totalBeats = beats;
        return;
    }

    // Sort by targetBeat
    std::sort(markers.begin(), markers.end(),
              [](const WarpMarker& a, const WarpMarker& b) { return a.targetBeat < b.targetBeat; });

    // Enforce strict monotonicity and sane local stretch ratios (0.45x .. 2.2x)
    std::vector<WarpMarker> clean;
    clean.reserve(markers.size() + 2);
    for (const auto& m : markers) {
        WarpMarker cur = m;
        cur.srcSec = clampd(cur.srcSec, 0.0, std::max(0.01, durationSec));
        if (clean.empty()) {
            clean.push_back(cur);
            continue;
        }
        const auto& prev = clean.back();
        const double dBeat = cur.targetBeat - prev.targetBeat;
        const double dSrc = cur.srcSec - prev.srcSec;
        if (dBeat < 0.0625 || dSrc < 0.015) {
            // Merge/keep userEdited or locked marker over auto marker
            if (cur.userEdited && !prev.userEdited) clean.back() = cur;
            continue;
        }
        const double expectedSrc = dBeat * T;
        const double ratio = expectedSrc / dSrc; // >1 means stretching slower, <1 means speeding up
        if (!cur.userEdited && (ratio < 0.48 || ratio > 2.15)) {
            continue;
        }
        clean.push_back(cur);
    }

    if (clean.size() < 2) {
        const double startSec = clean.empty() ? 0.0 : clean.front().srcSec;
        const double remSec = std::max(0.05, durationSec - startSec);
        const double beats = std::max(4.0, std::ceil((remSec / T) / 4.0) * 4.0);
        clean.clear();
        clean.push_back({ startSec, 0.0, true, false });
        clean.push_back({ durationSec, beats, true, false });
    }

    // Ensure first marker is at targetBeat == 0.0
    if (clean.front().targetBeat > 1e-4) {
        const double firstSrc = std::max(0.0, clean.front().srcSec - clean.front().targetBeat * T);
        clean.insert(clean.begin(), { firstSrc, 0.0, true, false });
    } else if (clean.front().targetBeat < -1e-4) {
        const double shift = -clean.front().targetBeat;
        for (auto& m : clean) m.targetBeat += shift;
    }

    // Extend cleanly to end of audio if needed
    if (clean.back().srcSec < durationSec - 0.02) {
        const double remSec = durationSec - clean.back().srcSec;
        const double remBeats = remSec / T;
        clean.push_back({ durationSec, clean.back().targetBeat + remBeats, false, false });
    }

    // Round totalBeats up to nearest whole bar (4 beats) for seamless Ableton looping
    const double rawEndBeat = clean.back().targetBeat;
    totalBeats = std::max(4.0, std::ceil((rawEndBeat - 0.05) / 4.0) * 4.0);
    markers = std::move(clean);
}

void rebuildWarpMarkers(const AudioData& audio, AnalysisResult& res, const AnalysisConfig& cfg,
                        const std::vector<WarpMarker>& userMarkers) {
    const double durationSec = audio.durationSeconds();
    if (durationSec <= 0.01) {
        res.markers.clear();
        res.totalBeats = 4.0;
        return;
    }

    const double baseBpm = cfg.bpmOverride > 0.0 ? cfg.bpmOverride : res.detectedBpm;
    const double mult = cfg.bpmMultiplier > 0.0 ? cfg.bpmMultiplier : 1.0;
    res.effectiveSourceBpm = clampd(baseBpm * mult, 40.0, 240.0);
    const double T = 60.0 / res.effectiveSourceBpm;

    // Downbeat
    double downbeat = cfg.downbeatOverrideSec >= 0.0
        ? clampd(cfg.downbeatOverrideSec, 0.0, std::max(0.0, durationSec - 0.05))
        : findDownbeat(res.onsets, res.effectiveSourceBpm, durationSec);

    // Apply user beat/subdivision phase offset
    downbeat = clampd(downbeat + cfg.phaseOffsetBeats * T, 0.0, std::max(0.0, durationSec - 0.05));
    res.downbeatSec = downbeat;

    // Compute pre-warp error (strictly linear from downbeat at effectiveSourceBpm)
    std::vector<WarpMarker> linearMarkers;
    const double linearBeats = std::max(1.0, (durationSec - downbeat) / T);
    linearMarkers.push_back({ downbeat, 0.0, true, false });
    linearMarkers.push_back({ durationSec, linearBeats, true, false });
    res.preWarpAvgErrorMs = measureGridErrorMs(res.onsets, linearMarkers, res.effectiveSourceBpm);

    std::vector<WarpMarker> markers;
    const double tighten = clampd((double) cfg.tighten, 0.0, 1.0);
    const double swing = clampd((double) cfg.swing, 0.0, 1.0);

    if (cfg.gridSnap == GridSnap::Off || tighten <= 0.001 || res.onsets.empty()) {
        markers = linearMarkers;
    } else {
        // Step 1: Viterbi Beat-Synchronous Tracker (catches rubato / human tempo drift!)
        const int numBeats = std::max(2, (int) std::floor((durationSec - downbeat) / T) + 1);
        const double maxDevSec = 0.22 * T; // allow ±22% beat drift per step smoothly
        const int nStates = 29;            // odd number so center state = 0 offset
        const int midState = nStates / 2;

        auto stateOffsetSec = [&](int s) -> double {
            return ((double) (s - midState) / (double) midState) * maxDevSec;
        };

        auto novAtSec = [&](double sec) -> double {
            if (res.noveltyCurve.empty() || res.noveltyHopSec <= 0.0) return 0.0;
            const double idx = sec / res.noveltyHopSec;
            const int i0 = (int) std::floor(idx);
            if (i0 < 0 || i0 + 1 >= (int) res.noveltyCurve.size()) return 0.0;
            const double frac = idx - (double) i0;
            return (double) res.noveltyCurve[(size_t) i0] * (1.0 - frac) +
                   (double) res.noveltyCurve[(size_t) (i0 + 1)] * frac;
        };

        // Observation reward at a candidate beat timestamp: strong P-center alignment
        auto beatReward = [&](double t) -> double {
            double r = 0.45 * novAtSec(t);
            const double sigma = 0.055 * T;
            const double inv2s2 = 1.0 / (2.0 * sigma * sigma);
            for (const auto& o : res.onsets) {
                const double dt = o.pCenterSec - t;
                if (std::abs(dt) < 0.25 * T) {
                    r += 1.2 * o.strength * std::exp(-dt * dt * inv2s2);
                }
            }
            return r;
        };

        std::vector<std::vector<double>> dp((size_t) numBeats, std::vector<double>((size_t) nStates, -1e9));
        std::vector<std::vector<int>> back((size_t) numBeats, std::vector<int>((size_t) nStates, midState));

        // Beat 0 anchored near downbeat
        for (int s = 0; s < nStates; ++s) {
            const double off = stateOffsetSec(s);
            const double priorPen = 2.5 * (off / T) * (off / T);
            dp[0][(size_t) s] = beatReward(downbeat + off) - priorPen;
        }

        for (int b = 1; b < numBeats; ++b) {
            const double nominalT = downbeat + b * T;
            for (int s = 0; s < nStates; ++s) {
                const double off = stateOffsetSec(s);
                const double tCur = nominalT + off;
                const double obs = beatReward(tCur) - 0.18 * (off / T) * (off / T); // mild tether to global grid

                double bestVal = -1e12;
                int bestPrev = midState;
                for (int ps = 0; ps < nStates; ++ps) {
                    const double dOff = off - stateOffsetSec(ps);
                    // Penalize sudden local tempo jumps (> ~12% per beat)
                    const double transPen = 18.0 * (dOff / T) * (dOff / T);
                    const double val = dp[(size_t) (b - 1)][(size_t) ps] - transPen;
                    if (val > bestVal) {
                        bestVal = val;
                        bestPrev = ps;
                    }
                }
                dp[(size_t) b][(size_t) s] = bestVal + obs;
                back[(size_t) b][(size_t) s] = bestPrev;
            }
        }

        // Backtrack optimal beat timestamps
        std::vector<double> beatTimes((size_t) numBeats, 0.0);
        int curS = midState;
        double bestEnd = -1e12;
        for (int s = 0; s < nStates; ++s) {
            if (dp[(size_t) (numBeats - 1)][(size_t) s] > bestEnd) {
                bestEnd = dp[(size_t) (numBeats - 1)][(size_t) s];
                curS = s;
            }
        }
        for (int b = numBeats - 1; b >= 0; --b) {
            const double nominalT = downbeat + b * T;
            const double trackedT = nominalT + stateOffsetSec(curS);
            // Blend tracked beat with linear beat by tighten
            beatTimes[(size_t) b] = nominalT + tighten * (trackedT - nominalT);
            curS = back[(size_t) b][(size_t) curS];
        }
        beatTimes[0] = downbeat;

        // Step 2: Emit beat markers + high-confidence P-center subdivision anchors!
        double maxStr = 0.0;
        for (const auto& o : res.onsets) maxStr = std::max(maxStr, o.strength);

        const double snapStep = (cfg.gridSnap == GridSnap::Beat) ? 1.0
                              : (cfg.gridSnap == GridSnap::Eighth) ? 0.5
                              : 0.25; // Sixteenth or Auto

        markers.push_back({ beatTimes[0], 0.0, true, false });

        for (int b = 0; b + 1 < numBeats; ++b) {
            const double t0 = beatTimes[(size_t) b];
            const double t1 = beatTimes[(size_t) (b + 1)];
            const double dt = std::max(0.05, t1 - t0);

            // Snap strong vocal P-centers inside this beat to the grid!
            if (cfg.gridSnap != GridSnap::Beat) {
                const double strThresh = (cfg.gridSnap == GridSnap::Auto) ? 0.30 * maxStr : 0.22 * maxStr;
                for (const auto& o : res.onsets) {
                    if (o.strength < strThresh) continue;
                    if (o.pCenterSec <= t0 + 0.08 * dt || o.pCenterSec >= t1 - 0.08 * dt) continue;

                    const double rawFrac = (o.pCenterSec - t0) / dt; // (0, 1)
                    const double rawBeat = (double) b + rawFrac;
                    double snappedBeat = std::round(rawBeat / snapStep) * snapStep;
                    snappedBeat = applySwing(snappedBeat, swing);

                    // Only snap if within reasonable capture radius (0.38 of a subdivision)
                    if (std::abs(rawBeat - snappedBeat) <= 0.38 * snapStep &&
                        snappedBeat > (double) b + 0.06 && snappedBeat < (double) (b + 1) - 0.06) {
                        const double targetB = rawBeat + tighten * (snappedBeat - rawBeat);
                        markers.push_back({ o.pCenterSec, targetB, false, false });
                    }
                }
            }

            // Emit beat boundary marker (unless a strong P-center already anchored very close to b+1)
            if (b + 1 < numBeats) {
                // Check if there's a strong P-center right near t1 (within ±18% of beat) and snap it directly!
                double bestT = t1;
                double bestD = 0.18 * dt;
                for (const auto& o : res.onsets) {
                    if (o.strength < 0.26 * maxStr) continue;
                    const double d = std::abs(o.pCenterSec - t1);
                    if (d < bestD) {
                        bestD = d;
                        bestT = t1 + tighten * (o.pCenterSec - t1);
                    }
                }
                markers.push_back({ bestT, (double) (b + 1), false, false });
            }
        }
    }

    // Merge user-edited markers (user markers override auto markers within ±0.35 beats)
    if (!userMarkers.empty()) {
        std::vector<WarpMarker> merged;
        for (const auto& m : markers) {
            bool shadowed = false;
            for (const auto& um : userMarkers) {
                if (std::abs(m.targetBeat - um.targetBeat) < 0.35 || std::abs(m.srcSec - um.srcSec) < 0.12) {
                    shadowed = true;
                    break;
                }
            }
            if (!shadowed) merged.push_back(m);
        }
        for (const auto& um : userMarkers) merged.push_back(um);
        markers = std::move(merged);
    }

    sanitizeMarkers(markers, durationSec, res.effectiveSourceBpm, res.totalBeats);
    res.markers = std::move(markers);
    res.postWarpAvgErrorMs = measureGridErrorMs(res.onsets, res.markers, res.effectiveSourceBpm);
}

AnalysisResult analyzeVocal(const AudioData& audio, const AnalysisConfig& cfg) {
    AnalysisResult res;
    if (audio.empty()) return res;

    extractVocalNovelty(audio, res.noveltyCurve, res.noveltyHopSec, res.onsets);
    estimateTempo(res.noveltyCurve, res.noveltyHopSec, res.onsets, cfg.bpmHint, res.detectedBpm, res.confidence);
    rebuildWarpMarkers(audio, res, cfg);
    return res;
}

} // namespace cadence
