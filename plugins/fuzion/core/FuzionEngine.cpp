#include "FuzionEngine.h"

#include <algorithm>
#include <cmath>

namespace fuzion {

namespace {
constexpr double kKneeDb = 6.0;
constexpr double kFollowFloorDb = -48.0;
constexpr double kSilentDb = -70.0;

inline double powDb(double p) { return 10.0 * std::log10(p + 1e-14) + 3.0103; } // mean square -> sine-peak dB
inline double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
} // namespace

// ------------------------------------------------------------------------------------ correlation

void Engine::Corr::push(double x, double y) {
    if (count == kCohLen) {
        const double ox = a[pos], oy = b[pos];
        sa -= ox; sb -= oy; saa -= ox * ox; sbb -= oy * oy; sab -= ox * oy;
    } else {
        ++count;
    }
    a[pos] = x; b[pos] = y;
    sa += x; sb += y; saa += x * x; sbb += y * y; sab += x * y;
    pos = (pos + 1) % kCohLen;
    if (pos == 0) { // re-sum now and then so rounding can't drift
        sa = sb = saa = sbb = sab = 0;
        for (int i = 0; i < count; ++i) { sa += a[i]; sb += b[i]; saa += a[i] * a[i]; sbb += b[i] * b[i]; sab += a[i] * b[i]; }
    }
}

double Engine::Corr::value() const {
    if (count < 60) return -1.0;
    const double n = (double) count, ma = sa / n, mb = sb / n;
    const double va = std::max(0.0, saa / n - ma * ma), vb = std::max(0.0, sbb / n - mb * mb), cov = sab / n - ma * mb;
    constexpr double eps = 0.25; // (0.5 dB)^2: below this a band counts as steady
    if (va < eps && vb < eps) return 1.0; // both steady: they move together
    return clampd(cov / std::sqrt((va + eps) * (vb + eps)), -1.0, 1.0);
}

double envelopeCorrelation(const double* a, const double* b, int n) {
    double sa = 0, sb = 0, saa = 0, sbb = 0, sab = 0;
    for (int i = 0; i < n; ++i) { sa += a[i]; sb += b[i]; saa += a[i] * a[i]; sbb += b[i] * b[i]; sab += a[i] * b[i]; }
    const double m = (double) std::max(1, n), ma = sa / m, mb = sb / m;
    const double va = std::max(0.0, saa / m - ma * ma), vb = std::max(0.0, sbb / m - mb * mb), cov = sab / m - ma * mb;
    constexpr double eps = 0.25;
    if (va < eps && vb < eps) return 1.0;
    return clampd(cov / std::sqrt((va + eps) * (vb + eps)), -1.0, 1.0);
}

// ------------------------------------------------------------------------------------ setup

void Engine::prepare(double sampleRate, int numChannels) {
    fs = sampleRate > 0 ? sampleRate : 48000.0;
    channels = std::clamp(numChannels, 1, 2);
    cohStride = std::max(1, (int) std::lround(fs * 0.005));
    lastXover = -1.0f;
    cur = target;
    reset();
}

void Engine::reset() {
    for (int c = 0; c < 2; ++c) {
        lp1[c].reset(); lp2[c].reset(); hp1[c].reset(); hp2[c].reset(); dryAp[c].reset();
        hilSub[c].reset(); hilTop[c].reset(); glueScHp[c].reset(); glueScHp2[c].reset();
    }
    detHp1.reset(); detHp2.reset(); followPow = cohPowSub = cohPowTop = 0;
    bridgeHp.reset(); bridgeHp2.reset(); bridgeLp.reset(); taperHp.reset();
    bpI.reset(); bpQ.reset(); bpTop.reset(); bpI2.reset(); bpQ2.reset(); bpTop2.reset();
    powSub = powTop = 0;
    grSub = grTop = slowRelSub = slowRelTop = 0;
    followEnv = followPeak = -120;
    followGain = 0;
    bridgePeak = 0;
    gluePow = 0; glueSlowDb = -60; glueGr = 0; glueSlowRel = 0;
    agIn = agOut = 0; agGain = 1.0;
    cur = target;
    sMix = cur.mix; sOut = dbToGain(cur.outputDb); sBridge = cur.bridge; sGlue = cur.glue; sFollow = cur.follow;
    const double th = cur.alignDeg * kPi / 180.0;
    alignCos = std::cos(th); alignSin = std::sin(th);
    eIH = eQH = eII = eHH = eYH = eYY = 0;
    sideEnv = 0;
    sideQuietSeconds = 1e9; // no top layer seen yet
    followActive = target.layers ? 0.0 : 1.0;
    ctrl = 0;
    cohCount = 0;
    corrIn.reset(); corrOut.reset();
    acc = {}; accN = 0;
    gSub = gTop = gGlue = 1.0; dSub = dTop = dGlue = 0.0;
    meters.cohesionIn.store(-1.0f); meters.cohesionOut.store(-1.0f);
    lastXover = -1.0f;
    updateFilters();
}

void Engine::updateFilters() {
    const double x = std::clamp((double) target.xoverHz, 20.0, 0.4 * fs);
    if (std::abs(x - lastXover) < 0.01) return;
    lastXover = (float) x;
    constexpr double q = 0.70710678118654752;
    for (int c = 0; c < 2; ++c) {
        lp1[c].set(Biquad::Type::Lowpass, fs, x, q); lp2[c].copyCoefficients(lp1[c]);
        hp1[c].set(Biquad::Type::Highpass, fs, x, q); hp2[c].copyCoefficients(hp1[c]);
        dryAp[c].set(Biquad::Type::Allpass, fs, x, q); // what the split's bands add up to
        glueScHp[c].set(Biquad::Type::Highpass, fs, x, q); glueScHp2[c].copyCoefficients(glueScHp[c]);
    }
    bridgeHp.set(Biquad::Type::Highpass, fs, 0.8 * x, q); bridgeHp2.copyCoefficients(bridgeHp);
    bridgeLp.set(Biquad::Type::Lowpass, fs, std::min(5.0 * x, 0.45 * fs), q);
    taperHp.set(fs, x * std::exp2(std::max(0.0f, target.taperOct)));
    bpI.set(Biquad::Type::Lowpass, fs, 2.0 * x, q);
    for (auto* b : { &bpQ, &bpTop, &bpI2, &bpQ2, &bpTop2 }) b->copyCoefficients(bpI);
    detHp1.set(Biquad::Type::Highpass, fs, x, q); detHp2.copyCoefficients(detHp1);
    subDetC = coef(fs, std::max(8.0, 2500.0 / x));
    cohC = coef(fs, 20.0);
    topDetC = coef(fs, 5.0);
}

double Engine::gainComputer(double levelDb, double threshDb, double ratio) const {
    const double over = levelDb - threshDb, slope = 1.0 / std::max(1.0, ratio) - 1.0;
    if (over <= -kKneeDb * 0.5) return 0.0;
    if (over >= kKneeDb * 0.5) return over * slope;
    const double t = over + kKneeDb * 0.5;
    return slope * t * t / (2.0 * kKneeDb);
}

// ------------------------------------------------------------------------------------ control rate

void Engine::controlTick() {
    const double taperBefore = cur.taperOct;
    cur = target;
    if (std::abs(cur.taperOct - taperBefore) > 1e-4) lastXover = -1.0f; // re-tune the taper too
    updateFilters();

    const double dt = (double) kControl / fs;
    const double kSmooth = 1.0 - std::exp(-dt / 0.02);
    sMix += (cur.mix - sMix) * kSmooth;
    sOut += (dbToGain(cur.outputDb) - sOut) * kSmooth;
    sBridge += (cur.bridge - sBridge) * kSmooth;
    sGlue += (cur.glue - sGlue) * kSmooth;
    sFollow += (cur.follow - sFollow) * kSmooth;

    // align: ease toward the new angle
    if (cur.layers) {
        const double th = cur.alignDeg * kPi / 180.0;
        const double k = 1.0 - std::exp(-dt / 0.03);
        alignCos += (std::cos(th) - alignCos) * k;
        alignSin += (std::sin(th) - alignSin) * k;
        const double m = std::sqrt(alignCos * alignCos + alignSin * alignSin);
        if (m > 1e-9) { alignCos /= m; alignSin /= m; }
    } else {
        alignCos = 1.0; alignSin = 0.0;
    }

    // ---- linked compression
    const double dbSub = powDb(powSub), dbTop = powDb(powTop);
    const double w = 0.5 * (std::clamp((double) cur.focus, -1.0, 1.0) + 1.0);
    const double dbLink = powDb((1.0 - w) * powSub + w * powTop);
    const double link = std::clamp((double) cur.link, 0.0, 1.0);
    const double T = cur.thresholdDb, R = cur.ratio;
    const double grLink = gainComputer(dbLink, T, R);
    const double tSub = (1.0 - link) * gainComputer(dbSub, T, R) + link * grLink;
    const double tTop = (1.0 - link) * gainComputer(dbTop, T, R) + link * grLink;

    const double att = coef(fs / kControl, std::max(0.05f, cur.attackMs));
    const double slowK = 1.0 - std::exp(-dt / 1.5);
    auto smoothGr = [&](double& gr, double targetDb, double& slow) {
        slow += (targetDb - slow) * slowK;
        double rel = cur.releaseMs;
        if (cur.autoRelease) rel *= 0.4 + 2.0 * std::min(1.0, -slow / 6.0); // longer when it is holding down a lot
        const double c = targetDb < gr ? att : coef(fs / kControl, std::max(1.0, rel));
        gr = targetDb + (gr - targetDb) * c;
    };
    smoothGr(grSub, tSub, slowRelSub);
    smoothGr(grTop, tTop, slowRelTop);

    // ---- follow: the sub's level follows the top's contour (only dips, never boosts)
    double followTarget = 0.0;
    // In layers mode, follow only acts once there's a top layer on the sidechain: none for 4 s
    // means nothing is routed there (or a sub-only section), so the sub is left alone. Fading
    // this in and out (0.2 s) avoids a jump when it changes.
    const bool topPresent = !cur.layers || sideQuietSeconds < 4.0;
    followActive += ((topPresent ? 1.0 : 0.0) - followActive) * (1.0 - std::exp(-dt / 0.2));
    {
        const double sc = coef(fs / kControl, std::max(1.0f, cur.smoothMs));
        const double lvl = powDb(followPow);
        followEnv = lvl + (followEnv - lvl) * sc;
        if (followEnv > followPeak) followPeak = followEnv;
        else followPeak = std::max(followEnv, followPeak - 3.0 * dt); // the reference sinks 3 dB/s
        double relDb = followEnv - followPeak;
        if (followEnv < kSilentDb) relDb = kFollowFloorDb;
        followTarget = followActive * sFollow * std::max(relDb, kFollowFloorDb);
    }
    followGain = followTarget;

    // ---- glue (gain computed from the sum, measured per sample below)
    double glueTarget = 0.0;
    {
        const double dbG = powDb(gluePow);
        if (dbG > -60.0) glueSlowDb += (dbG - glueSlowDb) * (1.0 - std::exp(-dt / 1.5));
        if (sGlue > 0.002) {
            const double th = glueSlowDb + 4.0 - 8.0 * sGlue, ratio = 1.0 + 3.0 * sGlue;
            glueTarget = std::max(-8.0, gainComputer(dbG, th, ratio));
        }
        glueSlowRel += (glueTarget - glueSlowRel) * slowK;
        const double rel = 50.0 + 150.0 * std::min(1.0, -glueSlowRel / 6.0);
        const double c = glueTarget < glueGr ? coef(fs / kControl, 10.0) : coef(fs / kControl, rel);
        glueGr = glueTarget + (glueGr - glueTarget) * c;
    }

    // ramp the applied gains across the next kControl samples
    const double nSub = dbToGain(grSub + followGain), nTop = dbToGain(grTop), nGlue = dbToGain(glueGr);
    dSub = (nSub - gSub) / kControl;
    dTop = (nTop - gTop) / kControl;
    dGlue = (nGlue - gGlue) / kControl;

    meters.subGainDb.store((float) (grSub + followGain), std::memory_order_relaxed);
    meters.topGainDb.store((float) grTop, std::memory_order_relaxed);
    meters.glueDb.store((float) glueGr, std::memory_order_relaxed);
}

// ------------------------------------------------------------------------------------ cohesion

void Engine::pushCohesion(double subInDb, double topInDb, double subOutDb, double topOutDb) {
    if (std::max(subInDb, topInDb) < -60.0) return; // nothing playing: keep the last reading
    auto c = [](double v) { return clampd(v, -80.0, 6.0); };
    corrIn.push(c(subInDb), c(topInDb));
    corrOut.push(c(subOutDb), c(topOutDb));
    meters.cohesionIn.store((float) corrIn.value(), std::memory_order_relaxed);
    meters.cohesionOut.store((float) corrOut.value(), std::memory_order_relaxed);
}

// ------------------------------------------------------------------------------------ audio

void Engine::process(float* const* main, int numCh, const float* const* side, int numSide, int n) {
    numCh = std::clamp(numCh, 1, 2);
    const bool stereo = numCh > 1;
    const double sideC = coef(fs, 300.0), agC = coef(fs, 2000.0), agSmooth = coef(fs, 200.0);
    const double peakRel = coef(fs, 60.0), glueDetC = coef(fs, 10.0), alignC = coef(fs, 2000.0);
    const bool haveSide = side != nullptr && numSide > 0;
    const long long tapPos = tap.written.load(std::memory_order_relaxed);

    for (int i = 0; i < n; ++i) {
        if (ctrl == 0) controlTick();
        ctrl = (ctrl + 1) % kControl;
        gSub += dSub; gTop += dTop; gGlue += dGlue;

        const double in[2] = { main[0][i], stereo ? main[1][i] : main[0][i] };
        double sub[2] = { 0, 0 }, top[2] = { 0, 0 }, dry[2] = { 0, 0 };

        if (!cur.layers) {
            for (int c = 0; c < numCh; ++c) {
                const double x = in[c];
                sub[c] = lp2[c].process(lp1[c].process(x));
                top[c] = hp2[c].process(hp1[c].process(x));
                dry[c] = dryAp[c].process(x);
            }
        } else {
            double sIn[2] = { 0, 0 };
            if (haveSide)
                for (int c = 0; c < numCh; ++c) sIn[c] = side[std::min(c, numSide - 1)][i];
            sideEnv = 0.5 * (sIn[0] * sIn[0] + sIn[numCh - 1] * sIn[numCh - 1]) + (sideEnv - 0.5 * (sIn[0] * sIn[0] + sIn[numCh - 1] * sIn[numCh - 1])) * sideC;
            double sI[2] = { 0, 0 }, sQ[2] = { 0, 0 }, tI[2] = { 0, 0 }, tQ[2] = { 0, 0 };
            for (int c = 0; c < numCh; ++c) {
                hilSub[c].process(in[c], sI[c], sQ[c]);
                hilTop[c].process(sIn[c], tI[c], tQ[c]);
                dry[c] = sI[c] + tI[c];
                sub[c] = alignCos * sI[c] + alignSin * sQ[c];
                top[c] = tI[c];
            }
            // measure how the layers line up in the low end (mono)
            const double k = stereo ? 0.5 : 1.0;
            const double mi = bpI2.process(bpI.process(k * (sI[0] + (stereo ? sI[1] : 0.0))));
            const double mq = bpQ2.process(bpQ.process(k * (sQ[0] + (stereo ? sQ[1] : 0.0))));
            const double mt = bpTop2.process(bpTop.process(k * (tI[0] + (stereo ? tI[1] : 0.0))));
            const double my = alignCos * mi + alignSin * mq;
            const double a = 1.0 - alignC;
            eIH += (mi * mt - eIH) * a;
            eQH += (mq * mt - eQH) * a;
            eII += (0.5 * (mi * mi + mq * mq) - eII) * a;
            eHH += (mt * mt - eHH) * a;
            eYH += (my * mt - eYH) * a;
            eYY += (my * my - eYY) * a;
        }
        if (!stereo) { sub[1] = sub[0]; top[1] = top[0]; dry[1] = dry[0]; }

        // detectors (mean square of the two channels)
        const double pS = 0.5 * (sub[0] * sub[0] + sub[1] * sub[1]);
        const double pT = 0.5 * (top[0] * top[0] + top[1] * top[1]);
        powSub = pS + (powSub - pS) * subDetC;
        powTop = pT + (powTop - pT) * topDetC;

        const double subInMono = 0.5 * (sub[0] + sub[1]), topInMono = 0.5 * (top[0] + top[1]);
        {
            const double t = detHp2.process(detHp1.process(topInMono));
            followPow = t * t + (followPow - t * t) * topDetC;
            cohPowTop = t * t + (cohPowTop - t * t) * cohC;
            cohPowSub = subInMono * subInMono + (cohPowSub - subInMono * subInMono) * cohC;
        }

        // band gains
        for (int c = 0; c < 2; ++c) { sub[c] *= gSub; top[c] *= gTop; }

        // stereo: mono sub, and the top's width fading in above the crossover
        if (cur.monoSub) { const double m = 0.5 * (sub[0] + sub[1]); sub[0] = sub[1] = m; }
        if (stereo && cur.taperOct > 0.01f) {
            const double m = 0.5 * (top[0] + top[1]);
            const double s = taperHp.process(0.5 * (top[0] - top[1]));
            top[0] = m + s; top[1] = m - s;
        }

        const double subMono = 0.5 * (sub[0] + sub[1]), topMono = 0.5 * (top[0] + top[1]);
        double wet[2];
        if (cur.listen == Listen::Sub) {
            wet[0] = sub[0]; wet[1] = sub[1];
        } else if (cur.listen == Listen::Top) {
            wet[0] = top[0]; wet[1] = top[1];
        } else {
            // bridge: 2nd and 3rd harmonics of the sub, kept to the gap above the crossover
            double bridge = 0.0;
            {
                const double ax = std::abs(subMono);
                bridgePeak = ax > bridgePeak ? ax : bridgePeak * peakRel;
                const double xn = clampd(subMono / (bridgePeak + 1e-9), -1.0, 1.0);
                const double h = 0.6 * (2.0 * xn * xn - 1.0) + 0.4 * (4.0 * xn * xn * xn - 3.0 * xn);
                const double f = bridgeLp.process(bridgeHp2.process(bridgeHp.process(h * bridgePeak)));
                bridge = f * 0.7 * sBridge;
            }
            const double drive = 2.0 * sBridge;
            for (int c = 0; c < 2; ++c) {
                double y = sub[c] + top[c] + bridge;
                if (drive > 0.02) y = std::tanh(drive * y) / drive; // light saturation of the sum (unity for small signals)
                wet[c] = y;
            }
            // glue: detector on the sum, sub mostly ignored (high-passed below the crossover)
            double pg = 0.0;
            for (int c = 0; c < numCh; ++c) { const double v = glueScHp2[c].process(glueScHp[c].process(wet[c])); pg += v * v; }
            pg /= numCh;
            gluePow = pg + (gluePow - pg) * glueDetC;
            wet[0] *= gGlue; wet[1] *= gGlue;
        }

        const double mixNow = cur.listen == Listen::Both ? sMix : 1.0;
        double out[2];
        for (int c = 0; c < 2; ++c) out[c] = dry[c] + (wet[c] - dry[c]) * mixNow;

        // auto gain: keep the long-term level where it came in
        if (cur.listen == Listen::Both) {
            const double pIn = 0.5 * (dry[0] * dry[0] + dry[1] * dry[1]);
            const double pOut = 0.5 * (out[0] * out[0] + out[1] * out[1]);
            agIn = pIn + (agIn - pIn) * agC;
            agOut = pOut + (agOut - pOut) * agC;
            double t = 1.0;
            if (cur.autoGain && agIn > 1e-8 && agOut > 1e-12) t = clampd(std::sqrt(agIn / agOut), 0.25, 4.0);
            else if (cur.autoGain) t = agGain; // silence: hold
            agGain = t + (agGain - t) * agSmooth;
        }
        const double g = sOut * (cur.listen == Listen::Both ? agGain : 1.0);
        main[0][i] = (float) (out[0] * g);
        if (stereo) main[1][i] = (float) (out[1] * g);
        {   // copies for the editor's spectrum (after the output is written; read-only for the UI)
            const auto k = (size_t) ((tapPos + i) & BandTap::kMask);
            tap.sub[k] = (float) subMono;
            tap.top[k] = (float) topMono;
            tap.out[k] = 0.5f * (main[0][i] + main[stereo ? 1 : 0][i]);
        }

        // cohesion: the bands' level contours every 5 ms (output = input + the gain applied)
        if (++cohCount >= cohStride) {
            const double si = powDb(cohPowSub), ti = powDb(cohPowTop);
            pushCohesion(si, ti, si + gainToDb(gSub), ti + gainToDb(gTop));
            cohCount = 0;
        }

        // scope column
        if (accN == 0) {
            acc.subMin = acc.subMax = (float) subMono; acc.topMin = acc.topMax = (float) topMono;
            acc.subInMin = acc.subInMax = (float) subInMono; acc.topInMin = acc.topInMax = (float) topInMono;
        } else {
            acc.subMin = std::min(acc.subMin, (float) subMono); acc.subMax = std::max(acc.subMax, (float) subMono);
            acc.topMin = std::min(acc.topMin, (float) topMono); acc.topMax = std::max(acc.topMax, (float) topMono);
            acc.subInMin = std::min(acc.subInMin, (float) subInMono); acc.subInMax = std::max(acc.subInMax, (float) subInMono);
            acc.topInMin = std::min(acc.topInMin, (float) topInMono); acc.topInMax = std::max(acc.topInMax, (float) topInMono);
        }
        if (++accN >= kScopeStride) {
            acc.subGainDb = (float) gainToDb(gSub);
            acc.topGainDb = (float) gainToDb(gTop);
            acc.glueDb = (float) gainToDb(gGlue);
            const int w = scopeWrite.load(std::memory_order_relaxed), next = (w + 1) % kScopeCapacity;
            if (next != scopeRead.load(std::memory_order_acquire)) {
                scope[(size_t) w] = acc;
                scopeWrite.store(next, std::memory_order_release);
            } else {
                scopeOverflow.store(true, std::memory_order_relaxed); // nobody reading
            }
            accN = 0;
        }
    }

    tap.written.store(tapPos + n, std::memory_order_release);

    // meters
    meters.autoGainDb.store((float) gainToDb(agGain), std::memory_order_relaxed);
    if (cur.layers) {
        const bool signal = haveSide && sideEnv > 1e-8;
        sideQuietSeconds = signal ? 0.0 : sideQuietSeconds + n / fs;
        meters.sidechainSignal.store(signal, std::memory_order_relaxed);
        const double norm = std::sqrt(std::max(1e-30, eII * eHH));
        const double mag = std::sqrt(eIH * eIH + eQH * eQH);
        meters.alignConfidence.store((float) clampd(mag / norm, 0.0, 1.0), std::memory_order_relaxed);
        meters.suggestedAlign.store((float) (std::atan2(eQH, eIH) * 180.0 / kPi), std::memory_order_relaxed);
        const double ny = std::sqrt(std::max(1e-30, eYY * eHH));
        meters.phase.store(eII > 1e-12 && eHH > 1e-12 ? (float) clampd(eYH / ny, -1.0, 1.0) : 0.0f, std::memory_order_relaxed);
    } else {
        meters.sidechainSignal.store(false, std::memory_order_relaxed);
    }
}

int Engine::popScope(ScopeFrame* out, int maxFrames) {
    int r = scopeRead.load(std::memory_order_relaxed), count = 0;
    const int w = scopeWrite.load(std::memory_order_acquire);
    // It filled up while nobody read it (the editor was closed): those frames are from back then,
    // not now, so drop them rather than draw old audio.
    if (scopeOverflow.exchange(false, std::memory_order_relaxed)) {
        scopeRead.store(w, std::memory_order_release);
        return 0;
    }
    while (r != w && count < maxFrames) {
        out[count++] = scope[(size_t) r];
        r = (r + 1) % kScopeCapacity;
    }
    scopeRead.store(r, std::memory_order_release);
    return count;
}

} // namespace fuzion
