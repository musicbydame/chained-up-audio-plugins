#include "DeMaster.h"
#include "Loudness.h"
#include "RefPlayer.h"
#include "TestHarness.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace eclipze;

namespace {
constexpr double kTwoPi = 6.283185307179586;

struct Stereo {
    std::vector<float> l, r;
    explicit Stereo(size_t n = 0) : l(n), r(n) {}
    size_t size() const { return l.size(); }
    void append(const Stereo& o) { l.insert(l.end(), o.l.begin(), o.l.end()); r.insert(r.end(), o.r.begin(), o.r.end()); }
};

Stereo sine(double fs, double seconds, double hz, double dbfs) {
    Stereo s((size_t) std::lround(fs * seconds));
    const double a = std::pow(10.0, dbfs / 20.0);
    for (size_t i = 0; i < s.size(); ++i) s.l[i] = s.r[i] = (float) (a * std::sin(kTwoPi * hz * (double) i / fs));
    return s;
}

double integrated(const Stereo& s, double fs) {
    const float* ch[2] = { s.l.data(), s.r.data() };
    return integratedLoudness(ch, 2, (long) s.size(), fs);
}

double peakDb(const std::vector<float>& x, size_t from, size_t to) {
    float p = 0;
    for (size_t i = from; i < to; ++i) p = std::max(p, std::abs(x[i]));
    return 20.0 * std::log10(p + 1e-12);
}
double rmsDb(const std::vector<float>& x, size_t from, size_t to) {
    double s = 0;
    for (size_t i = from; i < to; ++i) s += (double) x[i] * x[i];
    return 10.0 * std::log10(s / (double) (to - from) + 1e-24);
}

// A "mastered" drum loop: noise hits with a fast decay over a held bass note, then hard limited
// (gain up and clip), so the hits barely stand above the bass.
Stereo masteredLoop(double fs, double seconds) {
    Stereo s((size_t) (fs * seconds));
    qt::Rng rng(7);
    const double beat = 0.5;
    for (size_t i = 0; i < s.size(); ++i) {
        const double t = (double) i / fs, tb = std::fmod(t, beat);
        const double hit = rng.bipolar() * std::exp(-tb * 30.0) * 0.9;
        const double bass = 0.25 * std::sin(kTwoPi * 55.0 * t);
        const double x = std::tanh(4.0 * (hit + bass)) * 0.9;
        s.l[i] = s.r[i] = (float) x;
    }
    return s;
}
} // namespace

// ------------------------------------------------------------------------------------ loudness
// EBU Tech 3341 cases 1, 2 and 3 (stereo 1 kHz sines; the target tolerance is ±0.1 LU).

TEST(ebu3341_case1_minus23) {
    for (double fs : { 44100.0, 48000.0, 96000.0 }) {
        const double l = integrated(sine(fs, 20.0, 1000.0, -23.0), fs);
        CHECK_MSG(std::abs(l + 23.0) < 0.1, "fs %.0f: %.3f LUFS", fs, l);
    }
}

TEST(ebu3341_case2_minus33) {
    const double l = integrated(sine(48000.0, 20.0, 1000.0, -33.0), 48000.0);
    CHECK_MSG(std::abs(l + 33.0) < 0.1, "%.3f LUFS", l);
}

TEST(ebu3341_case3_gating) {
    const double fs = 48000.0;
    Stereo s = sine(fs, 10.0, 1000.0, -36.0);
    s.append(sine(fs, 60.0, 1000.0, -23.0));
    s.append(sine(fs, 10.0, 1000.0, -36.0));
    const double l = integrated(s, fs);
    CHECK_MSG(std::abs(l + 23.0) < 0.1, "%.3f LUFS", l);
}

TEST(meter_window_matches_integrated_on_steady_signal) {
    const double fs = 48000.0;
    Stereo s = sine(fs, 12.0, 1000.0, -18.0);
    LoudnessMeter m;
    m.prepare(fs);
    m.setWindowSeconds(10.0);
    const float* ch[2] = { s.l.data(), s.r.data() };
    // odd block sizes, like a host
    size_t pos = 0;
    int bs = 37;
    while (pos < s.size()) {
        const int n = (int) std::min<size_t>((size_t) bs, s.size() - pos);
        const float* p[2] = { ch[0] + pos, ch[1] + pos };
        m.process(p, 2, n);
        pos += (size_t) n;
        bs = bs * 7 % 1013 + 1;
    }
    CHECK_MSG(std::abs(m.windowLufs() + 18.0) < 0.1, "window %.3f", m.windowLufs());
    CHECK_MSG(std::abs(m.shortTermLufs() + 18.0) < 0.1, "short-term %.3f", m.shortTermLufs());
    CHECK(m.windowSecondsFilled() > 9.9);
}

TEST(meter_window_forgets_old_material) {
    const double fs = 48000.0;
    Stereo s = sine(fs, 10.0, 1000.0, -10.0);
    s.append(sine(fs, 6.0, 1000.0, -30.0));
    LoudnessMeter m;
    m.prepare(fs);
    m.setWindowSeconds(5.0);
    const float* ch[2] = { s.l.data(), s.r.data() };
    m.process(ch, 2, (int) s.size());
    CHECK_MSG(std::abs(m.windowLufs() + 30.0) < 0.2, "window %.3f", m.windowLufs());
}

TEST(mono_reads_as_dual_mono) {
    const double fs = 48000.0;
    Stereo s = sine(fs, 5.0, 1000.0, -20.0);
    const float* mono[1] = { s.l.data() };
    const float* stereo[2] = { s.l.data(), s.r.data() };
    CHECK(std::abs(integratedLoudness(mono, 1, (long) s.size(), fs) - integratedLoudness(stereo, 2, (long) s.size(), fs)) < 1e-6);
}

TEST(match_lowers_the_louder_side) {
    auto g = matchGains(-14.0, -8.0); // reference louder
    CHECK(std::abs(g.refDb + 6.0) < 1e-9 && g.mixDb == 0.0);
    g = matchGains(-9.0, -12.5); // mix louder
    CHECK(std::abs(g.mixDb + 3.5) < 1e-9 && g.refDb == 0.0);
    g = matchGains(kSilenceLufs, -8.0); // nothing measured yet: leave both alone
    CHECK(g.mixDb == 0.0 && g.refDb == 0.0);
    g = matchGains(-60.0, -5.0, 30.0);
    CHECK(std::abs(g.refDb + 30.0) < 1e-9);
}

// ------------------------------------------------------------------------------------ de-master

TEST(demaster_amount_zero_is_a_pure_delay) {
    const double fs = 48000.0;
    Stereo in = masteredLoop(fs, 2.0), out = in;
    DeMaster d;
    d.prepare(fs, 2);
    d.setAmount(0.0f);
    float* ch[2] = { out.l.data(), out.r.data() };
    d.process(ch, 2, (int) out.size());
    const int L = d.latencySamples();
    CHECK(L > 0);
    bool exact = true;
    for (size_t i = 0; i < in.size(); ++i) {
        const float expect = i >= (size_t) L ? in.l[i - (size_t) L] : 0.0f;
        if (out.l[i] != expect || out.r[i] != expect) { exact = false; break; }
    }
    CHECK(exact);
}

TEST(demaster_restores_punch) {
    const double fs = 48000.0;
    const Stereo in = masteredLoop(fs, 6.0);
    Stereo out = in;
    DeMaster d;
    d.prepare(fs, 2);
    d.setAmount(1.0f);
    float* ch[2] = { out.l.data(), out.r.data() };
    d.process(ch, 2, (int) out.size());
    const size_t from = (size_t) (2.0 * fs), to = in.size();
    const double crestIn = peakDb(in.l, from, to) - rmsDb(in.l, from, to);
    const double crestOut = peakDb(out.l, from, to) - rmsDb(out.l, from, to);
    NOTE("crest factor %.2f dB -> %.2f dB", crestIn, crestOut);
    CHECK_MSG(crestOut - crestIn > 3.0, "only %.2f dB more punch", crestOut - crestIn);
    CHECK(peakDb(out.l, 0, to) < peakDb(in.l, 0, to) + DeMaster::kMaxBoostDb + 0.01);
}

TEST(demaster_leaves_steady_tones_alone) {
    const double fs = 48000.0;
    for (double hz : { 40.0, 110.0, 1000.0 }) {
        const Stereo in = sine(fs, 6.0, hz, -6.0);
        Stereo out = in;
        DeMaster d;
        d.prepare(fs, 2);
        d.setAmount(1.0f);
        float* ch[2] = { out.l.data(), out.r.data() };
        d.process(ch, 2, (int) out.size());
        const size_t from = (size_t) (3.0 * fs), to = in.size();
        const double diff = rmsDb(out.l, from, to) - rmsDb(in.l, from, to);
        CHECK_MSG(std::abs(diff) < 0.25, "%.0f Hz changed by %.2f dB", hz, diff);
    }
}

// ------------------------------------------------------------------------------------ playback

TEST(player_same_rate_is_bit_exact) {
    RefAudio a;
    a.sampleRate = 48000.0;
    qt::Rng rng(3);
    for (int i = 0; i < 48000; ++i) { a.ch[0].push_back((float) rng.bipolar()); a.ch[1].push_back((float) rng.bipolar()); }
    RefPlayer p;
    p.prepare(48000.0, 48000.0);
    std::vector<float> l(1000), r(1000);
    float* out[2] = { l.data(), r.data() };
    p.render(a, 47500.0 / 48000.0, out, 2, 1000); // wraps around the end
    bool exact = true;
    for (int i = 0; i < 1000; ++i)
        if (l[(size_t) i] != a.ch[0][(size_t) ((47500 + i) % 48000)] || r[(size_t) i] != a.ch[1][(size_t) ((47500 + i) % 48000)]) exact = false;
    CHECK(exact);
}

TEST(player_resamples_cleanly) {
    for (auto rates : { std::pair<double, double> { 44100.0, 48000.0 }, { 96000.0, 48000.0 }, { 48000.0, 44100.0 } }) {
        const double src = rates.first, host = rates.second, hz = 997.0;
        RefAudio a;
        a.sampleRate = src;
        for (int i = 0; i < (int) src; ++i) a.ch[0].push_back((float) (0.5 * std::sin(kTwoPi * hz * i / src)));
        RefPlayer p;
        p.prepare(src, host);
        const int n = 4000;
        std::vector<float> out(n), ideal(n);
        float* o[1] = { out.data() };
        const double start = 0.25;
        p.render(a, start, o, 1, n);
        for (int i = 0; i < n; ++i) ideal[(size_t) i] = (float) (0.5 * std::sin(kTwoPi * hz * (start + i / host)));
        const double err = qt::errorDb(out.data(), ideal.data(), (size_t) n);
        CHECK_MSG(err < -80.0, "%.0f -> %.0f Hz: error %.1f dB", src, host, err);
    }
}

TEST(player_mono_feeds_both_outputs) {
    RefAudio a;
    a.sampleRate = 48000.0;
    for (int i = 0; i < 100; ++i) a.ch[0].push_back((float) i);
    RefPlayer p;
    p.prepare(48000.0, 48000.0);
    std::vector<float> l(10), r(10);
    float* out[2] = { l.data(), r.data() };
    p.render(a, 0.0, out, 2, 10);
    CHECK(l == r && l[3] == 3.0f);
}

TEST(ref_player_wraps_a_position_just_before_zero) {
    // seconds * rate slightly below 0 must not land on index len (one past the end)
    RefAudio a;
    a.sampleRate = 48000.0;
    a.ch[0].assign(48000 * 30, 0.25f); // 30 s, so len + a tiny negative rounds to len
    a.ch[1] = a.ch[0];
    RefPlayer p;
    p.prepare(48000.0, 48000.0);
    float l[64], r[64];
    float* out[2] = { l, r };
    p.render(a, -1e-16, out, 2, 64); // x 48000 = -4.8e-12, below the spacing of doubles near len
    bool ok = true;
    for (int i = 0; i < 64; ++i) ok = ok && std::abs(l[i] - 0.25f) < 1e-3f && std::abs(r[i] - 0.25f) < 1e-3f;
    CHECK(ok);
}
