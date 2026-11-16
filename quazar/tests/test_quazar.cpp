#include "PitchTracker.h"
#include "QuazarEngine.h"
#include "TestHarness.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace quazar;

namespace {
constexpr double kTwoPi = 6.283185307179586;

// band-limited sawtooth (harmonics up to 8 kHz), like a synth or picked bass
std::vector<float> saw(double fs, double seconds, double hz, double amp = 0.3) {
    std::vector<float> x((size_t) (fs * seconds));
    const int harmonics = std::max(1, (int) (8000.0 / hz));
    for (size_t i = 0; i < x.size(); ++i) {
        double s = 0;
        for (int h = 1; h <= harmonics; ++h) s += std::sin(kTwoPi * hz * h * (double) i / fs) / h;
        x[i] = (float) (amp * s * 0.6);
    }
    return x;
}

std::vector<float> sine(double fs, double seconds, double hz, double amp = 0.3) {
    std::vector<float> x((size_t) (fs * seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (amp * std::sin(kTwoPi * hz * (double) i / fs));
    return x;
}

// amplitude of the `hz` component in x[from..to) (Goertzel, Hann window)
double toneDb(const std::vector<float>& x, size_t from, size_t to, double hz, double fs) {
    const double w = kTwoPi * hz / fs, c = 2 * std::cos(w);
    double s1 = 0, s2 = 0, wsum = 0;
    const size_t n = to - from;
    for (size_t i = 0; i < n; ++i) {
        const double win = 0.5 - 0.5 * std::cos(kTwoPi * (double) i / (double) (n - 1));
        wsum += win;
        const double s0 = x[from + i] * win + c * s1 - s2;
        s2 = s1; s1 = s0;
    }
    const double p = s1 * s1 + s2 * s2 - c * s1 * s2;
    return 20.0 * std::log10(2.0 * std::sqrt(std::max(p, 0.0)) / wsum + 1e-12);
}

double rmsDb(const std::vector<float>& x, size_t from, size_t to) {
    double s = 0;
    for (size_t i = from; i < to; ++i) s += (double) x[i] * x[i];
    return 10.0 * std::log10(s / (double) (to - from) + 1e-24);
}

Params neutral() {
    Params p;
    p.subOn = p.rootOn = p.resOn = p.harmOn = false;
    p.autoGain = false;
    return p;
}

// runs a mono signal (as stereo) through an engine; returns the left output and the added-content tap
void run(Engine& e, const std::vector<float>& in, std::vector<float>& out, std::vector<float>* add = nullptr, int block = 256) {
    out = in;
    std::vector<float> r = in, tapD(in.size()), tapA(in.size());
    for (size_t pos = 0; pos < in.size(); pos += (size_t) block) {
        const int m = (int) std::min<size_t>((size_t) block, in.size() - pos);
        float* ch[2] = { out.data() + pos, r.data() + pos };
        e.process(ch, 2, m, tapD.data() + pos, tapA.data() + pos);
    }
    if (add) *add = tapA;
}
} // namespace

// ------------------------------------------------------------------------------------ tracker

TEST(tracks_bass_notes) {
    for (double fs : { 44100.0, 48000.0, 96000.0 }) {
        for (double hz : { 31.0, 41.2, 55.0, 73.4, 98.0, 146.8, 220.0 }) {
            for (int wave = 0; wave < 2; ++wave) {
                const auto x = wave == 0 ? sine(fs, 0.5, hz) : saw(fs, 0.5, hz);
                PitchTracker t;
                t.prepare(fs);
                t.setRange(25.0f, 500.0f);
                t.push(x.data(), (int) x.size());
                const auto& e = t.estimate();
                const double cents = 1200.0 * std::log2(e.hz / hz);
                CHECK_MSG(e.voiced && std::abs(cents) < 5.0, "%s %.1f Hz @ %.0f: got %.2f Hz (%.1f cents), voiced %d", wave ? "saw" : "sine", hz, fs,
                          e.hz, cents, (int) e.voiced);
            }
        }
    }
}

TEST(follows_a_note_change_quickly) {
    const double fs = 48000.0;
    auto x = saw(fs, 0.4, 55.0);
    const auto y = saw(fs, 0.4, 82.4);
    x.insert(x.end(), y.begin(), y.end());
    PitchTracker t;
    t.prepare(fs);
    t.setRange(25.0f, 500.0f);
    const size_t change = (size_t) (0.4 * fs);
    t.push(x.data(), (int) change);
    // how long after the change until it reads the new note
    size_t pos = change;
    while (pos < x.size() && std::abs(1200.0 * std::log2(t.estimate().hz / 82.4)) > 10.0) {
        t.push(x.data() + pos, 48);
        pos += 48;
    }
    const double ms = (double) (pos - change) / fs * 1000.0;
    NOTE("new note read after %.1f ms", ms);
    CHECK(ms < 70.0);
}

TEST(silence_and_noise_are_not_notes) {
    const double fs = 48000.0;
    PitchTracker t;
    t.prepare(fs);
    t.setRange(25.0f, 500.0f);
    std::vector<float> z((size_t) fs / 2, 0.0f);
    t.push(z.data(), (int) z.size());
    CHECK(!t.estimate().voiced);
    qt::Rng rng(5);
    for (auto& v : z) v = (float) (0.3 * rng.bipolar());
    t.reset();
    t.push(z.data(), (int) z.size());
    CHECK_MSG(!t.estimate().voiced, "white noise read as %.1f Hz (confidence %.2f)", t.estimate().hz, t.estimate().confidence);
}

TEST(note_names) {
    int oct; float cents;
    CHECK(std::string(noteName(41.2f, oct, cents)) == "E" && oct == 1 && std::abs(cents) < 2);
    CHECK(std::string(noteName(440.0f, oct, cents)) == "A" && oct == 4);
}

// ------------------------------------------------------------------------------------ engine

TEST(neutral_is_a_pure_delay) {
    const double fs = 48000.0;
    const auto x = saw(fs, 1.0, 55.0);
    for (float la : { 0.0f, 10.0f, 20.0f }) {
        Engine e;
        auto p = neutral();
        p.lookaheadMs = la;
        e.prepare(fs, 2);
        e.setParams(p);
        e.reset();
        std::vector<float> out;
        run(e, x, out);
        const int L = e.latencySamples();
        bool exact = true;
        for (size_t i = 0; i < x.size(); ++i)
            if (out[i] != (i >= (size_t) L ? x[i - (size_t) L] : 0.0f)) { exact = false; break; }
        CHECK_MSG(exact, "lookahead %.0f ms (latency %d) is not a clean delay", la, L);
    }
}

TEST(sub_plays_an_octave_down_in_tune) {
    const double fs = 48000.0;
    for (int oct : { -1, -2 }) {
        const double hz = 98.0;
        const auto x = saw(fs, 2.0, hz);
        Engine e;
        auto p = neutral();
        p.subOn = true;
        p.subOctave = oct;
        e.prepare(fs, 2);
        e.setParams(p);
        e.reset();
        std::vector<float> out, add;
        run(e, x, out, &add);
        const size_t from = (size_t) (0.5 * fs), to = x.size();
        const double sub = hz * std::exp2(oct);
        const double at = toneDb(add, from, to, sub, fs), off = toneDb(add, from, to, sub * 1.06, fs), fund = toneDb(add, from, to, hz, fs);
        NOTE("octave %d: %.1f Hz at %.1f dB, a semitone up %.1f dB, the note itself %.1f dB", oct, sub, at, off, fund);
        CHECK(at > -20.0);
        CHECK(at - off > 20.0);
        CHECK(at - fund > 25.0);
    }
}

TEST(sub_follows_midi_in_midi_mode) {
    const double fs = 48000.0;
    const auto x = saw(fs, 1.5, 110.0);
    Engine e;
    auto p = neutral();
    p.midiMode = true;
    p.subOn = true;
    p.subOctave = 0;
    e.prepare(fs, 2);
    e.setParams(p);
    e.reset();
    e.setMidiNote(65.41f, 1.0f);
    std::vector<float> out, add;
    run(e, x, out, &add);
    const size_t from = (size_t) (0.5 * fs);
    CHECK(toneDb(add, from, x.size(), 65.41, fs) - toneDb(add, from, x.size(), 110.0, fs) > 20.0);
}

TEST(root_boost_lifts_the_fundamental) {
    const double fs = 48000.0, hz = 55.0;
    const auto x = saw(fs, 2.0, hz);
    Engine e;
    auto p = neutral();
    p.rootOn = true;
    p.rootDb = 12.0f;
    p.rootWidth = 0.3f;
    e.prepare(fs, 2);
    e.setParams(p);
    e.reset();
    std::vector<float> out;
    run(e, x, out);
    const size_t from = (size_t) (0.6 * fs), to = x.size();
    const int L = e.latencySamples();
    const double f1 = toneDb(out, from, to, hz, fs) - toneDb(x, from - (size_t) L, to - (size_t) L, hz, fs);
    const double f4 = toneDb(out, from, to, hz * 4, fs) - toneDb(x, from - (size_t) L, to - (size_t) L, hz * 4, fs);
    NOTE("fundamental %+.1f dB, 4th harmonic %+.1f dB", f1, f4);
    CHECK(f1 > 9.0 && f1 < 12.5);
    CHECK(std::abs(f4) < 1.5);
}

TEST(harmonics_add_overtones_of_the_note) {
    const double fs = 48000.0, hz = 45.0;
    const auto x = sine(fs, 2.0, hz);
    Engine e;
    auto p = neutral();
    p.harmOn = true;
    p.harmDb = 0.0f;
    e.prepare(fs, 2);
    e.setParams(p);
    e.reset();
    std::vector<float> out, add;
    run(e, x, out, &add);
    const size_t from = (size_t) (0.6 * fs), to = x.size();
    const double h2 = toneDb(add, from, to, 2 * hz, fs), h3 = toneDb(add, from, to, 3 * hz, fs), h1 = toneDb(add, from, to, hz, fs);
    NOTE("added: 1st %.1f, 2nd %.1f, 3rd %.1f dB", h1, h2, h3);
    CHECK(h2 > -25.0 && h3 > -35.0);
    CHECK(h2 - h1 > 20.0);
}

TEST(auto_gain_keeps_the_level) {
    const double fs = 48000.0;
    const auto x = saw(fs, 6.0, 55.0, 0.2);
    Engine e;
    auto p = neutral();
    p.subOn = true;
    p.subDb = 6.0f;
    p.rootOn = true;
    p.drive = 0.5f;
    p.autoGain = true;
    e.prepare(fs, 2);
    e.setParams(p);
    e.reset();
    std::vector<float> out;
    run(e, x, out);
    const size_t from = (size_t) (4.0 * fs), to = x.size();
    const double d = rmsDb(out, from, to) - rmsDb(x, from, to);
    NOTE("level change with auto gain: %+.2f dB", d);
    CHECK(std::abs(d) < 1.0);
}

TEST(everything_on_is_block_size_independent_and_finite) {
    const double fs = 48000.0;
    auto x = saw(fs, 1.0, 55.0);
    const auto y = saw(fs, 1.0, 73.4);
    x.insert(x.end(), y.begin(), y.end());
    Params p;
    p.subOn = p.rootOn = p.resOn = p.harmOn = true;
    p.resQ = 1.0f; // self-oscillating
    p.drive = 0.6f; p.satType = SatType::Tube;
    p.comp = 0.7f;
    p.eqLowDb = 3; p.eqMidDb = -2; p.eqHighDb = 2;
    p.lowCutHz = 25; p.monoBelowHz = 120; p.mix = 0.8f;
    std::vector<float> a, b;
    {
        Engine e; e.prepare(fs, 2); e.setParams(p); e.reset();
        run(e, x, a, nullptr, 4096);
    }
    {
        Engine e; e.prepare(fs, 2); e.setParams(p); e.reset();
        // odd block sizes
        b = x;
        std::vector<float> r = x;
        size_t pos = 0; int bs = 13;
        while (pos < x.size()) {
            const int m = (int) std::min<size_t>((size_t) bs, x.size() - pos);
            float* ch[2] = { b.data() + pos, r.data() + pos };
            e.process(ch, 2, m);
            pos += (size_t) m;
            bs = bs * 7 % 997 + 1;
        }
    }
    bool same = true, finite = true;
    float peak = 0;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i] && same) NOTE("first difference at sample %zu: %.9g vs %.9g", i, a[i], b[i]);
        if (a[i] != b[i]) same = false;
        if (!std::isfinite(a[i])) finite = false;
        peak = std::max(peak, std::abs(a[i]));
    }
    CHECK(same);
    CHECK(finite);
    CHECK_MSG(peak < 4.0f, "peak %.2f", peak);
}
