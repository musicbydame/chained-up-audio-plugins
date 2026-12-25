#include "Ducker.h"
#include "TestHarness.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace recoil;

namespace {

constexpr double kFs = 48000.0;

std::vector<float> sine(double f, double amp, size_t n, double phase = 0.0) {
    std::vector<float> v(n);
    for (size_t i = 0; i < n; ++i) v[i] = (float) (amp * std::sin(2 * M_PI * f * (double) i / kFs + phase));
    return v;
}

void add(std::vector<float>& a, const std::vector<float>& b) {
    for (size_t i = 0; i < a.size(); ++i) a[i] += b[i];
}

// Runs a mono main signal (and optional mono sidechain) through a fresh ducker in blocks.
std::vector<float> run(const DuckerParams& p, std::vector<float> main, const std::vector<float>* sc, int block = 256,
                       Ducker* keep = nullptr) {
    Ducker local;
    Ducker& d = keep ? *keep : local;
    d.setParams(p);
    d.prepare(kFs, 1);
    for (size_t pos = 0; pos < main.size(); pos += (size_t) block) {
        const int n = (int) std::min<size_t>((size_t) block, main.size() - pos);
        float* io = main.data() + pos;
        const float* s = sc ? sc->data() + pos : nullptr;
        d.process(&io, 1, sc ? &s : nullptr, sc ? 1 : 0, n);
    }
    return main;
}

// Amplitude of the component at f over [a, b).
double amplitude(const std::vector<float>& v, double f, size_t a, size_t b) {
    double sc = 0, cc = 0;
    for (size_t i = a; i < b; ++i) {
        const double ph = 2 * M_PI * f * (double) i / kFs;
        sc += v[i] * std::sin(ph); cc += v[i] * std::cos(ph);
    }
    return 2.0 / (double) (b - a) * std::sqrt(sc * sc + cc * cc);
}

double db(double x) { return 20.0 * std::log10(std::max(x, 1e-12)); }

} // namespace

TEST(ducker_is_bit_transparent_without_a_kick) {
    qt::Rng rng(7);
    const size_t n = (size_t) kFs;
    std::vector<float> x(n);
    for (auto& s : x) s = (float) (rng.next() * 2.0 - 1.0) * 0.5f;
    DuckerParams p;
    p.lookaheadMs = 5.0f;
    const int L = Ducker::lookaheadSamples(p.lookaheadMs, kFs);

    const std::vector<float> silent(n, 0.0f);
    for (const std::vector<float>* sc : { (const std::vector<float>*) nullptr, &silent }) {
        const auto y = run(p, x, sc);
        size_t bad = 0;
        for (size_t i = 0; i < n; ++i) {
            const float want = i >= (size_t) L ? x[i - (size_t) L] : 0.0f;
            if (y[i] != want) ++bad;
        }
        CHECK_MSG(bad == 0, "%zu samples differ from the delayed input (sidechain %s)", bad, sc ? "silent" : "absent");
    }
}

TEST(ducker_wakes_mid_interval_and_renders_the_filter_tail) {
    std::vector<float> x(4096), kick(4096, 0.5f);
    x[1013] = 0.75f;
    DuckerParams p;
    p.thresholdDb = -45.0f;
    p.lookaheadMs = 5.0f;
    const int onset = 1013 + Ducker::lookaheadSamples(p.lookaheadMs, kFs);
    const auto y = run(p, x, &kick);
    CHECK(y == run(p, x, &kick, 7));
    CHECK(std::all_of(y.begin(), y.begin() + onset, [](float v) { return v == 0.0f; }));
    CHECK(y[onset] != 0.0f);
    CHECK(std::any_of(y.begin() + onset + 32, y.end(), [](float v) { return v != 0.0f; }));
}

TEST(ducker_cuts_the_kick_frequencies_and_leaves_the_rest) {
    const size_t n = (size_t) kFs * 2;
    auto bass = sine(50.0, 0.3, n);
    add(bass, sine(800.0, 0.3, n, 0.7));
    const auto kick = sine(50.0, 0.5, n, 1.3); // steady, well above the -18 dB threshold
    DuckerParams p;
    p.depthDb = 12.0f;
    p.lookaheadMs = 0.0f;
    const auto y = run(p, bass, &kick);
    const size_t a = n / 2;
    const double g50 = db(amplitude(y, 50.0, a, n) / amplitude(bass, 50.0, a, n));
    const double g400 = db(amplitude(y, 800.0, a, n) / amplitude(bass, 800.0, a, n));
    NOTE("50 Hz (under the kick): %.2f dB, 800 Hz (bass harmonic, above the 320 Hz split): %.2f dB", g50, g400);
    CHECK_MSG(g50 < -10.5 && g50 > -13.5, "50 Hz cut %.2f dB, want about -12", g50);
    CHECK_MSG(g400 > -0.5, "800 Hz cut %.2f dB, want untouched", g400);
}

TEST(ducker_uniform_cut_is_flat) {
    float cuts[Ducker::kBands];
    std::fill(cuts, cuts + Ducker::kBands, -12.0f);
    double lo = 0, hi = -100;
    for (double f = 40.0; f <= 320.0; f *= 1.02) {
        const double r = Ducker::responseDb(cuts, f, kFs);
        lo = std::min(lo, r); hi = std::max(hi, r);
    }
    NOTE("all bands at -12 dB: response %.2f .. %.2f dB between 40 and 320 Hz", lo, hi);
    CHECK_MSG(lo > -13.0 && hi < -11.0, "response %.2f .. %.2f, want -12 +-1", lo, hi);
}

TEST(ducker_display_curve_matches_audio) {
    // Steady kick at 50 Hz: the cuts settle, then the measured gain at several bass
    // frequencies must match responseDb() for the cuts the UI would read.
    const size_t n = (size_t) kFs * 2;
    const auto kick = sine(50.0, 0.25, n, 0.4);
    DuckerParams p;
    p.depthDb = 15.0f;
    p.lookaheadMs = 0.0f;
    double worst = 0.0;
    for (double f : { 31.5, 45.0, 50.0, 71.0, 100.0, 160.0, 250.0 }) {
        Ducker d;
        const auto bass = sine(f, 0.2, n);
        const auto y = run(p, bass, &kick, 256, &d);
        float cuts[Ducker::kBands];
        for (int i = 0; i < Ducker::kBands; ++i) cuts[i] = d.cutDb(i);
        const double measured = db(amplitude(y, f, n / 2, n) / amplitude(bass, f, n / 2, n));
        const double drawn = Ducker::responseDb(cuts, f, kFs);
        worst = std::max(worst, std::fabs(measured - drawn));
        NOTE("%6.1f Hz: audio %.3f dB, display %.3f dB", f, measured, drawn);
    }
    CHECK_MSG(worst < 0.1, "worst mismatch %.3f dB", worst);
}

TEST(ducker_recovers_to_bit_transparent_after_the_kick) {
    const size_t n = (size_t) kFs * 2;
    qt::Rng rng(3);
    std::vector<float> x(n);
    for (auto& s : x) s = (float) (rng.next() * 2.0 - 1.0) * 0.3f;
    std::vector<float> kick(n, 0.0f);
    const auto burst = sine(55.0, 0.8, (size_t) (0.15 * kFs));
    std::copy(burst.begin(), burst.end(), kick.begin() + (size_t) (0.2 * kFs));
    DuckerParams p;
    p.lookaheadMs = 0.0f;
    const auto y = run(p, x, &kick);
    size_t lastDiff = 0;
    for (size_t i = 0; i < n; ++i) if (y[i] != x[i]) lastDiff = i;
    const double ms = 1000.0 * (double) lastDiff / kFs;
    NOTE("output identical to the input again from %.0f ms (kick ends at 350 ms)", ms);
    CHECK_MSG(ms < 1500.0, "still processing at %.0f ms", ms);
}

TEST(ducker_output_is_independent_of_block_size) {
    const size_t n = (size_t) kFs;
    qt::Rng rng(11);
    std::vector<float> x(n), kick(n, 0.0f);
    for (auto& s : x) s = (float) (rng.next() * 2.0 - 1.0) * 0.3f;
    for (size_t k = 0; k < 4; ++k) {
        const auto burst = sine(60.0, 0.7, (size_t) (0.12 * kFs));
        std::copy(burst.begin(), burst.end(), kick.begin() + (size_t) ((0.05 + 0.24 * (double) k) * kFs));
    }
    DuckerParams p;
    const auto ref = run(p, x, &kick, 64);
    for (int block : { 1, 17, 512, 4096 }) {
        const auto y = run(p, x, &kick, block);
        size_t bad = 0;
        for (size_t i = 0; i < n; ++i) if (y[i] != ref[i]) ++bad;
        CHECK_MSG(bad == 0, "block %d: %zu samples differ", block, bad);
    }
}

TEST(ducker_lookahead_catches_the_kick_onset) {
    // Bass: steady 50 Hz. Kick: a 50 Hz burst from 500 ms. The bass level is measured over one
    // full 50 Hz cycle centred on times relative to the kick onset, in output time (after the
    // lookahead delay), against the delayed input.
    const size_t n = (size_t) kFs;
    const size_t onset = (size_t) (0.5 * kFs);
    const auto bass = sine(50.0, 0.3, n);
    std::vector<float> kick(n, 0.0f);
    const auto burst = sine(50.0, 0.8, (size_t) (0.2 * kFs));
    std::copy(burst.begin(), burst.end(), kick.begin() + (long) onset);
    const size_t half = (size_t) (0.010 * kFs);
    double atOnset[3] {};
    int k = 0;
    for (float la : { 0.0f, 5.0f, 10.0f }) {
        DuckerParams p;
        p.depthDb = 12.0f;
        p.lookaheadMs = la;
        const size_t L = (size_t) Ducker::lookaheadSamples(la, kFs);
        auto y = run(p, bass, &kick);
        std::vector<float> ref(n, 0.0f);
        for (size_t i = L; i < n; ++i) ref[i] = bass[i - L];
        char line[160];
        int w = std::snprintf(line, sizeof line, "lookahead %4.1f ms, cut at", la);
        for (int ms : { -10, 0, 10, 20, 40 }) {
            const size_t c = onset + L + (size_t) ((long) ms * (long) kFs / 1000);
            const double g = db(amplitude(y, 50.0, c - half, c + half) / amplitude(ref, 50.0, c - half, c + half));
            if (ms == 0) atOnset[k] = g;
            w += std::snprintf(line + w, sizeof line - (size_t) w, " %+d ms: %.1f dB ", ms, g);
        }
        NOTE("%s", line);
        ++k;
    }
    CHECK_MSG(atOnset[2] < atOnset[0] - 1.0, "10 ms lookahead should cut deeper at the onset (%.2f vs %.2f dB)", atOnset[2], atOnset[0]);
}

namespace {
// Runs mono main (+ optional sidechain) with a host transport at the given tempo.
std::vector<float> runWithTransport(const DuckerParams& p, std::vector<float> main, const std::vector<float>* sc, double bpm) {
    Ducker d;
    d.setParams(p);
    d.prepare(kFs, 1);
    if (p.curve != Curve::Follow) { // the plug-in hands the engine the selected curve's table
        float table[CurveShape::kTableSize];
        CurveShape::preset(p.curve).toTable(table);
        d.setCurveTable(table);
    }
    const int block = 256;
    for (size_t pos = 0; pos < main.size(); pos += (size_t) block) {
        const int n = (int) std::min<size_t>((size_t) block, main.size() - pos);
        d.setTransport((double) pos / kFs * bpm / 60.0, bpm, true);
        float* io = main.data() + pos;
        const float* s = sc ? sc->data() + pos : nullptr;
        d.process(&io, 1, sc ? &s : nullptr, sc ? 1 : 0, n);
    }
    return main;
}
} // namespace

TEST(ducker_sync_mode_pumps_on_the_beat_without_a_sidechain) {
    const double bpm = 120.0; // one beat = 500 ms
    const size_t n = (size_t) (kFs * 2.0);
    auto bass = sine(50.0, 0.3, n);
    add(bass, sine(800.0, 0.3, n, 0.7));
    DuckerParams p;
    p.trigger = Trigger::Sync;
    p.curve = Curve::Pump;
    p.lengthBeats = 1.0f;
    p.depthDb = 12.0f;
    const auto y = runWithTransport(p, bass, nullptr, bpm);
    // beat 3 starts at 1.0 s: just after it the 50 Hz is cut hard, late in the beat it is back
    auto gainAt = [&](double f, double t0, double t1) {
        const size_t a = (size_t) (t0 * kFs), b = (size_t) (t1 * kFs);
        return db(amplitude(y, f, a, b) / amplitude(bass, f, a, b));
    };
    const double early = gainAt(50.0, 1.0, 1.04), late = gainAt(50.0, 1.40, 1.48), hi = gainAt(800.0, 1.0, 1.5);
    NOTE("sync pump at 120 BPM: 50 Hz %.1f dB at the beat, %.1f dB late in it; 800 Hz %.2f dB", early, late, hi);
    CHECK_MSG(early < -8.0, "the beat should duck the low end (%.1f dB)", early);
    CHECK_MSG(late > -1.5, "the low end should be back late in the beat (%.1f dB)", late);
    CHECK_MSG(hi > -0.6, "above the 320 Hz split nothing should move (%.2f dB)", hi);
}

TEST(ducker_audio_curve_plays_its_shape_after_the_kick) {
    // A short kick at 500 ms. "Long" holds the duck for most of a beat after the kick has gone;
    // "Follow" lets go soon after the kick ends.
    const double bpm = 120.0;
    const size_t n = (size_t) kFs;
    const auto bass = sine(50.0, 0.3, n);
    std::vector<float> kick(n, 0.0f);
    const auto burst = sine(50.0, 0.8, (size_t) (0.06 * kFs));
    std::copy(burst.begin(), burst.end(), kick.begin() + (long) (0.5 * kFs));
    auto cutAfter = [&](Curve c) {
        DuckerParams p;
        p.curve = c;
        p.lengthBeats = 1.0f;
        p.lookaheadMs = 0.0f;
        const auto y = runWithTransport(p, bass, &kick, bpm);
        const size_t a = (size_t) (0.78 * kFs), b = (size_t) (0.82 * kFs); // 280-320 ms after the kick
        return db(amplitude(y, 50.0, a, b) / amplitude(bass, 50.0, a, b));
    };
    const double longCut = cutAfter(Curve::Long), followCut = cutAfter(Curve::Follow);
    NOTE("300 ms after a 60 ms kick: Long %.1f dB, Follow %.1f dB", longCut, followCut);
    CHECK_MSG(longCut < -8.0, "Long should still be ducking (%.1f dB)", longCut);
    CHECK_MSG(followCut > -3.0, "Follow should have let go (%.1f dB)", followCut);
}

TEST(ducker_sync_mode_has_no_latency) {
    DuckerParams p;
    p.trigger = Trigger::Sync;
    Ducker d;
    d.setParams(p);
    d.prepare(kFs, 2);
    CHECK_MSG(d.latencySamples() == 0, "sync latency %d samples", d.latencySamples());
}

TEST(ducker_curves_start_full_and_end_at_zero) {
    for (int c = (int) Curve::Pump; c < (int) Curve::Custom; ++c) {
        const double start = Ducker::curveShape((Curve) c, 0.0), end = Ducker::curveShape((Curve) c, 0.999);
        const double peak = [&] { double m = 0; for (int i = 0; i < 100; ++i) m = std::max(m, Ducker::curveShape((Curve) c, i / 100.0)); return m; }();
        CHECK_MSG(peak > 0.99 && peak <= 1.0, "curve %d peaks at %.3f", c, peak);
        CHECK_MSG(end < 0.02, "curve %d ends at %.3f", c, end);
        if (c != (int) Curve::Swell) CHECK_MSG(start > 0.99, "curve %d starts at %.3f", c, start);
    }
}

TEST(curve_shape_bends_and_edits) {
    // a straight segment is linear; positive tension starts slow, negative starts fast
    CHECK(std::fabs(CurveShape::bend(0.5f, 0.0f) - 0.5f) < 1e-6f);
    CHECK(CurveShape::bend(0.5f, 0.6f) < 0.2f);
    CHECK(CurveShape::bend(0.5f, -0.6f) > 0.8f);
    // tensionThrough puts the halfway point where asked
    for (float mid : { 0.15f, 0.5f, 0.85f }) {
        const float k = CurveShape::tensionThrough(1.0f, 0.0f, mid);
        const float got = 1.0f + (0.0f - 1.0f) * CurveShape::bend(0.5f, k);
        CHECK_MSG(std::fabs(got - mid) < 0.01f, "mid %.2f -> %.3f", mid, got);
    }
    // editing keeps the ends pinned and points sorted
    CurveShape s = CurveShape::preset(Curve::Linear);
    const int i = s.add(0.3f, 0.9f);
    CHECK(i == 1 && s.count == 3);
    s.move(i, 2.0f, 0.5f); // can't pass the last point
    CHECK(s.pts[1].t < 1.0f && s.pts[2].t == 1.0f);
    s.move(0, 0.5f, 0.7f); // the first point only moves up and down
    CHECK(s.pts[0].t == 0.0f && std::fabs(s.pts[0].v - 0.7f) < 1e-6f);
    CHECK(!s.remove(0) && !s.remove(s.count - 1) && s.remove(1) && s.count == 2);
    // saving and loading gives the same curve
    CurveShape t = CurveShape::preset(Curve::Tight), u;
    CHECK(CurveShape::fromString(t.toString(), u));
    double worst = 0;
    for (int k = 0; k <= 100; ++k) worst = std::max(worst, (double) std::fabs(t.eval(k / 100.0f) - u.eval(k / 100.0f)));
    CHECK_MSG(worst < 1e-3, "round trip differs by %.5f", worst);
    CHECK(!CurveShape::fromString("garbage", u));
}

TEST(ducker_plays_a_drawn_curve) {
    // Sync mode with a custom curve: full duck for the first half of the beat, none after.
    const double bpm = 120.0;
    const size_t n = (size_t) (kFs * 2.0);
    const auto bass = sine(50.0, 0.3, n);
    CurveShape c;
    c.count = 0;
    c.pts[(size_t) c.count++] = { 0.0f, 1.0f, 0.0f };
    c.pts[(size_t) c.count++] = { 0.48f, 1.0f, 0.0f };
    c.pts[(size_t) c.count++] = { 0.52f, 0.0f, 0.0f };
    c.pts[(size_t) c.count++] = { 1.0f, 0.0f, 0.0f };
    DuckerParams p;
    p.trigger = Trigger::Sync;
    p.curve = Curve::Custom;
    p.lengthBeats = 1.0f;
    Ducker d;
    d.setParams(p);
    d.prepare(kFs, 1);
    float table[CurveShape::kTableSize];
    c.toTable(table);
    d.setCurveTable(table);
    std::vector<float> y = bass;
    for (size_t pos = 0; pos < n; pos += 256) {
        const int m = (int) std::min<size_t>(256, n - pos);
        d.setTransport((double) pos / kFs * bpm / 60.0, bpm, true);
        float* io = y.data() + pos;
        d.process(&io, 1, nullptr, 0, m);
    }
    auto gainAt = [&](double t0, double t1) {
        const size_t a = (size_t) (t0 * kFs), b = (size_t) (t1 * kFs);
        return db(amplitude(y, 50.0, a, b) / amplitude(bass, 50.0, a, b));
    };
    const double first = gainAt(1.04, 1.20), second = gainAt(1.32, 1.48);
    NOTE("drawn curve: first half of the beat %.1f dB, second half %.1f dB", first, second);
    CHECK_MSG(first < -9.0, "first half should be ducked (%.1f dB)", first);
    CHECK_MSG(second > -1.0, "second half should be untouched (%.1f dB)", second);
}

TEST(ducker_split_ducks_below_it_and_passes_above) {
    // Sync, Gate curve (down for most of the beat). Three tones: 60 Hz, 150 Hz and 2 kHz.
    // Split at 320 Hz (Kickstart's default): the two lows duck, 2 kHz passes untouched.
    // Split off: everything ducks, 2 kHz included.
    const double bpm = 120.0;
    const size_t n = (size_t) (kFs * 2.0);
    auto measure = [&](bool split, double f) {
        const auto x = sine(f, 0.3, n);
        DuckerParams p;
        p.trigger = Trigger::Sync;
        p.curve = Curve::Gate;
        p.split = split;
        p.splitHz = 320.0f;
        const auto y = runWithTransport(p, x, nullptr, bpm);
        const size_t a = (size_t) (1.05 * kFs), b = (size_t) (1.30 * kFs);
        return db(amplitude(y, f, a, b) / amplitude(x, f, a, b));
    };
    const double on60 = measure(true, 60), on150 = measure(true, 150), on2k = measure(true, 2000);
    const double off60 = measure(false, 60), off2k = measure(false, 2000);
    NOTE("split 320 Hz: 60 Hz %.1f dB, 150 Hz %.1f dB, 2 kHz %.1f dB;  split off: 60 Hz %.1f dB, 2 kHz %.1f dB",
         on60, on150, on2k, off60, off2k);
    CHECK_MSG(on60 < -9.0 && on150 < -9.0, "below the split should duck (%.1f, %.1f dB)", on60, on150);
    CHECK_MSG(on2k > -0.5, "above the split should pass (%.1f dB)", on2k);
    CHECK_MSG(off60 < -9.0 && off2k < -9.0, "with the split off everything ducks (%.1f, %.1f dB)", off60, off2k);
}

// Clicks: ducking must change the gain smoothly. A 50 Hz bass ducked smoothly has next to nothing
// above 2 kHz; gain steps (and a duck that lets go and grabs again when a kick retriggers the curve)
// spray energy up there. Kicks come every half beat with a one-beat curve, so curves retrigger.
namespace {
// Peak level above ~2 kHz (two cascaded 2nd-order Butterworth high-passes), in dB re 1.0.
double hfPeakDb(const std::vector<float>& v, size_t a, size_t b) {
    const double w = 2 * M_PI * 2000.0 / kFs, cw = std::cos(w), al = std::sin(w) / (2 * 0.7071);
    const double b0 = (1 + cw) / 2 / (1 + al), b1 = -(1 + cw) / (1 + al), a1 = -2 * cw / (1 + al), a2 = (1 - al) / (1 + al);
    double x1[2] {}, x2[2] {}, y1[2] {}, y2[2] {}, m = 0.0;
    for (size_t i = 0; i < b; ++i) {
        double x = v[i];
        for (int s = 0; s < 2; ++s) {
            const double y = b0 * x + b1 * x1[s] + b0 * x2[s] - a1 * y1[s] - a2 * y2[s];
            x2[s] = x1[s]; x1[s] = x; y2[s] = y1[s]; y1[s] = y; x = y;
        }
        if (i >= a) m = std::max(m, std::fabs(x));
    }
    return 20.0 * std::log10(std::max(m, 1e-12));
}
std::vector<float> kickTrain(size_t n, double every) {
    std::vector<float> k(n, 0.0f);
    double ph = 0.0;
    for (size_t i = 0; i < n; ++i) {
        const double t = std::fmod((double) i / kFs, every);
        const double f = 48.0 + 112.0 * std::exp(-t * 40.0);
        ph += 2 * M_PI * f / kFs;
        k[i] = (float) (0.9 * std::sin(ph) * std::exp(-t * 9.0));
    }
    return k;
}
} // namespace

TEST(ducker_ducks_without_clicks) {
    const size_t n = (size_t) (2.0 * kFs);
    const auto bass = sine(50.0, 0.5, n);
    const auto kick = kickTrain(n, 0.25); // a kick every 1/8 at 120 BPM
    // limit: -60 dB re full scale (54 dB under the bass). The 0.1 ms attack asks for a 24 dB duck
    // in well under a millisecond, which has some energy up there by nature (it was -26 dB, a
    // loud click, before the cuts were ramped); it gets its own bar so it can't regress.
    struct Case { const char* name; Curve c; float attack; double limit; } cases[] = {
        { "follow, 0.1 ms attack", Curve::Follow, 0.1f, -50.0 }, { "follow, 1 ms attack", Curve::Follow, 1.0f, -60.0 },
        { "pump retriggered", Curve::Pump, 1.0f, -60.0 }, { "gate retriggered", Curve::Gate, 1.0f, -60.0 } };
    for (const auto& c : cases) {
        DuckerParams p;
        p.curve = c.c;
        p.attackMs = c.attack;
        p.depthDb = 24.0f;
        p.lengthBeats = 1.0f; // a beat long, kicks every half beat: always retriggers mid-curve
        p.lookaheadMs = 5.0f;
        const auto y = runWithTransport(p, bass, &kick, 120.0);
        const double hf = hfPeakDb(y, (size_t) (0.1 * kFs), n);
        NOTE("%s: peak above 2 kHz %.1f dB (bass at -6 dB)", c.name, hf);
        CHECK_MSG(hf < c.limit, "%s clicks (%.1f dB above 2 kHz)", c.name, hf);
    }
}

TEST(scope_keeps_trigger_and_kick_together_with_lookahead) {
    const auto kick = kickTrain(4800, 0.5);
    auto offset = [&](float lookahead) {
        DuckerParams p;
        p.lookaheadMs = lookahead;
        Ducker d;
        run(p, std::vector<float>(kick.size()), &kick, 127, &d);
        ScopeFrame frames[160];
        const int n = d.popScope(frames, 160);
        int onset = -1, trigger = -1;
        for (int i = 0; i < n; ++i) {
            if (onset < 0 && frames[i].kickMax > 0.01f) onset = i;
            if (trigger < 0 && frames[i].curvePhase < 0.5f) trigger = i;
        }
        CHECK(onset >= 0 && trigger >= 0);
        return trigger - onset;
    };
    const int baseline = offset(0);
    for (float ms : { 2.f, 5.f, 10.f, 20.f }) {
        const int drift = offset(ms) - baseline;
        CHECK_MSG(std::abs(drift) <= 1, "lookahead %.0f ms shifted the kick by %d columns", ms, drift);
    }
}

// ---- phase align

namespace {
// Runs in blocks and, like the plug-in's message thread, applies what Auto asks for.
std::vector<float> runAuto(DuckerParams& p, std::vector<float> bass, const std::vector<float>& kick, Ducker& d, int& moves) {
    d.setParams(p);
    d.prepare(kFs, 1);
    for (size_t pos = 0; pos < bass.size(); pos += 256) {
        const int n = (int) std::min<size_t>(256, bass.size() - pos);
        float* io = bass.data() + pos;
        const float* s = kick.data() + pos;
        d.process(&io, 1, &s, 1, n);
        if (const int deg = d.phase().takeSuggestion(); deg >= 0) { p.phaseDeg = (float) deg; ++moves; d.setParams(p); }
    }
    return bass;
}

// The match of what really comes out, over the last two seconds.
double heardMatch(const std::vector<float>& out, const std::vector<float>& kick, const Ducker& d) {
    double kk = 0, yy = 0, ky = 0;
    for (size_t i = out.size() - (size_t) kFs * 2; i < out.size(); ++i) {
        const double k = kick[i - (size_t) d.latencySamples()], y = out[i];
        kk += k * k; yy += y * y; ky += k * y;
    }
    return 2.0 * ky / (kk + yy);
}

// The kick's own low end as a bass, turned: a clash whose answer is known.
std::vector<float> turnedKick(const std::vector<float>& kick, double deg) {
    std::vector<float> b(kick.size());
    PhaseAlign::turn(kick.data(), b.data(), (int) kick.size(), deg, kFs);
    return b;
}
} // namespace

TEST(phase_turns_the_bass_by_the_angle_and_keeps_its_level) {
    const size_t n = (size_t) kFs;
    const auto x = sine(60.0, 0.5, n);
    for (float deg : { 0.0f, 45.0f, 90.0f, 135.0f, 180.0f, 270.0f }) {
        DuckerParams p;
        p.lookaheadMs = 0.0f;
        p.phaseDeg = deg;
        const auto y = run(p, x, nullptr);
        const auto want = sine(60.0, 0.5, n, -deg * M_PI / 180.0);
        double worst = 0.0;
        for (size_t i = n / 2; i < n; ++i) worst = std::max(worst, (double) std::fabs(y[i] - want[i]));
        CHECK_MSG(worst < 0.002, "%.0f degrees is off by %.4f", deg, worst);
        if (deg == 0.0f || deg == 180.0f) {
            size_t bad = 0;
            for (size_t i = 0; i < n; ++i) bad += y[i] != (deg == 0.0f ? x[i] : -x[i]);
            CHECK_MSG(bad == 0, "%.0f degrees must be exact, %zu samples differ", deg, bad);
        }
    }
}

TEST(phase_glides_without_clicks_or_dropouts) {
    const auto x = sine(50.0, 0.5, (size_t) kFs * 6);
    for (bool slow : { false, true }) {
        Ducker d;
        DuckerParams p;
        p.lookaheadMs = 0.0f;
        p.phaseAuto = slow;
        d.setParams(p);
        d.prepare(kFs, 1);
        auto y = x;
        // through both seams, both ways, and a change of mind halfway
        const float targets[] = { 0, 180, 350, 20, 340, 170, 190, 90, 270, 0 };
        for (size_t pos = 0, b = 0; pos < y.size(); pos += 64, ++b) {
            p.phaseDeg = targets[std::min<size_t>(9, b * 64 / 14400)];
            d.setParams(p);
            float* io = y.data() + pos;
            d.process(&io, 1, nullptr, 0, 64);
        }
        const double hf = hfPeakDb(y, 4800, y.size());
        double quietest = 1.0;
        for (size_t i = 4800; i + 960 < y.size(); i += 480) // one cycle at a time
            quietest = std::min(quietest, (double) *std::max_element(y.begin() + (long) i, y.begin() + (long) i + 960));
        NOTE("%s glide: peak above 2 kHz %.1f dB, quietest cycle %.2f (bass 0.50)", slow ? "auto" : "manual", hf, quietest);
        CHECK_MSG(hf < -60.0, "phase glide clicks (%.1f dB above 2 kHz)", hf);
        CHECK_MSG(quietest > 0.45, "the bass drops to %.2f during a glide", quietest);
        CHECK(std::equal(y.end() - 4800, y.end(), x.end() - 4800)); // back at 0: exact again
    }
}

TEST(phase_auto_finds_the_angle_then_holds) {
    const auto kick = kickTrain((size_t) kFs * 8, 0.5);
    for (double off : { 180.0, 90.0, 250.0 }) {
        DuckerParams p;
        p.depthDb = 0.0f;
        p.phaseAuto = true;
        Ducker d;
        int moves = 0;
        const double after = heardMatch(runAuto(p, turnedKick(kick, off), kick, d, moves), kick, d);
        NOTE("clash of %.0f degrees: auto turned %.0f, match %.2f before, %.2f after", off, p.phaseDeg, d.phase().preMatch(), after);
        CHECK_MSG(std::fabs(d.phase().postMatch(p.phaseDeg) - after) < 0.06, "the reading says %.2f, the output is %.2f", d.phase().postMatch(p.phaseDeg), after);
        CHECK_MSG(moves == 1, "auto moved %d times on a steady loop", moves);
        CHECK(!d.phase().listening());
        CHECK(d.phase().hearsKick());
        double best = -1.0; // what the best fixed angle reaches (a swept kick can't always be undone fully)
        for (int deg = 0; deg < 360; deg += 10) {
            DuckerParams q;
            q.depthDb = 0.0f;
            q.phaseDeg = (float) deg;
            Ducker fixed;
            const auto y = run(q, turnedKick(kick, off), &kick, 256, &fixed);
            best = std::max(best, heardMatch(y, kick, fixed));
        }
        CHECK_MSG(after > best - 0.03, "auto reaches %.2f, the best angle %.2f", after, best);
        CHECK(after > d.phase().preMatch() + 0.5);
    }
}

TEST(phase_auto_leaves_a_good_match_a_ducked_bass_and_a_loaded_session_alone) {
    const auto kick = kickTrain((size_t) kFs * 8, 0.5);
    auto movesFor = [&](std::vector<float> bass, float depth, bool loaded) {
        DuckerParams p;
        p.depthDb = depth;
        p.phaseAuto = true;
        p.thresholdDb = -40.0f;
        p.split = false;
        p.precision = 0.0f;
        p.curve = Curve::Follow;
        p.holdMs = 200.0f;
        Ducker d;
        if (loaded) d.phase().holdAuto(true);
        int moves = 0;
        runAuto(p, std::move(bass), kick, d, moves);
        return moves;
    };
    CHECK(movesFor(kick, 0.0f, false) == 0);
    auto quiet = turnedKick(kick, 180.0);
    for (auto& v : quiet) v *= 0.3f;
    CHECK(movesFor(quiet, 0.0f, false) == 1);   // clashing, and not ducked
    CHECK(movesFor(quiet, 24.0f, false) == 0);  // the duck already takes it away
    CHECK(movesFor(turnedKick(kick, 25.0), 0.0f, true) == 0); // near enough: the saved angle stays
}

TEST(phase_auto_waits_while_its_answer_could_not_be_used) {
    const auto kick = kickTrain((size_t) kFs * 5, 0.5);
    const auto bass = turnedKick(kick, 35.0); // too small a clash to be corrected later on
    DuckerParams p;
    p.depthDb = 0.0f;
    p.phaseAuto = p.phaseWaits = true;
    Ducker d;
    int moves = 0;
    runAuto(p, bass, kick, d, moves);
    CHECK(moves == 0 && d.phase().listening());
    p.phaseWaits = false;
    runAuto(p, bass, kick, d, moves);
    CHECK(moves == 1);
}

TEST(phase_auto_moves_again_when_the_bass_changes) {
    const size_t n = (size_t) kFs * 16;
    const auto kick = kickTrain(n, 0.5);
    auto bass = turnedKick(kick, 180.0);
    std::copy(kick.begin() + (long) n / 2, kick.end(), bass.begin() + (long) n / 2);
    DuckerParams p;
    p.depthDb = 0.0f;
    p.phaseAuto = true;
    Ducker d;
    int moves = 0;
    const double after = heardMatch(runAuto(p, bass, kick, d, moves), kick, d);
    NOTE("moves %d, final match %.2f", moves, after);
    CHECK(moves >= 2 && moves <= 4);
    CHECK(after > 0.9);
}

// Hosts reset a plug-in when the transport starts, stops or loops, sometimes before Auto has heard enough.
TEST(phase_auto_settles_although_the_host_keeps_resetting) {
    const auto kick = kickTrain((size_t) kFs * 12, 0.5);
    const auto bass = turnedKick(kick, 180.0);
    for (bool prepare : { false, true })
        for (double every : { 0.05, 0.55, 1.0, 1.9 }) {
            DuckerParams p;
            p.depthDb = 0.0f;
            p.phaseAuto = true;
            Ducker d;
            d.setParams(p);
            d.prepare(kFs, 1);
            auto y = bass;
            int moves = 0;
            double settled = 0.0;
            size_t next = (size_t) (every * kFs);
            for (size_t pos = 0; pos + 240 <= y.size(); pos += 240) {
                if (pos >= next) {
                    prepare ? d.prepare(kFs, 1) : d.reset();
                    next += (size_t) (every * kFs);
                }
                float* io = y.data() + pos;
                const float* s = kick.data() + pos;
                d.process(&io, 1, &s, 1, 240);
                if (const int deg = d.phase().takeSuggestion(); deg >= 0) {
                    if (++moves == 1) settled = (double) pos / kFs;
                    p.phaseDeg = (float) deg;
                    d.setParams(p);
                }
            }
            NOTE("%s every %.2f s: %d moves, first after %.2f s, to %.0f degrees", prepare ? "prepare" : "reset", every, moves, settled, p.phaseDeg);
            CHECK(moves == 1 && !d.phase().listening());
            CHECK(std::fabs(p.phaseDeg - 180.0f) < 10.0f);
            CHECK(settled > 1.9); // four whole kicks: a kick cut up by resets counts once
        }
}

TEST(phase_auto_settles_in_a_one_beat_loop_starting_anywhere_in_the_kick) {
    const auto kick = kickTrain((size_t) kFs, 0.5);
    const size_t beat = (size_t) kFs / 2;
    for (size_t start = 0; start < beat; start += 480) { // every 10 ms, and a reset each time round
        DuckerParams p;
        p.depthDb = 0.0f;
        p.phaseAuto = true;
        Ducker d;
        d.setParams(p);
        d.prepare(kFs, 1);
        int loops = 0;
        for (int deg = -1; deg < 0 && loops < 12; ++loops) {
            std::vector<float> k(kick.begin() + (long) start, kick.begin() + (long) (start + beat)), b(k);
            for (auto& v : b) v = -v;
            d.reset();
            float* io = b.data();
            const float* s = k.data();
            d.process(&io, 1, &s, 1, (int) beat);
            deg = d.phase().takeSuggestion();
        }
        CHECK_MSG(loops >= 4 && loops <= 8, "starting %zu ms in: %d loops", start / 48, loops);
    }
}

TEST(phase_auto_starts_fresh_after_a_rate_change_or_a_new_request) {
    const auto kick = kickTrain((size_t) kFs * 8, 0.5);
    const auto clash = turnedKick(kick, 180.0);
    enum { None, Rate, Clicked, ClickedWhileStopped, Loaded };
    for (int what : { None, Rate, Clicked, ClickedWhileStopped, Loaded }) {
        DuckerParams p;
        p.depthDb = 0.0f;
        p.phaseAuto = true;
        Ducker d;
        d.phase().watch(true); // the editor is open: the measurement runs on with Auto off
        d.setParams(p);
        d.prepare(kFs, 1);
        auto play = [&](std::vector<float> io, size_t from, size_t to) {
            for (size_t pos = from; pos < to; pos += 240) {
                float* b = io.data() + pos;
                const float* s = kick.data() + pos;
                d.process(&b, 1, &s, 1, 240);
            }
        };
        play(clash, 0, 86400); // 1.8 s: four kicks, one too few
        CHECK(d.phase().listening());
        d.reset();
        if (what == Rate) d.prepare(44100.0, 1);
        if (what == Clicked) {
            p.phaseAuto = false; d.setParams(p); play(clash, 86400, 86640);
            p.phaseAuto = true;  d.setParams(p);
        }
        if (what == ClickedWhileStopped) d.phase().holdAuto(false); // what the plug-in's timer does
        if (what == Loaded) d.phase().holdAuto(true);
        d.reset();
        play(clash, 86640, 110400); // one more kick
        const int deg = d.phase().takeSuggestion();
        CHECK_MSG((deg >= 0) == (what == None), "case %d: suggestion %d", what, deg);
        CHECK(d.phase().listening() == (what != None && what != Loaded));
    }
}

TEST(scope_shows_the_clash_and_what_turning_would_do) {
    const auto kick = kickTrain((size_t) kFs, 0.5);
    DuckerParams p;
    p.depthDb = 0.0f;
    Ducker d;
    d.phase().watch(true);
    run(p, turnedKick(kick, 180.0), &kick, 256, &d);
    static ScopeFrame frames[2000];
    const int n = d.popScope(frames, 2000);
    int loud = 0, clash = 0, fixed = 0;
    for (int i = 0; i < n; ++i) {
        if (frames[i].phase.level() < 0.3f) continue;
        ++loud;
        clash += frames[i].phase.match(1.0f, 0.0f) < -0.9f;  // as it is
        fixed += frames[i].phase.match(-1.0f, 0.0f) > 0.9f;  // turned 180 degrees
    }
    NOTE("%d loud columns, %d clash, %d add up once turned", loud, clash, fixed);
    CHECK(loud > 100 && clash > loud * 9 / 10 && fixed > loud * 9 / 10);
    CHECK(sizeof(ScopeFrame) == 64); // the ring is 8192 of these per instance
}

TEST(phase_measures_only_while_watched_or_on_auto) {
    const auto kick = kickTrain((size_t) kFs * 2, 0.5);
    for (int mode = 0; mode < 3; ++mode) { // neither, the editor, Auto
        DuckerParams p;
        p.phaseAuto = mode == 2;
        Ducker d;
        d.phase().watch(mode == 1);
        run(p, kick, &kick, 256, &d);
        CHECK(d.phase().hearsKick() == (mode != 0));
    }
}
