#include "Ducker.h"
#include "TestHarness.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace tranzit;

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

TEST(ducker_cuts_the_kick_frequencies_and_leaves_the_rest) {
    const size_t n = (size_t) kFs * 2;
    auto bass = sine(50.0, 0.3, n);
    add(bass, sine(400.0, 0.3, n, 0.7));
    const auto kick = sine(50.0, 0.5, n, 1.3); // steady, well above the -18 dB threshold
    DuckerParams p;
    p.depthDb = 12.0f;
    p.lookaheadMs = 0.0f;
    const auto y = run(p, bass, &kick);
    const size_t a = n / 2;
    const double g50 = db(amplitude(y, 50.0, a, n) / amplitude(bass, 50.0, a, n));
    const double g400 = db(amplitude(y, 400.0, a, n) / amplitude(bass, 400.0, a, n));
    NOTE("50 Hz (under the kick): %.2f dB, 400 Hz (bass harmonic): %.2f dB", g50, g400);
    CHECK_MSG(g50 < -10.5 && g50 > -13.5, "50 Hz cut %.2f dB, want about -12", g50);
    CHECK_MSG(g400 > -0.5, "400 Hz cut %.2f dB, want untouched", g400);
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
    add(bass, sine(400.0, 0.3, n, 0.7));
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
    const double early = gainAt(50.0, 1.0, 1.04), late = gainAt(50.0, 1.40, 1.48), hi = gainAt(400.0, 1.0, 1.5);
    NOTE("sync pump at 120 BPM: 50 Hz %.1f dB at the beat, %.1f dB late in it; 400 Hz %.2f dB", early, late, hi);
    CHECK_MSG(early < -8.0, "the beat should duck the low end (%.1f dB)", early);
    CHECK_MSG(late > -1.5, "the low end should be back late in the beat (%.1f dB)", late);
    CHECK_MSG(hi > -1.5, "above the focus range (250 Hz) only the fade-out edge may touch 400 Hz (%.2f dB)", hi);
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
    for (int c = (int) Curve::Pump; c < (int) Curve::Count; ++c) {
        const double start = Ducker::curveShape((Curve) c, 0.0), end = Ducker::curveShape((Curve) c, 0.999);
        const double peak = [&] { double m = 0; for (int i = 0; i < 100; ++i) m = std::max(m, Ducker::curveShape((Curve) c, i / 100.0)); return m; }();
        CHECK_MSG(peak > 0.99 && peak <= 1.0, "curve %d peaks at %.3f", c, peak);
        CHECK_MSG(end < 0.02, "curve %d ends at %.3f", c, end);
        if (c != (int) Curve::Swell) CHECK_MSG(start > 0.99, "curve %d starts at %.3f", c, start);
    }
}
