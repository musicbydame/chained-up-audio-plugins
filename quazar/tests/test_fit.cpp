#include "BassFit.h"
#include "TestHarness.h"

#include <cmath>
#include <vector>

using namespace quazar;

namespace {
constexpr double kTwoPi = 6.283185307179586;

// An 808: a pure sine per hit with a long decay, gliding from one note to the next on every other hit.
std::vector<float> eight08(double fs, double seconds) {
    std::vector<float> x((size_t) (fs * seconds));
    const double notes[] = { 41.20, 49.00, 43.65, 55.00 };
    const double hit = 0.5;
    double ph = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double t = (double) i / fs, th = std::fmod(t, hit);
        const int h = (int) (t / hit);
        double f = notes[h % 4];
        if (h % 2 == 1) { // slide in from the previous note over 120 ms
            const double from = notes[(h + 3) % 4];
            f = from * std::pow(f / from, std::min(1.0, th / 0.12));
        }
        ph += f / fs;
        x[i] = (float) (0.6 * std::sin(kTwoPi * ph) * std::exp(-th * 1.5) * std::min(1.0, th * 500.0));
    }
    return x;
}

// A bright synth bass: band-limited saws, sustained eighth notes.
std::vector<float> sawBass(double fs, double seconds, std::vector<float>* side = nullptr) {
    std::vector<float> x((size_t) (fs * seconds));
    if (side) side->assign(x.size(), 0.0f);
    const double notes[] = { 98.0, 110.0, 98.0, 130.8 };
    const double len = 0.25;
    double ph = 0, ph2 = 0;
    for (size_t i = 0; i < x.size(); ++i) {
        const double t = (double) i / fs, tn = std::fmod(t, len);
        const double f = notes[(int) (t / len) % 4];
        ph += f / fs;
        ph2 += f * 1.006 / fs; // a detuned second oscillator, panned: stereo lows
        double s = 0, s2 = 0;
        for (int h = 1; h <= 40; ++h) { s += std::sin(kTwoPi * ph * h) / h; s2 += std::sin(kTwoPi * ph2 * h) / h; }
        const double env = std::min(1.0, tn * 200.0) * (tn < len * 0.92 ? 1.0 : 0.3);
        x[i] = (float) (0.25 * s * env);
        if (side) { x[i] = (float) (0.25 * 0.5 * (s + s2) * env); (*side)[i] = (float) (0.25 * 0.5 * (s - s2) * env); }
    }
    return x;
}
} // namespace

TEST(fit_808_keeps_the_note_and_adds_harmonics) {
    const double fs = 48000.0;
    const auto x = eight08(fs, 8.0);
    const auto r = fitBass(x.data(), nullptr, (long) x.size(), fs);
    NOTE("median %.1f Hz (%.1f..%.1f), sub %.1f dB, harm %.1f dB, crest %.1f dB, slides %.3f, conf %.2f", r.medianHz, r.lowHz, r.highHz, r.subRelDb,
         r.harmRelDb, r.crestDb, r.slideRatio, r.confidence);
    for (auto& s : r.did) NOTE("did: %s", s.c_str());
    CHECK(r.ok);
    CHECK(r.medianHz > 40.0f && r.medianHz < 56.0f);
    CHECK(r.params.subOctave == 0 && !r.params.subOn); // a pure tone already in sub range
    CHECK(r.params.harmOn);
    CHECK(r.params.glideMs >= 25.0f);
    CHECK(r.params.range == Range::Low);
}

TEST(fit_bright_synth_bass_gets_a_sub_octave) {
    const double fs = 44100.0;
    const auto x = sawBass(fs, 6.0);
    const auto r = fitBass(x.data(), nullptr, (long) x.size(), fs);
    NOTE("median %.1f Hz, sub %.1f dB, harm %.1f dB, crest %.1f dB, slides %.3f", r.medianHz, r.subRelDb, r.harmRelDb, r.crestDb, r.slideRatio);
    for (auto& s : r.did) NOTE("did: %s", s.c_str());
    CHECK(r.ok);
    CHECK(r.params.subOn && r.params.subOctave == -1);
    CHECK(r.params.subDb >= -3.0f); // a saw has little sub of its own
    CHECK(!r.params.harmOn);
    CHECK(r.params.glideMs < 25.0f); // note jumps, not slides
    CHECK(r.params.monoBelowHz == 0.0f);
}

TEST(fit_wide_low_end_goes_mono) {
    const double fs = 48000.0;
    std::vector<float> side;
    const auto x = sawBass(fs, 6.0, &side);
    const auto r = fitBass(x.data(), side.data(), (long) x.size(), fs);
    NOTE("side lows %.1f dB under mid", -r.sideLowRelDb);
    CHECK(r.ok);
    CHECK(r.params.monoBelowHz > 0.0f);
}

TEST(fit_needs_notes) {
    const double fs = 48000.0;
    std::vector<float> z((size_t) (fs * 4), 0.0f);
    CHECK(!fitBass(z.data(), nullptr, (long) z.size(), fs).ok);
    qt::Rng rng(9);
    for (auto& v : z) v = (float) (0.2 * rng.bipolar());
    CHECK(!fitBass(z.data(), nullptr, (long) z.size(), fs).ok);
}

TEST(fit_is_repeatable) {
    const double fs = 48000.0;
    const auto x = sawBass(fs, 4.0);
    const auto a = fitBass(x.data(), nullptr, (long) x.size(), fs), b = fitBass(x.data(), nullptr, (long) x.size(), fs);
    CHECK(a.medianHz == b.medianHz && a.harmRelDb == b.harmRelDb && a.did == b.did);
}
