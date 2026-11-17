#include "DynamicEq.h"
#include "TestHarness.h"

#include <cstring>

using namespace umbra;

namespace {

// Steady-state gain (dB) of the EQ for a sine at f, measured over the last second of 2 s.
double measureGainDb(DynamicEq& eq, double fs, double f, double amp) {
    const size_t n = (size_t) fs * 2;
    std::vector<float> x(n), y;
    for (size_t i = 0; i < n; ++i) x[i] = (float) (amp * std::sin(2 * M_PI * f * (double) i / fs));
    y = x;
    for (size_t pos = 0; pos < n; pos += 256) {
        float* p = y.data() + pos;
        eq.process(&p, 1, (int) std::min<size_t>(256, n - pos));
    }
    auto amplitude = [&](const std::vector<float>& v) {
        double sc = 0, cc = 0;
        const size_t a = n / 2;
        for (size_t i = a; i < n; ++i) {
            const double ph = 2 * M_PI * f * (double) i / fs;
            sc += v[i] * std::sin(ph); cc += v[i] * std::cos(ph);
        }
        return 2.0 / (double) (n - a) * std::sqrt(sc * sc + cc * cc);
    };
    return 20 * std::log10(amplitude(y) / amplitude(x));
}

BandParams band(BandType t, float f, float g, float q, CutSlope s = CutSlope::dB24) {
    BandParams b;
    b.on = true; b.type = t; b.freqHz = f; b.gainDb = g; b.q = q; b.slope = s;
    return b;
}

} // namespace

TEST(eq_display_curve_matches_audio) {
    const double fs = 48000;
    const BandParams cases[] = {
        band(BandType::Bell, 1000, 6, 1.0f), band(BandType::Bell, 250, -9, 4.0f),
        band(BandType::LowShelf, 200, -6, 0.707f), band(BandType::HighShelf, 5000, 4, 0.707f),
        band(BandType::LowCut, 100, 0, 0.707f, CutSlope::dB12), band(BandType::LowCut, 100, 0, 0.707f, CutSlope::dB24),
        band(BandType::HighCut, 8000, 0, 0.707f, CutSlope::dB48), band(BandType::Notch, 1000, 0, 4.0f),
    };
    for (const auto& b : cases) {
        for (double f : { 40.0, 100.0, 317.0, 1000.0, 3100.0, 9000.0, 15000.0 }) {
            const double expect = DynamicEq::magnitudeDb(b, b.gainDb, f, fs);
            if (expect < -60) continue;
            DynamicEq eq;
            eq.prepare(fs, 1);
            eq.setBand(0, b);
            const double got = measureGainDb(eq, fs, f, 0.1);
            CHECK_MSG(std::fabs(got - expect) < 0.05, "type %d f0 %.0f at %.0f Hz: expect %.3f got %.3f",
                      (int) b.type, b.freqHz, f, expect, got);
        }
    }
    // sanity on the curves themselves
    CHECK(std::fabs(DynamicEq::magnitudeDb(cases[0], 6, 1000, fs) - 6.0) < 1e-6);
    CHECK(std::fabs(DynamicEq::magnitudeDb(cases[5], 0, 100, fs) + 3.01) < 0.05);   // Butterworth -3 dB
    CHECK(std::fabs(DynamicEq::magnitudeDb(cases[5], 0, 25, fs) + 48.2) < 1.0);    // 24 dB/oct, 2 oct down
}

TEST(eq_dynamic_band_follows_level) {
    const double fs = 48000;
    BandParams b = band(BandType::Bell, 1000, 0, 2.0f);
    b.dynamic = true; b.thresholdDb = -30; b.rangeDb = -12; b.attackMs = 5; b.releaseMs = 100;

    // below threshold: untouched
    { DynamicEq eq; eq.prepare(fs, 1); eq.setBand(0, b);
      const double g = measureGainDb(eq, fs, 1000, 0.01); // -40 dBFS
      CHECK_MSG(std::fabs(g) < 0.05, "below threshold gain %.3f", g); }

    // well above threshold: close to the curve, never past range
    { DynamicEq eq; eq.prepare(fs, 1); eq.setBand(0, b);
      const double g = measureGainDb(eq, fs, 1000, 0.5); // ~ -6 dBFS
      const double expect = DynamicEq::dynamicCurve(20 * std::log10(0.5), -30, -12);
      NOTE("dynamic bell at -6 dBFS: %.2f dB (curve says %.2f dB for the input peak level)", g, expect);
      CHECK_MSG(g < -6.0 && g > -12.0 - 1e-6, "gain %.2f", g);
      CHECK_MSG(std::fabs(g - expect) < 1.5, "gain %.2f vs %.2f", g, expect); }

    // off-band content does not trigger it
    { DynamicEq eq; eq.prepare(fs, 1); eq.setBand(0, b);
      DynamicEq probe; probe.prepare(fs, 1); probe.setBand(0, b);
      const double g = measureGainDb(eq, fs, 8000, 0.5);
      CHECK_MSG(std::fabs(g) < 0.2, "8 kHz tone moved a 1 kHz dynamic band by %.2f dB", g); }

    // upward range boosts
    { BandParams up = b; up.rangeDb = 6;
      DynamicEq eq; eq.prepare(fs, 1); eq.setBand(0, up);
      const double g = measureGainDb(eq, fs, 1000, 0.5);
      CHECK_MSG(g > 2.0 && g <= 6.0 + 1e-6, "upward gain %.2f", g); }
}

TEST(eq_disabled_bands_are_bit_transparent) {
    DynamicEq eq;
    eq.prepare(48000, 2);
    BandParams b = band(BandType::Bell, 1000, 6, 1);
    b.on = false;
    for (int i = 0; i < DynamicEq::kNumBands; ++i) eq.setBand(i, b);
    qt::Rng r(3);
    std::vector<float> L(10000), R(10000);
    for (size_t i = 0; i < L.size(); ++i) { L[i] = (float) r.bipolar(); R[i] = (float) r.bipolar(); }
    auto L0 = L, R0 = R;
    float* io[2] = { L.data(), R.data() };
    eq.process(io, 2, (int) L.size());
    CHECK(std::memcmp(L.data(), L0.data(), L.size() * 4) == 0);
    CHECK(std::memcmp(R.data(), R0.data(), R.size() * 4) == 0);
}

TEST(eq_type_switch_and_toggle_do_not_blow_up) {
    const double fs = 48000;
    DynamicEq eq;
    eq.prepare(fs, 2);
    qt::Rng r(8);
    std::vector<float> L(4800), R(4800);
    float peak = 0;
    for (int round = 0; round < 60; ++round) {
        BandParams b = band((BandType) (round % 6), (float) (40 * std::pow(2, (round * 7) % 9)), (float) ((round % 5) * 6 - 12),
                            0.3f + (float) (round % 4), (CutSlope) (round % 3));
        b.on = (round % 7) != 3;
        b.dynamic = round % 2 == 0;
        eq.setBand(round % 8, b);
        for (size_t i = 0; i < L.size(); ++i) { L[i] = (float) (0.3 * r.bipolar()); R[i] = (float) (0.3 * r.bipolar()); }
        float* io[2] = { L.data(), R.data() };
        eq.process(io, 2, (int) L.size());
        for (size_t i = 0; i < L.size(); ++i) peak = std::max({ peak, std::fabs(L[i]), std::fabs(R[i]) });
    }
    CHECK(std::isfinite(peak));
    CHECK_MSG(peak < 50.0f, "peak %.2f", peak);
}

TEST(eq_auto_release_lets_short_hits_go_faster_than_held_notes) {
    // A dynamic bell at 1 kHz with auto release, threshold 6 dB under the signal. A 30 ms hit
    // and a 1.5 s held note of the same level; 150 ms after each stops, the short hit should
    // have let go much further.
    const double fs = 48000.0;
    auto residual = [&](double toneSeconds) {
        DynamicEq eq;
        eq.prepare(fs, 1);
        BandParams b = band(BandType::Bell, 1000.0f, 0.0f, 1.0f);
        b.dynamic = true; b.thresholdDb = -12.0f; b.rangeDb = -12.0f; b.attackMs = 2.0f; b.autoRelease = true;
        eq.setBand(0, b);
        const size_t tone = (size_t) (toneSeconds * fs), n = tone + (size_t) (0.15 * fs);
        std::vector<float> x(n, 0.0f);
        for (size_t i = 0; i < tone; ++i) x[i] = (float) (0.5 * std::sin(2 * M_PI * 1000.0 * (double) i / fs));
        for (size_t pos = 0; pos < n; pos += 128) {
            float* p = x.data() + pos;
            eq.process(&p, 1, (int) std::min<size_t>(128, n - pos));
        }
        return eq.dynamicGainDb(0);
    };
    const double shortHit = residual(0.03), held = residual(1.5);
    NOTE("150 ms after the signal stops: short hit %.2f dB, held note %.2f dB", shortHit, held);
    CHECK_MSG(std::fabs(shortHit) < 0.5 * std::fabs(held), "short hit should recover faster (%.2f vs %.2f dB)", shortHit, held);
    CHECK_MSG(std::fabs(held) > 1.0, "a held note should still be held down a little (%.2f dB)", held);
}
