#include "Suppressor.h"
#include "TestHarness.h"

#include <cstdio>
#include <cstring>
#include <memory>

using namespace velvet;

namespace {

// Runs a suppressor over a whole signal with the given block-size pattern and returns the
// output aligned to the input (latency removed).
std::vector<std::vector<float>> run(Suppressor& s, std::vector<std::vector<float>> in, std::function<int()> blockSize,
                                    std::vector<std::vector<float>>* sc = nullptr) {
    const int C = (int) in.size(), L = s.latencySamples();
    const size_t n = in[0].size();
    for (auto& ch : in) ch.resize(n + (size_t) L, 0.0f);
    std::vector<float*> ptr((size_t) C);
    std::vector<const float*> scp(sc ? sc->size() : 0);
    if (sc) for (auto& ch : *sc) ch.resize(n + (size_t) L, 0.0f);
    size_t pos = 0;
    while (pos < n + (size_t) L) {
        const int b = (int) std::min<size_t>((size_t) blockSize(), n + (size_t) L - pos);
        for (int c = 0; c < C; ++c) ptr[(size_t) c] = in[(size_t) c].data() + pos;
        if (sc) for (size_t c = 0; c < sc->size(); ++c) scp[c] = (*sc)[c].data() + pos;
        s.process(ptr.data(), C, sc ? scp.data() : nullptr, sc ? (int) sc->size() : 0, b);
        pos += (size_t) b;
    }
    for (auto& ch : in) ch.erase(ch.begin(), ch.begin() + L);
    return in;
}

std::vector<float> noise(size_t n, uint32_t seed, double amp = 0.25) {
    qt::Rng r(seed);
    std::vector<float> v(n);
    for (auto& x : v) x = (float) (amp * r.bipolar());
    return v;
}

std::vector<float> pinkNoise(size_t n, uint32_t seed, double amp = 0.1) {
    qt::Rng r(seed);
    double b0 = 0, b1 = 0, b2 = 0, b3 = 0, b4 = 0, b5 = 0, b6 = 0;
    std::vector<float> v(n);
    for (auto& x : v) {
        const double w = r.bipolar();
        b0 = 0.99886 * b0 + w * 0.0555179; b1 = 0.99332 * b1 + w * 0.0750759; b2 = 0.96900 * b2 + w * 0.1538520;
        b3 = 0.86650 * b3 + w * 0.3104856; b4 = 0.55000 * b4 + w * 0.5329522; b5 = -0.7616 * b5 - w * 0.0168980;
        x = (float) (amp * (b0 + b1 + b2 + b3 + b4 + b5 + b6 + w * 0.5362) * 0.11);
        b6 = w * 0.115926;
    }
    return v;
}

// RBJ peaking EQ (matches the JS reference's peaking()).
void peaking(std::vector<float>& x, double fs, double f0, double gainDb, double Q) {
    const double A = std::pow(10, gainDb / 40), w = 2 * M_PI * f0 / fs, al = std::sin(w) / (2 * Q), a0 = 1 + al / A;
    const double b0 = (1 + al * A) / a0, b1 = -2 * std::cos(w) / a0, b2 = (1 - al * A) / a0, a1 = b1, a2 = (1 - al / A) / a0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    for (auto& v : x) { const double y = b0 * v + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2; x2 = x1; x1 = v; y2 = y1; y1 = y; v = (float) y; }
}

SuppressorParams defaults() { return SuppressorParams {}; }

// Averages the analysis tap's gain curve over a run (after a settling time).
struct GainProbe {
    std::vector<double> sum = std::vector<double>(AnalysisFrame::kPoints, 0.0);
    int frames = 0;
    void collect(Suppressor& s) {
        if (!s.analysis().fetch()) return;
        const auto& f = s.analysis().front();
        for (int i = 0; i < AnalysisFrame::kPoints; ++i) sum[(size_t) i] += f.gainDb[i];
        ++frames;
    }
    double at(int i) const { return frames ? sum[(size_t) i] / frames : 0.0; }
    double meanBetween(double f0, double f1) const {
        double acc = 0; int n = 0;
        for (int i = 0; i < AnalysisFrame::kPoints; ++i) {
            const double f = AnalysisFrame::pointHz(i);
            if (f >= f0 && f <= f1) { acc += at(i); ++n; }
        }
        return n ? acc / n : 0.0;
    }
};

GainProbe probeGain(Suppressor& s, const std::vector<float>& mono, double settleSeconds, double fs) {
    std::vector<float> buf = mono;
    GainProbe probe;
    const int H = s.fftSize() / 4;
    for (size_t pos = 0; pos + (size_t) H <= buf.size(); pos += (size_t) H) {
        float* p = buf.data() + pos;
        s.process(&p, 1, nullptr, 0, H);
        if ((double) pos / fs >= settleSeconds) probe.collect(s);
        else s.analysis().fetch();
    }
    return probe;
}

} // namespace

TEST(null_test_depth0_all_qualities_and_rates) {
    for (double fs : { 44100.0, 48000.0, 96000.0, 192000.0 }) {
        for (Quality q : { Quality::LowLatency, Quality::Standard, Quality::High }) {
            Suppressor s;
            s.prepare(fs, 2, q);
            auto p = defaults();
            p.depth = 0.0f;
            s.setParams(p);
            s.reset();
            const size_t n = (size_t) (fs * 0.5);
            std::vector<std::vector<float>> in { noise(n, 1), noise(n, 2) };
            auto out = run(s, in, [] { return 512; });
            const double eL = qt::errorDb(out[0].data(), in[0].data(), n), eR = qt::errorDb(out[1].data(), in[1].data(), n);
            CHECK_MSG(eL < -120 && eR < -120, "fs=%.0f q=%d: %.1f / %.1f dB", fs, (int) q, eL, eR);
            CHECK(s.latencySamples() == fftSizeFor(q, fs));
        }
    }
}

// The plug-in loads with the resonance section off. Off must leave audio untouched, even at the
// default Depth and on material it would otherwise cut.
TEST(disabled_is_transparent_at_default_settings) {
    for (Quality q : { Quality::LowLatency, Quality::Standard, Quality::High }) {
        Suppressor s;
        s.prepare(48000, 2, q);
        auto p = defaults();
        p.enabled = false;
        s.setParams(p);
        s.reset();
        const size_t n = 48000;
        std::vector<std::vector<float>> in { pinkNoise(n, 5, 0.3), pinkNoise(n, 6, 0.3) };
        for (auto& ch : in) peaking(ch, 48000, 3200, 16, 18); // a resonance it would cut if enabled
        auto out = run(s, in, [] { return 480; });
        const double eL = qt::errorDb(out[0].data(), in[0].data(), n), eR = qt::errorDb(out[1].data(), in[1].data(), n);
        CHECK_MSG(eL < -120 && eR < -120, "q=%d: %.1f / %.1f dB", (int) q, eL, eR);
    }
}

TEST(latency_values_match_writeup) {
    CHECK(fftSizeFor(Quality::LowLatency, 48000) == 1024);
    CHECK(fftSizeFor(Quality::Standard, 48000) == 2048);
    CHECK(fftSizeFor(Quality::High, 48000) == 4096);
    CHECK(fftSizeFor(Quality::Standard, 44100) == 2048);
    CHECK(fftSizeFor(Quality::Standard, 96000) == 4096);
    CHECK(fftSizeFor(Quality::Standard, 192000) == 8192);
}

TEST(mix_zero_is_exact_delay_and_delta_nulls_at_depth0) {
    Suppressor s;
    s.prepare(48000, 2, Quality::Standard);
    auto p = defaults();
    p.mix = 0.0f;
    s.setParams(p);
    s.reset();
    const size_t n = 48000;
    std::vector<std::vector<float>> in { noise(n, 3), noise(n, 4) };
    auto out = run(s, in, [] { return 333; });
    CHECK(std::memcmp(out[0].data(), in[0].data(), n * sizeof(float)) == 0);
    CHECK(std::memcmp(out[1].data(), in[1].data(), n * sizeof(float)) == 0);

    Suppressor d;
    d.prepare(48000, 2, Quality::Standard);
    p = defaults();
    p.depth = 0.0f;
    p.delta = true;
    d.setParams(p);
    d.reset();
    auto del = run(d, in, [] { return 512; });
    double e = 0, sg = 0;
    for (size_t i = 0; i < n; ++i) { e += (double) del[0][i] * del[0][i]; sg += (double) in[0][i] * in[0][i]; }
    const double db = 10 * std::log10(e / sg + 1e-300);
    CHECK_MSG(db < -120, "delta residual %.1f dB", db);
}

TEST(block_size_determinism_bit_exact) {
    const size_t n = 96000;
    std::vector<std::vector<float>> in { pinkNoise(n, 5), pinkNoise(n, 6) };
    peaking(in[0], 48000, 2500, 14, 12);
    peaking(in[1], 48000, 4100, 12, 10);
    std::vector<std::vector<float>> sc { pinkNoise(n, 7), pinkNoise(n, 8) };
    for (StereoMode m : { StereoMode::LR, StereoMode::MS, StereoMode::Mid, StereoMode::Side }) {
        for (bool useSc : { false, true }) {
            auto p = defaults();
            p.stereo = m; p.link = 0.5f; p.sidechain = useSc; p.mix = 0.8f; p.outputDb = -1.5f;
            Suppressor a, b;
            a.prepare(48000, 2, Quality::Standard); a.setParams(p); a.reset();
            b.prepare(48000, 2, Quality::Standard); b.setParams(p); b.reset();
            auto scA = sc, scB = sc;
            auto oa = run(a, in, [] { return 512; }, useSc ? &scA : nullptr);
            qt::Rng r(99);
            auto ob = run(b, in, [&] { return 1 + (int) (r.next() * 4096); }, useSc ? &scB : nullptr);
            const bool same = std::memcmp(oa[0].data(), ob[0].data(), n * 4) == 0 && std::memcmp(oa[1].data(), ob[1].data(), n * 4) == 0;
            CHECK_MSG(same, "stereo mode %d sidechain %d", (int) m, (int) useSc);
        }
    }
}

TEST(targeted_cut_lands_on_the_resonance) {
    const double fs = 48000;
    for (double f0 : { 700.0, 2000.0, 6500.0 }) {
        auto x = pinkNoise((size_t) (fs * 3), 11);
        peaking(x, fs, f0, 14, 10);
        Suppressor s;
        s.prepare(fs, 1, Quality::Standard);
        s.setParams(defaults());
        s.reset();
        auto probe = probeGain(s, x, 0.5, fs);
        int pk = 0;
        for (int i = 0; i < AnalysisFrame::kPoints; ++i) if (probe.at(i) < probe.at(pk)) pk = i;
        const double fPk = AnalysisFrame::pointHz(pk), off = std::fabs(std::log2(fPk / f0));
        NOTE("peak at %.0f Hz: deepest cut %.1f dB at %.0f Hz (%.2f oct off)", f0, probe.at(pk), fPk, off);
        CHECK_MSG(off < 1.0 / 6.0, "cut at %.0f Hz for a resonance at %.0f Hz", fPk, f0);
        // Elsewhere in the focus band (more than half an octave away) it should stay near 0 dB.
        double elsewhere = 0; int cnt = 0;
        for (int i = 0; i < AnalysisFrame::kPoints; ++i) {
            const double f = AnalysisFrame::pointHz(i);
            if (f < 200 || f > 18000 || std::fabs(std::log2(f / f0)) < 0.5) continue;
            elsewhere += probe.at(i); ++cnt;
        }
        elsewhere /= cnt;
        NOTE("  mean cut elsewhere in the focus band %.2f dB", elsewhere);
        CHECK_MSG(probe.at(pk) < -1.5, "cut only %.1f dB", probe.at(pk));
        CHECK_MSG(elsewhere > -0.3, "collateral %.2f dB", elsewhere);
        CHECK_MSG(probe.at(pk) >= -8.0 - 1e-6, "cut %.1f dB exceeds depth", probe.at(pk));
    }
}

TEST(leaves_noise_alone) {
    const double fs = 48000;
    struct Case { const char* name; std::vector<float> x; };
    Case cases[] = { { "white", noise((size_t) fs * 3, 21, 0.2) }, { "pink", pinkNoise((size_t) fs * 3, 22) } };
    for (auto& c : cases) {
        Suppressor s;
        s.prepare(fs, 1, Quality::Standard);
        s.setParams(defaults());
        s.reset();
        auto probe = probeGain(s, c.x, 0.5, fs);
        const double mean = probe.meanBetween(200, 18000);
        NOTE("%s noise: mean cut in focus band %.2f dB", c.name, mean);
        CHECK_MSG(mean > -0.5, "%s noise mean cut %.2f dB", c.name, mean);
    }
}

TEST(depth_is_a_hard_ceiling) {
    const double fs = 48000;
    auto x = pinkNoise((size_t) fs * 2, 31);
    peaking(x, fs, 3000, 30, 20);
    for (float depth : { 3.0f, 8.0f, 20.0f }) {
        for (Mode m : { Mode::Soft, Mode::Hard }) {
            Suppressor s;
            s.prepare(fs, 1, Quality::Standard);
            auto p = defaults();
            p.depth = depth; p.mode = m;
            s.setParams(p);
            s.reset();
            std::vector<float> buf = x;
            double minG = 0;
            for (size_t pos = 0; pos + 512 <= buf.size(); pos += 512) {
                float* ptr = buf.data() + pos;
                s.process(&ptr, 1, nullptr, 0, 512);
                if (s.analysis().fetch())
                    for (float g : s.analysis().front().gainDb) minG = std::min(minG, (double) g);
            }
            CHECK_MSG(minG >= -depth - 1e-4, "depth %.0f mode %d reached %.2f dB", depth, (int) m, minG);
        }
    }
}

TEST(sidechain_drives_detection) {
    const double fs = 48000;
    const size_t n = (size_t) fs * 2;
    auto mainSig = pinkNoise(n, 41);                // flat: nothing to cut on its own
    auto key = pinkNoise(n, 42);
    peaking(key, fs, 3000, 18, 12);                 // the key has a resonance at 3 kHz
    for (bool useSc : { false, true }) {
        Suppressor s;
        s.prepare(fs, 1, Quality::Standard);
        auto p = defaults();
        p.sidechain = useSc;
        s.setParams(p);
        s.reset();
        GainProbe probe;
        std::vector<float> buf = mainSig;
        for (size_t pos = 0; pos + 512 <= n; pos += 512) {
            float* io = buf.data() + pos;
            const float* scp = key.data() + pos;
            s.process(&io, 1, &scp, 1, 512);
            if (pos > fs / 2) probe.collect(s); else s.analysis().fetch();
        }
        const double at3k = probe.meanBetween(2800, 3200);
        NOTE("sidechain %s: cut around 3 kHz %.2f dB", useSc ? "on" : "off", at3k);
        if (useSc) CHECK(at3k < -2.0);
        else CHECK(at3k > -0.5);
    }
}

TEST(range_edges_fade_inward_and_nothing_cuts_outside) {
    for (double sk : { 0.18, 0.42 }) {
        CHECK(rangeWeight(1000, 1000, 8000, sk) == 0.0);
        CHECK(rangeWeight(8000, 1000, 8000, sk) == 0.0);
        CHECK(rangeWeight(990, 1000, 8000, sk) == 0.0);
        CHECK(std::abs(rangeWeight(1000 * std::pow(2.0, sk / 2), 1000, 8000, sk) - 0.5) < 1e-9);
        CHECK(rangeWeight(1000 * std::pow(2.0, sk), 1000, 8000, sk) == 1.0);
        CHECK(rangeWeight(5, 0, 1e9, sk) == 1.0); // both edges off
    }
    // resonances just outside each edge: the widened, smoothed mask must not reach them
    const double fs = 48000;
    auto x = pinkNoise((size_t) (fs * 3), 51);
    peaking(x, fs, 900, 18, 12);
    peaking(x, fs, 9000, 18, 12);
    for (float sk : { 0.18f, 0.42f }) {
        Suppressor s;
        s.prepare(fs, 1, Quality::Standard);
        auto p = defaults();
        p.depth = 20; p.focusLoHz = 1000; p.focusHiHz = 8000; p.skirtOct = sk;
        s.setParams(p);
        s.reset();
        auto probe = probeGain(s, x, 0.5, fs);
        double worst = 0;
        for (int i = 0; i < AnalysisFrame::kPoints; ++i) {
            const double f = AnalysisFrame::pointHz(i);
            if (f < 1000 * std::pow(2.0, -1.0 / 64) || f > 8000 * std::pow(2.0, 1.0 / 64)) worst = std::min(worst, probe.at(i));
        }
        NOTE("skirt %.2f oct: deepest cut outside the range %.3f dB", sk, worst);
        CHECK_MSG(worst > -0.05, "skirt %.2f: %.2f dB cut outside the range", sk, worst);
    }
}

// ---- equivalence with the JS reference model (M0 acceptance: C++ and JS agree to -90 dB) ----

#ifdef VELVET_JSC
static bool loadReference(const char* config, std::vector<float>& x, std::vector<double>& y) {
    const std::string cmd = std::string("\"") + VELVET_JSC + "\" \"" + VELVET_SOURCE_DIR + "/docs/figures/velvet-ref.js\" \""
                          + VELVET_SOURCE_DIR + "/plugins/velvet/tests/reference/dump.js\" -- " + config;
    FILE* f = popen(cmd.c_str(), "r");
    if (!f) return false;
    double a, b;
    while (std::fscanf(f, "%lf %lf", &a, &b) == 2) { x.push_back((float) a); y.push_back(b); }
    pclose(f);
    return x.size() == 76800;
}

TEST(matches_js_reference_model) {
    struct Cfg { const char* name; SuppressorParams p; };
    SuppressorParams hard = defaults();
    hard.depth = 14; hard.sharpness = 8; hard.selectivity = 3; hard.attackMs = 2; hard.releaseMs = 300;
    hard.mode = Mode::Hard; hard.focusLoHz = 100; hard.focusHiHz = 12000;
    SuppressorParams wide = defaults();
    wide.depth = 20; wide.sharpness = 0; wide.selectivity = 0; wide.attackMs = 50; wide.releaseMs = 10;
    wide.focusLoHz = 20; wide.focusHiHz = 20000;
    SuppressorParams gentle = defaults();
    gentle.depth = 10; gentle.selectivity = 4; gentle.focusLoHz = 2500; gentle.focusHiHz = 7000; gentle.skirtOct = 0.42f;
    const Cfg cfgs[] = { { "default", defaults() }, { "hard", hard }, { "gentle", gentle }, { "wide", wide } };
    for (const auto& c : cfgs) {
        std::vector<float> x;
        std::vector<double> yRef;
        if (!loadReference(c.name, x, yRef)) { CHECK_MSG(false, "could not run jsc for config %s", c.name); continue; }
        Suppressor s;
        s.prepare(48000, 1, Quality::Standard);
        s.setParams(c.p);
        s.reset();
        qt::Rng r(5);
        auto out = run(s, { x }, [&] { return 1 + (int) (r.next() * 2048); });
        double e = 0, sg = 0, change = 0;
        for (size_t i = 0; i < x.size(); ++i) {
            const double d = out[0][i] - yRef[i];
            e += d * d; sg += yRef[i] * yRef[i]; change += (yRef[i] - x[i]) * (yRef[i] - x[i]);
        }
        const double db = 10 * std::log10(e / sg + 1e-300);
        NOTE("%-7s C++ vs JS: %.1f dB (the processing itself changes the signal by %.1f dB)", c.name, db,
             10 * std::log10(change / sg));
        CHECK_MSG(db < -90.0, "config %s: %.1f dB", c.name, db);
    }
}
#endif

TEST(spectrum_subscription_keeps_audio_identical) {
    Suppressor visible, closed;
    visible.prepare(96000, 2, Quality::High);
    closed.prepare(96000, 2, Quality::High);
    closed.setAnalysisEnabled(false);
    for (float link : { 1.0f, 0.4f, 1.0f }) {
        SuppressorParams params;
        params.link = link;
        visible.setParams(params);
        closed.setParams(params);
        const std::vector<std::vector<float>> in { noise(24576, 1), noise(24576, 2) };
        CHECK(run(visible, in, [] { return 32; }) == run(closed, in, [] { return 257; }));
        CHECK(visible.analysis().fetch());
        CHECK(!closed.analysis().fetch());
    }
    closed.setAnalysisEnabled(true);
    run(closed, { noise(8192, 3), noise(8192, 4) }, [] { return 64; });
    CHECK(closed.analysis().fetch());
}
