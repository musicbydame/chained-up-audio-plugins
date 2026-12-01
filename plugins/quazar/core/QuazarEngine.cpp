#include "QuazarEngine.h"

#include <algorithm>
#include <cmath>

namespace quazar {

namespace {
constexpr double kTwoPi = 6.283185307179586;
constexpr int kChunk = 64; // the tracker's estimate is refreshed between chunks

float dbToGain(float db) { return std::pow(10.0f, db / 20.0f); }
float coefMs(double ms, double fs) { return ms <= 0.0 ? 0.0f : (float) std::exp(-1.0 / (ms * 0.001 * fs)); }

float saturate(SatType t, float u) {
    switch (t) {
        case SatType::Warm: return std::tanh(u);
        case SatType::Tube: return u >= 0.0f ? std::tanh(u) : std::tanh(0.6f * u) / 0.6f * (1.0f / (1.0f + 0.25f * std::abs(u))); // asymmetric
        case SatType::Fuzz: { const float v = 2.5f * u; return (v >= 0 ? 1.0f : -1.0f) * (1.0f - std::exp(-std::abs(v))); }
    }
    return u;
}

void rangeHz(Range r, float& lo, float& hi, float& envHz) {
    switch (r) {
        case Range::Low: lo = 25.0f; hi = 250.0f; envHz = 300.0f; break;
        case Range::Mid: lo = 35.0f; hi = 500.0f; envHz = 600.0f; break;
        case Range::Wide: lo = 50.0f; hi = 1000.0f; envHz = 1200.0f; break;
    }
}
} // namespace

void Engine::prepare(double sampleRate, int numChannels) {
    fs = sampleRate;
    numCh = std::clamp(numChannels, 1, 2);
    pitch.prepare(sampleRate);
    lineLen = (int) std::ceil(kMaxLookaheadMs * 0.001 * fs) + 2;
    for (auto& l : line) l.assign((size_t) lineLen, 0.0f);
    mono.assign(kChunk, 0.0f);
    int ring = 1;
    while (ring < (int) (fs / 20.0) + 2) ring <<= 1; // one period of the lowest note (25 Hz) and some
    sqCum.assign((size_t) ring, 0.0);
    sqMask = ring - 1;
    setParams(p);
    reset();
}

void Engine::reset() {
    pitch.reset();
    for (auto& l : line) std::fill(l.begin(), l.end(), 0.0f);
    writePos = 0;
    logHz = std::log2(55.0);
    phase0 = phaseSub = 0.0;
    gate = env = 0.0f;
    std::fill(sqCum.begin(), sqCum.end(), 0.0);
    cum = 0.0;
    sqPos = 0;
    level = 0.0f;
    bpIc1 = bpIc2 = lockErr = 0.0;
    for (auto& b : envLp) b.reset();
    for (auto* arr : { root, eqLow, eqMid, eqHigh, monoHp })
        for (int c = 0; c < 2; ++c) arr[c].reset();
    for (auto& lc : lowCut) for (auto& b : lc) b.reset();
    svf = {};
    dcX[0] = dcX[1] = dcY[0] = dcY[1] = 0.0;
    compEnv = 0.0f;
    agIn = agOut = 0.0;
    agGain = 1.0f;
    mixSmooth = p.mix;
    outSmooth = dbToGain(p.outputDb);
    lastFilterHz = -1.0f;
    filterCountdown = 0;
    counter = 0;
    heldOn = false;
    heldLog = std::log2(55.0);
    track = {};
}

void Engine::setParams(const Params& np) {
    const bool rangeChanged = np.range != p.range || lastFilterHz < 0.0f;
    p = np;
    delay = std::clamp((int) std::lround(std::min(p.lookaheadMs, kMaxLookaheadMs) * 0.001 * fs), 0, lineLen - 2);
    float lo, hi, envHz;
    rangeHz(p.range, lo, hi, envHz);
    pitch.setRange(lo, hi);
    pitch.setThreshold(0.06f + 0.30f * std::clamp(p.sensitivity, 0.0f, 1.0f));
    if (rangeChanged) {
        envLp[0].setLowpass(fs, envHz, 0.5411961);
        envLp[1].setLowpass(fs, envHz, 1.3065630);
    }
    // static filters (cheap enough to set every block)
    for (int c = 0; c < 2; ++c) {
        Biquad t;
        t.setLowShelf(fs, 100.0, p.eqLowDb); eqLow[c].copyCoefficients(t);
        t.setPeak(fs, 700.0, 0.8, p.eqMidDb); eqMid[c].copyCoefficients(t);
        t.setHighShelf(fs, 4000.0, p.eqHighDb); eqHigh[c].copyCoefficients(t);
        if (p.lowCutHz > 0.0f) {
            t.setHighpass(fs, p.lowCutHz, 0.5411961); lowCut[c][0].copyCoefficients(t);
            t.setHighpass(fs, p.lowCutHz, 1.3065630); lowCut[c][1].copyCoefficients(t);
        }
        if (p.monoBelowHz > 0.0f) { t.setHighpass(fs, p.monoBelowHz, 0.7071068); monoHp[c].copyCoefficients(t); }
    }
}

void Engine::updateFilters(bool force) {
    const float hz = (float) std::exp2(logHz);
    if (!force && std::abs(hz - lastFilterHz) < lastFilterHz * 0.002f && filterCountdown > 0) return;
    lastFilterHz = hz;
    filterCountdown = 32;
    {   // phase-lock band pass at the note (k = 1/Q, Q 1.5)
        const double g = std::tan(3.141592653589793 * std::min((double) hz, fs * 0.45) / fs), k = 1.0 / 1.5;
        bpA1 = 1.0 / (1.0 + g * (g + k)); bpA2 = g * bpA1; bpA3 = g * bpA2;
    }
    if (p.rootOn) {
        const double q = 8.0 * std::pow(0.0625, (double) std::clamp(p.rootWidth, 0.0f, 1.0f));
        rootTarget.setPeak(fs, hz, q, p.rootDb * gate);
        for (auto& r : root) r.copyCoefficients(rootTarget);
    }
}

void Engine::process(float* const* ch, int nc, int n, float* dryTap, float* addTap) {
    nc = std::min(nc, numCh);
    const float glideC = coefMs(p.glideMs, fs);
    const float gateAtt = coefMs(3.0, fs), gateRel = coefMs(40.0, fs);
    const float envAtt = coefMs(2.0, fs), envRel = coefMs(60.0, fs);
    const float smooth = coefMs(20.0, fs);
    const float subG = p.subOn ? dbToGain(p.subDb) : 0.0f;
    const float harmG = p.harmOn ? dbToGain(p.harmDb) : 0.0f;
    const float resG = p.resOn ? dbToGain(p.resDb) : 0.0f;
    const double subMul = std::exp2((double) p.subOctave);
    const float shapeK = 1.0f + 7.0f * p.subShape, shapeNorm = 1.0f / std::tanh(shapeK);
    // harmonic weights
    const float w2 = 1.0f - 0.6f * p.harmTone, w3 = 0.3f + 0.5f * p.harmTone, w4 = 0.15f + 0.45f * p.harmTone;
    const float wn = 1.0f / (w2 + w3 + w4);
    // resonance
    const double rq = std::clamp((double) p.resQ, 0.0, 1.0);
    double k = 2.0 * (1.0 - rq) * (1.0 - rq) + 0.02 * (1.0 - rq);
    const bool selfOsc = rq > 0.97;
    if (selfOsc) k = -0.004;
    const float resOutScale = (float) std::max(k, 0.06);
    // saturation
    const bool sat = p.drive > 0.0f;
    const float satG = dbToGain(p.drive * 30.0f);
    const float satNorm = 0.25f / std::max(1e-6f, saturate(p.satType, satG * 0.25f));
    const double dcR = std::exp(-kTwoPi * 8.0 / fs);
    // compressor
    const bool comp = p.comp > 0.0f;
    const float thr = -6.0f - 24.0f * p.comp, ratio = 2.0f + 4.0f * p.comp;
    const float makeup = dbToGain(-thr * (1.0f - 1.0f / ratio) * 0.35f);
    const float cAtt = coefMs(5.0, fs), cRel = coefMs(120.0, fs);
    const bool eqL = std::abs(p.eqLowDb) > 0.01f, eqM = std::abs(p.eqMidDb) > 0.01f, eqH = std::abs(p.eqHighDb) > 0.01f;
    const float mixT = std::clamp(p.mix, 0.0f, 1.0f), outT = dbToGain(p.outputDb);
    const float agC = coefMs(1500.0, fs), agSmooth = coefMs(200.0, fs);
    const float noteVel = p.midiMode ? midiVel : 1.0f;
    const bool anyLayer = subG > 0.0f || harmG > 0.0f || resG > 0.0f || p.rootOn;
    const bool oscs = subG > 0.0f || harmG > 0.0f;
    const double fundPerSub = std::exp2(-(double) p.subOctave); // sub phase -> fundamental-rate phase
    // phase lock: error smoothed at ~15 Hz, steering with a ~20 ms time constant
    const double lockA = 1.0 - std::exp(-kTwoPi * 15.0 / fs), lockK = 1.0 / (3.141592653589793 * 0.02 * fs);
    const float levelC = coefMs(3.0, fs);

    for (int done = 0; done < n;) {
        // chunks end at whole multiples of kChunk samples since reset, so the output doesn't
        // depend on the host's block size
        const int m = std::min(kChunk - (int) (counter % kChunk), n - done);
        for (int i = 0; i < m; ++i) {
            float s = 0.0f;
            for (int c = 0; c < nc; ++c) s += ch[c][done + i];
            mono[(size_t) i] = s / (float) nc;
        }
        // The tracker's verdict is taken once per whole chunk, from the audio before it, so the
        // result is the same however the host splits its blocks.
        if (counter % kChunk == 0) {
            const auto& est = pitch.estimate();
            heldOn = est.voiced && est.hz > 0.0f;
            if (est.hz > 0.0f) heldLog = std::log2((double) std::max(est.hz, 10.0f));
        }
        pitch.push(mono.data(), m);
        bool on = heldOn;
        double targetLog = heldLog;
        if (p.midiMode) { // MIDI notes arrive between calls, at their own sample positions
            on = midiHz > 0.0f;
            if (on) targetLog = std::log2((double) std::max(midiHz, 10.0f));
        }
        if (on && gate < 0.05f) logHz = targetLog; // a new note after a gap: start on it, don't glide in

        for (int i = 0; i < m; ++i) {
            const int idx = done + i;
            // envelopes and pitch
            const float lowBand = envLp[1].process(envLp[0].process(mono[(size_t) i]));
            const float a = std::abs(lowBand);
            env = a > env ? envAtt * env + (1 - envAtt) * a : envRel * env + (1 - envRel) * a;
            {   // ripple-free level: RMS over one period of the note (30 ms when there's no note)
                cum += (double) lowBand * lowBand;
                sqCum[(size_t) (sqPos & sqMask)] = cum;
                const double period = std::exp2(-logHz) * fs;
                const int N = std::clamp((int) std::lround(on ? period : 0.03 * fs), 16, sqMask);
                const double ms = std::max(0.0, (cum - sqCum[(size_t) ((sqPos - N) & sqMask)]) / N);
                ++sqPos;
                const float lv = (float) std::sqrt(2.0 * ms); // a sine's peak
                level = levelC * level + (1 - levelC) * lv;
            }
            const float gt = on ? 1.0f : 0.0f;
            gate = gt > gate ? gateAtt * gate + (1 - gateAtt) * gt : gateRel * gate + (1 - gateRel) * gt;
            logHz = glideC * logHz + (1 - glideC) * targetLog;
            if (--filterCountdown <= 0) updateFilters(false);
            const double hz = std::exp2(logHz);

            // the delayed dry signal
            const int readPos = (writePos - delay + lineLen) % lineLen;
            float dry[2] = { 0, 0 };
            for (int c = 0; c < nc; ++c) {
                line[(size_t) c][(size_t) writePos] = ch[c][idx];
                dry[c] = line[(size_t) c][(size_t) readPos];
            }
            writePos = (writePos + 1) % lineLen;
            const float dryMid = nc > 1 ? 0.5f * (dry[0] + dry[1]) : dry[0];

            // generated layers (mono)
            float add = 0.0f;
            const float lvl = level * gate * noteVel;
            if (oscs) {
                phaseSub += hz * subMul / fs;
                // phase lock to the bass's fundamental (audio mode, while there is one to follow)
                const double v3 = dryMid - bpIc2;
                const double v1 = bpA1 * bpIc1 + bpA2 * v3, v2 = bpIc2 + bpA2 * bpIc1 + bpA3 * v3;
                bpIc1 = 2 * v1 - bpIc1;
                bpIc2 = 2 * v2 - bpIc2;
                const double bs = v1 / 1.5, bc = -v2 / 1.5; // ~ sin and cos of the fundamental's phase
                const double fundAmp = std::sqrt(bs * bs + bc * bc);
                if (!p.midiMode && gate > 0.5f && fundAmp > 0.1 * level && fundAmp > 1e-5) {
                    double e = std::atan2(bs, bc) / kTwoPi - phaseSub * fundPerSub;
                    e -= std::floor(e + 0.5); // wrap to -0.5..0.5 cycles
                    lockErr += lockA * (e - lockErr);
                    phaseSub += std::clamp(lockK * lockErr, -0.02 * hz / fs, 0.02 * hz / fs) * subMul;
                } else {
                    lockErr *= 1.0 - lockA;
                }
                phaseSub -= std::floor(phaseSub);
            }
            if (subG > 0.0f) {
                float sv = (float) std::sin(kTwoPi * phaseSub);
                if (p.subShape > 0.0f) sv = std::tanh(shapeK * sv) * shapeNorm;
                add += sv * lvl * subG;
            }
            if (harmG > 0.0f) {
                phase0 = phaseSub * fundPerSub; // the same locked phase, at the note's own rate
                phase0 -= std::floor(phase0);
                const float c1 = (float) std::cos(kTwoPi * phase0), c2 = c1 * c1;
                const float h = w2 * (2 * c2 - 1) + w3 * (4 * c2 * c1 - 3 * c1) + w4 * (8 * c2 * c2 - 8 * c2 + 1);
                add += h * wn * lvl * harmG;
            }
            if (resG > 0.0f) {
                const double fr = std::clamp(hz * std::exp2(p.resTune / 12.0), 20.0, fs * 0.45);
                const double g = std::tan(3.141592653589793 * fr / fs);
                const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;
                const double x = dryMid + (selfOsc ? 1e-5 * ((double) (((unsigned) (counter + i) * 1103515245u + 12345u) & 0xffff) / 32768.0 - 1.0) : 0.0);
                const double v3 = x - svf.ic2;
                const double v1 = a1 * svf.ic1 + a2 * v3, v2 = svf.ic2 + a2 * svf.ic1 + a3 * v3;
                svf.ic1 = 2 * v1 - svf.ic1;
                svf.ic2 = 2 * v2 - svf.ic2;
                if (selfOsc) { svf.ic1 = 3.0 * std::tanh(svf.ic1 / 3.0); svf.ic2 = 3.0 * std::tanh(svf.ic2 / 3.0); }
                add += (float) v1 * resOutScale * resG * gate * noteVel;
            }

            float y[2] = { 0, 0 };
            float rootDelta = 0.0f; // what the root boost adds (mid)
            for (int c = 0; c < nc; ++c) {
                float v = dry[c];
                if (p.rootOn) { v = root[c].process(v); rootDelta += (v - dry[c]) / (float) nc; }
                v += add;
                if (sat) {
                    v = saturate(p.satType, v * satG) * satNorm;
                    // DC blocker (the asymmetric curves leave an offset)
                    const double o = v - dcX[c] + dcR * dcY[c];
                    dcX[c] = v; dcY[c] = o;
                    v = (float) o;
                }
                y[c] = v;
            }
            if (comp) {
                const float det = std::max(std::abs(y[0]), nc > 1 ? std::abs(y[1]) : 0.0f);
                compEnv = det > compEnv ? cAtt * compEnv + (1 - cAtt) * det : cRel * compEnv + (1 - cRel) * det;
                const float lv = 20.0f * std::log10(compEnv + 1e-9f), over = lv - thr;
                float grDb = 0.0f;
                if (over > 3.0f) grDb = over * (1.0f - 1.0f / ratio);
                else if (over > -3.0f) grDb = (over + 3.0f) * (over + 3.0f) / 12.0f * (1.0f - 1.0f / ratio); // soft knee
                const float gg = dbToGain(-grDb) * makeup;
                for (int c = 0; c < nc; ++c) y[c] *= gg;
            }
            for (int c = 0; c < nc; ++c) {
                if (eqL) y[c] = eqLow[c].process(y[c]);
                if (eqM) y[c] = eqMid[c].process(y[c]);
                if (eqH) y[c] = eqHigh[c].process(y[c]);
                if (p.lowCutHz > 0.0f) y[c] = lowCut[c][1].process(lowCut[c][0].process(y[c]));
            }
            if (p.monoBelowHz > 0.0f && nc > 1) {
                const float mid = 0.5f * (y[0] + y[1]);
                const float side = monoHp[1].process(monoHp[0].process(0.5f * (y[0] - y[1])));
                y[0] = mid + side;
                y[1] = mid - side;
            }

            // mix, output, auto gain
            mixSmooth = smooth * mixSmooth + (1 - smooth) * mixT;
            outSmooth = smooth * outSmooth + (1 - smooth) * outT;
            float msIn = 0.0f, msOut = 0.0f;
            for (int c = 0; c < nc; ++c) {
                const float wet = mixSmooth >= 1.0f ? y[c] : dry[c] + (y[c] - dry[c]) * mixSmooth;
                y[c] = wet * outSmooth;
                msIn += dry[c] * dry[c];
                msOut += y[c] * y[c];
            }
            if (p.autoGain && anyLayer) {
                agIn = agC * agIn + (1 - agC) * msIn;
                agOut = agC * agOut + (1 - agC) * msOut;
                float target = 1.0f;
                if (agIn > 1e-8 && agOut > 1e-12) target = std::clamp((float) std::sqrt(agIn / agOut), 0.125f, 8.0f) * outT;
                agGain = agSmooth * agGain + (1 - agSmooth) * target;
                for (int c = 0; c < nc; ++c) y[c] *= agGain;
            } else {
                agGain = 1.0f;
            }
            for (int c = 0; c < nc; ++c) ch[c][idx] = y[c];
            if (dryTap) dryTap[idx] = dryMid;
            if (addTap) addTap[idx] = add + rootDelta; // the layers QUAZAR generates, before the output stages
        }
        done += m;
        counter += m;
    }

    track.hz = (float) std::exp2(logHz);
    track.confidence = pitch.estimate().confidence;
    track.voiced = gate > 0.5f;
    track.level = level;
    track.autoGainDb = 20.0f * std::log10(std::max(agGain, 1e-6f));
}

} // namespace quazar
