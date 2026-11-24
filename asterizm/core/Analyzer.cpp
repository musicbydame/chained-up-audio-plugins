#include "Analyzer.h"
#include "Fft.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace asterizm {

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kRate = 11025.0;     // analysis rate
constexpr int kYinWindow = 384;       // ~35 ms
constexpr int kYinMaxLag = 170;       // ~65 Hz
constexpr int kYinMinLag = 10;        // ~1.1 kHz
constexpr int kYinHop = 64;           // ~5.8 ms
constexpr int kFftSize = 4096;        // ~370 ms
constexpr int kFftHop = 512;          // ~46 ms
constexpr double kMaxSeconds = 180.0;

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void lowpass(double fs, double hz, double q) {
        const double w = 2.0 * kPi * hz / fs, c = std::cos(w), al = std::sin(w) / (2.0 * q), a0 = 1.0 + al;
        b0 = (1.0 - c) * 0.5 / a0; b1 = (1.0 - c) / a0; b2 = b0; a1 = -2.0 * c / a0; a2 = (1.0 - al) / a0;
    }
    float run(float x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
};

std::vector<float> toAnalysisRate(const float* x, int n, double fs) {
    if (std::abs(fs - kRate) < 1.0) return std::vector<float>(x, x + n);
    // 4th-order Butterworth low pass, then linear interpolation (fine at this ratio)
    Biquad f1, f2;
    f1.lowpass(fs, std::min(4600.0, fs * 0.45), 0.5412);
    f2.lowpass(fs, std::min(4600.0, fs * 0.45), 1.3066);
    std::vector<float> filtered((size_t) n);
    for (int i = 0; i < n; ++i) filtered[(size_t) i] = f2.run(f1.run(x[i]));
    const double step = fs / kRate;
    const int outN = (int) std::floor((n - 1) / step);
    std::vector<float> out((size_t) std::max(0, outN));
    for (int i = 0; i < outN; ++i) {
        const double p = i * step;
        const int k = (int) p;
        const double fr = p - k;
        out[(size_t) i] = (float) (filtered[(size_t) k] * (1.0 - fr) + filtered[(size_t) std::min(n - 1, k + 1)] * fr);
    }
    return out;
}

double median(std::vector<double> v) {
    if (v.empty()) return 0.0;
    std::nth_element(v.begin(), v.begin() + (long) v.size() / 2, v.end());
    return v[v.size() / 2];
}

double toMidi(double hz) { return 69.0 + 12.0 * std::log2(hz / 440.0); }

// ---- YIN, frame by frame
struct PitchFrame {
    double t = 0.0;      // seconds (centre of the window)
    double midi = 0.0;   // fractional, before the tuning correction
    float conf = 0.0f;   // 1 - normalised difference
    float rmsDb = -120.0f;
    bool voiced = false;
};

std::vector<PitchFrame> trackPitch(const std::vector<float>& x) {
    std::vector<PitchFrame> frames;
    const int n = (int) x.size();
    if (n < kYinWindow + kYinMaxLag + 2) return frames;
    std::vector<double> d((size_t) kYinMaxLag + 1), dn((size_t) kYinMaxLag + 1);
    for (int start = 0; start + kYinWindow + kYinMaxLag < n; start += kYinHop) {
        PitchFrame f;
        f.t = (start + kYinWindow * 0.5) / kRate;
        const float* w = x.data() + start;
        double e = 0.0;
        for (int j = 0; j < kYinWindow; ++j) e += (double) w[j] * w[j];
        f.rmsDb = (float) (10.0 * std::log10(e / kYinWindow + 1e-20));
        if (f.rmsDb < -75.0f) { frames.push_back(f); continue; }
        for (int tau = 1; tau <= kYinMaxLag; ++tau) {
            double s = 0.0;
            const float* a = w;
            const float* b = w + tau;
            for (int j = 0; j < kYinWindow; ++j) {
                const double v = (double) a[j] - b[j];
                s += v * v;
            }
            d[(size_t) tau] = s;
        }
        double run = 0.0;
        dn[0] = 1.0;
        for (int tau = 1; tau <= kYinMaxLag; ++tau) {
            run += d[(size_t) tau];
            dn[(size_t) tau] = run > 0.0 ? d[(size_t) tau] * tau / run : 1.0;
        }
        int best = -1;
        for (int tau = kYinMinLag; tau < kYinMaxLag; ++tau)
            if (dn[(size_t) tau] < 0.15) {
                while (tau + 1 < kYinMaxLag && dn[(size_t) tau + 1] < dn[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        if (best < 0) {
            best = kYinMinLag;
            for (int tau = kYinMinLag; tau < kYinMaxLag; ++tau)
                if (dn[(size_t) tau] < dn[(size_t) best]) best = tau;
        }
        // parabolic refinement
        double lag = best;
        if (best > 1 && best < kYinMaxLag) {
            const double y0 = dn[(size_t) best - 1], y1 = dn[(size_t) best], y2 = dn[(size_t) best + 1];
            const double den = y0 - 2.0 * y1 + y2;
            if (std::abs(den) > 1e-12) lag = best + 0.5 * (y0 - y2) / den;
        }
        f.conf = (float) std::clamp(1.0 - dn[(size_t) best], 0.0, 1.0);
        f.midi = toMidi(kRate / lag);
        f.voiced = f.conf > 0.72f;
        frames.push_back(f);
    }
    return frames;
}

// ---- multi-pitch on an FFT
struct Peak { double hz, mag; };
struct PolyFrame { double t; std::vector<std::pair<int, float>> pitches; float level; };

std::vector<PolyFrame> multiPitch(const std::vector<float>& x, double tuningSemis) {
    std::vector<PolyFrame> out;
    const int n = (int) x.size();
    if (n < kFftSize / 4) return out;
    umbra::Fft fft;
    fft.prepare(kFftSize);
    fft.setSize(kFftSize);
    std::vector<float> win((size_t) kFftSize), buf((size_t) kFftSize), re((size_t) kFftSize / 2 + 1), im((size_t) kFftSize / 2 + 1);
    for (int i = 0; i < kFftSize; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos(2.0 * kPi * i / (kFftSize - 1)));
    std::vector<double> mag((size_t) kFftSize / 2 + 1);
    const double binHz = kRate / kFftSize;
    for (int start = -kFftSize / 2; start < n - kFftSize / 4; start += kFftHop) {
        double energy = 0.0;
        for (int i = 0; i < kFftSize; ++i) {
            const int k = start + i;
            const float v = (k >= 0 && k < n) ? x[(size_t) k] : 0.0f;
            buf[(size_t) i] = v * win[(size_t) i];
            energy += (double) v * v;
        }
        PolyFrame pf;
        pf.t = (start + kFftSize * 0.5) / kRate;
        pf.level = (float) (10.0 * std::log10(energy / kFftSize + 1e-20));
        if (pf.level < -75.0f) { out.push_back(pf); continue; }
        fft.forward(buf.data(), re.data(), im.data());
        double top = 0.0;
        for (size_t k = 0; k < mag.size(); ++k) { mag[k] = std::sqrt((double) re[k] * re[k] + (double) im[k] * im[k]); top = std::max(top, mag[k]); }
        std::vector<Peak> peaks;
        const int kLo = 4, kHi = std::min((int) mag.size() - 3, (int) (2600.0 / binHz));
        for (int k = kLo; k < kHi; ++k) {
            const double m = mag[(size_t) k];
            if (m < top * 0.015 || m <= mag[(size_t) k - 1] || m < mag[(size_t) k + 1] || m < mag[(size_t) k - 2] || m < mag[(size_t) k + 2]) continue;
            const double a = std::log(mag[(size_t) k - 1] + 1e-12), b = std::log(m + 1e-12), c = std::log(mag[(size_t) k + 1] + 1e-12);
            const double den = a - 2.0 * b + c;
            const double off = std::abs(den) > 1e-12 ? 0.5 * (a - c) / den : 0.0;
            peaks.push_back({ (k + off) * binHz, m });
        }
        if (peaks.empty()) { out.push_back(pf); continue; }
        // iterative: the most salient fundamental, its harmonics damped, again
        float first = 0.0f;
        for (int iter = 0; iter < 6; ++iter) {
            int bestM = -1;
            double bestS = 0.0;
            for (int m = 33; m <= 96; ++m) {
                const double f0 = 440.0 * std::pow(2.0, (m - 69 + tuningSemis) / 12.0);
                double s = 0.0;
                bool hasFundamental = false;
                for (int h = 1; h <= 8; ++h) {
                    const double target = f0 * h;
                    if (target > 2600.0) break;
                    double best = 0.0;
                    for (const auto& p : peaks)
                        if (std::abs(p.hz / target - 1.0) < 0.028) best = std::max(best, p.mag);
                    if (h == 1 && best > 0.0) hasFundamental = true;
                    s += best * std::pow(0.82, h - 1);
                }
                if (hasFundamental && s > bestS) { bestS = s; bestM = m; }
            }
            if (bestM < 0) break;
            if (iter == 0) first = (float) bestS;
            if (bestS < first * 0.22) break;
            pf.pitches.push_back({ bestM, (float) (bestS / first) });
            const double f0 = 440.0 * std::pow(2.0, (bestM - 69 + tuningSemis) / 12.0);
            for (auto& p : peaks)
                for (int h = 1; h <= 8; ++h)
                    if (std::abs(p.hz / (f0 * h) - 1.0) < 0.028) { p.mag *= 0.25; break; }
        }
        out.push_back(pf);
    }
    return out;
}

double measureTuning(const std::vector<PitchFrame>& frames) {
    double sx = 0.0, sy = 0.0;
    for (const auto& f : frames) {
        if (!f.voiced || f.conf < 0.85f) continue;
        const double dev = f.midi - std::round(f.midi);
        const double w = std::pow(10.0, f.rmsDb / 20.0);
        sx += w * std::cos(2.0 * kPi * dev);
        sy += w * std::sin(2.0 * kPi * dev);
    }
    if (std::hypot(sx, sy) < 1e-9) return 0.0;
    return std::atan2(sy, sx) / (2.0 * kPi); // semitones, -0.5..0.5
}

std::vector<Note> segmentMelody(const std::vector<PitchFrame>& frames, double tuning, double secToBeat, double offsetBeats, float gateDb) {
    std::vector<Note> notes;
    const int nf = (int) frames.size();
    auto usable = [&](int i) { return frames[(size_t) i].voiced && frames[(size_t) i].rmsDb > gateDb; };
    // corrected pitch, median of 5 voiced neighbours
    std::vector<double> m((size_t) nf, 0.0);
    for (int i = 0; i < nf; ++i) {
        if (!usable(i)) continue;
        std::vector<double> v;
        for (int j = std::max(0, i - 2); j <= std::min(nf - 1, i + 2); ++j)
            if (usable(j)) v.push_back(frames[(size_t) j].midi - tuning);
        m[(size_t) i] = median(v);
    }
    float peakDb = -120.0f;
    for (const auto& f : frames) peakDb = std::max(peakDb, f.rmsDb);

    const double hopSec = kYinHop / kRate;
    int start = -1, lastVoiced = -1, offCount = 0, moveCount = 0;
    auto close = [&](int from, int to) { // frames [from, to]
        if (from < 0 || to - from + 1 < 12) return; // ~70 ms minimum
        std::vector<double> v;
        double conf = 0.0, lvl = 0.0;
        int count = 0;
        const int skip = from + (to - from + 1) * 15 / 100; // skip the scoop into the note
        for (int i = skip; i <= to; ++i)
            if (usable(i)) { v.push_back(m[(size_t) i]); conf += frames[(size_t) i].conf; lvl += std::pow(10.0, (frames[(size_t) i].rmsDb - peakDb) / 20.0); ++count; }
        if (count < 6) return;
        Note nt;
        nt.midi = (int) std::lround(median(v));
        nt.start = offsetBeats + (frames[(size_t) from].t - kYinWindow * 0.25 / kRate) * secToBeat;
        nt.length = (frames[(size_t) to].t - frames[(size_t) from].t + hopSec) * secToBeat;
        nt.strength = (float) std::clamp((conf / count) * std::sqrt(lvl / count) * 1.4, 0.05, 1.0);
        notes.push_back(nt);
    };
    for (int i = 0; i < nf; ++i) {
        if (usable(i)) {
            offCount = 0;
            if (start < 0) { start = i; moveCount = 0; }
            else {
                // the note's pitch so far (median of its last frames)
                std::vector<double> v;
                for (int j = std::max(start, i - 1 - 16); j < i - moveCount; ++j)
                    if (usable(j)) v.push_back(m[(size_t) j]);
                const double ref = v.empty() ? m[(size_t) i] : median(v);
                if (std::abs(m[(size_t) i] - std::round(ref)) > 0.7) {
                    if (++moveCount >= 7) { // held for ~40 ms: a new note
                        close(start, i - moveCount);
                        start = i - moveCount + 1;
                        moveCount = 0;
                    }
                } else {
                    moveCount = 0;
                }
                // a re-sung note on the same pitch: the level jumps
                if (i - start > 14 && i >= 4 && frames[(size_t) i].rmsDb - frames[(size_t) i - 4].rmsDb > 9.0f) {
                    close(start, i - 3);
                    start = i - 2;
                }
            }
            lastVoiced = i;
        } else if (start >= 0) {
            if (++offCount >= 5) { close(start, lastVoiced); start = -1; offCount = 0; }
        }
    }
    if (start >= 0) close(start, lastVoiced);
    // join the same pitch across tiny gaps (breaths, consonants)
    std::vector<Note> merged;
    for (const auto& nt : notes) {
        if (!merged.empty()) {
            auto& p = merged.back();
            const double gapBeats = nt.start - (p.start + p.length);
            if (p.midi == nt.midi && gapBeats < 0.05 * secToBeat) {
                p.length = nt.start + nt.length - p.start;
                p.strength = std::max(p.strength, nt.strength);
                continue;
            }
        }
        merged.push_back(nt);
    }
    return merged;
}

void chromaFromNotes(Analysis& a) {
    const int beats = std::max(1, (int) std::ceil(a.lengthBeats - 1e-6));
    a.chroma.assign((size_t) beats, {});
    for (const auto& nt : a.notes) {
        for (int b = std::max(0, (int) std::floor(nt.start)); b < beats && b < nt.start + nt.length; ++b) {
            const double ov = std::min<double>(b + 1, nt.start + nt.length) - std::max<double>(b, nt.start);
            if (ov > 0) a.chroma[(size_t) b][(size_t) pcOf(nt.midi)] += (float) (ov * nt.strength);
        }
    }
    for (auto& c : a.chroma) {
        float s = 0.0f;
        for (float v : c) s += v;
        if (s > 1e-6f)
            for (float& v : c) v /= s;
    }
}

} // namespace

int Analysis::bars() const {
    // a ring-out tail under a beat past the last bar line isn't another bar, unless a note starts there
    int b = (int) std::ceil((lengthBeats - 1.0) / beatsPerBar - 1e-6);
    for (const auto& n : notes) b = std::max(b, (int) std::floor(n.start / beatsPerBar + 1e-6) + 1);
    return std::clamp(b, 1, 64);
}

int Analysis::lowestNote() const {
    int lo = 127;
    for (const auto& n : notes) lo = std::min(lo, n.midi);
    return notes.empty() ? 60 : lo;
}

int Analysis::highestNote() const {
    int hi = 0;
    for (const auto& n : notes) hi = std::max(hi, n.midi);
    return notes.empty() ? 72 : hi;
}

Analysis analyseAudio(const float* mono, int n, double fs, double bpm, double offsetBeats, SourceKind kind) {
    Analysis a;
    a.bpm = std::clamp(bpm, 20.0, 400.0);
    n = std::min(n, (int) (kMaxSeconds * fs));
    if (n <= 0 || fs <= 0.0) return a;
    const auto x = toAnalysisRate(mono, n, fs);
    const double secToBeat = a.bpm / 60.0;
    a.lengthBeats = offsetBeats + (double) n / fs * secToBeat;

    // overview
    {
        const int cols = std::max(1, (int) std::ceil(a.lengthBeats * Analysis::kOverviewPerBeat));
        a.overview.assign((size_t) cols, 0.0f);
        for (size_t i = 0; i < x.size(); ++i) {
            const double beat = offsetBeats + i / kRate * secToBeat;
            const int c = std::clamp((int) (beat * Analysis::kOverviewPerBeat), 0, cols - 1);
            a.overview[(size_t) c] = std::max(a.overview[(size_t) c], std::abs(x[i]));
        }
        float peak = 1e-9f;
        for (float v : a.overview) peak = std::max(peak, v);
        for (float& v : a.overview) v /= peak;
    }

    const auto frames = trackPitch(x);
    float peakDb = -120.0f;
    for (const auto& f : frames) peakDb = std::max(peakDb, f.rmsDb);
    const float gateDb = std::max(-65.0f, peakDb - 40.0f);
    const double tuning = measureTuning(frames);
    a.tuningCents = (float) (tuning * 100.0);
    int active = 0, voiced = 0;
    for (const auto& f : frames)
        if (f.rmsDb > gateDb) { ++active; if (f.voiced) ++voiced; }
    a.voicedFraction = active > 0 ? (float) voiced / (float) active : 0.0f;

    const auto poly = multiPitch(x, tuning);
    double pitchesPerFrame = 0.0;
    int polyActive = 0;
    float polyPeak = -120.0f;
    for (const auto& pf : poly) polyPeak = std::max(polyPeak, pf.level);
    for (const auto& pf : poly) {
        if (pf.level < polyPeak - 40.0f) continue;
        ++polyActive;
        for (const auto& p : pf.pitches)
            if (p.second >= 0.45f) pitchesPerFrame += 1.0;
    }
    pitchesPerFrame /= std::max(1, polyActive);

    bool isPoly = kind == SourceKind::Chords;
    if (kind == SourceKind::Auto)
        isPoly = (pitchesPerFrame >= 1.7 && a.voicedFraction < 0.6f) || (a.voicedFraction < 0.25f && pitchesPerFrame >= 1.25);
    a.polyphonic = isPoly;

    if (!isPoly) {
        a.notes = segmentMelody(frames, tuning, secToBeat, offsetBeats, gateDb);
        chromaFromNotes(a);
        return a;
    }

    // chords: pitches held on an 1/8-note grid become notes; chroma from the saliences
    const double cell = 0.5;
    const int cells = std::max(1, (int) std::ceil(a.lengthBeats / cell));
    std::vector<std::array<float, 128>> grid((size_t) cells);
    std::vector<int> counts((size_t) cells, 0);
    for (auto& g : grid) g.fill(0.0f);
    const int beats = std::max(1, (int) std::ceil(a.lengthBeats - 1e-6));
    a.chroma.assign((size_t) beats, {});
    for (const auto& pf : poly) {
        if (pf.level < polyPeak - 40.0f) continue;
        const double beat = offsetBeats + pf.t * secToBeat;
        const int c = (int) std::floor(beat / cell);
        if (c < 0 || c >= cells) continue;
        ++counts[(size_t) c];
        for (const auto& p : pf.pitches) {
            grid[(size_t) c][(size_t) p.first] += p.second;
            const int b = std::clamp((int) beat, 0, beats - 1);
            a.chroma[(size_t) b][(size_t) pcOf(p.first)] += p.second;
        }
    }
    for (auto& c : a.chroma) {
        float s = 0.0f;
        for (float v : c) s += v;
        if (s > 1e-6f)
            for (float& v : c) v /= s;
    }
    for (int m = 0; m < 128; ++m) {
        int from = -1;
        float sum = 0.0f;
        for (int c = 0; c <= cells; ++c) {
            const float v = c < cells && counts[(size_t) c] > 0 ? grid[(size_t) c][(size_t) m] / (float) counts[(size_t) c] : 0.0f;
            if (v >= 0.35f) {
                if (from < 0) { from = c; sum = 0.0f; }
                sum += v;
            } else if (from >= 0) {
                Note nt;
                nt.midi = m;
                nt.start = from * cell;
                nt.length = (c - from) * cell;
                nt.strength = std::clamp(sum / (float) (c - from), 0.05f, 1.0f);
                a.notes.push_back(nt);
                from = -1;
            }
        }
    }
    std::sort(a.notes.begin(), a.notes.end(), [](const Note& p, const Note& q) { return p.start < q.start || (p.start == q.start && p.midi < q.midi); });
    return a;
}

Analysis analyseNotes(std::vector<Note> notes, double bpm, double lengthBeats) {
    Analysis a;
    a.bpm = std::clamp(bpm, 20.0, 400.0);
    std::sort(notes.begin(), notes.end(), [](const Note& p, const Note& q) { return p.start < q.start || (p.start == q.start && p.midi < q.midi); });
    double end = lengthBeats;
    for (const auto& nt : notes) end = std::max(end, nt.start + nt.length);
    a.lengthBeats = std::ceil(end / a.beatsPerBar - 1e-6) * a.beatsPerBar;
    a.notes = std::move(notes);
    // more than one note at once most of the time: chords
    double overlap = 0.0, total = 0.0;
    for (size_t i = 0; i < a.notes.size(); ++i) {
        total += a.notes[i].length;
        for (size_t j = i + 1; j < a.notes.size() && a.notes[j].start < a.notes[i].start + a.notes[i].length; ++j)
            overlap += std::min(a.notes[i].start + a.notes[i].length, a.notes[j].start + a.notes[j].length) - a.notes[j].start;
    }
    a.polyphonic = total > 0.0 && overlap / total > 0.5;
    a.voicedFraction = 1.0f;
    chromaFromNotes(a);
    a.overview.assign((size_t) std::max(1.0, a.lengthBeats * Analysis::kOverviewPerBeat), 0.0f);
    return a;
}

std::array<float, 12> pitchProfile(const Analysis& a) {
    std::array<float, 12> h {};
    for (const auto& nt : a.notes) {
        const double pos = std::fmod(nt.start, (double) a.beatsPerBar);
        const float metric = pos < 0.1 || pos > a.beatsPerBar - 0.1 ? 1.35f : (std::abs(pos - std::round(pos)) < 0.1 ? 1.1f : 1.0f);
        h[(size_t) pcOf(nt.midi)] += (float) std::min(nt.length, 4.0) * nt.strength * metric;
    }
    if (a.polyphonic)
        for (const auto& c : a.chroma)
            for (int i = 0; i < 12; ++i) h[(size_t) i] += c[(size_t) i] * 0.5f;
    float s = 0.0f;
    for (float v : h) s += v;
    if (s > 0.0f)
        for (float& v : h) v /= s;
    return h;
}

std::vector<KeyGuess> detectKey(const Analysis& a, const Key* hint) {
    const auto h = pitchProfile(a);
    static const float kDegree[7] = { 0.75f, 0.45f, 0.55f, 0.45f, 0.72f, 0.42f, 0.40f };
    static const float kPrior[(size_t) Mode::Count] = { 0.03f, 0.03f, -0.015f, -0.04f, -0.04f, -0.015f, -0.05f };

    // the last long note and the first note lean towards the tonic
    int lastPc = -1, firstPc = -1;
    for (auto it = a.notes.rbegin(); it != a.notes.rend(); ++it)
        if (it->length >= 0.75) { lastPc = pcOf(it->midi); break; }
    if (!a.notes.empty()) firstPc = pcOf(a.notes.front().midi);

    float mean = 0.0f;
    for (float v : h) mean += v / 12.0f;
    std::vector<KeyGuess> out;
    for (int m = 0; m < (int) Mode::Count; ++m) {
        // one degree template for every mode, so they compete on equal terms (Kostka-Payne's
        // minor profile all but forbids the b7, which pop and house melodies sing all the time)
        float tmpl[12];
        for (float& v : tmpl) v = 0.07f;
        for (int d = 0; d < 7; ++d) tmpl[modeSteps((Mode) m)[(size_t) d]] = kDegree[d];
        float tm = 0.0f;
        for (float v : tmpl) tm += v / 12.0f;
        for (int t = 0; t < 12; ++t) {
            double sxy = 0, sxx = 0, syy = 0;
            for (int i = 0; i < 12; ++i) {
                const double x = h[(size_t) wrap12(i + t)] - mean, y = tmpl[i] - tm;
                sxy += x * y; sxx += x * x; syy += y * y;
            }
            float score = sxx > 0 ? (float) (sxy / std::sqrt(sxx * syy)) : 0.0f;
            score += kPrior[m];
            const Key k { t, (Mode) m };
            // a mode only wins when the melody sings the note that sets it apart
            // (dorian's 6th, phrygian's b2, lydian's #4, mixolydian's b7, harmonic minor's 7th)
            static const int kTell[(size_t) Mode::Count] = { -1, -1, 9, 1, 6, 10, 11 };
            if (kTell[m] >= 0 && h[(size_t) wrap12(t + kTell[m])] < 0.04f) score -= 0.25f;
            if (lastPc == t) score += 0.04f;
            if (firstPc == t) score += 0.015f;
            // a scale note the melody leans on that this key doesn't have
            float outside = 0.0f;
            for (int i = 0; i < 12; ++i)
                if (!k.inScale(i)) outside += h[(size_t) i];
            score -= outside * 0.6f;
            if (hint != nullptr) {
                if (*hint == k) score += 0.2f;
                else if (hint->tonic == t && modeIsMinor(hint->mode) == modeIsMinor((Mode) m)) score += 0.05f;
            }
            out.push_back({ k, score, 0.0f });
        }
    }
    std::sort(out.begin(), out.end(), [](const KeyGuess& p, const KeyGuess& q) { return p.score > q.score; });
    double weight = 0.0;
    for (const auto& nt : a.notes) weight += nt.length;
    const float amount = (float) std::clamp(weight / 12.0, 0.25, 1.0);
    // confidence: how far the best key is ahead of the next one, scaled by how much material there is
    if (out.size() > 1) {
        const float margin = out[0].score - out[1].score;
        out[0].confidence = std::clamp((0.45f + margin * 4.0f) * amount + std::max(0.0f, out[0].score - 0.6f) * 0.5f, 0.05f, 0.99f);
    }
    return out;
}

} // namespace asterizm
