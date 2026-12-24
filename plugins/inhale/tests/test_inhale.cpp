// Inhale core tests.
#include "InhaleEngine.h"
#include "RiserRender.h"
#include "TestHarness.h"

#include <chrono>
#include <cmath>
#include <thread>
#include <vector>

using namespace inhale;

namespace {

constexpr double kPi = 3.14159265358979323846;

double db(double v) { return 20.0 * std::log10(v + 1e-12); }

double rms(const std::vector<float>& x, size_t a, size_t b) {
    double s = 0;
    b = std::min(b, x.size());
    for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt(s / (double) std::max<size_t>(1, b - a));
}

// a snare-ish hit: noise with a fast decay and a tone, `preroll` samples of silence first
std::vector<float> makeHit(double fs, int preroll, double seconds, double level, uint32_t seed = 9) {
    qt::Rng rng(seed);
    std::vector<float> x((size_t) (preroll + seconds * fs), 0.0f);
    for (size_t i = (size_t) preroll; i < x.size(); ++i) {
        const double t = (double) (i - (size_t) preroll) / fs;
        x[i] = (float) (level * (0.7 * rng.bipolar() + 0.5 * std::sin(2 * kPi * 190 * t)) * std::exp(-t * 18.0));
    }
    return x;
}

// RT60 from the energy slope (in 20 ms windows) between `from` and `to` seconds
double rt60(const std::vector<float>& x, double fs, double from, double to) {
    std::vector<double> ts, ds;
    for (double t = from; t < to; t += 0.02) {
        const double e = rms(x, (size_t) (t * fs), (size_t) ((t + 0.02) * fs));
        ts.push_back(t);
        ds.push_back(db(e));
    }
    double mt = 0, md = 0;
    for (size_t i = 0; i < ts.size(); ++i) { mt += ts[i]; md += ds[i]; }
    mt /= ts.size(); md /= ts.size();
    double num = 0, den = 0;
    for (size_t i = 0; i < ts.size(); ++i) { num += (ts[i] - mt) * (ds[i] - md); den += (ts[i] - mt) * (ts[i] - mt); }
    return -60.0 / (num / den);
}

// bandpass 700..2200 Hz (the IR's mid band)
std::vector<float> midBand(const std::vector<float>& x, double fs) {
    auto run = [&](std::vector<float> v, bool hp, double hz) {
        const double w = 2 * kPi * hz / fs, c = std::cos(w), al = std::sin(w) / (2 * 0.7071);
        const double a0 = 1 + al, b0 = (hp ? (1 + c) / 2 : (1 - c) / 2) / a0, b1 = (hp ? -(1 + c) : (1 - c)) / a0, a1 = -2 * c / a0, a2 = (1 - al) / a0;
        for (int pass = 0; pass < 2; ++pass) {
            double z1 = 0, z2 = 0;
            for (auto& s : v) {
                const double y = b0 * s + z1;
                z1 = b1 * s - a1 * y + z2;
                z2 = b0 * s - a2 * y;
                s = (float) y;
            }
        }
        return v;
    };
    return run(run(x, true, 700.0), false, 2200.0);
}

// runs `engine` over `in` (stereo, in place) in blocks; a short sleep per block gives the
// render thread real time to work (the engine itself never waits)
void runEngine(Engine& e, std::vector<float>& l, std::vector<float>& r, int block, const std::vector<int64_t>& notes = {}) {
    std::vector<int> pos;
    for (size_t at = 0; at < l.size(); at += (size_t) block) {
        const int n = (int) std::min<size_t>((size_t) block, l.size() - at);
        pos.clear();
        for (auto t : notes)
            if (t >= (int64_t) at && t < (int64_t) at + n) pos.push_back((int) (t - (int64_t) at));
        float* io[2] = { l.data() + at, r.data() + at };
        e.process(io, 2, n, pos.data(), (int) pos.size());
        std::this_thread::sleep_for(std::chrono::microseconds(600));
    }
}

int lastAbove(const std::vector<float>& x, float thr) {
    for (int i = (int) x.size() - 1; i >= 0; --i)
        if (std::abs(x[(size_t) i]) > thr) return i;
    return -1;
}
int firstAbove(const std::vector<float>& x, float thr, size_t from = 0) {
    for (size_t i = from; i < x.size(); ++i)
        if (std::abs(x[i]) > thr) return (int) i;
    return -1;
}

} // namespace

TEST(ir_decays_at_the_set_rate) {
    const double fs = 48000.0;
    for (float decay : { 1.5f, 3.0f }) {
        RenderParams p;
        p.space = Space::Hall;
        p.decaySec = decay;
        std::vector<float> l, r;
        RiserRenderer::synthesiseIr(p, fs, (int) (fs * decay * 1.2), l, r);
        const double measured = rt60(midBand(l, fs), fs, 0.15, decay * 0.6);
        NOTE("hall decay %.1f s: mid-band RT60 %.2f s", effectiveDecay(p), measured);
        CHECK(std::abs(measured - effectiveDecay(p)) < 0.15 * effectiveDecay(p));
        // left and right are decorrelated
        double sl = 0, sr = 0, slr = 0;
        for (size_t i = 0; i < l.size(); ++i) { sl += l[i] * l[i]; sr += r[i] * r[i]; slr += l[i] * r[i]; }
        CHECK(std::abs(slr / std::sqrt(sl * sr)) < 0.05);
    }
}

TEST(darker_tone_decays_highs_faster) {
    const double fs = 48000.0;
    auto hfShare = [&](float tone) {
        RenderParams p;
        p.decaySec = 2.0f; p.tone = tone;
        std::vector<float> l, r;
        RiserRenderer::synthesiseIr(p, fs, (int) (fs * 2.0), l, r);
        // energy above ~5 kHz in the late tail, relative to all of it (first difference = crude high pass)
        double hf = 0, all = 0;
        for (size_t i = (size_t) (0.8 * fs); i < l.size(); ++i) { const double d = l[i] - l[i - 1]; hf += d * d; all += (double) l[i] * l[i]; }
        return db(std::sqrt(hf / all));
    };
    const double dark = hfShare(-1.0f), bright = hfShare(1.0f);
    NOTE("late-tail high-frequency share: dark %.1f dB, bright %.1f dB", dark, bright);
    CHECK(dark < bright - 10.0);
}

TEST(riser_swells_into_the_onset_and_is_the_right_length) {
    const double fs = 48000.0;
    const int preroll = 96, riserLen = (int) fs; // 1 s
    auto hit = makeHit(fs, preroll, 0.25, 0.5);
    const float* src[1] = { hit.data() };
    RenderParams p;
    p.decaySec = 2.5f;
    Riser riser;
    RiserRenderer rr;
    rr.render(src, 1, (int) hit.size(), preroll, fs, riserLen, p, riser);
    CHECK(riser.length() == riserLen);
    const double first = rms(riser.ch[0], 0, (size_t) riserLen / 2), last = rms(riser.ch[0], (size_t) (riserLen * 0.9), (size_t) riserLen);
    NOTE("riser: first half %.1f dB, last 10 %% %.1f dB", db(first), db(last));
    CHECK(last > first * 3.0);
    // the loudest stretch is right before the end (the onset)
    size_t peakAt = 0;
    float peak = 0;
    for (size_t i = 0; i < riser.ch[0].size(); ++i)
        if (std::abs(riser.ch[0][i]) > peak) { peak = std::abs(riser.ch[0][i]); peakAt = i; }
    CHECK(peakAt > (size_t) (riserLen * 0.85));
}

TEST(riser_level_follows_the_hit) {
    const double fs = 48000.0;
    const int preroll = 96, riserLen = (int) (0.75 * fs);
    RiserRenderer rr;
    auto endLevel = [&](double level, Space space, float decay, double& hitDb) {
        auto hit = makeHit(fs, preroll, 0.25, level);
        hitDb = db(rms(hit, (size_t) preroll, hit.size()));
        const float* src[1] = { hit.data() };
        RenderParams p;
        p.space = space; p.decaySec = decay;
        Riser riser;
        rr.render(src, 1, (int) hit.size(), preroll, fs, riserLen, p, riser);
        return db(std::sqrt(0.5 * (std::pow(rms(riser.ch[0], (size_t) (riserLen * 0.8), (size_t) riserLen), 2) +
                                   std::pow(rms(riser.ch[1], (size_t) (riserLen * 0.8), (size_t) riserLen), 2))));
    };
    double h1, h2, h3;
    const double loud = endLevel(0.5, Space::Hall, 3.0f, h1), quiet = endLevel(0.05, Space::Hall, 3.0f, h2), plate = endLevel(0.5, Space::Plate, 1.0f, h3);
    NOTE("riser end vs hit: loud %.1f dB, quiet %.1f dB, short plate %.1f dB (target -3.1)", loud - h1, quiet - h2, plate - h3);
    for (double d : { loud - h1, quiet - h2, plate - h3 }) CHECK(std::abs(d + 3.1) < 0.6);
}

TEST(tension_holds_back_and_sweep_darkens_the_start) {
    const double fs = 48000.0;
    const int preroll = 96, riserLen = (int) fs;
    auto hit = makeHit(fs, preroll, 0.25, 0.5);
    const float* src[1] = { hit.data() };
    RiserRenderer rr;
    auto render = [&](float tension, float sweep) {
        RenderParams p;
        p.decaySec = 3.0f; p.tension = tension; p.sweep = sweep;
        Riser r;
        rr.render(src, 1, (int) hit.size(), preroll, fs, riserLen, p, r);
        return r;
    };
    auto plain = render(0, 0), tense = render(1, 0), swept = render(0, 1);
    auto firstHalf = [&](const Riser& r) { return db(rms(r.ch[0], 0, (size_t) riserLen / 2)); };
    auto hfEarly = [&](const Riser& r) {
        double hf = 0, all = 0;
        for (size_t i = 1; i < (size_t) riserLen / 3; ++i) { const double d = r.ch[0][i] - r.ch[0][i - 1]; hf += d * d; all += (double) r.ch[0][i] * r.ch[0][i]; }
        return db(std::sqrt(hf / (all + 1e-30)));
    };
    NOTE("first half: plain %.1f dB, tension 100 %% %.1f dB; early HF share plain %.1f, swept %.1f dB", firstHalf(plain), firstHalf(tense),
         hfEarly(plain), hfEarly(swept));
    CHECK(firstHalf(tense) < firstHalf(plain) - 6.0);
    CHECK(hfEarly(swept) < hfEarly(plain) - 10.0);
}

TEST(live_riser_lands_exactly_on_the_delayed_hit) {
    const double fs = 48000.0;
    Engine e;
    e.prepare(fs, 2);
    e.setMaxRiser(1.0);
    LiveParams lp;
    lp.riserSec = 0.5; lp.thresholdDb = -30.0f; lp.dry = false; // riser only
    RenderParams rp;
    e.setParams(lp, rp);
    e.reset();
    const int L = e.latencySamples();
    const size_t n = (size_t) (1.0 * fs) + (size_t) L + (size_t) fs;
    std::vector<float> l(n, 0.0f), r(n, 0.0f);
    const size_t hitAt = (size_t) fs;
    auto hit = makeHit(fs, 0, 0.3, 0.5);
    for (size_t i = 0; i < hit.size(); ++i) l[hitAt + i] = r[hitAt + i] = hit[i];
    runEngine(e, l, r, 512);
    CHECK(e.ui.risers.load() == 1);
    const size_t hitOut = hitAt + (size_t) L;
    const int end = lastAbove(l, 1e-4f), start = firstAbove(l, 1e-5f);
    NOTE("latency %.2f s; riser %.3f .. %.3f s before the hit", L / fs, ((double) hitOut - start) / fs, ((double) hitOut - end) / fs);
    CHECK(end >= 0 && std::abs((double) end - (double) hitOut) < 0.002 * fs);
    CHECK(start >= (int) (hitOut - (size_t) (0.5 * fs)) - 2);
    // and with the hits on: the hit comes through exactly L later
    Engine e2;
    e2.prepare(fs, 2);
    e2.setMaxRiser(1.0);
    lp.dry = true;
    e2.setParams(lp, rp);
    e2.reset();
    std::vector<float> l2(n, 0.0f), r2(n, 0.0f);
    for (size_t i = 0; i < hit.size(); ++i) l2[hitAt + i] = r2[hitAt + i] = hit[i];
    runEngine(e2, l2, r2, 333);
    CHECK(std::abs(l2[hitOut + 100] - (l[hitOut + 100] + hit[100])) < 1e-5f); // riser tail is ~0 after the hit
}

TEST(live_mode_after_sample_mode_allocates_its_jobs_and_still_lands) {
    // prepared in sample mode, the job buffers aren't allocated; switching to live mode has the
    // render thread allocate them, and the first hit still gets its riser, on time
    const double fs = 48000.0;
    Engine e;
    LiveParams lp;
    lp.sampleMode = true;
    e.setParams(lp, {});
    e.prepare(fs, 2);
    e.setMaxRiser(1.0);
    lp.sampleMode = false;
    lp.riserSec = 0.5; lp.thresholdDb = -30.0f; lp.dry = false;
    e.setParams(lp, {});
    e.reset();
    const int L = e.latencySamples();
    std::vector<float> l((size_t) (2.0 * fs) + (size_t) L, 0.0f), r = l;
    const size_t hitAt = (size_t) (0.05 * fs); // soon after the switch
    auto hit = makeHit(fs, 0, 0.3, 0.5);
    for (size_t i = 0; i < hit.size(); ++i) l[hitAt + i] = r[hitAt + i] = hit[i];
    // this test runs far faster than real time: first let the render thread (it naps up to 20 ms in
    // sample mode) see the switch, as it would before any real hit has played its source length
    std::vector<float> a(64, 0.0f), b = a;
    runEngine(e, a, b, 64);
    std::this_thread::sleep_for(std::chrono::milliseconds(60));
    e.reset();
    runEngine(e, l, r, 512);
    CHECK(e.ui.risers.load() == 1);
    CHECK(e.ui.dropped.load() == 0);
    const int end = lastAbove(l, 1e-4f);
    CHECK(end >= 0 && std::abs((double) end - (double) (hitAt + (size_t) L)) < 0.002 * fs);
}

TEST(spacing_and_midi_triggers) {
    const double fs = 48000.0;
    // two hits 0.2 s apart with 0.5 s spacing: one riser
    {
        Engine e;
        e.prepare(fs, 2);
        e.setMaxRiser(0.5);
        LiveParams lp;
        lp.riserSec = 0.25; lp.spacingSec = 0.5f;
        e.setParams(lp, {});
        e.reset();
        std::vector<float> l((size_t) (5 * fs), 0.0f), r = l;
        auto hit = makeHit(fs, 0, 0.1, 0.5);
        for (double at : { 1.0, 1.2 })
            for (size_t i = 0; i < hit.size(); ++i) l[(size_t) (at * fs) + i] = r[(size_t) (at * fs) + i] = hit[i];
        runEngine(e, l, r, 256);
        CHECK(e.ui.risers.load() == 1);
    }
    // MIDI mode: notes mark the hits, the audio level doesn't matter
    {
        Engine e;
        e.prepare(fs, 2);
        e.setMaxRiser(0.5);
        LiveParams lp;
        lp.riserSec = 0.25; lp.midiTrigger = true; lp.spacingSec = 0.1f;
        e.setParams(lp, {});
        e.reset();
        std::vector<float> l((size_t) (5 * fs), 0.0f), r = l;
        auto hit = makeHit(fs, 0, 0.1, 0.01); // quiet: below any threshold
        for (double at : { 1.0, 2.0 })
            for (size_t i = 0; i < hit.size(); ++i) l[(size_t) (at * fs) + i] = r[(size_t) (at * fs) + i] = hit[i];
        runEngine(e, l, r, 256, { (int64_t) fs, (int64_t) (2 * fs) });
        CHECK(e.ui.risers.load() == 2);
    }
}

TEST(sample_mode_starts_the_riser_on_the_midi_note) {
    const double fs = 48000.0;
    SampleSource s;
    s.fs = fs;
    s.riser.ch[0].assign((size_t) (0.4 * fs), 0.1f);
    s.riser.ch[1] = s.riser.ch[0];
    auto hit = std::make_shared<SampleAudio>();
    hit->ch[0].assign((size_t) (0.2 * fs), 0.5f);
    hit->ch[1] = hit->ch[0];
    s.hit = hit;
    Engine e;
    e.prepare(fs, 2);
    e.setMaxRiser(1.0);
    LiveParams lp;
    lp.sampleMode = true; lp.dry = false;
    e.setParams(lp, {});
    e.reset();
    e.setSample(&s);
    CHECK(e.latencySamples() == 0); // sample mode adds no latency
    std::vector<float> l((size_t) (2 * fs), 0.0f), r = l;
    const int64_t note = (int64_t) fs;
    runEngine(e, l, r, 512, { note });
    const size_t hitOut = (size_t) note + (size_t) (0.4 * fs); // the riser starts on the note, the hit follows it
    CHECK(std::abs(l[hitOut - 1] - 0.1f) < 1e-6f);                       // the riser's last sample
    CHECK(std::abs(l[hitOut] - 0.5f) < 1e-6f);                           // the hit, on the note
    CHECK(std::abs(l[hitOut - (size_t) (0.4 * fs)] - 0.1f) < 1e-6f);     // the riser's first
    CHECK(std::abs(l[hitOut - (size_t) (0.4 * fs) - 1]) < 1e-9f);        // nothing before it
    e.setSample(nullptr);
}

TEST(stays_finite_with_extreme_settings) {
    for (double fs : { 44100.0, 96000.0 }) {
        Engine e;
        e.prepare(fs, 2);
        e.setMaxRiser(2.0);
        LiveParams lp;
        lp.riserSec = 2.0; lp.thresholdDb = -60.0f; lp.spacingSec = 0.0f; lp.sourceSec = 1.0f; lp.gapMs = 250.0f;
        RenderParams rp;
        rp.space = Space::Shimmer; rp.decaySec = 15.0f; rp.tone = 1.0f; rp.tension = 1.0f; rp.sweep = 1.0f; rp.levelDb = 12.0f;
        e.setParams(lp, rp);
        e.reset();
        qt::Rng rng(5);
        std::vector<float> l((size_t) (6 * fs)), r;
        for (auto& v : l) v = (float) (rng.bipolar() * (rng.next() < 0.001 ? 1.0 : 0.05));
        r = l;
        runEngine(e, l, r, 61);
        bool ok = true;
        for (size_t i = 0; i < l.size(); ++i) ok = ok && std::isfinite(l[i]) && std::abs(l[i]) < 50.0f;
        CHECK(ok);
        NOTE("fs %.0f: %d risers, %d dropped", fs, e.ui.risers.load(), e.ui.dropped.load());
    }
}

// ------------------------------------------------------------------------------------ fx

namespace {
Riser constantRiser(double fs, double seconds, float v = 1.0f) {
    Riser r;
    r.ch[0].assign((size_t) (seconds * fs), v);
    r.ch[1] = r.ch[0];
    return r;
}
Riser sineRiser(double fs, double seconds, double hz) {
    Riser r;
    r.ch[0].resize((size_t) (seconds * fs));
    for (size_t i = 0; i < r.ch[0].size(); ++i) r.ch[0][i] = (float) (0.5 * std::sin(2 * kPi * hz * (double) i / fs));
    r.ch[1] = r.ch[0];
    return r;
}
int zeroCrossings(const std::vector<float>& x, size_t a, size_t b) {
    int n = 0;
    for (size_t i = a + 1; i < b; ++i)
        if ((x[i - 1] < 0.0f) != (x[i] < 0.0f)) ++n;
    return n;
}
} // namespace

TEST(tremolo_is_locked_to_the_hit) {
    const double fs = 48000.0;
    RenderParams p;
    p.bpm = 120.0; p.tremBeats = 0.25; p.tremDepth = 1.0f; // a 125 ms cycle
    const size_t n = (size_t) fs;
    auto at = [&](const Riser& r, double msBefore) { return r.ch[0][n - 1 - (size_t) (msBefore * 0.001 * fs)]; };
    p.tremShape = TremShape::Smooth;
    auto smooth = constantRiser(fs, 1.0);
    applyTremolo(smooth, p, fs);
    NOTE("smooth: on the hit %.3f, 62.5 ms before %.3f, 125 ms before %.3f", at(smooth, 0), at(smooth, 62.5), at(smooth, 125));
    CHECK(std::abs(at(smooth, 0) - 1.0f) < 1e-4f);
    CHECK(at(smooth, 62.5) < 0.01f);
    CHECK(at(smooth, 125) > 0.99f);
    p.tremShape = TremShape::Gate;
    auto gate = constantRiser(fs, 1.0);
    applyTremolo(gate, p, fs);
    CHECK(at(gate, 31.0) > 0.99f && at(gate, 94.0) < 0.01f && at(gate, 0) > 0.99f);
    // accelerate: fewer pulses in the first half than in the second
    p.tremShape = TremShape::Smooth;
    p.tremAccel = 1.0f;
    auto acc = constantRiser(fs, 1.0);
    applyTremolo(acc, p, fs);
    auto troughs = [&](size_t a, size_t b) {
        int k = 0;
        for (size_t i = a + 1; i + 1 < b; ++i)
            if (acc.ch[0][i] < acc.ch[0][i - 1] && acc.ch[0][i] <= acc.ch[0][i + 1] && acc.ch[0][i] < 0.05f) ++k;
        return k;
    };
    NOTE("accelerate: %d pulses in the first half, %d in the second", troughs(0, n / 2), troughs(n / 2, n));
    CHECK(troughs(0, n / 2) < troughs(n / 2, n));
}

TEST(fx_telephone_band_limits_and_pitch_rise_ends_in_tune) {
    const double fs = 48000.0;
    RenderParams p;
    p.fxAmount = 1.0f;
    // telephone: a 100 Hz tone mostly disappears, a 1 kHz tone stays
    auto level = [&](double hz) {
        auto r = sineRiser(fs, 0.5, hz);
        p.fx = Fx::Telephone;
        applyFx(r, p, fs);
        double s = 0;
        for (size_t i = r.ch[0].size() / 2; i < r.ch[0].size(); ++i) s += (double) r.ch[0][i] * r.ch[0][i];
        return db(std::sqrt(s / (r.ch[0].size() / 2)));
    };
    const double lo = level(100.0), mid = level(1000.0);
    NOTE("telephone: 100 Hz %.1f dB, 1 kHz %.1f dB", lo, mid);
    CHECK(lo < mid - 20.0);
    // pitch rise: an octave down at the start, in tune at the end, still ending on the last sample
    auto r = sineRiser(fs, 1.0, 1000.0);
    const auto original = r.ch[0];
    p.fx = Fx::PitchRise;
    applyFx(r, p, fs);
    const size_t n = r.ch[0].size();
    // still gliding until the hit, so the last 50 ms average just under the original pitch
    const int early = zeroCrossings(r.ch[0], (size_t) (0.45 * fs), (size_t) (0.5 * fs)), late = zeroCrossings(r.ch[0], n - (size_t) (0.05 * fs), n);
    NOTE("pitch rise: %d zero crossings per 50 ms mid-way, %d in the last 50 ms (1 kHz = 100)", early, late);
    CHECK(late >= 97 && late <= 101);
    CHECK(early < late - 15);
    CHECK(std::abs(r.ch[0][n - 1] - original[n - 1]) < 1e-6f);
}

TEST(every_fx_stays_finite_and_audible) {
    const double fs = 44100.0;
    for (int f = 1; f < (int) Fx::Count; ++f) {
        RenderParams p;
        p.fx = (Fx) f;
        p.fxAmount = 1.0f;
        p.tremDepth = 0.8f; p.tremShape = TremShape::Ramp; p.tremAccel = 1.0f;
        auto hit = makeHit(fs, 64, 0.2, 0.5);
        const float* src[1] = { hit.data() };
        Riser r;
        RiserRenderer rr;
        rr.render(src, 1, (int) hit.size(), 64, fs, (int) (0.8 * fs), p, r);
        bool finite = true;
        double e = 0;
        for (auto& c : r.ch)
            for (float v : c) { finite = finite && std::isfinite(v); e += (double) v * v; }
        CHECK_MSG(finite && e > 1e-6, "fx %d", f);
    }
}

TEST(dense_hits_with_long_risers_all_get_one) {
    // hits every 0.3 s with the longest lookahead: every riser waits ~9 s for its slot, so ~30 overlap
    const double fs = 44100.0;
    Engine e;
    LiveParams lp;
    lp.riserSec = 0.1; lp.spacingSec = 0.25f; lp.sourceSec = 0.02f; lp.midiTrigger = true; lp.dry = false;
    e.setParams(lp, {});
    e.setMaxRiser(8.0);
    e.prepare(fs, 2);
    const int L = e.latencySamples(), gap = (int) (0.3 * fs), hits = 24;
    std::vector<float> l((size_t) (L + (hits + 1) * gap), 0.0f), r = l;
    std::vector<int64_t> notes;
    const auto hit = makeHit(fs, 0, 0.02, 0.5);
    for (int h = 0; h < hits; ++h) {
        notes.push_back((h + 1) * (int64_t) gap);
        for (size_t i = 0; i < hit.size(); ++i) l[(size_t) notes.back() + i] = r[(size_t) notes.back() + i] = hit[i];
    }
    runEngine(e, l, r, 512, notes);
    CHECK(e.ui.dropped.load() == 0);
    for (auto n : notes) // each riser's loudest part sits right before its hit
        CHECK(rms(l, (size_t) (n + L) - (size_t) (0.02 * fs), (size_t) (n + L)) > 1e-3);
}

TEST(switching_to_live_mode_does_not_replay_the_sample) {
    const double fs = 48000.0;
    SampleSource s;
    s.fs = fs;
    s.riser.ch[0].assign((size_t) (0.4 * fs), 0.1f);
    s.riser.ch[1] = s.riser.ch[0];
    Engine e;
    e.prepare(fs, 2);
    LiveParams lp;
    lp.sampleMode = true; lp.dry = false;
    e.setParams(lp, {});
    e.reset();
    e.setSample(&s);
    std::vector<float> l((size_t) (0.2 * fs), 0.0f), r = l;
    runEngine(e, l, r, 512, { 0 });
    CHECK(std::abs(l.back()) > 0.05f); // playing
    lp.sampleMode = false;
    e.setParams(lp, {});
    std::vector<float> l2((size_t) (8 * fs), 0.0f), r2 = l2;
    runEngine(e, l2, r2, 512);
    CHECK(rms(l2, 0, l2.size()) < 1e-9);
    e.setSample(nullptr);
}

TEST(preview_toggles_and_stops_without_a_click) {
    const double fs = 48000.0;
    SampleSource s;
    s.fs = fs;
    s.riser.ch[0].assign((size_t) fs, 0.5f);
    s.riser.ch[1] = s.riser.ch[0];
    Engine e;
    e.prepare(fs, 2);
    LiveParams lp;
    lp.sampleMode = true; lp.dry = false;
    e.setParams(lp, {});
    e.reset();
    e.setSample(&s);
    std::vector<float> l(4096, 0.0f), r = l;
    e.togglePreview();
    runEngine(e, l, r, 512);
    CHECK(e.ui.samplePlaying.load());
    CHECK(l.back() > 0.4f);
    float last = l.back(), jump = 0.0f;
    e.togglePreview();
    std::fill(l.begin(), l.end(), 0.0f); r = l;
    runEngine(e, l, r, 512);
    for (float v : l) { jump = std::max(jump, std::abs(v - last)); last = v; }
    CHECK(jump < 0.01f);
    CHECK(std::abs(l.back()) < 1e-6f);
    CHECK(!e.ui.samplePlaying.load());
    e.togglePreview(); // and it plays again
    runEngine(e, l, r, 512);
    CHECK(e.ui.samplePlaying.load());
    e.setSample(nullptr);
}

TEST(offline_export_has_the_same_risers_as_playback) {
    const double fs = 44100.0;
    Engine e;
    LiveParams lp;
    lp.sampleMode = true; // prepared in sample mode: the job buffers come late, too
    e.setParams(lp, {});
    e.prepare(fs, 2);
    e.setMaxRiser(1.0);
    lp.sampleMode = false; lp.riserSec = 0.4; lp.spacingSec = 0.5f; lp.dry = false;
    e.setParams(lp, {});
    e.setOffline(true);
    const int L = e.latencySamples(), hits = 4;
    std::vector<float> l((size_t) (hits * fs) + (size_t) L, 0.0f), r = l;
    const auto hit = makeHit(fs, 0, 0.2, 0.5);
    for (int h = 0; h < hits; ++h)
        for (size_t i = 0; i < hit.size(); ++i) l[(size_t) (h * fs) + 64 + i] = r[(size_t) (h * fs) + 64 + i] = hit[i];
    for (size_t at = 0; at < l.size(); at += 512) { // as fast as it goes
        float* io[2] = { l.data() + at, r.data() + at };
        e.process(io, 2, (int) std::min<size_t>(512, l.size() - at), nullptr, 0);
    }
    CHECK(e.ui.dropped.load() == 0);
    for (int h = 0; h < hits; ++h) {
        const size_t out = (size_t) (h * fs) + 64 + (size_t) L;
        CHECK(rms(l, out - (size_t) (0.1 * fs), out) > 1e-3);
    }
}

TEST(offline_dense_hits_in_huge_blocks_all_land) {
    // 50 ms spacing (the floor) with a 1 s capture keeps 20 hits capturing at once, and the longest
    // lookahead keeps ~190 risers waiting. 1 s export blocks hold many hits each, whose risers must
    // start inside the same block.
    const double fs = 44100.0;
    Engine e;
    LiveParams lp;
    lp.riserSec = 0.1; lp.spacingSec = 0.05f; lp.sourceSec = 1.0f; lp.midiTrigger = true; lp.dry = false;
    e.setParams(lp, {});
    e.setMaxRiser(8.0);
    e.prepare(fs, 2);
    e.setOffline(true);
    const int L = e.latencySamples(), gap = (int) (0.05 * fs), hits = 200;
    std::vector<float> l((size_t) (L + (hits + 2) * gap + fs), 0.0f), r = l;
    std::vector<int64_t> notes;
    const auto hit = makeHit(fs, 0, 0.02, 0.5);
    for (int h = 0; h < hits; ++h) {
        notes.push_back((h + 1) * (int64_t) gap);
        for (size_t i = 0; i < hit.size(); ++i) l[(size_t) notes.back() + i] = r[(size_t) notes.back() + i] = hit[i];
    }
    runEngine(e, l, r, (int) fs, notes);
    CHECK(e.ui.dropped.load() == 0);
    CHECK(e.ui.risers.load() == hits);
    int landed = 0;
    for (auto n : notes) landed += rms(l, (size_t) (n + L) - (size_t) (0.02 * fs), (size_t) (n + L)) > 1e-3;
    CHECK(landed == hits);
}
