#include "Loudness.h"

#include <algorithm>
#include <cmath>

namespace eclipze {

void KWeighting::prepare(double sampleRate) {
    const double pi = 3.14159265358979323846;
    // Stage 1: the head's high shelf (+4 dB above ~1.7 kHz). Coefficients derived for any rate;
    // at 48 kHz they equal the table in BS.1770.
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan(pi * f0 / sampleRate);
        const double Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        b1[0] = (Vh + Vb * K / Q + K * K) / a0;
        b1[1] = 2.0 * (K * K - Vh) / a0;
        b1[2] = (Vh - Vb * K / Q + K * K) / a0;
        a1[0] = 2.0 * (K * K - 1.0) / a0;
        a1[1] = (1.0 - K / Q + K * K) / a0;
    }
    // Stage 2: the RLB high pass (~38 Hz).
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan(pi * f0 / sampleRate);
        const double a0 = 1.0 + K / Q + K * K;
        b2[0] = 1.0; b2[1] = -2.0; b2[2] = 1.0;
        a2[0] = 2.0 * (K * K - 1.0) / a0;
        a2[1] = (1.0 - K / Q + K * K) / a0;
    }
    reset();
}

double powerToLufs(double power) { return power > 1e-20 ? -0.691 + 10.0 * std::log10(power) : kSilenceLufs; }
double lufsToPower(double lufs) { return std::pow(10.0, (lufs + 0.691) / 10.0); }

double gatedLoudness(const double* p, int count) {
    const double absGate = lufsToPower(-70.0);
    double sum = 0.0;
    int n = 0;
    for (int i = 0; i < count; ++i)
        if (p[i] > absGate) { sum += p[i]; ++n; }
    if (n == 0) return kSilenceLufs;
    const double relGate = sum / n * std::pow(10.0, -10.0 / 10.0);
    double sum2 = 0.0;
    int n2 = 0;
    for (int i = 0; i < count; ++i)
        if (p[i] > absGate && p[i] > relGate) { sum2 += p[i]; ++n2; }
    return n2 > 0 ? powerToLufs(sum2 / n2) : kSilenceLufs;
}

// ------------------------------------------------------------------------------------ meter

void LoudnessMeter::prepare(double sampleRate, double maxWindowSeconds) {
    fs = sampleRate;
    subLen = std::max(1, (int) std::lround(sampleRate * 0.1));
    sub.assign((size_t) std::max(40, (int) std::ceil(maxWindowSeconds * 10.0) + 4), 0.0);
    scratch.assign(sub.size(), 0.0);
    for (auto& f : k) f.prepare(sampleRate);
    windowSubs = std::min(windowSubs, (int) sub.size() - 3);
    reset();
}

void LoudnessMeter::reset() {
    for (auto& f : k) f.reset();
    std::fill(sub.begin(), sub.end(), 0.0);
    subPos = 0; subAcc = 0.0; subWrite = 0; subCount = 0; filledBlocks = 0;
    window = shortTerm = momentary = kSilenceLufs;
}

void LoudnessMeter::setWindowSeconds(double seconds) {
    windowSubs = std::clamp((int) std::lround(seconds * 10.0), 4, std::max(4, (int) sub.size() - 3));
}

double LoudnessMeter::windowSecondsFilled() const { return std::min(filledBlocks, windowSubs) * 0.1; }

void LoudnessMeter::process(const float* const* ch, int numCh, int n) {
    const int nc = std::min(numCh, 2);
    const double chWeight = nc == 1 ? 2.0 : 1.0;
    for (int i = 0; i < n; ++i) {
        double s = 0.0;
        for (int c = 0; c < nc; ++c) {
            const double y = k[c].process(ch[c][i]);
            s += y * y;
        }
        subAcc += s * chWeight;
        if (++subPos >= subLen) endSubBlock();
    }
}

void LoudnessMeter::endSubBlock() {
    const int size = (int) sub.size();
    sub[(size_t) subWrite] = subAcc / subLen;
    subWrite = (subWrite + 1) % size;
    subCount = std::min(subCount + 1, size);
    subAcc = 0.0;
    subPos = 0;

    auto at = [&](int back) { return sub[(size_t) ((subWrite - 1 - back + 2 * size) % size)]; }; // back = 0 is the newest
    auto block = [&](int back) { // 400 ms block ending `back` sub-blocks ago
        double s = 0.0;
        for (int j = 0; j < 4; ++j) s += at(back + j);
        return s * 0.25;
    };
    if (subCount < 4) return;

    const double mom = block(0);
    momentary = powerToLufs(mom);
    if (mom > lufsToPower(-70.0)) ++filledBlocks;
    else filledBlocks = std::max(0, filledBlocks - 1);

    const int st = std::min(subCount, 30);
    double s = 0.0;
    for (int j = 0; j < st; ++j) s += at(j);
    shortTerm = powerToLufs(s / st);

    const int blocks = std::min(windowSubs, subCount) - 3;
    for (int b = 0; b < blocks; ++b) scratch[(size_t) b] = block(b);
    window = gatedLoudness(scratch.data(), blocks);
}

double integratedLoudness(const float* const* ch, int numCh, long n, double sampleRate) {
    const int nc = std::min(numCh, 2);
    const double chWeight = nc == 1 ? 2.0 : 1.0;
    KWeighting k[2];
    for (auto& f : k) f.prepare(sampleRate);
    const long subLen = std::max(1L, std::lround(sampleRate * 0.1));
    std::vector<double> subs;
    subs.reserve((size_t) (n / subLen + 1));
    double acc = 0.0;
    long pos = 0;
    for (long i = 0; i < n; ++i) {
        double s = 0.0;
        for (int c = 0; c < nc; ++c) {
            const double y = k[c].process(ch[c][i]);
            s += y * y;
        }
        acc += s * chWeight;
        if (++pos == subLen) { subs.push_back(acc / subLen); acc = 0.0; pos = 0; }
    }
    if (subs.size() < 4) return kSilenceLufs;
    std::vector<double> blocks(subs.size() - 3);
    for (size_t b = 0; b < blocks.size(); ++b) blocks[b] = 0.25 * (subs[b] + subs[b + 1] + subs[b + 2] + subs[b + 3]);
    return gatedLoudness(blocks.data(), (int) blocks.size());
}

MatchGains matchGains(double mixLufs, double refLufs, double maxCutDb) {
    MatchGains g;
    if (mixLufs <= kSilenceLufs + 1.0 || refLufs <= kSilenceLufs + 1.0) return g;
    const double d = refLufs - mixLufs;
    if (d > 0.0) g.refDb = -std::min(d, maxCutDb);
    else g.mixDb = -std::min(-d, maxCutDb);
    return g;
}

} // namespace eclipze
