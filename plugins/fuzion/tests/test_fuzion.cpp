// FUZION core tests.
#include "FuzionEngine.h"
#include "TestHarness.h"

#include <complex>
#include <vector>

using namespace fuzion;

namespace {

struct Stereo {
    std::vector<float> l, r;
    explicit Stereo(size_t n = 0) : l(n, 0.0f), r(n, 0.0f) {}
    size_t size() const { return l.size(); }
};

// Runs the engine over `main` in place (blocks of 256), with an optional sidechain.
void run(Engine& e, Stereo& main, const Stereo* side = nullptr, int block = 256) {
    for (size_t pos = 0; pos < main.size(); pos += (size_t) block) {
        const int n = (int) std::min((size_t) block, main.size() - pos);
        float* ch[2] = { main.l.data() + pos, main.r.data() + pos };
        if (side != nullptr) {
            const float* sc[2] = { side->l.data() + pos, side->r.data() + pos };
            e.process(ch, 2, sc, 2, n);
        } else {
            e.process(ch, 2, nullptr, 0, n);
        }
    }
}

double rms(const std::vector<float>& v, size_t from, size_t to) {
    double s = 0;
    for (size_t i = from; i < to; ++i) s += (double) v[i] * v[i];
    return std::sqrt(s / (double) std::max<size_t>(1, to - from));
}

double db(double g) { return 20.0 * std::log10(g + 1e-12); }

// level while the test bass's top is on minus while it is off (windows on the 8th-note grid)
double onOffDb(const std::vector<float>& v, double fs, double from, int periods) {
    const double eighth = 60.0 / 140.0 / 2.0, period = 2.0 * eighth, t0 = std::ceil(from / period) * period;
    double on = 0, off = 0;
    for (int k = 0; k < periods; ++k) {
        const double s = t0 + k * period;
        on += rms(v, (size_t) ((s + 0.03) * fs), (size_t) ((s + eighth - 0.01) * fs));
        off += rms(v, (size_t) ((s + eighth + 0.03) * fs), (size_t) ((s + period - 0.01) * fs));
    }
    return db(on / periods) - db(off / periods);
}

// a reference allpass at the crossover (what the split adds up to)
std::vector<float> allpassed(const std::vector<float>& x, double fs, double hz) {
    Biquad ap;
    ap.set(Biquad::Type::Allpass, fs, hz, 0.70710678118654752);
    std::vector<float> y(x.size());
    for (size_t i = 0; i < x.size(); ++i) y[i] = (float) ap.process(x[i]);
    return y;
}

// the test bass: a sine sub (pink) and a buzzy top whose level is chopped in 8ths
struct Bass {
    Stereo sub, top, sum;
};
Bass makeBass(double fs, double seconds, bool chopTop, double subHz = 55.0) {
    const size_t n = (size_t) (fs * seconds);
    Bass b { Stereo(n), Stereo(n), Stereo(n) };
    double ph = 0;
    const double eighth = 60.0 / 140.0 / 2.0;
    for (size_t i = 0; i < n; ++i) {
        const double t = (double) i / fs;
        ph += 2.0 * kPi * subHz / fs;
        const double s = 0.5 * std::sin(ph);
        double top = 0;
        for (int h = 2; h <= 24; ++h) top += std::sin(ph * h) / h;
        const bool on = !chopTop || std::fmod(t, 2.0 * eighth) < eighth;
        top *= 0.18 * (on ? 1.0 : 0.0);
        b.sub.l[i] = b.sub.r[i] = (float) s;
        b.top.l[i] = (float) (top * 1.0);
        b.top.r[i] = (float) (top * 0.8);
        b.sum.l[i] = (float) (s + top);
        b.sum.r[i] = (float) (s + top * 0.8);
    }
    return b;
}

} // namespace

TEST(hilbert_pair_is_90_degrees_in_the_bass) {
    for (double fs : { 44100.0, 48000.0 })
        for (double f : { 25.0, 40.0, 80.0, 160.0, 1000.0, 8000.0 }) {
            Hilbert h;
            const int n = (int) (fs * 3);
            std::complex<double> ci = 0, cq = 0;
            for (int k = 0; k < n; ++k) {
                double i, q;
                h.process(std::sin(2 * kPi * f * k / fs), i, q);
                if (k > n / 2) {
                    const auto e = std::polar(1.0, -2 * kPi * f * k / fs);
                    ci += i * e;
                    cq += q * e;
                }
            }
            const double diff = std::arg(cq / ci) * 180.0 / kPi;
            CHECK_MSG(std::abs(diff - 90.0) < 2.0, "fs %.0f f %.0f diff %.2f", fs, f, diff);
        }
}

TEST(split_bands_add_up_to_an_allpass) {
    // neutral settings: the output is the input through the crossover's allpass, nothing else
    const double fs = 48000.0;
    Engine e;
    Params p; // defaults: threshold 0, everything off
    p.autoGain = false;
    e.setParams(p);
    e.prepare(fs, 2);
    qt::Rng rng(7);
    Stereo x((size_t) fs);
    for (size_t i = 0; i < x.size(); ++i) { x.l[i] = (float) (0.3 * rng.bipolar()); x.r[i] = (float) (0.3 * rng.bipolar()); }
    const auto refL = allpassed(x.l, fs, p.xoverHz);
    Stereo y = x;
    run(e, y);
    const double err = qt::errorDb(y.l.data(), refL.data(), y.size());
    NOTE("neutral error vs allpass: %.1f dB", err);
    CHECK(err < -100.0);
}

TEST(mix_zero_is_the_dry_path) {
    const double fs = 48000.0;
    Engine e;
    Params p;
    p.thresholdDb = -30; p.ratio = 6; p.follow = 1; p.bridge = 1; p.glue = 1; p.mix = 0; p.autoGain = false;
    e.setParams(p);
    e.prepare(fs, 2);
    auto b = makeBass(fs, 1.0, true);
    const auto ref = allpassed(b.sum.l, fs, p.xoverHz);
    run(e, b.sum);
    CHECK(qt::errorDb(b.sum.l.data(), ref.data(), ref.size()) < -100.0);
}

TEST(link_makes_both_bands_move_together) {
    const double fs = 48000.0;
    auto measure = [&](float link) {
        Engine e;
        Params p;
        p.thresholdDb = -24; p.ratio = 4; p.link = link; p.focus = 0.6f; p.autoGain = false;
        e.setParams(p);
        e.prepare(fs, 2);
        auto b = makeBass(fs, 2.0, true);
        std::vector<ScopeFrame> f(Engine::kScopeCapacity);
        double worst = 0;
        for (size_t pos = 0; pos < b.sum.size(); pos += 256) {
            const int n = (int) std::min<size_t>(256, b.sum.size() - pos);
            float* ch[2] = { b.sum.l.data() + pos, b.sum.r.data() + pos };
            e.process(ch, 2, nullptr, 0, n);
            const int got = e.popScope(f.data(), (int) f.size());
            if (pos > (size_t) fs / 2)
                for (int k = 0; k < got; ++k) worst = std::max(worst, (double) std::abs(f[(size_t) k].subGainDb - f[(size_t) k].topGainDb));
        }
        return worst;
    };
    const double linked = measure(1.0f), apart = measure(0.0f);
    NOTE("largest sub/top gain difference: linked %.2f dB, independent %.2f dB", linked, apart);
    CHECK(linked < 0.05);
    CHECK(apart > 3.0);
}

TEST(follow_makes_the_sub_gap_with_the_top) {
    const double fs = 48000.0;
    auto gapDepth = [&](float follow, float& cohesion) {
        Engine e;
        Params p;
        p.follow = follow; p.autoGain = false; p.listen = Listen::Sub;
        e.setParams(p);
        e.prepare(fs, 2);
        auto b = makeBass(fs, 4.5, true);
        run(e, b.sum);
        cohesion = e.meters.cohesionOut.load();
        return onOffDb(b.sum.l, fs, 2.0, 4);
    };
    float cohNone = 0, cohFull = 0;
    const double none = gapDepth(0.0f, cohNone), full = gapDepth(1.0f, cohFull);
    NOTE("sub on/off difference: follow 0 %.1f dB, follow 100 %% %.1f dB; cohesion %.2f -> %.2f", none, full, cohNone, cohFull);
    CHECK(std::abs(none) < 1.0);
    CHECK(full > 20.0);
    CHECK(cohFull > cohNone + 0.3f);
}

TEST(follow_does_nothing_without_a_sidechain_in_layers_mode) {
    const double fs = 48000.0;
    Engine e;
    Params p;
    p.layers = true; p.follow = 1.0f; p.autoGain = false;
    e.setParams(p);
    e.prepare(fs, 2);
    auto b = makeBass(fs, 1.0, false);
    Stereo y = b.sub;
    run(e, y); // no sidechain at all
    CHECK(std::abs(db(rms(y.l, 24000, 48000)) - db(rms(b.sub.l, 24000, 48000))) < 0.5);
}

TEST(follow_keeps_working_through_a_short_silence_on_the_sidechain) {
    // layers mode: the top layer stops for 2 s (a gap, not a missing route); the sub stays gapped
    const double fs = 48000.0;
    Engine e;
    Params p;
    p.layers = true; p.follow = 1.0f; p.autoGain = false;
    e.setParams(p);
    e.prepare(fs, 2);
    auto b = makeBass(fs, 5.0, false);
    for (size_t i = (size_t) (2.5 * fs); i < (size_t) (4.5 * fs); ++i) b.top.l[i] = b.top.r[i] = 0.0f;
    Stereo y = b.sub;
    run(e, y, &b.top);
    const double during = db(rms(y.l, (size_t) (3.8 * fs), (size_t) (4.4 * fs))), before = db(rms(y.l, (size_t) (1.5 * fs), (size_t) (2.4 * fs)));
    NOTE("sub with the top playing %.1f dB, 1.3-1.9 s into a top-layer gap %.1f dB", before, during);
    CHECK(during < before - 20.0);
}

TEST(auto_align_finds_the_phase_offset) {
    const double fs = 48000.0;
    for (double offset : { 0.0, 60.0, 120.0, 180.0, -90.0 }) {
        const size_t n = (size_t) (fs * 3);
        Stereo sub(n), top(n);
        for (size_t i = 0; i < n; ++i) {
            const double w = 2 * kPi * 70.0 * (double) i / fs;
            sub.l[i] = sub.r[i] = (float) (0.5 * std::sin(w));
            // the top layer: its fundamental lags by `offset`, plus harmonics
            double t = 0.3 * std::sin(w - offset * kPi / 180.0);
            for (int h = 3; h <= 12; ++h) t += 0.05 * std::sin(h * w);
            top.l[i] = top.r[i] = (float) t;
        }
        Engine e;
        Params p;
        p.layers = true; p.autoGain = false;
        e.setParams(p);
        e.prepare(fs, 2);
        Stereo y = sub;
        run(e, y, &top);
        // rotating the sub by -offset lines it up with the top
        double want = -offset;
        double got = e.meters.suggestedAlign.load();
        double d = std::remainder(got - want, 360.0);
        NOTE("offset %.0f: suggested %.1f (confidence %.2f, phase before %.2f)", offset, got, e.meters.alignConfidence.load(), e.meters.phase.load());
        CHECK(std::abs(d) < 8.0);
        // and applying it puts them in phase
        p.alignDeg = (float) got;
        e.setParams(p);
        Stereo y2 = sub;
        e.reset();
        run(e, y2, &top);
        CHECK(e.meters.phase.load() > 0.9f);
    }
}

TEST(bridge_adds_harmonics_above_the_crossover_only_when_on) {
    const double fs = 48000.0;
    auto bandEnergy = [&](float bridge) {
        Engine e;
        Params p;
        p.bridge = bridge; p.autoGain = false;
        e.setParams(p);
        e.prepare(fs, 2);
        const size_t n = (size_t) fs;
        Stereo x(n);
        for (size_t i = 0; i < n; ++i) x.l[i] = x.r[i] = (float) (0.4 * std::sin(2 * kPi * 50.0 * (double) i / fs));
        run(e, x);
        // energy at 100 and 150 Hz (the 2nd and 3rd harmonics)
        std::complex<double> h2 = 0, h3 = 0;
        for (size_t i = n / 2; i < n; ++i) {
            h2 += (double) x.l[i] * std::polar(1.0, -2 * kPi * 100.0 * (double) i / fs);
            h3 += (double) x.l[i] * std::polar(1.0, -2 * kPi * 150.0 * (double) i / fs);
        }
        return db((std::abs(h2) + std::abs(h3)) / (double) (n / 2));
    };
    const double off = bandEnergy(0.0f), on = bandEnergy(1.0f);
    NOTE("harmonics: bridge off %.1f dB, on %.1f dB", off, on);
    CHECK(off < -90.0);
    CHECK(on > -30.0);
}

TEST(mono_sub_and_taper) {
    const double fs = 48000.0;
    Engine e;
    Params p;
    p.monoSub = true; p.taperOct = 2.0f; p.autoGain = false; p.listen = Listen::Sub;
    e.setParams(p);
    e.prepare(fs, 2);
    const size_t n = (size_t) fs;
    Stereo x(n);
    for (size_t i = 0; i < n; ++i) {
        const double t = (double) i / fs;
        x.l[i] = (float) (0.4 * std::sin(2 * kPi * 50 * t));
        x.r[i] = (float) (0.4 * std::sin(2 * kPi * 50 * t + 1.5)); // a wide sub
    }
    run(e, x);
    double side = 0;
    for (size_t i = n / 2; i < n; ++i) side = std::max(side, (double) std::abs(x.l[i] - x.r[i]));
    CHECK(side < 1e-6);

    // taper: a side signal just above the crossover is narrowed, high up it stays
    auto sideGain = [&](double hz, float taper) {
        Engine t;
        Params q;
        q.taperOct = taper; q.autoGain = false; q.listen = Listen::Top;
        t.setParams(q);
        t.prepare(fs, 2);
        Stereo s(n);
        for (size_t i = 0; i < n; ++i) { const float v = (float) (0.2 * std::sin(2 * kPi * hz * (double) i / fs)); s.l[i] = v; s.r[i] = -v; }
        run(t, s);
        return db(rms(s.l, n / 2, n) / (0.2 / std::sqrt(2.0)));
    };
    const double near = sideGain(150.0, 2.0f), far = sideGain(4000.0, 2.0f), nearOff = sideGain(150.0, 0.0f);
    NOTE("side level at 150 Hz: taper %.1f dB (off %.1f dB); at 4 kHz %.1f dB", near, nearOff, far);
    CHECK(near < nearOff - 6.0);
    CHECK(std::abs(far) < 0.5);
}

TEST(glue_evens_out_the_bass_and_auto_gain_holds_level) {
    const double fs = 48000.0;
    auto swing = [&](float glue, double& level) {
        Engine e;
        Params p;
        p.glue = glue; p.autoGain = true;
        e.setParams(p);
        e.prepare(fs, 2);
        // a growl alternating loud / 12 dB quieter in 8ths, no sub
        const size_t n = (size_t) (fs * 6.5);
        Stereo in(n);
        const double eighth = 60.0 / 140.0 / 2.0;
        for (size_t i = 0; i < n; ++i) {
            const double t = (double) i / fs, w = 2 * kPi * 55.0 * t;
            double v = 0;
            for (int h = 3; h <= 24; ++h) v += std::sin(w * h) / h;
            v *= std::fmod(t, 2.0 * eighth) < eighth ? 0.3 : 0.075;
            in.l[i] = in.r[i] = (float) v;
        }
        Stereo x = in;
        run(e, x);
        level = db(rms(x.l, (size_t) (4 * fs), n)) - db(rms(in.l, (size_t) (4 * fs), n));
        return onOffDb(x.l, fs, 4.0, 4);
    };
    double l0, l1;
    const double s0 = swing(0.0f, l0), s1 = swing(1.0f, l1);
    NOTE("loud/quiet swing: glue 0 %.2f dB, glue 100 %% %.2f dB; level change %.2f / %.2f dB", s0, s1, l0, l1);
    CHECK(s1 < s0 - 2.0);
    CHECK(std::abs(l1) < 1.0);
}

TEST(stays_finite_with_extreme_settings) {
    for (double fs : { 44100.0, 96000.0 }) {
        Engine e;
        Params p;
        p.thresholdDb = -60; p.ratio = 20; p.attackMs = 0.1f; p.releaseMs = 5; p.link = 0.5f; p.focus = -1;
        p.follow = 1; p.smoothMs = 1; p.bridge = 1; p.glue = 1; p.monoSub = true; p.taperOct = 3; p.xoverHz = 300;
        e.setParams(p);
        e.prepare(fs, 2);
        qt::Rng rng(3);
        Stereo x((size_t) fs);
        for (size_t i = 0; i < x.size(); ++i) { x.l[i] = (float) (2.0 * rng.bipolar()); x.r[i] = (i % 4000 < 2000) ? 0.0f : (float) rng.bipolar(); }
        Stereo side = x;
        run(e, x, nullptr, 61);
        p.layers = true;
        e.setParams(p);
        run(e, side, &x, 61);
        bool ok = true;
        for (size_t i = 0; i < x.size(); ++i) ok = ok && std::isfinite(x.l[i]) && std::isfinite(side.l[i]) && std::abs(side.l[i]) < 100.0f;
        CHECK(ok);
    }
}

TEST(envelope_correlation_basics) {
    double a[100], b[100], c[100];
    for (int i = 0; i < 100; ++i) { a[i] = -20 + 10 * std::sin(i * 0.3); b[i] = -30 + 5 * std::sin(i * 0.3); c[i] = -20 - 10 * std::sin(i * 0.3); }
    CHECK(envelopeCorrelation(a, b, 100) > 0.95);
    CHECK(envelopeCorrelation(a, c, 100) < -0.95);
}

TEST(spectrum_history_holds_partial_hops_and_recovers_after_wrap) {
    using Tap = cua::SpectrumHistory<2, 2048>;
    Tap tap;
    Tap::Snapshot view;
    const auto push = [&](int i) { tap.push({ (float) i, (float) -i }); };
    for (int i = 0; i < Tap::kHop - 1; ++i) push(i);
    CHECK(tap.read(view) == 0);
    push(Tap::kHop - 1);
    CHECK(tap.read(view) == Tap::kHop);
    // Model a stalled editor and a new one opened after many wraps.
    constexpr int end = Tap::kSize * 11 + Tap::kHop;
    for (int i = Tap::kHop; i < end + 17; ++i) push(i);
    CHECK(view.audio[0][0] == 0.0f);
    Tap::Snapshot reopened;
    for (auto* snapshot : { &view, &reopened }) {
        CHECK(tap.read(*snapshot) == end);
        for (int i = end - Tap::kSize; i < end; ++i) {
            CHECK(snapshot->audio[0][i & Tap::kMask] == (float) i);
            CHECK(snapshot->audio[1][i & Tap::kMask] == (float) -i);
        }
    }
}
