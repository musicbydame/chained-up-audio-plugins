#include "RiserRender.h"

#include <algorithm>
#include <cmath>

namespace implozion {

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void set(bool highpass, double fs, double hz) {
        const double w = 2.0 * kPi * std::clamp(hz, 5.0, 0.45 * fs) / fs, c = std::cos(w), alpha = std::sin(w) / (2.0 * 0.70710678118654752);
        const double a0 = 1.0 + alpha;
        if (highpass) { b0 = (1.0 + c) * 0.5 / a0; b1 = -(1.0 + c) / a0; }
        else { b0 = (1.0 - c) * 0.5 / a0; b1 = (1.0 - c) / a0; }
        b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - alpha) / a0;
    }
    void reset() { z1 = z2 = 0; }
    inline double run(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// 24 dB/oct Linkwitz-Riley: two Butterworth sections
struct Lr4 {
    Biquad a, b;
    void set(bool highpass, double fs, double hz) { a.set(highpass, fs, hz); b = a; a.reset(); b.reset(); }
    inline double run(double x) { return b.run(a.run(x)); }
};

struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed ? seed : 1u) {}
    inline float next() { // -1..1
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) ((double) s / 2147483648.0 - 1.0);
    }
};

// what each space does on top of the knobs
struct SpaceShape { float decayMul, lowFactor, toneOffset, early, smoothMs, shimmer, bright; };
constexpr SpaceShape kSpaces[(int) Space::Count] = {
    { 1.00f, 1.15f,  0.00f, 0.60f, 8.0f,  0.00f,  0.00f }, // Hall
    { 0.80f, 0.90f,  0.30f, 0.00f, 2.0f,  0.00f,  0.20f }, // Plate
    { 1.60f, 1.25f, -0.20f, 0.80f, 15.0f, 0.00f,  0.00f }, // Cathedral
    { 0.35f, 1.00f,  0.00f, 1.00f, 3.0f,  0.00f,  0.00f }, // Room
    { 1.10f, 1.20f, -0.65f, 0.40f, 10.0f, 0.00f, -0.30f }, // Dark
    { 1.20f, 1.00f,  0.20f, 0.30f, 10.0f, 0.55f,  0.10f }, // Shimmer
    { 1.10f, 0.85f,  0.45f, 0.00f, 5.0f,  0.00f,  0.35f }, // Air
};

const SpaceShape& shapeOf(Space s) { return kSpaces[std::clamp((int) s, 0, (int) Space::Count - 1)]; }

int nextPow2(int n) { int p = 16; while (p < n) p <<= 1; return p; }

double rms(const float* x, int a, int b) {
    double s = 0;
    for (int i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt(s / std::max(1, b - a));
}

} // namespace

float effectiveDecay(const RenderParams& p) { return std::clamp(p.decaySec * shapeOf(p.space).decayMul, 0.15f, 25.0f); }

void RiserRenderer::synthesiseIr(const RenderParams& p, double fs, int len, std::vector<float>& left, std::vector<float>& right, uint32_t seed) {
    const auto& sh = shapeOf(p.space);
    const double T = effectiveDecay(p);
    const double tone = std::clamp((double) p.tone + sh.toneOffset, -1.0, 1.0);
    const double hf = tone < 0.0 ? std::max(0.15, 1.0 + 0.8 * tone) : 1.0 + 0.25 * tone;
    const double factor[6] = { sh.lowFactor, 0.5 * (sh.lowFactor + 1.0), 1.0, std::sqrt(hf), hf, hf * 0.75 };
    const double bright = 0.5 * tone + sh.bright;
    double gain[6];
    for (int b = 0; b < 6; ++b) gain[b] = std::pow(10.0, (b >= 2 ? (b - 2) * 3.0 * bright : 0.0) / 20.0);
    const double edges[5] = { 180.0, 700.0, 2200.0, 5500.0, 11000.0 };
    const double tauSmooth = 0.001 * sh.smoothMs; // a few ms: the tail starts at full level

    len = std::max(1, len);
    std::vector<float>* outs[2] = { &left, &right };
    std::vector<float> rest((size_t) len), band((size_t) len);
    for (int c = 0; c < 2; ++c) {
        auto& out = *outs[c];
        out.assign((size_t) len, 0.0f);
        Rng rng(seed + 7919u * (uint32_t) (c + 1));
        for (int i = 0; i < len; ++i) rest[(size_t) i] = rng.next();
        // split the noise into six bands, each fading at its own rate
        for (int b = 0; b < 6; ++b) {
            if (b < 5 && edges[b] < 0.45 * fs) {
                Lr4 lp, hp;
                lp.set(false, fs, edges[b]);
                hp.set(true, fs, edges[b]);
                for (int i = 0; i < len; ++i) {
                    const double x = rest[(size_t) i];
                    band[(size_t) i] = (float) lp.run(x);
                    rest[(size_t) i] = (float) hp.run(x);
                }
            } else {
                std::copy(rest.begin(), rest.end(), band.begin());
                std::fill(rest.begin(), rest.end(), 0.0f);
            }
            const double step = std::exp(-6.907755 / (T * factor[b] * fs));
            double env = gain[b];
            for (int i = 0; i < len; ++i) {
                out[(size_t) i] += (float) (band[(size_t) i] * env);
                env *= step;
            }
            if (b >= 4 && !(edges[std::min(b, 4)] < 0.45 * fs)) break;
        }
        // a few ms of smoothing at the start (no click), then full level
        for (int i = 0; i < len; ++i) out[(size_t) i] *= (float) (1.0 - std::exp(-(double) i / (tauSmooth * fs)));
        // early reflections: a few sparse taps, a little different left and right
        if (sh.early > 0.0f) {
            const int early = std::min(len, (int) (0.1 * fs));
            const double diffuse = std::max(rms(out.data(), 0, early), 0.5 * rms(out.data(), 0, std::min(len, (int) (0.25 * T * fs))));
            const double scale = std::clamp(0.6 + T / 6.0, 0.6, 1.6);
            Rng er(seed * 31u + 17u + (uint32_t) c);
            for (int k = 0; k < 10; ++k) {
                const double ms = (4.0 + 75.0 * std::pow((k + 1) / 10.0, 1.4)) * scale + 3.0 * er.next();
                const int at = (int) (ms * 0.001 * fs);
                if (at <= 0 || at >= len) continue;
                const double g = sh.early * 0.5 * std::pow(0.82, k) * (er.next() >= 0.0f ? 1.0 : -1.0);
                out[(size_t) at] += (float) (g * 8.0 * diffuse);
            }
        }
        // unit energy
        double e = 0;
        for (float v : out) e += (double) v * v;
        const float norm = e > 0 ? (float) (1.0 / std::sqrt(e)) : 0.0f;
        for (auto& v : out) v *= norm;
    }
}

void RiserRenderer::render(const float* const* source, int srcCh, int srcLen, int preroll, double fs, int riserLen, const RenderParams& p,
                           Riser& out) {
    riserLen = std::max(16, riserLen);
    srcLen = std::max(1, srcLen);
    preroll = std::clamp(preroll, 0, srcLen - 1);
    srcCh = std::clamp(srcCh, 1, 2);
    for (auto& c : out.ch) c.assign((size_t) riserLen, 0.0f);

    // the hit, mono, and how loud it is (what you hear, before any filtering)
    std::vector<float> src((size_t) srcLen);
    for (int i = 0; i < srcLen; ++i) src[(size_t) i] = srcCh > 1 ? 0.5f * (source[0][i] + source[1][i]) : source[0][i];
    const double hitRms = rms(src.data(), preroll, srcLen);
    if (hitRms < 1e-7) return;

    // low cut on what feeds the reverb (keeps the riser out of the sub)
    {
        Lr4 hp;
        hp.set(true, fs, std::max(20.0f, p.lowCutHz));
        for (auto& v : src) v = (float) hp.run(v);
    }
    // shimmer: an octave up of the hit feeds the same reverb
    const auto& sh = shapeOf(p.space);
    if (sh.shimmer > 0.0f) {
        Lr4 lp;
        lp.set(false, fs, 0.22 * fs);
        std::vector<float> filtered((size_t) srcLen);
        for (int i = 0; i < srcLen; ++i) filtered[(size_t) i] = (float) lp.run(src[(size_t) i]);
        for (int i = 0; 2 * i < srcLen; ++i) src[(size_t) i] += sh.shimmer * filtered[(size_t) (2 * i)];
    }

    // The classic reverse reverb (reverse the clip, add reverb, reverse the result): the hit is
    // convolved with the IR played backwards, so every moment of the hit gets a tail that swells
    // up to it. Before the onset that is a riser that keeps building right into the hit.
    // Done as rev(rev(hit) * IR): with H hit samples (from the onset), the riser sample for time
    // t before the onset (t = 1..riserLen) is w[H - 1 + t] of w = rev(hit) * IR.
    const int H = std::max(1, srcLen - preroll);
    const int irLen = H + riserLen;
    const int N = nextPow2(H + irLen);
    if (N > fftMax) {
        fft.prepare(N);
        fftMax = N;
        cached = {};
    }
    fft.setSize(N);
    const int K = N / 2 + 1;
    std::vector<float> work((size_t) N, 0.0f), re((size_t) K), im((size_t) K);
    IrKey key;
    key.space = (int) p.space; key.len = irLen; key.fftSize = N;
    key.decay = p.decaySec; key.tone = p.tone; key.fs = fs;
    if (!(key == cached)) {
        std::vector<float> irL, irR;
        synthesiseIr(p, fs, irLen, irL, irR);
        const std::vector<float>* irs[2] = { &irL, &irR };
        for (int c = 0; c < 2; ++c) {
            std::fill(work.begin(), work.begin() + N, 0.0f);
            std::copy(irs[c]->begin(), irs[c]->end(), work.begin());
            irRe[c].assign((size_t) K, 0.0f);
            irIm[c].assign((size_t) K, 0.0f);
            fft.forward(work.data(), irRe[c].data(), irIm[c].data());
        }
        cached = key;
    }
    std::fill(work.begin(), work.begin() + N, 0.0f);
    for (int i = 0; i < H; ++i) work[(size_t) i] = src[(size_t) (preroll + H - 1 - i)]; // the hit, backwards
    fft.forward(work.data(), re.data(), im.data());
    // riser sample j is t = riserLen - j before the onset: each channel's wet signal goes straight
    // into the riser (through `work`, no full-length copy per channel)
    std::vector<float> yr((size_t) K), yi((size_t) K);
    for (int c = 0; c < 2; ++c) {
        for (int k = 0; k < K; ++k) {
            yr[(size_t) k] = re[(size_t) k] * irRe[c][(size_t) k] - im[(size_t) k] * irIm[c][(size_t) k];
            yi[(size_t) k] = re[(size_t) k] * irIm[c][(size_t) k] + im[(size_t) k] * irRe[c][(size_t) k];
        }
        fft.inverse(yr.data(), yi.data(), work.data());
        for (int j = 0; j < riserLen; ++j) out.ch[c][(size_t) j] = work[(size_t) (H - 1 + (riserLen - j))];
    }
    // width as mid/side
    const float w = std::clamp(p.width, 0.0f, 1.0f);
    for (int j = 0; j < riserLen; ++j) {
        const float l = out.ch[0][(size_t) j], r = out.ch[1][(size_t) j];
        const float m = 0.5f * (l + r), sd = 0.5f * (l - r) * w;
        out.ch[0][(size_t) j] = m + sd;
        out.ch[1][(size_t) j] = m - sd;
    }

    // tension: hold the swell back toward the end
    if (p.tension > 0.001f) {
        const double k = 4.0 * std::clamp((double) p.tension, 0.0, 1.0);
        for (int j = 0; j < riserLen; ++j) {
            const float g = (float) std::pow((double) (j + 1) / riserLen, k);
            out.ch[0][(size_t) j] *= g;
            out.ch[1][(size_t) j] *= g;
        }
    }
    // sweep: a low pass that opens across the riser, from ~180 Hz to fully open at the hit
    if (p.sweep > 0.001f) {
        const double sw = std::clamp((double) p.sweep, 0.0, 1.0);
        for (int c = 0; c < 2; ++c) {
            Lr4 lp;
            for (int j = 0; j < riserLen; ++j) {
                if (j % 32 == 0) {
                    const double u = (double) j / riserLen;
                    const double hz = 20000.0 * std::pow(180.0 / 20000.0, (1.0 - u) * sw);
                    const auto za = lp.a, zb = lp.b;
                    lp.a.set(false, fs, hz); lp.b = lp.a;
                    lp.a.z1 = za.z1; lp.a.z2 = za.z2; lp.b.z1 = zb.z1; lp.b.z2 = zb.z2; // keep the state
                }
                out.ch[c][(size_t) j] = (float) lp.run(out.ch[c][(size_t) j]);
            }
        }
    }
    applyFx(out, p, fs);

    // fades: in over the first 10 % (min 30 ms), out over the last 1 ms
    const int fadeIn = std::min(riserLen / 2, std::max((int) (0.03 * fs), riserLen / 10));
    const int fadeOut = std::min(riserLen / 4, std::max(1, (int) (0.001 * fs)));
    for (int j = 0; j < fadeIn; ++j) {
        const float g = (float) (0.5 - 0.5 * std::cos(kPi * j / fadeIn));
        out.ch[0][(size_t) j] *= g;
        out.ch[1][(size_t) j] *= g;
    }
    for (int j = 0; j < fadeOut; ++j) {
        const float g = (float) (j + 0.5) / fadeOut;
        out.ch[0][(size_t) (riserLen - 1 - j)] *= g;
        out.ch[1][(size_t) (riserLen - 1 - j)] *= g;
    }
    // level: the last fifth of the riser (its loudest part) sits a little under the hit, so
    // every riser lands at the same place in the mix whatever the space, length or source
    const int a = riserLen - std::max(1, riserLen / 5);
    const double endRms = std::sqrt(0.5 * (std::pow(rms(out.ch[0].data(), a, riserLen), 2) + std::pow(rms(out.ch[1].data(), a, riserLen), 2)));
    if (endRms < 1e-12) return;
    const double target = hitRms * std::pow(10.0, p.levelDb / 20.0) * 0.7;
    const float g = (float) std::min(1000.0, target / endRms);
    for (auto& c : out.ch)
        for (auto& v : c) v *= g;
    // after the level is set, so the tremolo only ever dips
    applyTremolo(out, p, fs);
}

// ------------------------------------------------------------------------------------ effects

namespace {

// linear-interpolated read, 0 outside
inline float readAt(const std::vector<float>& x, double pos) {
    if (pos < 0.0) return 0.0f;
    const auto i = (size_t) pos;
    if (i + 1 >= x.size()) return i < x.size() ? x[i] : 0.0f;
    const float f = (float) (pos - (double) i);
    return x[i] + f * (x[i + 1] - x[i]);
}

void chorus(Riser& r, double fs, float amount, float depthMs = 3.0f) {
    const int n = r.length();
    const double base[3] = { 12.0, 17.0, 23.0 }, rate[3] = { 0.31, 0.47, 0.63 };
    std::vector<float> in[2] = { r.ch[0], r.ch[1] };
    for (int c = 0; c < 2; ++c)
        for (int j = 0; j < n; ++j) {
            const double t = j / fs;
            double wet = 0.0;
            for (int v = 0; v < 3; ++v) {
                const double ph = 2.0 * kPi * rate[v] * t + v * 2.1 + (c == 0 ? 0.0 : kPi * 0.5);
                const double d = (base[v] + depthMs * std::sin(ph)) * 0.001 * fs;
                wet += readAt(in[c], j - d);
            }
            r.ch[c][(size_t) j] = in[c][(size_t) j] + amount * (float) (wet / 3.0);
        }
}

} // namespace

void applyFx(Riser& r, const RenderParams& p, double fs) {
    const int n = r.length();
    const float a = std::clamp(p.fxAmount, 0.0f, 1.0f);
    if (p.fx == Fx::Off || n <= 0 || a <= 0.0f) return;
    switch (p.fx) {
        case Fx::Chorus: chorus(r, fs, 0.4f + 0.8f * a, 2.0f + 3.0f * a); break;
        case Fx::Flanger: {
            std::vector<float> in[2] = { r.ch[0], r.ch[1] };
            for (int c = 0; c < 2; ++c) {
                std::vector<float> f((size_t) n, 0.0f);
                for (int j = 0; j < n; ++j) {
                    const double t = j / fs, ph = 2.0 * kPi * 0.18 * t + (c == 0 ? 0.0 : kPi * 0.5);
                    const double d = (1.0 + 2.5 * (1.0 + std::sin(ph))) * 0.001 * fs;
                    f[(size_t) j] = in[c][(size_t) j] + (0.45f + 0.35f * a) * readAt(f, j - d);
                }
                for (int j = 0; j < n; ++j) r.ch[c][(size_t) j] = in[c][(size_t) j] * (1.0f - 0.5f * a) + 0.5f * a * f[(size_t) j];
            }
            break;
        }
        case Fx::Telephone: {
            // a small speaker: 400 Hz .. 3.2 kHz, driven, nearly mono
            for (int c = 0; c < 2; ++c) {
                Lr4 hp, lp;
                hp.set(true, fs, 400.0);
                lp.set(false, fs, 3200.0);
                double peak = 1e-9;
                for (float v : r.ch[c]) peak = std::max(peak, (double) std::abs(v));
                const double drive = 2.0 + 6.0 * a;
                for (int j = 0; j < n; ++j) {
                    const double x = r.ch[c][(size_t) j];
                    const double tel = std::tanh(drive * lp.run(hp.run(x)) / peak) * peak / std::tanh(drive);
                    r.ch[c][(size_t) j] = (float) (x * (1.0 - a) + tel * a);
                }
            }
            for (int j = 0; j < n; ++j) {
                const float m = 0.5f * (r.ch[0][(size_t) j] + r.ch[1][(size_t) j]), sd = 0.5f * (r.ch[0][(size_t) j] - r.ch[1][(size_t) j]) * (1.0f - 0.8f * a);
                r.ch[0][(size_t) j] = m + sd;
                r.ch[1][(size_t) j] = m - sd;
            }
            break;
        }
        case Fx::LoFi: {
            // fewer bits and a lower sample rate, more of both with the amount
            const double q = std::pow(2.0, 15.0 - 11.0 * a);
            const int hold = 1 + (int) std::round(15.0 * a * a * fs / 48000.0);
            double peak = 1e-9;
            for (auto& c : r.ch)
                for (float v : c) peak = std::max(peak, (double) std::abs(v));
            for (int c = 0; c < 2; ++c) {
                float held = 0.0f;
                for (int j = 0; j < n; ++j) {
                    if (j % hold == 0) held = r.ch[c][(size_t) j];
                    r.ch[c][(size_t) j] = (float) (std::round(held / peak * q) / q * peak);
                }
            }
            break;
        }
        case Fx::Underwater: {
            // a resonant low pass breathing around 500 Hz, plus a slow chorus
            for (int c = 0; c < 2; ++c) {
                Biquad lp;
                for (int j = 0; j < n; ++j) {
                    if (j % 32 == 0) {
                        const double hz = 520.0 * std::pow(2.0, 0.6 * std::sin(2.0 * kPi * 0.35 * j / fs + c * 0.8));
                        const double z1 = lp.z1, z2 = lp.z2;
                        const double w = 2.0 * kPi * hz / fs, cs = std::cos(w), al = std::sin(w) / (2.0 * 1.6), a0 = 1.0 + al;
                        lp.b0 = (1.0 - cs) * 0.5 / a0; lp.b1 = (1.0 - cs) / a0; lp.b2 = lp.b0; lp.a1 = -2.0 * cs / a0; lp.a2 = (1.0 - al) / a0;
                        lp.z1 = z1; lp.z2 = z2;
                    }
                    const double x = r.ch[c][(size_t) j];
                    r.ch[c][(size_t) j] = (float) (x * (1.0 - a) + lp.run(x) * a);
                }
            }
            chorus(r, fs, 0.5f * a, 4.0f);
            break;
        }
        case Fx::PitchRise: {
            // play the riser slower at the start, speeding up to normal at the hit: it glides up
            // (up to an octave) and still ends exactly on the hit
            for (int c = 0; c < 2; ++c) {
                const std::vector<float> in = r.ch[c];
                double pos = n - 1;
                for (int j = n - 1; j >= 0; --j) {
                    r.ch[c][(size_t) j] = readAt(in, pos);
                    const double u = (double) j / n;
                    pos -= std::pow(2.0, -a * (1.0 - u));
                }
            }
            break;
        }
        case Fx::PingPong: {
            // bounces left and right on 1/8 notes, centred on the hit
            const double period = 0.5 * 60.0 / std::max(20.0, p.bpm);
            for (int j = 0; j < n; ++j) {
                const double before = (double) (n - 1 - j) / fs;
                const double pan = std::sin(2.0 * kPi * before / period);
                r.ch[0][(size_t) j] *= (float) (1.0 - a * std::max(0.0, pan));
                r.ch[1][(size_t) j] *= (float) (1.0 - a * std::max(0.0, -pan));
            }
            break;
        }
        default: break;
    }
}

void applyTremolo(Riser& r, const RenderParams& p, double fs) {
    const int n = r.length();
    const double depth = std::clamp((double) p.tremDepth, 0.0, 1.0);
    if (depth <= 0.0 || n <= 0) return;
    const double cycleSec = std::max(0.005, p.tremBeats * 60.0 / std::max(20.0, p.bpm));
    const double accel = std::clamp((double) p.tremAccel, 0.0, 1.0);
    // walk back from the hit: the phase is 0 on the hit, so a pulse lands right on it
    double phase = 0.0;
    for (int j = n - 1; j >= 0; --j) {
        const double f = phase - std::floor(phase);
        double g = 1.0;
        switch (p.tremShape) {
            case TremShape::Smooth: g = 1.0 - depth * 0.5 * (1.0 - std::cos(2.0 * kPi * f)); break;
            case TremShape::Gate: {
                // on for the half cycle before each pulse, with soft edges (no clicks)
                const double edge = 0.06;
                double on;
                if (f < 0.5 - edge) on = 1.0;
                else if (f < 0.5) on = 0.5 + 0.5 * std::cos(kPi * (f - (0.5 - edge)) / edge);
                else if (f < 1.0 - edge) on = 0.0;
                else on = 0.5 - 0.5 * std::cos(kPi * (f - (1.0 - edge)) / edge);
                g = 1.0 - depth * (1.0 - on);
                break;
            }
            case TremShape::Ramp: g = 1.0 - depth * f; break; // swells up into each pulse
        }
        r.ch[0][(size_t) j] *= (float) g;
        r.ch[1][(size_t) j] *= (float) g;
        // accelerate: slower further back (down to a quarter of the rate at the start)
        const double u = (double) j / n;
        const double rate = std::pow(4.0, -accel * (1.0 - u)) / cycleSec;
        phase += rate / fs;
    }
}

} // namespace implozion
