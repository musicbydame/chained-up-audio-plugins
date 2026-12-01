// STARBURZT core tests: transparency, block independence, cut / boost of transients only,
// level independence, frequency selectivity, the sensitivity curve, decay and band listen.
#include "TestHarness.h"
#include "TransientEngine.h"

#include <algorithm>
#include <cmath>
#include <vector>

using namespace starburzt;

namespace {

constexpr double kFs = 48000.0;

struct Stereo {
    std::vector<float> l, r;
    explicit Stereo(size_t n = 0) : l(n, 0.0f), r(n, 0.0f) {}
    size_t size() const { return l.size(); }
};

void run(TransientEngine& e, Stereo& s, int block = 256) {
    for (size_t pos = 0; pos < s.size(); pos += (size_t) block) {
        const int n = (int) std::min((size_t) block, s.size() - pos);
        float* ch[2] = { s.l.data() + pos, s.r.data() + pos };
        e.process(ch, 2, n);
    }
}

double rms(const std::vector<float>& v, size_t from, size_t to) {
    double s = 0;
    for (size_t i = from; i < std::min(to, v.size()); ++i) s += (double) v[i] * v[i];
    return std::sqrt(s / (double) std::max<size_t>(1, to - from));
}
double db(double g) { return 20.0 * std::log10(g + 1e-12); }

// A steady tone with a broadband "hit" (decaying noise burst, 3 ms decay) every 250 ms,
// starting at 0.5 s. Returns the hit start positions.
std::vector<size_t> makeHits(Stereo& s, double toneHz, double toneAmp, double hitAmp, double hitDecay = 0.003,
                             double hitLoHz = 0.0, uint32_t seed = 1) {
    qt::Rng rng(seed);
    std::vector<size_t> hits;
    double lp = 0.0;
    const double alpha = hitLoHz > 0.0 ? std::exp(-2.0 * M_PI * hitLoHz / kFs) : 0.0;
    for (size_t i = 0; i < s.size(); ++i) {
        const double t = (double) i / kFs;
        double v = toneAmp * std::sin(2.0 * M_PI * toneHz * t);
        const double since = t - 0.5;
        if (since >= 0.0) {
            const double ph = std::fmod(since, 0.25);
            if (ph < 1.0 / kFs) hits.push_back(i);
            double n = rng.bipolar();
            if (hitLoHz > 0.0) { lp = alpha * lp + (1.0 - alpha) * n; n -= lp; } // high-passed burst
            v += hitAmp * std::exp(-ph / hitDecay) * n;
        }
        s.l[i] = s.r[i] = (float) v;
    }
    return hits;
}

// Amplitude of the toneHz component in [from, to) (projection on sin / cos).
double toneAmp(const std::vector<float>& v, size_t from, size_t to, double hz) {
    double a = 0, b = 0;
    for (size_t i = from; i < to; ++i) {
        const double w = 2.0 * M_PI * hz * (double) i / kFs;
        a += v[i] * std::sin(w);
        b += v[i] * std::cos(w);
    }
    return 2.0 * std::sqrt(a * a + b * b) / (double) (to - from);
}

Params base(Mode m, float depth) {
    Params p;
    p.mode = m;
    p.depth = depth;
    p.sensitivity = 6.0f;
    p.sharpness = 3.0f;
    p.decay = 2.0f;
    return p;
}

// Hit energy (first 8 ms of each hit) and steady energy (well between hits), in and out.
struct HitStats { double hitIn, hitOut, steadyIn, steadyOut; };
HitStats stats(const Stereo& in, const Stereo& out, const std::vector<size_t>& hits, int lat) {
    double hi = 0, ho = 0, si = 0, so = 0;
    int n = 0;
    for (size_t h : hits) {
        if (h + (size_t) lat + 12000 > out.size()) break;
        hi += rms(in.l, h, h + 384);
        ho += rms(out.l, h + (size_t) lat, h + (size_t) lat + 384);
        si += rms(in.l, h + 7000, h + 11000);
        so += rms(out.l, h + 7000 + (size_t) lat, h + 11000 + (size_t) lat);
        ++n;
    }
    // the hits' own energy: total minus the steady tone's (powers subtract)
    auto own = [](double total, double steady) { return std::sqrt(std::max(1e-12, total * total - steady * steady)); };
    return { own(hi / n, si / n), own(ho / n, so / n), si / n, so / n };
}

} // namespace

TEST(neutral_at_zero_depth_is_a_pure_delay) {
    for (int w = 0; w < 3; ++w)
        for (bool hr : { false, true }) {
            TransientEngine e;
            e.prepare(kFs, 2, (Window) w, hr);
            Params p = base(Mode::Cut, 0.0f);
            e.setParams(p);
            e.reset();
            Stereo s(48000);
            makeHits(s, 220.0, 0.3, 0.5);
            Stereo in = s;
            run(e, s);
            const int L = e.latencySamples();
            const double err = qt::errorDb(s.l.data() + L, in.l.data(), s.size() - (size_t) L);
            CHECK_MSG(err < -100.0, "window %d hiRes %d: error %.1f dB", w, (int) hr, err);
        }
}

TEST(output_does_not_depend_on_block_size) {
    Stereo a(30000), b;
    makeHits(a, 300.0, 0.2, 0.6);
    b = a;
    TransientEngine e1, e2;
    for (auto* e : { &e1, &e2 }) { e->prepare(kFs, 2, Window::Medium, false); e->setParams(base(Mode::Cut, 12.0f)); e->reset(); }
    run(e1, a, 512);
    run(e2, b, 37);
    double maxd = 0;
    for (size_t i = 0; i < a.size(); ++i) maxd = std::max(maxd, (double) std::abs(a.l[i] - b.l[i]));
    CHECK_MSG(maxd < 1e-6, "max diff %g", maxd);
}

TEST(cut_reduces_hits_and_leaves_the_steady_tone) {
    Stereo s(kFs * 3);
    const auto hits = makeHits(s, 220.0, 0.2, 0.6);
    const Stereo in = s;
    TransientEngine e;
    e.prepare(kFs, 2, Window::Medium, false);
    e.setParams(base(Mode::Cut, 12.0f));
    e.reset();
    run(e, s);
    const auto st = stats(in, s, hits, e.latencySamples());
    const double hitChange = db(st.hitOut / st.hitIn), steadyChange = db(st.steadyOut / st.steadyIn);
    NOTE("hit %.1f dB, steady %.2f dB", hitChange, steadyChange);
    CHECK(hitChange < -4.0);
    CHECK(std::abs(steadyChange) < 0.5);
}

TEST(boost_raises_hits_and_leaves_the_steady_tone) {
    Stereo s(kFs * 3);
    const auto hits = makeHits(s, 220.0, 0.2, 0.3);
    const Stereo in = s;
    TransientEngine e;
    e.prepare(kFs, 2, Window::Medium, false);
    e.setParams(base(Mode::Boost, 9.0f));
    e.reset();
    run(e, s);
    const auto st = stats(in, s, hits, e.latencySamples());
    const double hitChange = db(st.hitOut / st.hitIn), steadyChange = db(st.steadyOut / st.steadyIn);
    NOTE("hit %+.1f dB, steady %.2f dB", hitChange, steadyChange);
    CHECK(hitChange > 3.0);
    CHECK(std::abs(steadyChange) < 0.5);
}

TEST(reaction_does_not_depend_on_input_level) {
    double change[2];
    for (int i = 0; i < 2; ++i) {
        const double g = i == 0 ? 1.0 : 0.05; // -26 dB
        Stereo s(kFs * 2);
        const auto hits = makeHits(s, 220.0, 0.2 * g, 0.6 * g);
        const Stereo in = s;
        TransientEngine e;
        e.prepare(kFs, 2, Window::Medium, false);
        e.setParams(base(Mode::Cut, 12.0f));
        e.reset();
        run(e, s);
        const auto st = stats(in, s, hits, e.latencySamples());
        change[i] = db(st.hitOut / st.hitIn);
    }
    NOTE("hit change at 0 dB %.2f, at -26 dB %.2f", change[0], change[1]);
    CHECK(std::abs(change[0] - change[1]) < 0.5);
}

TEST(sharp_cuts_leave_a_low_tone_under_high_clicks_alone) {
    // high-passed clicks (above ~3 kHz) over a 100 Hz tone: the tone must not duck with the clicks
    Stereo s(kFs * 3);
    const auto hits = makeHits(s, 100.0, 0.3, 0.4, 0.002, 3000.0);
    const Stereo in = s;
    TransientEngine e;
    e.prepare(kFs, 2, Window::Medium, false);
    Params p = base(Mode::Cut, 18.0f);
    p.sharpness = 7.0f;
    e.setParams(p);
    e.reset();
    run(e, s);
    const int L = e.latencySamples();
    double toneIn = 0, toneOut = 0, hitIn = 0, hitOut = 0;
    int n = 0;
    for (size_t h : hits) {
        if (h + (size_t) L + 4800 > s.size()) break;
        toneIn += toneAmp(in.l, h, h + 960, 100.0);
        toneOut += toneAmp(s.l, h + (size_t) L, h + (size_t) L + 960, 100.0);
        auto own = [](double total, double tone) { return std::sqrt(std::max(1e-12, total * total - 0.5 * tone * tone)); };
        hitIn += own(rms(in.l, h, h + 256), toneAmp(in.l, h, h + 960, 100.0));
        hitOut += own(rms(s.l, h + (size_t) L, h + (size_t) L + 256), toneAmp(s.l, h + (size_t) L, h + (size_t) L + 960, 100.0));
        ++n;
    }
    NOTE("tone during clicks %.2f dB, clicks %.1f dB", db(toneOut / toneIn), db(hitOut / hitIn));
    CHECK(std::abs(db(toneOut / toneIn)) < 0.5);
    CHECK(db(hitOut / hitIn) < -3.0);
}

TEST(curve_lo_cut_keeps_processing_out_of_the_lows) {
    // low thuds (100 Hz bursts) only: with the lo cut at 1 kHz nothing should happen
    Stereo s(kFs * 2);
    std::vector<size_t> hits;
    for (size_t i = 0; i < s.size(); ++i) {
        const double t = (double) i / kFs, since = t - 0.5;
        double v = 0.05 * std::sin(2.0 * M_PI * 60.0 * t);
        if (since >= 0) {
            const double ph = std::fmod(since, 0.25);
            if (ph < 1.0 / kFs) hits.push_back(i);
            v += 0.6 * std::exp(-ph / 0.05) * std::sin(2.0 * M_PI * 100.0 * ph);
        }
        s.l[i] = s.r[i] = (float) v;
    }
    const Stereo in = s;
    double change[2];
    for (int pass = 0; pass < 2; ++pass) {
        Stereo x = in;
        TransientEngine e;
        e.prepare(kFs, 2, Window::Long, false);
        Params p = base(Mode::Cut, 12.0f);
        if (pass == 1) { p.curve.band[0].on = true; p.curve.band[0].freqHz = 1000.0f; p.curve.band[0].slope = CutSlope::dB48; }
        e.setParams(p);
        e.reset();
        run(e, x);
        change[pass] = db(stats(in, x, hits, e.latencySamples()).hitOut / stats(in, x, hits, e.latencySamples()).hitIn);
    }
    NOTE("thud change without lo cut %.1f dB, with lo cut at 1 kHz %.2f dB", change[0], change[1]);
    CHECK(change[0] < -2.0);
    CHECK(std::abs(change[1]) < 0.3);
}

TEST(longer_decay_holds_the_cut_longer) {
    double tail[2];
    for (int pass = 0; pass < 2; ++pass) {
        Stereo s(kFs * 2);
        const auto hits = makeHits(s, 220.0, 0.01, 0.6, 0.03);
        const Stereo in = s;
        TransientEngine e;
        e.prepare(kFs, 2, Window::Medium, false);
        Params p = base(Mode::Cut, 12.0f);
        p.decay = pass == 0 ? 0.0f : 7.0f;
        e.setParams(p);
        e.reset();
        run(e, s);
        const int L = e.latencySamples();
        double ti = 0, to = 0;
        for (size_t h : hits) {
            if (h + (size_t) L + 6000 > s.size()) break;
            ti += rms(in.l, h + 2400, h + 4800);  // 50-100 ms after the hit
            to += rms(s.l, h + 2400 + (size_t) L, h + 4800 + (size_t) L);
        }
        tail[pass] = db(to / ti);
    }
    NOTE("50-100 ms after the hit: decay 0 %.2f dB, decay 7 %.2f dB", tail[0], tail[1]);
    CHECK(tail[1] < tail[0] - 1.0);
}

TEST(band_listen_plays_only_the_change) {
    Stereo s(kFs * 2);
    makeHits(s, 220.0, 0.2, 0.6);
    const Stereo in = s;
    TransientEngine e;
    e.prepare(kFs, 2, Window::Medium, false);
    Params p = base(Mode::Cut, 12.0f);
    p.listenBand = 2; // the middle bell, 1.2 kHz
    e.setParams(p);
    e.reset();
    run(e, s);
    const int L = e.latencySamples();
    // between hits nothing is processed, so listening is silent there; on hits it carries signal
    const double quiet = rms(s.l, 24000 + 7000 + (size_t) L, 24000 + 11000 + (size_t) L);
    const double onHit = rms(s.l, 24000 + (size_t) L, 24000 + 600 + (size_t) L);
    NOTE("listen: between hits %.1f dB, on a hit %.1f dB", db(quiet), db(onHit));
    CHECK(db(quiet) < -60.0);
    CHECK(db(onHit) > -40.0);
}

TEST(curve_shapes) {
    Curve c;
    CHECK(std::abs(curveDb(c, 1000.0)) < 1e-9); // all bands at 0 dB, cuts off
    c.band[2].gainDb = 6.0f;
    CHECK(std::abs(curveDb(c, 1200.0) - 6.0) < 0.05);
    c.band[0].on = true; c.band[0].freqHz = 200.0f; c.band[0].slope = CutSlope::dB24;
    CHECK(std::abs(bandDb(c.band[0], 0, 200.0) + 3.01) < 0.05);
    CHECK(bandDb(c.band[0], 0, 50.0) < -40.0);
    CurveBand t { true, CurveType::Tilt, 1000.0f, 8.0f, 1.0f, CutSlope::dB12 };
    CHECK(bandDb(t, 2, 20000.0) > 3.5 && bandDb(t, 2, 20.0) < -3.5 && std::abs(bandDb(t, 2, 1000.0)) < 1e-9);
}

