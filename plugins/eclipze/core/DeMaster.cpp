#include "DeMaster.h"

#include <algorithm>
#include <cmath>

namespace eclipze {

namespace {
double coef(double ms, double fs) { return std::exp(-1.0 / (ms * 0.001 * fs)); }

// Restore curve: how far the fast envelope is over the slow one (dB) to the boost (dB).
// Up to the knee nothing happens (a held low note ripples by a dB or so); above it the boost
// grows faster than the jump, like an expander on transients.
constexpr double kKneeDb = 1.5, kRestoreRatio = 3.0;
// Expansion: this much extra cut per dB a passage sits under the recent loud level, at full amount.
constexpr double kExpandRatio = 0.35, kExpandLimitDb = 4.0;
} // namespace

void DeMaster::prepare(double sampleRate, int numChannels) {
    fs = sampleRate;
    numCh = std::clamp(numChannels, 1, 2);
    delay = (int) std::lround(kLookaheadMs * 0.001 * fs);
    for (auto& l : line) l.assign((size_t) delay + 1, 0.0f);
    fastAtt = coef(0.3, fs);  fastRel = coef(25.0, fs);
    slowAtt = coef(25.0, fs); slowRel = coef(250.0, fs);
    levelCoef = coef(300.0, fs);
    longAtt = coef(400.0, fs);
    longCoef = coef(3000.0, fs);
    gainAtt = coef(0.5, fs);  gainRel = coef(40.0, fs);
    reset();
}

void DeMaster::reset() {
    for (auto& l : line) std::fill(l.begin(), l.end(), 0.0f);
    writePos = 0;
    fastEnv = slowEnv = 0.0;
    slowDb = longDb = -120.0;
    gainDb = 0.0;
    lastDb = 0.0f;
}

void DeMaster::process(float* const* ch, int nc, int n) {
    nc = std::min(nc, numCh);
    const int len = delay + 1;
    const double a = amount;
    for (int i = 0; i < n; ++i) {
        // detect on the undelayed input (stereo linked)
        double x = 0.0;
        for (int c = 0; c < nc; ++c) x = std::max(x, (double) std::abs(ch[c][i]));
        fastEnv = x > fastEnv ? fastAtt * fastEnv + (1 - fastAtt) * x : fastRel * fastEnv + (1 - fastRel) * x;
        slowEnv = x > slowEnv ? slowAtt * slowEnv + (1 - slowAtt) * x : slowRel * slowEnv + (1 - slowRel) * x;

        // The level trackers run even at amount 0, so turning it up doesn't start from cold.
        const double fDb = 20.0 * std::log10(fastEnv + 1e-9), sDb = 20.0 * std::log10(slowEnv + 1e-9);
        // Coming out of silence (a track start, a seek) the averages would lag far behind and
        // read as a huge jump: start them at the current level, and keep them within reach of it.
        if (slowDb < -60.0 && sDb > -60.0) slowDb = longDb = sDb;
        slowDb = levelCoef * slowDb + (1 - levelCoef) * std::max(sDb, -120.0);
        // The reference level rises quickly and falls slowly: loud sections set it, so a quiet
        // passage after a loud one reads as below it and is pushed down (bus compression lifted it).
        const double lc = slowDb > longDb ? longAtt : longCoef;
        longDb = lc * longDb + (1 - lc) * slowDb;
        longDb = std::max(longDb, slowDb - kExpandLimitDb / kExpandRatio);
        double target = 0.0;
        if (a > 0.0) {
            const double over = fDb - sDb - kKneeDb;
            const double restore = over > 0.0 && sDb > -70.0 ? over * kRestoreRatio : 0.0;
            // section level vs the last couple of seconds
            const double expand = slowDb > -60.0 ? std::clamp((slowDb - longDb) * kExpandRatio, -kExpandLimitDb, 0.0) : 0.0;
            target = std::clamp(a * (restore + expand), -kExpandLimitDb, kMaxBoostDb);
        }
        const double gc = target > gainDb ? gainAtt : gainRel;
        gainDb = gc * gainDb + (1 - gc) * target;
        const float g = a > 0.0 ? (float) std::pow(10.0, gainDb / 20.0) : 1.0f;

        const int readPos = (writePos + 1) % len; // oldest sample: `delay` samples back
        for (int c = 0; c < nc; ++c) {
            auto& l = line[(size_t) c];
            l[(size_t) writePos] = ch[c][i];
            ch[c][i] = l[(size_t) readPos] * g;
        }
        writePos = readPos;
    }
    lastDb = (float) (a > 0.0 ? gainDb : 0.0);
}

} // namespace eclipze
