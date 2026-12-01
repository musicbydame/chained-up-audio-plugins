#include "Generator.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <map>
#include <set>
#include <tuple>
#include <cstdio>
#include <cstdlib>

namespace pryzm {

namespace {

constexpr float kReject = -1.0e6f;
constexpr int kBeam = 64;
constexpr int kMaxBars = 8; // a loop, not a song: chords never run longer than 8 bars

uint32_t hash3(uint32_t a, uint32_t b, uint32_t c) {
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}
float noise(uint32_t seed, uint32_t slot, uint32_t cand) { return (float) (hash3(seed, slot, cand) & 0xFFFFFF) / (float) 0xFFFFFF - 0.5f; }

bool icOne(int a, int b) { const int d = wrap12(a - b); return d == 1 || d == 11; }

struct Cand {
    Chord chord;
    float base = 0.0f; // flavour, density and colour preference
    int fn = 0;
    uint16_t mask = 0; // pitch classes
};

// ---------------------------------------------------------------- flavour tables

float qualityBonus(Flavour f, Quality q) {
    using Q = Quality;
    switch (f) {
        case Flavour::Deep:
            switch (q) {
                case Q::Min7: return 0.3f; case Q::Min9: return 0.5f; case Q::Min11: return 0.45f; case Q::Min7Add11: return 0.4f;
                case Q::Dom9Sus4: return 0.25f; case Q::Dom7Sus4: return 0.1f; case Q::Maj7: return 0.2f; case Q::Maj9: return 0.35f;
                case Q::Add9: return 0.2f; case Q::MinAdd9: return 0.25f; case Q::Sus2: return 0.2f; case Q::SixNine: return 0.1f;
                case Q::Dim: return -0.6f; case Q::Dom7: return -0.25f; case Q::Dom13: return -0.3f; case Q::Maj6: return -0.2f;
                default: return 0.0f;
            }
        case Flavour::Soul:
            switch (q) {
                case Q::Maj9: return 0.5f; case Q::Min9: return 0.5f; case Q::Dom9: return 0.4f; case Q::Dom13: return 0.5f;
                case Q::Min11: return 0.35f; case Q::SixNine: return 0.35f; case Q::Maj7: return 0.3f; case Q::Min7: return 0.3f;
                case Q::Dom7: return 0.2f; case Q::HalfDim7: return 0.2f; case Q::Maj13: return 0.3f; case Q::Min6: return 0.15f;
                case Q::Major: case Q::Minor: return -0.15f; case Q::Dim: return -0.5f; case Q::Sus2: return -0.1f;
                default: return 0.0f;
            }
        case Flavour::Cinematic:
            switch (q) {
                case Q::Major: return 0.25f; case Q::Minor: return 0.25f; case Q::Sus2: return 0.4f; case Q::Sus4: return 0.3f;
                case Q::Add9: return 0.4f; case Q::MinAdd9: return 0.45f; case Q::Maj7: return 0.1f; case Q::Maj7Sharp11: return 0.2f;
                case Q::Min6: return 0.1f; case Q::Aug: return -0.2f;
                case Q::Dom7: return -0.35f; case Q::Dom9: return -0.3f; case Q::Dom13: return -0.6f; case Q::Min11: return -0.1f;
                default: return 0.0f;
            }
        case Flavour::Dark:
            switch (q) {
                case Q::Minor: return 0.3f; case Q::MinAdd9: return 0.35f; case Q::Min7: return 0.2f; case Q::MinMaj7: return 0.45f;
                case Q::HalfDim7: return 0.3f; case Q::Dim: return 0.1f; case Q::Dim7: return 0.1f; case Q::Sus2: return 0.15f;
                case Q::Min11: return 0.2f; case Q::Min9: return 0.15f; case Q::Maj7: return -0.1f;
                case Q::Dom13: return -0.6f; case Q::SixNine: return -0.5f; case Q::Maj6: return -0.4f; case Q::Maj9: return -0.2f;
                default: return 0.0f;
            }
        case Flavour::Dreamy:
            switch (q) {
                case Q::Maj7: return 0.4f; case Q::Maj9: return 0.5f; case Q::Maj7Sharp11: return 0.55f; case Q::Add9: return 0.4f;
                case Q::SixNine: return 0.4f; case Q::Sus2: return 0.3f; case Q::Min9: return 0.3f; case Q::Maj13: return 0.2f;
                case Q::MinAdd9: return 0.2f; case Q::Min11: return 0.15f;
                case Q::Dim: return -0.6f; case Q::Dom7: return -0.35f; case Q::Dom13: return -0.2f; case Q::HalfDim7: return -0.2f;
                default: return 0.0f;
            }
        case Flavour::PopArt:
            switch (q) {
                case Q::Major: return 0.2f; case Q::Minor: return 0.2f; case Q::Sus2: return 0.3f; case Q::Sus4: return 0.3f;
                case Q::Add9: return 0.35f; case Q::MinAdd9: return 0.2f; case Q::Maj7: return 0.1f; case Q::Min7: return 0.1f;
                case Q::Dom13: return -0.4f; case Q::Dim: return -0.4f; case Q::HalfDim7: return -0.2f;
                default: return 0.0f;
            }
        default: return 0.0f;
    }
}

// root motion (interval up from a to b, semitones) and the flavour's own moves
float motionScore(Flavour f, int iv) {
    static const float base[12] = { -0.3f, 0.0f, 0.35f, 0.3f, 0.25f, 0.7f, -0.4f, 0.3f, 0.4f, 0.45f, 0.35f, 0.1f };
    float s = base[wrap12(iv)];
    switch (f) {
        case Flavour::Deep: if (iv == 10) s += 0.25f; if (iv == 8) s += 0.2f; if (iv == 3) s += 0.15f; break;
        case Flavour::Soul: if (iv == 5) s += 0.3f; if (iv == 2) s += 0.1f; if (iv == 11) s += 0.15f; break;
        case Flavour::Cinematic: if (iv == 4 || iv == 8) s += 0.3f; if (iv == 3 || iv == 9) s += 0.15f; break;
        case Flavour::Dark: if (iv == 1) s += 0.35f; if (iv == 11) s += 0.2f; if (iv == 8) s += 0.2f; break;
        case Flavour::Dreamy: if (iv == 2) s += 0.25f; if (iv == 4) s += 0.2f; if (iv == 7) s += 0.1f; break;
        case Flavour::PopArt: if (iv == 9) s += 0.15f; if (iv == 7) s += 0.1f; if (iv == 2) s += 0.1f; break;
        default: break;
    }
    return s;
}

// ---------------------------------------------------------------- candidates

std::vector<Quality> palette(float density) {
    using Q = Quality;
    std::vector<Q> p { Q::Major, Q::Minor, Q::Dim, Q::Sus2, Q::Sus4, Q::Aug };
    if (density >= 0.25f) for (Q q : { Q::Maj7, Q::Min7, Q::Dom7, Q::HalfDim7, Q::Add9, Q::MinAdd9, Q::Maj6, Q::Min6, Q::Dom7Sus4, Q::MinMaj7, Q::Dim7 }) p.push_back(q);
    if (density >= 0.55f) for (Q q : { Q::Maj9, Q::Min9, Q::Dom9, Q::Min11, Q::SixNine, Q::Dom9Sus4, Q::Maj7Sharp11, Q::Min7Add11 }) p.push_back(q);
    if (density >= 0.75f) for (Q q : { Q::Dom13, Q::Maj13 }) p.push_back(q);
    return p;
}

uint16_t maskOf(const Chord& c) {
    uint16_t m = 0;
    for (int pc : c.pcs()) m |= (uint16_t) (1u << pc);
    return m;
}

Cand makeCand(const Chord& c, const Key& k, const Settings& s) {
    Cand x;
    x.chord = c;
    x.fn = functionOf(c, k);
    x.mask = maskOf(c);
    const auto& info = qualityInfo(c.quality);
    const float target = 3.0f + s.density * 2.5f;
    x.base = qualityBonus(s.flavour, c.quality) - 0.3f * std::abs((float) info.complexity - target);
    if (c.quality == Quality::Dim) x.base -= 0.4f;
    if (c.quality == Quality::Dim7) x.base -= 0.3f;
    if (c.quality == Quality::Aug) x.base -= s.flavour == Flavour::Cinematic ? 0.2f : 1.0f;
    if (c.quality == Quality::MinMaj7 && s.flavour != Flavour::Dark && s.flavour != Flavour::Cinematic) x.base -= 0.4f;
    // suspensions belong on the dominant (and the tonic, ii and v in deep house); elsewhere they read as a mistake
    {
        const int iv = wrap12(c.root - k.tonic);
        const bool sus = c.quality == Quality::Sus2 || c.quality == Quality::Sus4;
        const bool domSus = c.quality == Quality::Dom7Sus4 || c.quality == Quality::Dom9Sus4;
        const bool home = iv == 7 || (c.source == Source::Secondary);
        const bool deepOk = s.flavour == Flavour::Deep && (iv == 2 || iv == 0 || iv == 5);
        if (domSus && !home) x.base -= deepOk ? 0.35f : 0.6f;
        if (sus && !(home || iv == 0 || iv == 5 || iv == 10)) x.base -= 0.3f;
    }
    const float col = s.colour;
    switch (c.source) {
        case Source::Diatonic: break;
        case Source::Borrowed: x.base -= (1.0f - col) * 1.1f - col * 0.25f; break;
        case Source::Secondary: x.base -= (1.0f - col) * 0.9f + 0.1f; break;
        case Source::TritoneSub: x.base -= (1.0f - col) * 1.5f + 0.2f; break;
        case Source::Chromatic: x.base -= (1.0f - col) * 1.6f + 0.2f; break;
    }
    // the flavour's favourite colours
    if (c.source == Source::Borrowed) {
        const int iv = wrap12(c.root - k.tonic);
        if (s.flavour == Flavour::Dark && iv == 1) x.base += 0.3f;      // bII
        if (s.flavour == Flavour::Cinematic) x.base += 0.2f;
        if (s.flavour == Flavour::Deep && (iv == 10 || iv == 5)) x.base += 0.1f;
    }
    if (s.flavour == Flavour::Soul && (c.source == Source::Secondary || c.source == Source::TritoneSub)) x.base += 0.3f;
    if (s.flavour == Flavour::Cinematic && c.source == Source::Chromatic) x.base += 0.3f;
    return x;
}

std::vector<Cand> buildCandidates(const Key& k, const Settings& s) {
    std::vector<Cand> out;
    std::set<std::pair<int, int>> seen;
    auto add = [&](const Chord& c) {
        if (!seen.insert({ c.root, (int) c.quality }).second) return;
        out.push_back(makeCand(c, k, s));
    };
    const auto pal = palette(s.density);
    // diatonic
    for (int d = 0; d < 7; ++d)
        for (Quality q : pal) {
            const Chord c = makeChord(k, d, 0, q, Source::Diatonic);
            if (chordInScale(c, k)) add(c);
        }
    // the minor key's dominant (harmonic minor's V and vii°7) is standard practice
    if (k.mode == Mode::Minor || k.mode == Mode::Dorian) {
        const Key hm { k.tonic, Mode::HarmonicMinor };
        for (Quality q : { Quality::Major, Quality::Dom7, Quality::Dom7Sus4, Quality::Dom9 })
            if (std::find(pal.begin(), pal.end(), q) != pal.end() || q == Quality::Major) {
                Chord c = makeChord(k, 4, 0, q, Source::Borrowed);
                if (!chordInScale(c, k) && chordInScale(c, hm)) {
                    auto x = makeCand(c, k, s);
                    x.base += (1.0f - s.colour) * 1.1f * 0.85f; // nearly diatonic
                    if (seen.insert({ c.root, (int) c.quality }).second) out.push_back(x);
                }
            }
    }
    if (s.colour <= 0.02f) return out;

    // borrowed from the parallel modes
    const Mode majorish[] = { Mode::Minor, Mode::Dorian, Mode::Mixolydian, Mode::Lydian, Mode::Major };
    const Mode minorish[] = { Mode::Major, Mode::Dorian, Mode::Phrygian, Mode::HarmonicMinor, Mode::Minor };
    const Mode* par = modeIsMinor(k.mode) ? minorish : majorish;
    for (int i = 0; i < 5; ++i) {
        const Key pk { k.tonic, par[i] };
        if (pk.mode == k.mode) continue;
        if (pk.mode == Mode::Phrygian && s.colour < 0.35f) continue;
        for (int d = 0; d < 7; ++d) {
            int alt = wrap12(pk.degreePc(d) - k.degreePc(d));
            if (alt > 6) alt -= 12;
            if (std::abs(alt) > 1) continue;
            for (Quality q : pal) {
                if (q == Quality::Aug || q == Quality::Dim7) continue;
                const Chord c = makeChord(k, d, alt, q, Source::Borrowed);
                if (!chordInScale(c, k) && chordInScale(c, pk)) add(c);
            }
        }
    }
    // secondary dominants of the scale's major and minor chords
    for (int d = 1; d < 7; ++d) {
        const int third = wrap12(k.degreePc(d + 2) - k.degreePc(d)), fifth = wrap12(k.degreePc(d + 4) - k.degreePc(d));
        if (fifth != 7 || (third != 3 && third != 4)) continue;
        const int target = k.degreePc(d);
        const int targetLetter = (k.tonicLetter() + d) % 7;
        for (Quality q : { Quality::Major, Quality::Dom7, Quality::Dom7Sus4, Quality::Dom9, Quality::Dom13 }) {
            if (q != Quality::Major && std::find(pal.begin(), pal.end(), q) == pal.end()) continue;
            Chord c;
            c.root = wrap12(target + 7);
            c.rootLetter = (targetLetter + 4) % 7;
            c.quality = q;
            c.source = Source::Secondary;
            c.target = target;
            c.targetDegree = d;
            if (chordInScale(c, k)) continue; // just a diatonic chord
            if (!seen.insert({ c.root, (int) c.quality }).second) continue;
            out.push_back(makeCand(c, k, s));
        }
    }
    // tritone substitutes (a half step above the target)
    if (s.colour >= 0.5f && s.density >= 0.4f)
        for (int d = 0; d < 7; ++d) {
            const int third = wrap12(k.degreePc(d + 2) - k.degreePc(d)), fifth = wrap12(k.degreePc(d + 4) - k.degreePc(d));
            if (fifth != 7 || (third != 3 && third != 4)) continue;
            for (Quality q : { Quality::Dom7, Quality::Dom9 }) {
                if (std::find(pal.begin(), pal.end(), q) == pal.end()) continue;
                Chord c;
                c.target = k.degreePc(d);
                c.targetDegree = d;
                c.root = wrap12(c.target + 1);
                c.rootLetter = (k.tonicLetter() + d + 1) % 7;
                c.quality = q;
                c.source = Source::TritoneSub;
                if (!seen.insert({ c.root, (int) c.quality }).second) continue;
                out.push_back(makeCand(c, k, s));
            }
        }
    // chromatic mediants: major chords a third from the tonic
    if (s.colour >= 0.55f)
        for (int iv : { 3, 4, 8, 9 })
            for (Quality q : { Quality::Major, Quality::Maj7, Quality::Add9 }) {
                if (q != Quality::Major && std::find(pal.begin(), pal.end(), q) == pal.end()) continue;
                const Chord c = makeChordOnRoot(k, wrap12(k.tonic + iv), q, Source::Chromatic);
                if (chordInScale(c, k)) continue;
                add(c);
            }
    return out;
}

// ---------------------------------------------------------------- the melody, slot by slot

struct SlotInfo {
    double start = 0.0, length = 0.0;
    float w[12] {};
    bool held[12] {};
    float total = 0.0f;
    bool strong = true; // a bar / rate boundary at its start (weak: a split inside a slot)
};

// a note that's heard as part of the harmony in [start, start+len), not a passing note
bool isHeld(const Note& n, double start, double len) {
    if (n.strength < 0.08f) return false;
    const double ov = std::min(start + len, n.start + n.length) - std::max(start, n.start);
    if (ov >= 0.375) return true;
    const bool onBeat = n.start >= start - 1e-6 && std::abs(n.start - std::round(n.start)) < 0.08;
    return onBeat && ov >= 0.25;
}

SlotInfo describe(const Analysis& a, double start, double len) {
    SlotInfo s;
    s.start = start;
    s.length = len;
    for (const auto& n : a.notes) {
        if (n.start >= start + len || n.start + n.length <= start) continue;
        const double ov = std::min(start + len, n.start + n.length) - std::max(start, n.start);
        const double pos = n.start - start;
        float metric = 1.0f;
        if (pos < -1e-6) metric = 0.8f;                                   // held over from before
        else if (pos < 0.1) metric = 1.5f;                                // on the change
        else if (std::abs(n.start - std::round(n.start)) < 0.1) metric = 1.2f;
        const int pc = pcOf(n.midi);
        s.w[pc] += (float) ov * n.strength * metric;
        if (isHeld(n, start, len)) s.held[pc] = true;
    }
    // chord samples: what the chroma hears strongly counts too
    if (a.polyphonic && !a.chroma.empty()) {
        const int b0 = std::max(0, (int) std::floor(start)), b1 = std::min((int) a.chroma.size(), (int) std::ceil(start + len));
        float avg[12] {};
        int n = 0;
        for (int b = b0; b < b1; ++b, ++n)
            for (int i = 0; i < 12; ++i) avg[i] += a.chroma[(size_t) b][(size_t) i];
        if (n > 0)
            for (int i = 0; i < 12; ++i) {
                avg[i] /= (float) n;
                s.w[i] += avg[i] * (float) len * 0.5f;
                if (avg[i] >= 0.15f) s.held[i] = true;
            }
    }
    for (float v : s.w) s.total += v;
    return s;
}

float fitScore(const Cand& c, const SlotInfo& s, const Key& k) {
    if (s.total < 1e-4f) return 0.0f;
    const auto pcs = c.chord.pcs();
    const auto& info = qualityInfo(c.chord.quality);
    float score = 0.0f;
    for (int pc = 0; pc < 12; ++pc) {
        const float w = s.w[pc];
        if (w <= 0.0f) continue;
        float v;
        if (c.mask & (1u << pc)) {
            v = 1.0f;
        } else {
            bool clash = false, chromaticClash = false;
            for (int ct : pcs)
                if (icOne(pc, ct)) { clash = true; if (!k.inScale(ct)) chromaticClash = true; }
            if (s.held[pc] && clash) return kReject;
            const int rel = wrap12(pc - c.chord.root);
            if (s.held[pc]) {
                // a held note that isn't in the chord: fine as a 9th, 11th (minor / sus) or 13th
                const bool tension = rel == 2 || rel == 9 || (rel == 5 && (info.minorThird || !info.majorThird)) || (rel == 10 && info.minorThird);
                v = (tension && k.inScale(pc)) ? 0.35f : -0.6f;
            } else if (clash) {
                v = chromaticClash ? -1.5f : (k.inScale(pc) ? -0.25f : -0.8f);
            } else {
                v = k.inScale(pc) ? 0.15f : -0.3f;
            }
        }
        score += w * v;
    }
    return score / s.total;
}

float transitionScore(const Cand& a, const Cand& b, const Key& k, const Settings& s) {
    const int iv = wrap12(b.chord.root - a.chord.root);
    float t = motionScore(s.flavour, iv);
    if (iv == 0) t = -0.3f; // same root, new colour
    if (a.chord.source == Source::Secondary || a.chord.source == Source::TritoneSub) {
        if (b.chord.root == a.chord.target) t += 1.1f;
        else t -= s.colour > 0.7f ? 0.5f : 1.0f;
    }
    if (b.chord.source == Source::Secondary && iv == 5) t += 0.1f; // a dominant chain
    if (a.fn == 2 && b.fn == 0 && a.chord.source != Source::Secondary) t += 0.3f;
    if (a.fn == 2 && b.fn == 1 && s.flavour != Flavour::Deep && k.mode != Mode::Mixolydian && a.chord.source == Source::Diatonic) t -= 0.2f;
    t += 0.07f * (float) __builtin_popcount((unsigned) (a.mask & b.mask));
    return t;
}

// stock loops, as root intervals from the tonic (their rotations count too)
bool isCliche(const int r[4], bool minor) {
    static const int major[][4] = { { 0, 7, 9, 5 }, { 0, 9, 5, 7 }, { 0, 5, 7, 5 }, { 0, 5, 0, 7 } };
    static const int minorL[][4] = { { 0, 8, 3, 10 }, { 0, 10, 8, 10 }, { 0, 8, 10, 0 }, { 0, 5, 7, 0 } };
    auto match = [&](const int (*set)[4], int n) {
        for (int p = 0; p < n; ++p)
            for (int rot = 0; rot < 4; ++rot) {
                bool ok = true;
                for (int i = 0; i < 4 && ok; ++i) ok = r[i] == set[p][(i + rot) % 4];
                if (ok) return true;
            }
        return false;
    };
    return minor ? match(minorL, 4) : match(major, 4);
}

struct Node {
    int cand = -1, parent = -1;
    float score = 0.0f;
    int last[3] = { -1, -1, -1 }; // the three distinct chords before this one (most recent first)
};

std::vector<SlotInfo> makeSlots(const Analysis& a, const Settings& s, double totalBeats) {
    const int bpb = a.beatsPerBar;
    double base, fine;
    switch (s.rate) {
        case Rate::TwoBars: base = fine = 2.0 * bpb; break;
        case Rate::OneBar: base = fine = bpb; break;
        case Rate::HalfBar: base = fine = bpb * 0.5; break;
        case Rate::Beat: base = fine = 1.0; break;
        case Rate::Auto: default:
            // simple: a chord a bar; then a change at the half bar where the melody asks; dense: half
            // bars as the norm (passing chords add more); very dense: changes on any beat
            if (s.density < 0.4f) { base = bpb; fine = bpb; }
            else if (s.density < 0.75f) { base = bpb; fine = bpb * 0.5; }
            else if (s.density < 0.9f) { base = bpb * 0.5; fine = bpb * 0.5; }
            else { base = bpb * 0.5; fine = 1.0; }
            break;
    }
    std::vector<SlotInfo> slots;
    for (double t = 0.0; t < totalBeats - 1e-6; t += fine) {
        auto si = describe(a, t, std::min(fine, totalBeats - t));
        si.strong = std::abs(std::fmod(t, base)) < 1e-6;
        slots.push_back(si);
    }
    return slots;
}

struct SearchResult { std::vector<int> path; };

SearchResult search(const std::vector<Cand>& cands, const std::vector<SlotInfo>& slots, const Key& k, const Settings& s, uint32_t seed,
                    const std::vector<std::vector<int>>& avoid, float avoidWeight, int phraseSlots, bool forceLoop) {
    // avoid: the earlier options' chord roots, one per beat
    const int S = (int) slots.size(), C = (int) cands.size();
    std::vector<std::vector<Node>> layers;
    layers.reserve((size_t) S);
    const bool minorKey = modeIsMinor(k.mode);
    const float noiseAmt = 0.45f;
    auto ancestor = [&](int layer, int idx, int back) {
        while (back-- > 0 && layer >= 0) { idx = layers[(size_t) layer][(size_t) idx].parent; --layer; }
        return layer >= 0 && idx >= 0 ? layers[(size_t) layer][(size_t) idx].cand : -1;
    };

    std::vector<float> fits((size_t) C);
    for (int j = 0; j < S; ++j) {
        const auto& sl = slots[(size_t) j];
        bool relaxed = false;
        for (;;) {
            for (int c = 0; c < C; ++c) {
                float f = fitScore(cands[(size_t) c], sl, k);
                if (f <= kReject * 0.5f && relaxed) f = -4.0f;
                fits[(size_t) c] = f;
            }
            bool any = false;
            for (float f : fits) any = any || f > kReject * 0.5f;
            if (any || relaxed) break;
            relaxed = true;
        }
        auto slotScore = [&](int c) {
            float v = 2.2f * fits[(size_t) c] + cands[(size_t) c].base + noiseAmt * noise(seed, (uint32_t) j, (uint32_t) c);
            const size_t beat = (size_t) sl.start;
            for (const auto& other : avoid)
                if (beat < other.size() && other[beat] == cands[(size_t) c].chord.root) v -= avoidWeight;
            return v;
        };
        std::vector<Node> next;
        if (j == 0) {
            for (int c = 0; c < C; ++c) {
                if (fits[(size_t) c] <= kReject * 0.5f) continue;
                Node n;
                n.cand = c;
                n.score = slotScore(c);
                const auto& ch = cands[(size_t) c];
                if (ch.fn == 0) n.score += 0.4f * (1.0f - s.colour * 0.6f);
                if (ch.chord.source != Source::Diatonic) n.score -= 0.4f; // open in the key
                next.push_back(n);
            }
        } else {
            const auto& prev = layers[(size_t) j - 1];
            const float weakChange = -(1.0f - s.density) * 1.6f - 0.15f;
            for (int pi = 0; pi < (int) prev.size(); ++pi) {
                const auto& p = prev[(size_t) pi];
                const auto& pc = cands[(size_t) p.cand];
                const int periodCand = phraseSlots > 0 && j >= phraseSlots ? ancestor(j - 1, pi, phraseSlots - 1) : -1;
                for (int c = 0; c < C; ++c) {
                    if (fits[(size_t) c] <= kReject * 0.5f) continue;
                    Node n;
                    n.cand = c;
                    n.parent = pi;
                    float v = p.score + slotScore(c);
                    if (c == p.cand) {
                        std::copy(p.last, p.last + 3, n.last);
                        v += sl.strong ? (s.rate == Rate::Auto ? -0.5f : -0.6f) : 0.1f * (1.0f - s.density);
                        // a secondary dominant that just sits there isn't resolving
                        if (pc.chord.source == Source::Secondary || pc.chord.source == Source::TritoneSub) v -= 0.3f;
                    } else {
                        n.last[0] = p.cand; n.last[1] = p.last[0]; n.last[2] = p.last[1];
                        v += transitionScore(pc, cands[(size_t) c], k, s);
                        if (!sl.strong) v += weakChange;
                        // the same chord colour three times running is a pattern, not a progression
                        const auto qOf = [&](int ci) { return ci < 0 ? -1 : (int) cands[(size_t) ci].chord.quality; };
                        const int q = qOf(c);
                        if (q == qOf(n.last[0]) && q == qOf(n.last[1])) v -= 0.45f;
                        const auto isSus = [&](int ci) { return ci >= 0 && !qualityInfo(cands[(size_t) ci].chord.quality).majorThird && !qualityInfo(cands[(size_t) ci].chord.quality).minorThird; };
                        if (isSus(c) && isSus(n.last[0])) v -= 0.35f;
                        if (n.last[2] >= 0) {
                            const int r[4] = { wrap12(cands[(size_t) n.last[2]].chord.root - k.tonic), wrap12(cands[(size_t) n.last[1]].chord.root - k.tonic),
                                               wrap12(cands[(size_t) n.last[0]].chord.root - k.tonic), wrap12(cands[(size_t) c].chord.root - k.tonic) };
                            if (isCliche(r, minorKey)) v -= 1.2f;
                            const auto rootOf = [&](int ci) { return cands[(size_t) ci].chord.root; };
                            if (rootOf(n.last[1]) == rootOf(c) && rootOf(n.last[2]) == rootOf(n.last[0])) v -= 0.5f * (0.5f + s.density); // A B A B
                        }
                    }
                    // each phrase starts at home more often than not (keeps the key audible at high colour)
                    if (phraseSlots > 0 && j % phraseSlots == 0 && cands[(size_t) c].fn == 0 && cands[(size_t) c].chord.source == Source::Diatonic) v += 0.25f;
                    if (periodCand >= 0) {
                        if (periodCand == c) v += 0.3f;
                        else if (cands[(size_t) periodCand].chord.root == cands[(size_t) c].chord.root) v += 0.12f;
                    }
                    // the turnaround: the last slot leads back to the first chord
                    if (j == S - 1 && forceLoop) {
                        const int first = ancestor(j - 1, pi, j - 1);
                        if (first >= 0 && first != c) {
                            v += 0.8f * transitionScore(cands[(size_t) c], cands[(size_t) first], k, s);
                            const int fn = cands[(size_t) c].fn;
                            if ((fn == 1 || fn == 2) && cands[(size_t) first].fn == 0) v += 0.3f;
                        }
                    }
                    n.score = v;
                    next.push_back(n);
                }
            }
        }
        // keep the best of each (chord, recent history) and then the best kBeam
        std::sort(next.begin(), next.end(), [](const Node& x, const Node& y) { return x.score > y.score; });
        std::vector<Node> kept;
        std::set<std::tuple<int, int, int>> seen;
        for (const auto& n : next) {
            if (!seen.insert({ n.cand, n.last[0], n.last[1] }).second) continue;
            kept.push_back(n);
            if ((int) kept.size() >= kBeam) break;
        }
        if (kept.empty()) { // can't happen (relaxed always yields), but stay safe
            Node n;
            n.cand = 0;
            n.parent = j > 0 ? 0 : -1;
            kept.push_back(n);
        }
        layers.push_back(std::move(kept));
    }
    SearchResult r;
    r.path.assign((size_t) S, 0);
    int idx = 0; // best is first
    for (int j = S - 1; j >= 0; --j) {
        r.path[(size_t) j] = layers[(size_t) j][(size_t) idx].cand;
        idx = layers[(size_t) j][(size_t) idx].parent;
        if (idx < 0) idx = 0;
    }
    return r;
}

// ---------------------------------------------------------------- voicing

std::vector<int> heldMidi(const Analysis& a, double start, double len) {
    std::vector<int> out;
    for (const auto& n : a.notes)
        if (n.start < start + len && n.start + n.length > start && isHeld(n, start, len)) out.push_back(n.midi);
    return out;
}

std::vector<int> strictPcs(const Analysis& a, double start, double len) {
    std::vector<int> out;
    if (!a.polyphonic || a.chroma.empty()) return out;
    const int b0 = std::max(0, (int) std::floor(start)), b1 = std::min((int) a.chroma.size(), (int) std::ceil(start + len));
    float avg[12] {};
    int n = 0;
    for (int b = b0; b < b1; ++b, ++n)
        for (int i = 0; i < 12; ++i) avg[i] += a.chroma[(size_t) b][(size_t) i];
    for (int i = 0; i < 12 && n > 0; ++i)
        if (avg[i] / (float) n >= 0.15f) out.push_back(i);
    return out;
}

bool badPair(int a, int b) { return a != b && std::abs(a - b) % 12 == 1; }

struct VoiceState { std::vector<int> prev; int prevBass = -1; };

// role of each chord tone: 0 root, 1 third / sus, 2 fifth, 3 seventh / sixth, 4 tension
std::vector<std::pair<int, int>> tonesWithRoles(const Chord& c) {
    const auto& q = qualityInfo(c.quality);
    std::vector<std::pair<int, int>> out;
    for (size_t i = 0; i < q.intervals.size(); ++i) {
        const int d = q.degrees[i];
        int role = 4;
        if (d == 1) role = 0;
        else if (d == 3 || ((d == 2 || d == 4) && (c.quality == Quality::Sus2 || c.quality == Quality::Sus4 || c.quality == Quality::Dom7Sus4 || c.quality == Quality::Dom9Sus4))) role = 1;
        else if (d == 5) role = 2;
        else if (d == 7 || d == 6) role = 3;
        out.push_back({ wrap12(c.root + q.intervals[i]), role });
    }
    // a fifth a semitone from another tone (#11, b13) goes
    std::vector<std::pair<int, int>> kept;
    for (const auto& t : out) {
        bool drop = false;
        if (t.second == 2)
            for (const auto& o : out) drop = drop || (o.second != 2 && icOne(t.first, o.first));
        if (!drop) kept.push_back(t);
    }
    return kept;
}

void voiceOne(VoicedChord& vc, const Analysis& a, const Settings& s, const Key& k, VoiceState& st, bool first) {
    const auto held = heldMidi(a, vc.start, vc.length);
    const auto strict = strictPcs(a, vc.start, vc.length);
    auto clashesMelody = [&](int m) {
        for (int h : held) if (badPair(m, h)) return true;
        for (int pc : strict) if (icOne(pcOf(m), pc)) return true;
        return false;
    };
    auto tones = tonesWithRoles(vc.chord);
    // A tone a semitone from a held melody note leaves the voicing: either the melody sings that
    // chord tone itself (it sings both F and Gb over Gbmaj7) or it would rub against it.
    {
        std::vector<int> heard;
        for (int h : held) heard.push_back(pcOf(h));
        heard.insert(heard.end(), strict.begin(), strict.end());
        std::vector<std::pair<int, int>> kept;
        for (const auto& t : tones) {
            bool rub = false;
            for (int h : heard) rub = rub || icOne(t.first, h);
            if (!rub) kept.push_back(t);
        }
        if (!kept.empty()) tones = kept;
        else tones = { { vc.chord.root, 0 } };
    }
    // ---- bass
    vc.bass = -1;
    int bassPc = -1;
    if (s.bass != BassMode::Off) {
        struct Opt { int pc; float cost; };
        std::vector<Opt> opts { { vc.chord.root, 0.0f } };
        const auto& info = qualityInfo(vc.chord.quality);
        if (s.bass == BassMode::Smooth && !first && vc.chord.quality != Quality::Power) {
            for (const auto& t : tones) {
                if (t.second == 1 && (info.majorThird || info.minorThird)) opts.push_back({ t.first, 2.5f });
                if (t.second == 2) opts.push_back({ t.first, 3.5f });
                if (t.second == 3 && s.density >= 0.5f && wrap12(t.first - vc.chord.root) == 10) opts.push_back({ t.first, 4.0f });
            }
        }
        if (s.bass == BassMode::Pedal) {
            bool ok = true; // nothing a semitone above the pedal (a minor 9th over it)
            for (const auto& t : tones) ok = ok && wrap12(t.first - k.tonic) != 1;
            if (ok || vc.chord.has(k.tonic)) opts.insert(opts.begin(), { k.tonic, -10.0f });
        }
        float best = 1e9f;
        for (const auto& o : opts) {
            const int ref = st.prevBass >= 0 ? st.prevBass : 41;
            int m = 36 + wrap12(o.pc - 36);
            if (m + 12 <= 47 && std::abs(m + 12 - ref) < std::abs(m - ref)) m += 12;
            if (clashesMelody(m)) continue;
            // every upper note sits above the bass: one a semitone above its pitch class would be a minor 9th
            bool clashChord = false;
            for (const auto& t : tones) clashChord = clashChord || wrap12(t.first - o.pc) == 1;
            if (clashChord) continue;
            const float cost = o.cost + 0.8f * (float) std::abs(m - ref) / 2.0f;
            if (cost < best) { best = cost; vc.bass = m; bassPc = o.pc; }
        }
    }
    // ---- upper voices
    const int want = s.density < 0.3f ? 3 : (s.density < 0.7f ? 4 : 5);
    std::vector<std::pair<int, int>> order = tones;
    std::stable_sort(order.begin(), order.end(), [](const auto& x, const auto& y) {
        static const int prio[5] = { 3, 0, 4, 1, 2 }; // third, seventh, tension, root, fifth
        return prio[x.second] < prio[y.second];
    });
    const bool rootless = bassPc == vc.chord.root && s.density >= 0.55f && (int) order.size() - 1 >= 3;
    std::vector<int> pcs;
    for (const auto& t : order) {
        if (rootless && t.second == 0) continue;
        if (t.first == bassPc && t.second == 2 && bassPc != vc.chord.root) continue; // the fifth is in the bass already
        pcs.push_back(t.first);
    }
    // don't double the bass's note if it's an inversion
    if (bassPc >= 0 && bassPc != vc.chord.root) {
        auto it = std::find(pcs.begin(), pcs.end(), bassPc);
        if (it != pcs.end() && pcs.size() > 3) pcs.erase(it);
    }
    if ((int) pcs.size() > want) pcs.resize((size_t) want);
    // a triad in four voices: double the fifth, else the root (never the third)
    while ((int) pcs.size() < want && (int) pcs.size() < 4) {
        int dbl = -1;
        for (const auto& t : tones)
            if (t.second == 2 && std::count(pcs.begin(), pcs.end(), t.first) == 1) dbl = t.first;
        if (dbl < 0 && !rootless && std::count(pcs.begin(), pcs.end(), vc.chord.root) <= 1) dbl = vc.chord.root;
        if (dbl < 0) break;
        pcs.push_back(dbl);
    }
    if (pcs.empty()) pcs.push_back(vc.chord.root);

    const int spreadLo[3] = { 0, 12, 17 }, spreadHi[3] = { 12, 19, 27 };
    const int style = (int) s.voicing;
    int lo = s.centre - 9, hi = s.centre + 14 + (style == 2 ? 5 : 0);
    if (style == 2) lo -= 3;

    std::vector<int> best;
    float bestCost = 1e9f;
    for (int attempt = 0; attempt < 8 && best.empty(); ++attempt) {
        if (attempt == 6) { lo -= 5; hi += 5; }
        // the options for each tone
        std::vector<std::vector<int>> opts;
        for (int pc : pcs) {
            std::vector<int> o;
            for (int m = lo; m <= hi; ++m)
                if (pcOf(m) == pc) o.push_back(m);
            opts.push_back(o);
        }
        std::vector<size_t> idx(opts.size(), 0);
        bool done = opts.empty();
        for (const auto& o : opts) done = done || o.empty();
        while (!done) {
            std::vector<int> v;
            for (size_t i = 0; i < opts.size(); ++i) v.push_back(opts[i][idx[i]]);
            std::sort(v.begin(), v.end());
            bool ok = std::adjacent_find(v.begin(), v.end()) == v.end() && v.front() >= 48;
            for (size_t i = 0; ok && i < v.size(); ++i) {
                for (size_t j = i + 1; ok && j < v.size(); ++j) ok = !badPair(v[i], v[j]);
                if (ok && vc.bass >= 0) ok = !badPair(v[i], vc.bass);
                if (ok) ok = !clashesMelody(v[i]);
                if (ok && i + 1 < v.size()) {
                    const int gap = v[i + 1] - v[i];
                    if (v[i] < 52 && gap < 5) ok = false;
                    else if (v[i] < 55 && gap < 3) ok = false;
                    if (gap > (style == 2 ? 16 : 12)) ok = false;
                }
            }
            if (ok) {
                float cost = 0.0f;
                const int spread = v.back() - v.front();
                if (spread < spreadLo[style]) cost += 0.3f * (float) (spreadLo[style] - spread);
                if (spread > spreadHi[style]) cost += 0.3f * (float) (spread - spreadHi[style]);
                double mean = 0.0;
                for (int m : v) mean += m;
                mean /= (double) v.size();
                cost += 0.08f * (float) std::abs(mean - s.centre);
                if (!st.prev.empty()) {
                    float d = 0.0f;
                    for (int m : v) { int b = 99; for (int p : st.prev) b = std::min(b, std::abs(m - p)); d += (float) b; }
                    for (int p : st.prev) { int b = 99; for (int m : v) b = std::min(b, std::abs(m - p)); d += (float) b; }
                    cost += 0.3f * d;
                    const int topMove = std::abs(v.back() - st.prev.back());
                    if (topMove > 4) cost += 0.15f * (float) (topMove - 4);
                } else {
                    cost += 0.25f * (float) std::abs(mean - s.centre);
                }
                for (size_t i = 0; i + 1 < v.size(); ++i)
                    if (v[i + 1] - v[i] == 2) cost += s.density < 0.5f ? 0.6f : 0.15f;
                for (int h : held) {
                    for (int m : v) {
                        if (m > h && h >= lo + 10) cost += 0.12f * (float) (m - h);
                        if (m == h) cost += 0.2f;
                    }
                }
                if (cost < bestCost) { bestCost = cost; best = v; }
            }
            // next combination
            size_t i = 0;
            while (i < idx.size()) {
                if (++idx[i] < opts[i].size()) break;
                idx[i] = 0;
                ++i;
            }
            done = i == idx.size();
        }
        if (best.empty()) {
            // drop a tone: the fifth, a doubled tone, the root (if the bass has it), then tensions from the end
            if (pcs.size() <= 1) {
                if (attempt < 6) continue;
                break;
            }
            int drop = -1;
            for (size_t i = 0; i < pcs.size() && drop < 0; ++i)
                if (std::count(pcs.begin(), pcs.end(), pcs[i]) > 1) drop = (int) i;
            for (size_t i = 0; i < pcs.size() && drop < 0; ++i)
                if (vc.chord.intervalOf(pcs[i]) == 7) drop = (int) i;
            for (size_t i = 0; i < pcs.size() && drop < 0; ++i)
                if (pcs[i] == vc.chord.root && bassPc == vc.chord.root) drop = (int) i;
            if (drop < 0) drop = (int) pcs.size() - 1;
            pcs.erase(pcs.begin() + drop);
        }
    }
    if (best.empty() && std::getenv("PRYZM_DEBUG")) {
        std::fprintf(stderr, "empty voicing %s bass %d lo %d hi %d held:", vc.chord.symbol().c_str(), vc.bass, lo, hi);
        for (int h : held) std::fprintf(stderr, " %d", h);
        std::fprintf(stderr, " strict:");
        for (int h : strict) std::fprintf(stderr, " %d", h);
        std::fprintf(stderr, "\n");
    }
    vc.notes = best;
    st.prev = best.empty() ? st.prev : best;
    if (vc.bass >= 0) st.prevBass = vc.bass;
    // names
    vc.symbol = vc.chord.symbol();
    if (bassPc >= 0 && bassPc != vc.chord.root) {
        std::string bassName;
        const auto spelled = vc.chord.spelledNotes();
        const auto& q = qualityInfo(vc.chord.quality);
        for (size_t i = 0; i < q.intervals.size(); ++i)
            if (wrap12(vc.chord.root + q.intervals[i]) == bassPc) { bassName = spelled[i]; break; }
        if (bassName.empty()) bassName = k.spellPc(bassPc);
        vc.symbol += "/" + bassName;
    }
    vc.roman = romanNumeral(vc.chord, k);
}

std::string summarise(const Progression& p) {
    int counts[5] = {};
    int passing = 0;
    for (const auto& c : p.chords) {
        ++counts[(int) c.chord.source];
        if (c.passing) ++passing;
    }
    std::string s;
    auto add = [&](int n, const char* one, const char* many) {
        if (n == 0) return;
        if (!s.empty()) s += ", ";
        s += std::to_string(n) + " " + (n == 1 ? one : many);
    };
    add(counts[(int) Source::Borrowed], "borrowed", "borrowed");
    add(counts[(int) Source::Secondary], "secondary dominant", "secondary dominants");
    add(counts[(int) Source::TritoneSub], "tritone sub", "tritone subs");
    add(counts[(int) Source::Chromatic], "chromatic mediant", "chromatic mediants");
    add(passing, "passing chord", "passing chords");
    return s.empty() ? std::string("all in key") : s;
}

void addPassingChords(Progression& p, const Analysis& a, const Settings& s, const std::vector<Cand>& cands, uint32_t seed) {
    if (s.density < 0.7f) return;
    const float chance = std::min(0.9f, (s.density - 0.6f) * 2.0f * (0.4f + s.colour));
    const Key& k = p.key;
    std::vector<VoicedChord> out;
    const int n = (int) p.chords.size();
    for (int i = 0; i < n; ++i) {
        const auto& cur = p.chords[(size_t) i];
        const auto& nxt = p.chords[(size_t) ((i + 1) % n)];
        const bool lastToFirst = i == n - 1;
        const float r = noise(seed ^ 0xABCDu, (uint32_t) i, 7u) + 0.5f;
        const bool alreadyDominant = cur.chord.source == Source::Secondary || cur.chord.source == Source::TritoneSub || wrap12(nxt.chord.root - cur.chord.root) == 5;
        if (cur.length < 2.0 - 1e-6 || r > chance || alreadyDominant || nxt.chord == cur.chord || (lastToFirst && n < 2)) { out.push_back(cur); continue; }
        const double span = cur.length >= 4.0 ? 1.0 : (cur.length >= 3.0 ? 1.0 : 0.5 * cur.length);
        const double at = cur.start + cur.length - span;
        const SlotInfo si = describe(a, at, span);
        // approach chords: V7 (or 7sus4) of the next chord, its tritone sub, or the scale chord a step away
        std::vector<Cand> opts;
        const int nextLetter = nxt.chord.rootLetter;
        for (Quality q : { Quality::Dom7, Quality::Dom7Sus4, Quality::Dom9 }) {
            Chord c;
            c.root = wrap12(nxt.chord.root + 7);
            c.rootLetter = (nextLetter + 4) % 7;
            c.quality = q;
            c.source = chordInScale(c, k) ? Source::Diatonic : Source::Secondary;
            c.target = nxt.chord.root;
            c.targetDegree = k.degreeOf(nxt.chord.root);
            if (c.source == Source::Secondary && (c.targetDegree < 0 || s.colour < 0.2f)) continue;
            opts.push_back(makeCand(c, k, s));
            if (s.colour >= 0.6f && q != Quality::Dom7Sus4) {
                Chord t = c;
                t.root = wrap12(nxt.chord.root + 1);
                t.rootLetter = (nextLetter + 1) % 7;
                t.source = Source::TritoneSub;
                if (t.targetDegree >= 0) opts.push_back(makeCand(t, k, s));
            }
        }
        for (const auto& c : cands)
            if (c.chord.source == Source::Diatonic) {
                const int iv = wrap12(nxt.chord.root - c.chord.root);
                if ((iv == 2 || iv == 10) && qualityInfo(c.chord.quality).complexity >= 4) opts.push_back(c);
            }
        float bestScore = 0.25f;
        const Cand* best = nullptr;
        for (const auto& o : opts) {
            const float f = fitScore(o, si, k);
            if (f <= kReject * 0.5f || (si.total > 0.0f && f < 0.2f)) continue;
            if (o.chord == cur.chord || o.chord == nxt.chord) continue;
            const float sc = 0.8f * f + 0.5f * o.base + (o.chord.source != Source::Diatonic ? 0.3f : 0.0f) + noise(seed, (uint32_t) i, (uint32_t) o.chord.root * 32u + (uint32_t) o.chord.quality) * 0.3f;
            if (sc > bestScore) { bestScore = sc; best = &o; }
        }
        if (best == nullptr) { out.push_back(cur); continue; }
        VoicedChord head = cur;
        head.length = cur.length - span;
        VoicedChord pass;
        pass.chord = best->chord;
        pass.start = at;
        pass.length = span;
        pass.passing = true;
        pass.fit = std::max(0.0f, fitScore(*best, si, k));
        out.push_back(head);
        out.push_back(pass);
    }
    p.chords = std::move(out);
}

} // namespace

const char* flavourName(Flavour f) {
    static const char* n[] = { "Deep", "Soul", "Cinematic", "Dark", "Dreamy", "Pop Art" };
    return n[(size_t) f];
}

const char* rhythmName(Rhythm r) {
    static const char* n[] = { "Hold", "Stabs", "Pulse", "3-3-2", "Arp" };
    return n[(size_t) r];
}

void voiceProgression(Progression& p, const Analysis& a, const Settings& s) {
    VoiceState st;
    for (size_t i = 0; i < p.chords.size(); ++i) voiceOne(p.chords[i], a, s, p.key, st, i == 0);
    // a second pass from the last voicing, so the loop's way back to the top leads well too
    if (p.chords.size() > 1) {
        voiceOne(p.chords[0], a, s, p.key, st, true);
        for (size_t i = 1; i < p.chords.size(); ++i) voiceOne(p.chords[i], a, s, p.key, st, false);
    }
    p.summary = summarise(p);
}

// The chord root on each beat (what the ear tells options apart by, not a 7th vs a 9th).
std::vector<int> rootsPerBeat(const std::vector<int>& path, const std::vector<SlotInfo>& slots, const std::vector<Cand>& cands, double total) {
    std::vector<int> out((size_t) std::ceil(total - 1e-6), -1);
    for (size_t j = 0; j < path.size(); ++j)
        for (size_t b = (size_t) slots[j].start; b < out.size() && (double) b < slots[j].start + slots[j].length - 1e-6; ++b) out[b] = cands[(size_t) path[j]].chord.root;
    return out;
}

// Tech-house takes on the same material. Option A is the settings as set; the others change the
// loop length, harmonic rhythm and colour so the eight options don't all sound alike. A chosen
// rate (not Auto) and colour 0 ("strictly in key") are kept.
Settings variant(const Settings& s, int o) {
    Settings v = s;
    const bool autoRate = s.rate == Rate::Auto;
    switch (o % 8) {
        case 1: if (s.colour > 0.0f) v.colour = std::min(1.0f, s.colour + 0.3f); break;           // borrowed colours
        case 2: v.phraseBars = 2; if (autoRate) v.rate = Rate::OneBar; break;                       // two-chord vamp
        case 3: if (autoRate) v.rate = Rate::HalfBar; else v.density = std::min(1.0f, s.density + 0.3f); break; // moves every half bar
        case 4: v.density = std::min(1.0f, s.density + 0.3f); break;                                // 9ths and 11ths
        case 5: v.phraseBars = 1; if (autoRate) v.rate = Rate::HalfBar; break;                      // one-bar stab loop
        case 6: if (autoRate) v.rate = Rate::TwoBars; else v.phraseBars = 4; break;                 // long and hypnotic
        case 7: v.density = std::max(0.0f, s.density - 0.3f); v.colour = std::max(0.0f, s.colour - 0.2f); break; // stripped back
        default: break;
    }
    return v;
}

std::vector<Progression> generate(const Analysis& a, const Key& key, const Settings& s, int options) {
    std::vector<Progression> out;
    const int bpb = a.beatsPerBar;
    double total = a.empty() && a.lengthBeats < bpb ? std::max(1, s.phraseBars) * bpb : std::max(1, a.bars()) * bpb;
    total = std::min(total, (double) kMaxBars * bpb);
    std::vector<std::vector<int>> previous;
    for (int o = 0; o < options; ++o) {
        const Settings v = variant(s, o);
        const auto cands = buildCandidates(key, v);
        if (cands.empty()) return out;
        const auto slots = makeSlots(a, v, total);
        if (slots.empty()) return out;
        const double slotLen = slots.front().length;
        int phraseSlots = v.phraseBars > 0 ? (int) std::lround(v.phraseBars * bpb / slotLen) : 0;
        if (phraseSlots >= (int) slots.size()) phraseSlots = 0;

        uint32_t seed = hash3(s.seed, (uint32_t) o, 0x51u);
        SearchResult r;
        std::vector<int> roots;
        // each option must be its own: search again, pushing harder away from the others, if it isn't
        for (int attempt = 0; attempt < 5; ++attempt) {
            r = search(cands, slots, key, v, seed, previous, 0.6f * (1.0f + 1.5f * (float) attempt), phraseSlots, true);
            roots = rootsPerBeat(r.path, slots, cands, total);
            if (std::find(previous.begin(), previous.end(), roots) == previous.end()) break;
            seed = hash3(seed, (uint32_t) attempt, 0x77u);
        }
        previous.push_back(roots);
        Progression p;
        p.key = key;
        p.lengthBeats = total;
        p.seed = s.seed;
        p.option = o;
        // merge held chords
        for (size_t j = 0; j < r.path.size(); ++j) {
            const auto& c = cands[(size_t) r.path[j]];
            const float f = std::max(0.0f, fitScore(c, slots[j], key));
            if (!p.chords.empty() && p.chords.back().chord == c.chord) {
                p.chords.back().length += slots[j].length;
                p.chords.back().fit = std::min(p.chords.back().fit, f);
                continue;
            }
            VoicedChord vc;
            vc.chord = c.chord;
            vc.start = slots[j].start;
            vc.length = slots[j].length;
            vc.fit = slots[j].total > 0.0f ? f : 1.0f;
            p.chords.push_back(vc);
        }
        addPassingChords(p, a, v, cands, seed);
        voiceProgression(p, a, v);
        out.push_back(std::move(p));
    }
    return out;
}

std::vector<Chord> alternatives(const Analysis& a, const Progression& p, int index, const Settings& s, int max) {
    std::vector<Chord> out;
    if (index < 0 || index >= (int) p.chords.size()) return out;
    const auto& vc = p.chords[(size_t) index];
    const auto cands = buildCandidates(p.key, s);
    const auto si = describe(a, vc.start, vc.length);
    const int n = (int) p.chords.size();
    const Cand prev = makeCand(p.chords[(size_t) ((index + n - 1) % n)].chord, p.key, s);
    const Cand next = makeCand(p.chords[(size_t) ((index + 1) % n)].chord, p.key, s);
    std::vector<std::pair<float, Chord>> scored;
    for (const auto& c : cands) {
        if (c.chord == vc.chord) continue;
        const float f = fitScore(c, si, p.key);
        if (f <= kReject * 0.5f) continue;
        float sc = 2.2f * f + c.base;
        if (n > 1) sc += 0.6f * (transitionScore(prev, c, p.key, s) + transitionScore(c, next, p.key, s));
        scored.push_back({ sc, c.chord });
    }
    std::sort(scored.begin(), scored.end(), [](const auto& x, const auto& y) { return x.first > y.first; });
    // varied: not five flavours of the same root
    std::map<int, int> perRoot;
    for (const auto& sc : scored) {
        if (perRoot[sc.second.root]++ >= 2) continue;
        out.push_back(sc.second);
        if ((int) out.size() >= max) break;
    }
    return out;
}

void replaceChord(Progression& p, int index, const Chord& c, const Analysis& a, const Settings& s) {
    if (index < 0 || index >= (int) p.chords.size()) return;
    auto& vc = p.chords[(size_t) index];
    vc.chord = c;
    const Cand x = makeCand(c, p.key, s);
    vc.fit = std::max(0.0f, fitScore(x, describe(a, vc.start, vc.length), p.key));
    voiceProgression(p, a, s);
}

std::string findClash(const Progression& p, const Analysis& a) {
    for (const auto& vc : p.chords) {
        std::vector<int> all = vc.notes;
        if (vc.bass >= 0) all.push_back(vc.bass);
        for (size_t i = 0; i < all.size(); ++i)
            for (size_t j = i + 1; j < all.size(); ++j)
                if (badPair(all[i], all[j]))
                    return vc.symbol + ": notes " + std::to_string(all[i]) + " and " + std::to_string(all[j]) + " a minor second / ninth apart";
        for (int h : heldMidi(a, vc.start, vc.length))
            for (int m : all)
                if (badPair(m, h)) return vc.symbol + " at beat " + std::to_string(vc.start) + ": note " + std::to_string(m) + " against the melody's " + std::to_string(h);
        for (int pc : strictPcs(a, vc.start, vc.length))
            for (int m : all)
                if (icOne(pcOf(m), pc)) return vc.symbol + " at beat " + std::to_string(vc.start) + ": against the sample's " + p.key.spellPc(pc);
        if (vc.chord.source == Source::Diatonic)
            for (int m : all)
                if (!p.key.inScale(pcOf(m))) return vc.symbol + " is marked diatonic but has " + p.key.spellPc(pcOf(m));
        if (vc.notes.empty()) return vc.symbol + " has no notes";
    }
    return {};
}

std::vector<NoteEvent> renderEvents(const Progression& p, Rhythm rhythm, bool withBass) {
    std::vector<NoteEvent> ev;
    for (const auto& vc : p.chords) {
        const double end = vc.start + vc.length;
        auto addChord = [&](double t, double len, float vel, bool bassToo) {
            len = std::min(len, end - t);
            if (len <= 0.01) return;
            for (size_t i = 0; i < vc.notes.size(); ++i)
                ev.push_back({ t, len, vc.notes[i], std::clamp(vel - 0.03f * (float) i, 0.2f, 1.0f), false });
            if (bassToo && withBass && vc.bass >= 0) ev.push_back({ t, len, vc.bass, std::min(1.0f, vel + 0.05f), true });
        };
        switch (rhythm) {
            case Rhythm::Hold:
            default:
                addChord(vc.start, vc.length - 0.02, 0.72f, true);
                break;
            case Rhythm::Stabs: // off-beat 8ths, the house stab
                for (double t = std::ceil(vc.start - 0.5 - 1e-9) + 0.5; t < end - 1e-9; t += 1.0)
                    if (t >= vc.start - 1e-9) addChord(t, 0.28, 0.82f, true);
                break;
            case Rhythm::Pulse:
                for (double t = vc.start; t < end - 1e-9; t += 0.5)
                    addChord(t, 0.4, std::abs(t - std::round(t)) < 1e-6 ? 0.85f : 0.62f, true);
                break;
            case Rhythm::Syncopated: { // 3-3-2 in 16ths over each half bar
                const double cell = 2.0;
                for (double c0 = std::floor(vc.start / cell) * cell; c0 < end - 1e-9; c0 += cell)
                    for (double off : { 0.0, 0.75, 1.5 }) {
                        const double t = c0 + off;
                        if (t >= vc.start - 1e-9 && t < end - 1e-9) addChord(t, off == 1.5 ? 0.4 : 0.6, off == 0.0 ? 0.85f : 0.7f, true);
                    }
                break;
            }
            case Rhythm::Arp: {
                if (withBass && vc.bass >= 0) ev.push_back({ vc.start, vc.length - 0.02, vc.bass, 0.75f, true });
                if (vc.notes.empty()) break;
                std::vector<int> seq = vc.notes;
                for (int i = (int) vc.notes.size() - 2; i >= 1; --i) seq.push_back(vc.notes[(size_t) i]);
                int step = 0;
                for (double t = vc.start; t < end - 1e-9; t += 0.25, ++step) {
                    const int m = seq[(size_t) step % seq.size()];
                    ev.push_back({ t, std::min(0.24, end - t), m, step % 4 == 0 ? 0.8f : 0.62f, false });
                }
                break;
            }
        }
    }
    std::sort(ev.begin(), ev.end(), [](const NoteEvent& x, const NoteEvent& y) { return x.start < y.start || (x.start == y.start && x.midi < y.midi); });
    return ev;
}

} // namespace pryzm
