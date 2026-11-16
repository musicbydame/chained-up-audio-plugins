#include "Ducker.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>

namespace tranzit {

namespace {
constexpr double kLowestHz = 20.0;
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double gainToDb(double g) { return 20.0 * std::log10(std::max(g, 1e-9)); }

inline void finish(double g, double k, double& a1, double& a2, double& a3) {
    a1 = 1.0 / (1.0 + g * (g + k));
    a2 = g * a1;
    a3 = g * a2;
}

// One TPT state-variable step. Returns v1 (band) and updates the two integrator states.
inline double svfBand(double x, double a1, double a2, double a3, double& ic1, double& ic2) {
    const double v3 = x - ic2;
    const double v1 = a1 * ic1 + a2 * v3;
    const double v2 = ic2 + a2 * ic1 + a3 * v3;
    ic1 = 2.0 * v1 - ic1;
    ic2 = 2.0 * v2 - ic2;
    return v1;
}
} // namespace

double Ducker::bandHz(int i) { return kLowestHz * std::pow(2.0, i / 3.0); }

int Ducker::lookaheadSamples(float ms, double fs) {
    return (int) std::lround(std::clamp((double) ms, 0.0, (double) kMaxLookaheadMs) * 0.001 * fs);
}

void Ducker::designBell(Svf& s, double hz, double q, double gainDb, double fs) {
    const double A = std::pow(10.0, gainDb / 40.0);
    const double g = std::tan(M_PI * std::min(hz, 0.49 * fs) / fs);
    s.k = 1.0 / (q * A);
    s.m1 = s.k * (A * A - 1.0);
    finish(g, s.k, s.a1, s.a2, s.a3);
}

void Ducker::designBandpass(Svf& s, double hz, double q, double fs) {
    const double g = std::tan(M_PI * std::min(hz, 0.49 * fs) / fs);
    s.k = 1.0 / q;
    s.m1 = 0.0;
    finish(g, s.k, s.a1, s.a2, s.a3);
}

double Ducker::focusWeight(double hz, double lo, double hi) {
    if (hi < lo) std::swap(lo, hi);
    const double fade = 0.5; // octaves
    double w = 1.0;
    const double below = std::log2(lo / hz), above = std::log2(hz / hi);
    if (below > 0.0) w = below >= fade ? 0.0 : 0.5 * (1.0 + std::cos(M_PI * below / fade));
    if (above > 0.0) w = std::min(w, above >= fade ? 0.0 : 0.5 * (1.0 + std::cos(M_PI * above / fade)));
    return w;
}

double Ducker::amountFor(double levelDb, double thresholdDb, double rangeDb) {
    const double r = std::max(1.0, rangeDb);
    const double x = std::clamp((levelDb - (thresholdDb - r)) / r, 0.0, 1.0);
    return x * x * (3.0 - 2.0 * x);
}

// Overlap compensation: neighbouring bells overlap, so a uniform request of X dB per band
// sums to more than X. Measured at the middle band with every band at -6 dB.
double Ducker::overlapComp(double fs) {
    const double t = std::tan(M_PI * bandHz(kBands / 2) / fs);
    double sum = 0.0;
    for (int j = 0; j < kBands; ++j) sum += bellDb(bandHz(j), -6.0, t, fs);
    return sum / -6.0;
}

double Ducker::bellDb(double hz, double gainDb, double t, double fs) {
    Svf s;
    designBell(s, hz, kBellQ, gainDb, fs);
    const double g = s.a2 / s.a1, W = t / g, W2 = W * W;
    const std::complex<double> den(1.0 - W2, s.k * W), num(1.0 - W2, (s.k + s.m1) * W);
    return gainToDb(std::abs(num) / std::abs(den));
}

double Ducker::curveShape(Curve c, double t) {
    if (t < 0.0) t = 0.0;
    if (t >= 1.0) return 0.0;
    return CurveShape::preset(c).eval((float) t);
}

void Ducker::setCurveTable(const float* table) {
    for (int i = 0; i < CurveShape::kTableSize; ++i) table_[(size_t) i].store(table[i], std::memory_order_relaxed);
}

double Ducker::tableAt(double t) const {
    if (t >= 1.0) return 0.0;
    const double x = std::max(0.0, t) * (CurveShape::kTableSize - 1);
    const int i = (int) x;
    const double f = x - i;
    const double a = table_[(size_t) i].load(std::memory_order_relaxed);
    const double b = table_[(size_t) std::min(i + 1, CurveShape::kTableSize - 1)].load(std::memory_order_relaxed);
    return a + (b - a) * f;
}

double Ducker::responseDb(const float* cutDb, double freqHz, double fs) {
    if (freqHz <= 0.0 || freqHz >= 0.5 * fs) return 0.0;
    const double comp = overlapComp(fs), t = std::tan(M_PI * freqHz / fs);
    double db = 0.0;
    for (int j = 0; j < kBands; ++j)
        if (cutDb[j] != 0.0f) db += bellDb(bandHz(j), cutDb[j] / comp, t, fs);
    return db;
}

void Ducker::prepare(double sampleRate, int numChannels) {
    if (table_[0].load() == 0.0f && table_[1].load() == 0.0f) { // nothing set yet: start on Pump
        float t[CurveShape::kTableSize];
        CurveShape::preset(Curve::Pump).toTable(t);
        setCurveTable(t);
    }
    fs_ = sampleRate;
    numCh_ = std::clamp(numChannels, 1, kMaxChannels);
    for (int i = 0; i < kBands; ++i) {
        designBandpass(det_[i], bandHz(i), kDetectQ, fs_);
        // detector release: long enough to bridge the gaps of a rectified sine at this band
        const double tau = std::max(1.5 / bandHz(i), 0.004);
        envRel_[i] = std::exp(-(double) kControlInterval / (fs_ * tau));
    }
    comp_ = overlapComp(fs_);
    const int maxDelay = lookaheadSamples(kMaxLookaheadMs, fs_);
    for (auto& r : ring_) r.assign((size_t) maxDelay + 1, 0.0f);
    scRing_.assign((size_t) maxDelay + 1, 0.0f);
    aSmooth_ = std::exp(-(double) kControlInterval / (fs_ * 0.02));
    pitchA_ = 1.0 - std::exp(-2.0 * M_PI * 180.0 / fs_); // two one-poles at 180 Hz: fundamentals only
    pitchDecay_ = std::exp(-1.0 / (fs_ * 0.1));
    reset();
}

void Ducker::reset() {
    std::memset(scIc1_, 0, sizeof(scIc1_)); std::memset(scIc2_, 0, sizeof(scIc2_));
    std::memset(mnIc1_, 0, sizeof(mnIc1_)); std::memset(mnIc2_, 0, sizeof(mnIc2_));
    std::memset(ic1_, 0, sizeof(ic1_)); std::memset(ic2_, 0, sizeof(ic2_));
    std::memset(scfIc1_, 0, sizeof(scfIc1_)); std::memset(scfIc2_, 0, sizeof(scfIc2_));
    scfLo_ = scfHi_ = -1.0f;
    for (int i = 0; i < kBands; ++i) {
        scPeak_[i] = mnPeak_[i] = scEnv_[i] = mnEnv_[i] = amount_[i] = holdLeft_[i] = cutDb_[i] = 0.0;
        designBell(cut_[i], bandHz(i), kBellQ, 0.0, fs_);
        ui_[i].cut.store(0.0f); ui_[i].kick.store(-120.0f); ui_[i].bass.store(-120.0f);
    }
    for (auto& r : ring_) std::fill(r.begin(), r.end(), 0.0f);
    std::fill(scRing_.begin(), scRing_.end(), 0.0f);
    ringPos_ = 0;
    acc_ = {};
    accN_ = 0;
    curveT_ = 1e9;
    armed_ = true;
    std::fill(std::begin(latch_), std::end(latch_), 0.0);
    pitchLp1_ = pitchLp2_ = pitchPk_ = pitchHz_ = 0.0;
    pitchSign_ = pitchSince_ = 0;
    delay_ = target_.trigger == Trigger::Sync ? 0 : lookaheadSamples(target_.lookaheadMs, fs_);
    mix_ = std::clamp((double) target_.mix, 0.0, 1.0);
    out_ = dbToGain(target_.outputDb);
    ctrl_ = 0;
    scSeen_ = false;
    scQuiet_ = 0;
    scActive_.store(false);
}

void Ducker::setTransport(double ppqAtBlockStart, double bpm, bool playing) {
    if (bpm > 1.0) bpm_ = bpm;
    if (playing) ppq_ = ppqAtBlockStart;
}

void Ducker::pushScope() {
    const int w = scopeWrite_.load(std::memory_order_relaxed);
    const int next = (w + 1) % kScopeCapacity;
    if (next == scopeRead_.load(std::memory_order_acquire)) return; // UI not reading: drop
    scope_[(size_t) w] = acc_;
    scopeWrite_.store(next, std::memory_order_release);
}

int Ducker::popScope(ScopeFrame* out, int maxFrames) {
    int r = scopeRead_.load(std::memory_order_relaxed), n = 0;
    const int w = scopeWrite_.load(std::memory_order_acquire);
    while (r != w && n < maxFrames) {
        out[n++] = scope_[(size_t) r];
        r = (r + 1) % kScopeCapacity;
    }
    scopeRead_.store(r, std::memory_order_release);
    return n;
}

void Ducker::designScFilter(float lo, float hi) {
    const double qs[2] = { 0.54119610, 1.30656296 }; // 4th-order Butterworth
    lo = std::clamp(lo, 10.0f, 20000.0f);
    hi = std::clamp(hi, lo * 1.05f, 20000.0f);
    const double gLo = std::tan(M_PI * std::min((double) lo, 0.49 * fs_) / fs_);
    const double gHi = std::tan(M_PI * std::min((double) hi, 0.49 * fs_) / fs_);
    for (int i = 0; i < 2; ++i) {
        scHp_[i].k = scLp_[i].k = 1.0 / qs[i];
        finish(gLo, scHp_[i].k, scHp_[i].a1, scHp_[i].a2, scHp_[i].a3);
        finish(gHi, scLp_[i].k, scLp_[i].a1, scLp_[i].a2, scLp_[i].a3);
    }
    scfLo_ = lo;
    scfHi_ = hi;
}

void Ducker::controlTick() {
    const DuckerParams& p = target_;
    const double dt = kControlInterval / fs_;
    const double aAtt = std::exp(-dt / std::max(0.0001, p.attackMs * 0.001));
    const double aRel = std::exp(-dt / std::max(0.001, p.releaseMs * 0.001));
    const double holdS = std::max(0.0, p.holdMs * 0.001);
    const double depth = std::clamp((double) p.depthDb, 0.0, 24.0);

    if (p.scFilter && (p.scLowHz != scfLo_ || p.scHighHz != scfHi_)) designScFilter(p.scLowHz, p.scHighHz);

    // Sync mode needs no detection, so it runs without lookahead (zero latency), like Kickstart.
    const bool sync = p.trigger == Trigger::Sync;
    delay_ = sync ? 0 : lookaheadSamples(p.lookaheadMs, fs_);
    const Curve curve = (sync && p.curve == Curve::Follow) ? Curve::Pump : p.curve;

    for (int i = 0; i < kBands; ++i) {
        scEnv_[i] = std::max(scPeak_[i], scEnv_[i] * envRel_[i]);
        mnEnv_[i] = std::max(mnPeak_[i], mnEnv_[i] * envRel_[i]);
        scPeak_[i] = mnPeak_[i] = 0.0;
        if (scEnv_[i] < 1e-9) scEnv_[i] = 0.0;
        if (mnEnv_[i] < 1e-9) mnEnv_[i] = 0.0;
    }
    double loudest = -240.0;
    for (int i = 0; i < kBands; ++i)
        if (scEnv_[i] > 0.0 && focusWeight(bandHz(i), p.focusLoHz, p.focusHiHz) > 0.0) loudest = std::max(loudest, gainToDb(scEnv_[i]));
    const double precision = std::clamp((double) p.precision, 0.0, 1.0);
    loudestDb_ = std::max(-120.0, loudest);

    // curve position 0..1 (1 = finished). Sync: from the timeline. Audio: from the last kick,
    // detected when the kick's loudest band in the focus range crosses the threshold.
    double curvePos = 0.0;
    {
        const double lenBeats = std::clamp((double) p.lengthBeats, 1.0 / 16.0, 8.0);
        if (sync) {
            double ph = std::fmod(ppq_, lenBeats);
            if (ph < 0.0) ph += lenBeats;
            curvePhase_ = ph / lenBeats;
        } else {
            if (armed_ && loudest >= p.thresholdDb) {
                armed_ = false;
                curveT_ = 0.0;
                std::fill(std::begin(latch_), std::end(latch_), 0.0);
            } else if (!armed_ && loudest < p.thresholdDb - 6.0 && curveT_ > 0.03) {
                armed_ = true;
            }
            curvePhase_ = curveT_ / (lenBeats * 60.0 / bpm_);
            curveT_ += dt;
        }
        if (curve != Curve::Follow) curvePos = tableAt(curvePhase_);
    }

    for (int i = 0; i < kBands; ++i) {
        const double kickDb = gainToDb(scEnv_[i]);
        const double effDb = kickDb - precision * std::max(0.0, loudest - kickDb);
        const double want = scEnv_[i] > 0.0
                                ? amountFor(effDb, p.thresholdDb, p.rangeDb) * focusWeight(bandHz(i), p.focusLoHz, p.focusHiHz)
                                : 0.0;
        double& a = amount_[i];
        if (curve != Curve::Follow) {
            // curve modes: a fixed shape per trigger, a 1 ms glide so steps never click
            double w;
            if (sync) w = focusWeight(bandHz(i), p.focusLoHz, p.focusHiHz);
            else {
                if (curveT_ < 0.03) latch_[i] = std::max(latch_[i], want); // catch the kick's shape
                w = latch_[i];
            }
            const double target = w * curvePos;
            const double aClick = std::exp(-dt / 0.001);
            a = target + (a - target) * aClick;
            if (target == 0.0 && depth * a < 0.005) a = 0.0;
        } else if (want >= a) {
            a = want + (a - want) * aAtt;
            holdLeft_[i] = holdS;
        } else if (holdLeft_[i] > 0.0) {
            holdLeft_[i] -= dt;
        } else {
            a = want + (a - want) * aRel;
        }
        if (want == 0.0 && depth * a < 0.005) a = 0.0; // under 0.005 dB: snap to an exact bypass

        const double cut = -depth * a;
        if (cut != cutDb_[i]) {
            cutDb_[i] = cut;
            designBell(cut_[i], bandHz(i), kBellQ, cut / comp_, fs_);
        }
        ui_[i].cut.store((float) cut, std::memory_order_relaxed);
        ui_[i].kick.store((float) kickDb, std::memory_order_relaxed);
        ui_[i].bass.store((float) gainToDb(mnEnv_[i]), std::memory_order_relaxed);
    }

    const double mixT = std::clamp((double) p.mix, 0.0, 1.0), outT = dbToGain(p.outputDb);
    mix_ = mixT + (mix_ - mixT) * aSmooth_;
    out_ = outT + (out_ - outT) * aSmooth_;
    if (std::fabs(mix_ - mixT) < 1e-6) mix_ = mixT;
    if (std::fabs(out_ - outT) < 1e-7) out_ = outT;
}

void Ducker::process(float* const* io, int numChannels, const float* const* sc, int numSc, int numSamples) {
    const int C = std::min(numChannels, numCh_);
    const int S = sc ? std::min(numSc, kMaxChannels) : 0;
    const int ringSize = (int) ring_[0].size();
    const bool delta = target_.delta, listen = target_.listenSc;

    int done = 0;
    while (done < numSamples) {
        if (ctrl_ == 0) controlTick();
        const int n = std::min(numSamples - done, kControlInterval - ctrl_);

        // ---- sidechain filter: only the chosen band of the kick reaches detection, the kick
        //      view and "listen"
        const bool scf = target_.scFilter && scfLo_ > 0.0f;
        float scBuf[kMaxChannels][kControlInterval];
        const float* scc[kMaxChannels] = { nullptr, nullptr };
        for (int c = 0; c < S; ++c) {
            if (!scf) { scc[c] = sc[c] + done; continue; }
            for (int i = 0; i < n; ++i) {
                double v = sc[c][done + i];
                for (int st = 0; st < 2; ++st) { // high-pass: input - k*band - low
                    const Pass& f = scHp_[st];
                    double& i1 = scfIc1_[c][st];
                    double& i2 = scfIc2_[c][st];
                    const double v3 = v - i2, v1 = f.a1 * i1 + f.a2 * v3, v2 = i2 + f.a2 * i1 + f.a3 * v3;
                    i1 = 2.0 * v1 - i1; i2 = 2.0 * v2 - i2;
                    v = v - f.k * v1 - v2;
                }
                for (int st = 0; st < 2; ++st) { // low-pass
                    const Pass& f = scLp_[st];
                    double& i1 = scfIc1_[c][2 + st];
                    double& i2 = scfIc2_[c][2 + st];
                    const double v3 = v - i2, v1 = f.a1 * i1 + f.a2 * v3, v2 = i2 + f.a2 * i1 + f.a3 * v3;
                    i1 = 2.0 * v1 - i1; i2 = 2.0 * v2 - i2;
                    v = v2;
                }
                scBuf[c][i] = (float) v;
            }
            scc[c] = scBuf[c];
        }

        // ---- detection: sidechain bands (drive the cuts) and main bands (display only)
        bool scNonZero = false;
        for (int c = 0; c < S; ++c) {
            const float* x = sc[c] + done;
            for (int i = 0; i < n; ++i) if (x[i] != 0.0f) { scNonZero = true; break; }
        }
        for (int c = 0; c < S; ++c) {
            const float* x = scc[c];
            for (int b = 0; b < kBands; ++b) {
                const Svf& d = det_[b];
                double ic1 = scIc1_[c][b], ic2 = scIc2_[c][b], pk = scPeak_[b];
                for (int i = 0; i < n; ++i)
                    pk = std::max(pk, std::fabs(d.k * svfBand(x[i], d.a1, d.a2, d.a3, ic1, ic2)));
                scIc1_[c][b] = ic1; scIc2_[c][b] = ic2; scPeak_[b] = pk;
            }
        }
        for (int c = 0; c < C; ++c) {
            const float* x = io[c] + done;
            for (int b = 0; b < kBands; ++b) {
                const Svf& d = det_[b];
                double ic1 = mnIc1_[c][b], ic2 = mnIc2_[c][b], pk = mnPeak_[b];
                for (int i = 0; i < n; ++i)
                    pk = std::max(pk, std::fabs(d.k * svfBand(x[i], d.a1, d.a2, d.a3, ic1, ic2)));
                mnIc1_[c][b] = ic1; mnIc2_[c][b] = ic2; mnPeak_[b] = pk;
            }
        }
        if (scNonZero) { scSeen_ = true; scQuiet_ = 0; }
        else if (scSeen_ && (scQuiet_ += n) > (int) (2.0 * fs_)) scSeen_ = false;
        scActive_.store(scSeen_, std::memory_order_relaxed);

        // ---- waveform view: the kick, delayed like the main signal
        float kickMin = acc_.kickMin, kickMax = acc_.kickMax;
        {
            int pos = ringPos_;
            for (int i = 0; i < n; ++i) {
                float k = 0.0f;
                for (int c = 0; c < S; ++c) k += scc[c][i];
                scRing_[(size_t) pos] = S > 0 ? k / (float) S : 0.0f;
                int rd = pos - delay_;
                if (rd < 0) rd += ringSize;
                kickMin = std::min(kickMin, scRing_[(size_t) rd]);
                kickMax = std::max(kickMax, scRing_[(size_t) rd]);
                if (++pos == ringSize) pos = 0;
            }
        }
        float inMin = acc_.inMin, inMax = acc_.inMax, outMin = acc_.outMin, outMax = acc_.outMax;

        // ---- lookahead delay, cuts, mix
        const double mix = mix_, out = out_;
        for (int c = 0; c < C; ++c) {
            float* x = io[c] + done;
            float* ring = ring_[c].data();
            int pos = ringPos_;
            for (int i = 0; i < n; ++i) {
                ring[pos] = x[i];
                int rd = pos - delay_;
                if (rd < 0) rd += ringSize;
                const double dry = ring[rd];
                if (++pos == ringSize) pos = 0;

                double v = dry;
                for (int b = 0; b < kBands; ++b) {
                    const Svf& s = cut_[b];
                    v += s.m1 * svfBand(v, s.a1, s.a2, s.a3, ic1_[c][b], ic2_[c][b]);
                }
                double y = delta ? dry - v : dry + mix * (v - dry);
                if (listen) y = S > 0 ? scc[std::min(c, S - 1)][i] : 0.0;
                x[i] = (float) (y * out);
                inMin = std::min(inMin, (float) dry); inMax = std::max(inMax, (float) dry);
                if (c == 0) {
                    // bass pitch from the time between upward crossings of its low-passed signal
                    pitchLp1_ += pitchA_ * (dry - pitchLp1_);
                    pitchLp2_ += pitchA_ * (pitchLp1_ - pitchLp2_);
                    pitchPk_ = std::max(std::fabs(pitchLp2_), pitchPk_ * pitchDecay_);
                    const double hyst = 0.2 * pitchPk_;
                    ++pitchSince_;
                    if (pitchSign_ <= 0 && pitchLp2_ > hyst && pitchPk_ > 1e-4) {
                        const double hz = fs_ / pitchSince_;
                        if (hz >= 20.0 && hz <= 1000.0) pitchHz_ = pitchHz_ > 0.0 ? 0.7 * pitchHz_ + 0.3 * hz : hz;
                        pitchSign_ = 1;
                        pitchSince_ = 0;
                    } else if (pitchSign_ >= 0 && pitchLp2_ < -hyst) {
                        pitchSign_ = -1;
                    }
                    if (pitchSince_ > (int) (0.1 * fs_)) pitchHz_ = 0.0; // silent or no clear pitch
                }
                outMin = std::min(outMin, x[i]); outMax = std::max(outMax, x[i]);
            }
        }
        ringPos_ = (ringPos_ + n) % ringSize;

        double deepest = 0.0;
        for (int b = 0; b < kBands; ++b) deepest = std::min(deepest, cutDb_[b]);
        acc_.inMin = inMin; acc_.inMax = inMax; acc_.outMin = outMin; acc_.outMax = outMax; acc_.kickMin = kickMin; acc_.kickMax = kickMax;
        acc_.cutDb = std::min(acc_.cutDb, (float) deepest);
        ppq_ += (double) n * bpm_ / (60.0 * fs_);
        if ((accN_ += n) >= kScopeStride) {
            acc_.ppq = ppq_;
            acc_.bpm = (float) bpm_;
            acc_.bassHz = (float) pitchHz_;
            acc_.curvePhase = (float) std::min(curvePhase_, 2.0);
            acc_.kickDetDb = (float) loudestDb_;
            pushScope();
            acc_ = {};
            accN_ = 0;
        }

        done += n;
        ctrl_ = (ctrl_ + n) % kControlInterval;
    }
}

} // namespace tranzit
