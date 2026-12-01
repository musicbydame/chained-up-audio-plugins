#include "BassFit.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace quazar {

namespace {
constexpr double kTwoPi = 6.283185307179586;

std::string note(float hz) {
    int oct; float cents;
    const char* n = noteName(hz, oct, cents);
    return std::string(n) + std::to_string(oct);
}

std::string fmt(const char* f, double v) {
    char buf[64];
    std::snprintf(buf, sizeof buf, f, v);
    return buf;
}

double db(double ratio) { return 10.0 * std::log10(std::max(ratio, 1e-12)); }

struct Frame { float hz; float conf; bool voiced; };
} // namespace

FitResult fitBass(const float* mid, const float* side, long n, double fs) {
    FitResult r;
    if (mid == nullptr || n < (long) fs) {
        r.heard.push_back("Not enough audio to listen to.");
        return r;
    }

    // ---- 1. track the pitch, frame by frame (one frame per tracker hop) ----
    PitchTracker t;
    t.prepare(fs);
    t.setRange(25.0f, 1000.0f);
    t.setThreshold(0.15f);
    const int hop = PitchTracker::kHop * t.decimation();
    const double gate = std::pow(10.0, -50.0 / 20.0);
    std::vector<Frame> frames;
    frames.reserve((size_t) (n / hop + 1));
    for (long pos = 0; pos + hop <= n; pos += hop) {
        t.push(mid + pos, hop);
        double s = 0.0;
        for (int i = 0; i < hop; ++i) s += (double) mid[pos + i] * mid[pos + i];
        const auto& e = t.estimate();
        frames.push_back({ e.hz, e.confidence, e.voiced && e.hz > 0.0f && std::sqrt(s / hop) > gate });
    }

    std::vector<float> logs;
    double confSum = 0.0;
    for (const auto& f : frames)
        if (f.voiced) { logs.push_back(std::log2(f.hz)); confSum += f.conf; }
    r.voicedSeconds = (float) ((double) logs.size() * hop / fs);
    if (r.voicedSeconds < 1.0f) {
        r.heard.push_back("Couldn't hear a clear bass note.");
        r.did.push_back("Play a few notes with the bass soloed, then try again.");
        return r;
    }
    r.confidence = (float) (confSum / (double) logs.size());
    std::vector<float> sorted = logs;
    std::sort(sorted.begin(), sorted.end());
    auto pct = [&](double q) { return std::exp2(sorted[(size_t) std::clamp(q * (double) (sorted.size() - 1), 0.0, (double) sorted.size() - 1)]); };
    r.medianHz = (float) pct(0.5);
    r.lowHz = (float) pct(0.1);
    r.highHz = (float) pct(0.9);

    // ---- 2. slides: runs of steady pitch movement, not single-step note changes ----
    {
        const double frameSec = (double) hop / fs;
        int slideFrames = 0, run = 0, dir = 0;
        for (size_t i = 1; i < frames.size(); ++i) {
            if (!frames[i].voiced || !frames[i - 1].voiced) { run = 0; continue; }
            const double cents = 1200.0 * std::log2(frames[i].hz / frames[i - 1].hz);
            const double stPerSec = std::abs(cents) / 100.0 / frameSec;
            const int d = cents > 0 ? 1 : -1;
            if (stPerSec > 8.0 && stPerSec < 400.0) {
                run = d == dir ? run + 1 : 1;
                dir = d;
                if (run == 3) slideFrames += 3;
                else if (run > 3) ++slideFrames;
            } else {
                run = 0;
            }
        }
        r.slideRatio = (float) slideFrames / (float) logs.size();
    }

    // ---- 3. spectral balance around the note: sub under it, overtones above it, rumble ----
    {
        constexpr int N = 8192;
        umbra::Fft fft;
        fft.prepare(N);
        fft.setSize(N);
        std::vector<float> win(N), buf(N), re(N / 2 + 1), im(N / 2 + 1);
        for (int i = 0; i < N; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos(kTwoPi * i / (N - 1)));
        double eSub = 0, eFund = 0, eHarm = 0, eRumble = 0;
        int used = 0;
        auto band = [&](double lo, double hi) {
            double e = 0;
            const int b0 = std::max(1, (int) std::floor(lo / fs * N)), b1 = std::min(N / 2, (int) std::ceil(hi / fs * N));
            for (int b = b0; b <= b1; ++b) e += (double) re[(size_t) b] * re[(size_t) b] + (double) im[(size_t) b] * im[(size_t) b];
            return e;
        };
        for (long start = 0; start + N <= n; start += N / 2) {
            // the frames inside this window must agree on one note
            const long f0 = start / hop, f1 = std::min((long) frames.size() - 1, (start + N) / hop);
            std::vector<float> hz;
            for (long f = f0; f <= f1; ++f)
                if (frames[(size_t) f].voiced) hz.push_back(frames[(size_t) f].hz);
            if (hz.size() < (size_t) ((f1 - f0 + 1) * 3 / 4)) continue;
            std::sort(hz.begin(), hz.end());
            const double f = hz[hz.size() / 2];
            if (1200.0 * std::log2(hz.back() / hz.front()) > 100.0) continue; // moving: skip
            for (int i = 0; i < N; ++i) buf[(size_t) i] = mid[start + i] * win[(size_t) i];
            fft.forward(buf.data(), re.data(), im.data());
            const double fund = band(f * 0.85, f * 1.18);
            if (fund <= 0.0) continue;
            eFund += fund;
            eSub += band(10.0, f * 0.75);
            for (int k = 2; k <= 6; ++k) eHarm += band(k * f * 0.94, k * f * 1.06);
            if (f > 40.0) eRumble += band(5.0, 25.0);
            ++used;
        }
        if (used > 0) {
            r.subRelDb = (float) db(eSub / eFund);
            r.harmRelDb = (float) db(eHarm / eFund);
            r.rumbleRelDb = eRumble > 0.0 ? (float) db(eRumble / eFund) : -120.0f;
        } else { // only moving notes: assume a typical bass
            r.subRelDb = -30.0f;
            r.harmRelDb = -10.0f;
        }
    }

    // ---- 4. punch (crest factor over the notes) ----
    {
        double peak = 0, sum = 0;
        long cnt = 0;
        for (size_t f = 0; f < frames.size(); ++f) {
            if (!frames[f].voiced) continue;
            for (long i = (long) f * hop; i < (long) (f + 1) * hop && i < n; ++i) {
                peak = std::max(peak, (double) std::abs(mid[i]));
                sum += (double) mid[i] * mid[i];
                ++cnt;
            }
        }
        r.crestDb = cnt > 0 ? (float) (20.0 * std::log10(peak / std::sqrt(sum / (double) cnt + 1e-24) + 1e-12)) : 0.0f;
    }

    // ---- 5. stereo in the low end ----
    if (side != nullptr) {
        Biquad lm[2], ls[2];
        for (auto* pair : { lm, ls }) { pair[0].setLowpass(fs, 150.0, 0.5411961); pair[1].setLowpass(fs, 150.0, 1.3065630); }
        double em = 0, es = 0;
        for (long i = 0; i < n; ++i) {
            const float a = lm[1].process(lm[0].process(mid[i])), b = ls[1].process(ls[0].process(side[i]));
            em += (double) a * a;
            es += (double) b * b;
        }
        r.sideLowRelDb = em > 0 ? (float) db(es / em) : -120.0f;
    }

    // ---- 6. decide ----
    Params p;
    p.autoGain = true;
    p.mix = 1.0f;
    const float med = r.medianHz;

    // tracking range
    // (Low covers 25-250 Hz: use it whenever the notes fit, with room under the lowest one)
    if (r.lowHz < 34.0f || (r.lowHz < 45.0f && r.highHz <= 240.0f)) p.range = Range::Low;
    else if (r.highHz > 480.0f && r.lowHz >= 50.0f) p.range = Range::Wide;
    else p.range = Range::Mid;

    // sub octave: aim for a sub between 30 and ~60 Hz
    int k = 0;
    if (med / 2.0f >= 30.0f) k = 1;
    if (med / 4.0f >= 38.0f) k = 2;
    p.subOctave = -k;
    const bool pure = r.harmRelDb < -15.0f;
    if (k == 0) {
        // already at sub frequencies: don't stack a copy of the note on a pure tone; thicken anything else
        p.subOn = !pure;
        p.subDb = -6.0f;
        p.subShape = 0.1f;
    } else {
        p.subOn = true;
        p.subDb = r.subRelDb > -8.0f ? -6.0f : r.subRelDb < -20.0f ? 0.0f : -3.0f;
        p.subShape = r.harmRelDb < -22.0f ? 0.1f : 0.0f;
    }
    // harmonics for sine-like sources
    p.harmOn = pure;
    p.harmDb = r.harmRelDb < -25.0f ? -3.0f : -6.0f;
    p.harmTone = 0.4f;
    // root boost where the fundamental is weak next to its overtones
    p.rootOn = r.harmRelDb > -1.0f;
    p.rootDb = std::clamp(4.0f + 0.5f * (r.harmRelDb + 1.0f), 3.0f, 9.0f);
    p.rootWidth = 0.4f;
    p.resOn = false;
    // dynamics
    p.comp = r.crestDb > 15.0f ? 0.35f : r.crestDb > 11.0f ? 0.2f : 0.1f;
    p.lookaheadMs = r.crestDb > 13.0f ? 20.0f : 10.0f;
    p.glideMs = r.slideRatio > 0.06f ? 60.0f : r.slideRatio > 0.02f ? 25.0f : 8.0f;
    p.sensitivity = r.confidence > 0.92f ? 0.45f : r.confidence > 0.82f ? 0.55f : 0.65f;
    p.monoBelowHz = r.sideLowRelDb > -26.0f ? 120.0f : 0.0f;
    p.lowCutHz = r.rumbleRelDb > -12.0f && med > 40.0f ? 20.0f : 0.0f;
    if (r.harmRelDb < -25.0f) { p.satType = SatType::Warm; p.drive = 0.12f; }
    r.params = p;
    r.ok = true;

    // ---- 7. say what it heard and did ----
    r.heard.push_back("Notes " + note(r.lowHz) + " to " + note(r.highHz) + ", mostly around " + note(med) + fmt(" (%.0f Hz)", med));
    if (r.subRelDb < -20.0f) r.heard.push_back("Little sub of its own" + fmt(" (%.0f dB under the note)", -r.subRelDb));
    else if (r.subRelDb > -8.0f) r.heard.push_back("Already plenty of sub under the note");
    if (pure) r.heard.push_back("Few overtones: a pure, sine-like tone");
    else if (r.harmRelDb > -1.0f) r.heard.push_back("Bright: overtones as loud as the note itself");
    else r.heard.push_back("A balanced set of overtones");
    r.heard.push_back(r.crestDb > 13.0f ? "Punchy, fast attacks" : r.crestDb > 9.0f ? "Moderate attacks" : "Smooth, sustained notes");
    if (r.slideRatio > 0.02f) r.heard.push_back("Slides between notes");
    if (p.monoBelowHz > 0.0f) r.heard.push_back("Stereo spread in the low end");
    if (p.lowCutHz > 0.0f) r.heard.push_back("Rumble under 25 Hz");

    if (p.subOn) r.did.push_back(k == 0 ? "SUB on the note itself" + fmt(" at %+.0f dB, to thicken it", p.subDb)
                                        : "SUB " + std::to_string(k) + (k == 1 ? " octave" : " octaves") + " down" + fmt(" at %+.0f dB", p.subDb));
    else r.did.push_back("SUB off: the note is already in sub range");
    if (p.harmOn) r.did.push_back("HARMONICS on, so it reads on phones and laptops");
    if (p.rootOn) r.did.push_back("ROOT" + fmt(" %+.0f dB on the fundamental", p.rootDb));
    r.did.push_back(fmt("Compress %.0f %%", p.comp * 100.0) + fmt(", lookahead %.0f ms", p.lookaheadMs));
    if (p.glideMs > 10.0f) r.did.push_back(fmt("Glide %.0f ms to follow the slides", p.glideMs));
    if (p.monoBelowHz > 0.0f) r.did.push_back(fmt("Mono below %.0f Hz", p.monoBelowHz));
    if (p.lowCutHz > 0.0f) r.did.push_back(fmt("Low cut at %.0f Hz", p.lowCutHz));
    if (p.drive > 0.0f) r.did.push_back("A touch of warm saturation");
    return r;
}

} // namespace quazar
