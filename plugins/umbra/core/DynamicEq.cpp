#include "DynamicEq.h"

#include <algorithm>
#include <complex>
#include <cstring>

namespace umbra {

namespace {
constexpr double kButter24[2] = { 0.54119610, 1.30656296 };
constexpr double kButter48[4] = { 0.50979558, 0.60134489, 0.89997622, 2.56291545 };

inline bool isCut(BandType t) { return t == BandType::LowCut || t == BandType::HighCut; }

inline void finish(DynamicEq::Stage& s) {
    s.a1 = 1.0 / (1.0 + s.g * (s.g + s.k));
    s.a2 = s.g * s.a1;
    s.a3 = s.g * s.a2;
}
} // namespace

int DynamicEq::design(BandType type, CutSlope slope, double freqHz, double q, double gainDb, double fs, Stage* out) {
    const double f = std::clamp(freqHz, 5.0, 0.49 * fs);
    const double g0 = std::tan(M_PI * f / fs);
    const double A = std::pow(10.0, gainDb / 40.0);
    q = std::max(0.025, q);
    switch (type) {
        case BandType::Bell: {
            Stage& s = out[0];
            s.g = g0; s.k = 1.0 / (q * A); s.m0 = 1.0; s.m1 = s.k * (A * A - 1.0); s.m2 = 0.0;
            finish(s); return 1;
        }
        case BandType::LowShelf: {
            Stage& s = out[0];
            s.g = g0 / std::sqrt(A); s.k = 1.0 / q; s.m0 = 1.0; s.m1 = s.k * (A - 1.0); s.m2 = A * A - 1.0;
            finish(s); return 1;
        }
        case BandType::HighShelf: {
            Stage& s = out[0];
            s.g = g0 * std::sqrt(A); s.k = 1.0 / q; s.m0 = A * A; s.m1 = s.k * (1.0 - A) * A; s.m2 = 1.0 - A * A;
            finish(s); return 1;
        }
        case BandType::Notch: {
            Stage& s = out[0];
            s.g = g0; s.k = 1.0 / q; s.m0 = 1.0; s.m1 = -s.k; s.m2 = 0.0;
            finish(s); return 1;
        }
        case BandType::LowCut:
        case BandType::HighCut: {
            const double qScale = q / 0.70710678;
            int n = 1;
            double qs[4] = { q, 0, 0, 0 };
            if (slope == CutSlope::dB24) { n = 2; qs[0] = kButter24[0]; qs[1] = kButter24[1] * qScale; }
            if (slope == CutSlope::dB48) { n = 4; for (int i = 0; i < 4; ++i) qs[i] = kButter48[i]; qs[3] *= qScale; }
            for (int i = 0; i < n; ++i) {
                Stage& s = out[i];
                s.g = g0; s.k = 1.0 / std::max(0.025, qs[i]);
                if (type == BandType::LowCut) { s.m0 = 1.0; s.m1 = -s.k; s.m2 = -1.0; }
                else { s.m0 = 0.0; s.m1 = 0.0; s.m2 = 1.0; }
                finish(s);
            }
            return n;
        }
    }
    return 0;
}

double DynamicEq::magnitudeDb(const BandParams& p, double totalGainDb, double freqHz, double fs) {
    if (freqHz <= 0.0 || freqHz >= 0.5 * fs) return 0.0;
    Stage st[kMaxStages];
    const int n = design(p.type, p.slope, p.freqHz, p.q, totalGainDb, fs, st);
    const double t = std::tan(M_PI * freqHz / fs);
    double mag = 1.0;
    for (int i = 0; i < n; ++i) {
        const Stage& s = st[i];
        const double W = t / s.g, W2 = W * W;
        const std::complex<double> den(1.0 - W2, s.k * W);
        const std::complex<double> num(s.m0 * (1.0 - W2) + s.m2, (s.m0 * s.k + s.m1) * W);
        mag *= std::abs(num) / std::abs(den);
    }
    return 20.0 * std::log10(std::max(mag, 1e-12));
}

double DynamicEq::dynamicCurve(double levelDb, double thresholdDb, double rangeDb) {
    const double over = levelDb - thresholdDb;
    const double r = std::fabs(rangeDb);
    if (over <= 0.0 || r < 1e-3) return 0.0;
    return rangeDb * (1.0 - std::exp(-over / (2.0 * r)));
}

void DynamicEq::prepare(double sampleRate, int numChannels) {
    fs_ = sampleRate;
    shortRelease_ = std::exp(-1.0 / (fs_ * 0.040));
    longRelease_ = std::exp(-1.0 / (fs_ * (0.040 + 0.560)));
    numCh_ = std::clamp(numChannels, 1, kMaxChannels);
    const double ctrlRate = fs_ / kControlInterval;
    aSmooth_ = std::exp(-1.0 / (ctrlRate * 0.03)); // parameter glide, 30 ms
    aAmt_ = std::exp(-1.0 / (ctrlRate * 0.01));    // on/off and dynamic on/off fades, 10 ms
    reset();
}

void DynamicEq::clearState(Band& b) {
    std::memset(b.ic1, 0, sizeof(b.ic1));
    std::memset(b.ic2, 0, sizeof(b.ic2));
    std::memset(b.dic1, 0, sizeof(b.dic1));
    std::memset(b.dic2, 0, sizeof(b.dic2));
    b.env = b.sustain = 0.0;
}

void DynamicEq::reset() {
    ctrl_ = 0;
    for (auto& b : bands_) {
        clearState(b);
        b.primed = false;
        b.amt = 0.0;
        b.dynAmt = 0.0;
        b.nStages = 0;
        b.activeType = b.target.type;
        b.activeSlope = b.target.slope;
        b.uiDyn.store(0.0f);
    }
}

void DynamicEq::controlTick(Band& b) {
    const BandParams& t = b.target;
    bool structureOk = t.type == b.activeType && (!isCut(t.type) || t.slope == b.activeSlope);
    if (!structureOk && b.amt < 1e-4) {
        // fade-out finished: switch filter type/slope with clean state, then fade back in
        b.activeType = t.type;
        b.activeSlope = t.slope;
        clearState(b);
        b.primed = false;
        structureOk = true;
    }
    const double want = (t.on && structureOk) ? 1.0 : 0.0;
    b.amt = want + (b.amt - want) * aAmt_;
    if (want == 0.0 && b.amt < 1e-4) {
        if (b.nStages != 0) { clearState(b); b.nStages = 0; }
        b.amt = 0.0;
        b.primed = false;
        b.dynAmt = 0.0;
        b.uiDyn.store(0.0f, std::memory_order_relaxed);
        return;
    }
    if (want == 1.0 && b.amt > 1.0 - 1e-6) b.amt = 1.0;

    const double lf = std::log(std::clamp((double) t.freqHz, 10.0, 0.49 * fs_));
    const double lq = std::log(std::clamp((double) t.q, 0.025, 40.0));
    const double gn = t.gainDb;
    const bool stableShape = b.primed && b.lf == lf && b.lq == lq && b.gain == gn;
    if (!b.primed) { b.lf = lf; b.lq = lq; b.gain = gn; b.primed = true; }
    else {
        b.lf = lf + (b.lf - lf) * aSmooth_;
        b.lq = lq + (b.lq - lq) * aSmooth_;
        b.gain = gn + (b.gain - gn) * aSmooth_;
    }

    const bool hasGain = bandHasGain(b.activeType);
    const double wantDyn = (hasGain && t.dynamic) ? 1.0 : 0.0;
    const bool wasStatic = b.dynAmt == 0.0;
    b.dynAmt = wantDyn + (b.dynAmt - wantDyn) * aAmt_;
    if (wantDyn == 0.0 && b.dynAmt < 1e-4) { b.dynAmt = 0.0; b.env = b.sustain = 0.0; }
    if (stableShape && wasStatic && wantDyn == 0.0) return;
    const double freq = std::exp(b.lf), q = std::exp(b.lq);
    double dynDb = 0.0;
    if (b.dynAmt > 0.0) {
        const double levelDb = 20.0 * std::log10(b.env + 1e-12);
        dynDb = b.dynAmt * dynamicCurve(levelDb, t.thresholdDb, t.rangeDb);
    }
    b.uiDyn.store((float) dynDb, std::memory_order_relaxed);

    b.nStages = design(b.activeType, b.activeSlope, freq, q, hasGain ? b.gain + dynDb : 0.0, fs_, b.st);

    // detector: band-pass for bells, low-pass for low shelves, high-pass for high shelves
    b.det.g = std::tan(M_PI * std::min(freq, 0.49 * fs_) / fs_);
    b.det.k = b.activeType == BandType::Bell ? 1.0 / q : 1.41421356;
    finish(b.det);
}

void DynamicEq::process(float* const* io, int numChannels, int numSamples) {
    const int C = std::min(numChannels, numCh_);
    int done = 0;
    while (done < numSamples) {
        if (ctrl_ == 0)
            for (auto& b : bands_) controlTick(b);
        const int chunk = std::min(numSamples - done, kControlInterval - ctrl_);
        for (int c = 0; c < C; ++c) std::memcpy(scratch_[c], io[c] + done, sizeof(float) * (size_t) chunk);

        for (auto& b : bands_) {
            if (b.amt == 0.0 || b.nStages == 0) continue;

            if (b.dynAmt > 0.0) {
                const double aA = std::exp(-1.0 / (fs_ * std::max(0.0001, (double) b.target.attackMs / 1000.0)));
                const double aR = std::exp(-1.0 / (fs_ * std::max(0.001, (double) b.target.releaseMs / 1000.0)));
                // Auto release: the release time stretches with how long the band has been above
                // its threshold, from 40 ms for a short hit to 600 ms for a note held half a
                // second or more. Plucks recover quickly; held notes recover gently, no pumping.
                const bool autoRel = b.target.autoRelease;
                const double thrLin = std::pow(10.0, b.target.thresholdDb / 20.0), dt = 1.0 / fs_;
                const Stage& d = b.det;
                for (int i = 0; i < chunk; ++i) {
                    double lvl = 0.0;
                    for (int c = 0; c < C; ++c) {
                        const double v0 = scratch_[c][i];
                        const double v3 = v0 - b.dic2[c];
                        const double v1 = d.a1 * b.dic1[c] + d.a2 * v3;
                        const double v2 = b.dic2[c] + d.a2 * b.dic1[c] + d.a3 * v3;
                        b.dic1[c] = 2.0 * v1 - b.dic1[c];
                        b.dic2[c] = 2.0 * v2 - b.dic2[c];
                        double y;
                        if (b.activeType == BandType::LowShelf) y = v2;
                        else if (b.activeType == BandType::HighShelf) y = v0 - d.k * v1 - v2;
                        else y = d.k * v1;
                        lvl = std::max(lvl, std::fabs(y));
                    }
                    double a = lvl > b.env ? aA : aR;
                    if (autoRel) {
                        b.sustain = b.env > thrLin ? std::min(0.5, b.sustain + dt) : std::max(0.0, b.sustain - dt);
                        if (lvl <= b.env) {
                            if (b.sustain == 0.0) a = shortRelease_;
                            else if (b.sustain == 0.5) a = longRelease_;
                            else a = std::exp(-1.0 / (fs_ * (0.040 + 0.560 * b.sustain / 0.5)));
                        }
                    }
                    b.env = a * b.env + (1.0 - a) * lvl;
                }
            }

            const double amt = b.amt;
            for (int c = 0; c < C; ++c) {
                float* x = io[c] + done;
                double* ic1 = b.ic1[c];
                double* ic2 = b.ic2[c];
                for (int i = 0; i < chunk; ++i) {
                    const double in = x[i];
                    double v = in;
                    for (int s = 0; s < b.nStages; ++s) {
                        const Stage& st = b.st[s];
                        const double v3 = v - ic2[s];
                        const double v1 = st.a1 * ic1[s] + st.a2 * v3;
                        const double v2 = ic2[s] + st.a2 * ic1[s] + st.a3 * v3;
                        ic1[s] = 2.0 * v1 - ic1[s];
                        ic2[s] = 2.0 * v2 - ic2[s];
                        v = st.m0 * v + st.m1 * v1 + st.m2 * v2;
                    }
                    x[i] = (float) (in + amt * (v - in));
                }
            }
        }
        done += chunk;
        ctrl_ = (ctrl_ + chunk) % kControlInterval;
    }
}

} // namespace umbra
