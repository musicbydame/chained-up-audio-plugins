#include "Theory.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>

namespace pryzm {

namespace {

constexpr int kLetterPc[7] = { 0, 2, 4, 5, 7, 9, 11 };  // C D E F G A B
constexpr char kLetters[7] = { 'C', 'D', 'E', 'F', 'G', 'A', 'B' };

constexpr const char* kFlat        = "\xe2\x99\xad";      // ♭
constexpr const char* kSharp       = "\xe2\x99\xaf";      // ♯
constexpr const char* kDoubleFlat  = "\xf0\x9d\x84\xab";  // 𝄫
constexpr const char* kDoubleSharp = "\xf0\x9d\x84\xaa";  // 𝄪
constexpr const char* kDim         = "\xc2\xb0";          // °
constexpr const char* kHalfDim     = "\xc3\xb8";          // ø

const std::array<std::array<int, 7>, (size_t) Mode::Count> kSteps = { {
    { 0, 2, 4, 5, 7, 9, 11 },  // major
    { 0, 2, 3, 5, 7, 8, 10 },  // natural minor
    { 0, 2, 3, 5, 7, 9, 10 },  // dorian
    { 0, 1, 3, 5, 7, 8, 10 },  // phrygian
    { 0, 2, 4, 6, 7, 9, 11 },  // lydian
    { 0, 2, 4, 5, 7, 9, 10 },  // mixolydian
    { 0, 2, 3, 5, 7, 8, 11 },  // harmonic minor
} };

// where the mode sits in its parent major scale (degree), for the key signature and tonic letter
constexpr int kParentDegree[(size_t) Mode::Count] = { 0, 5, 1, 2, 3, 4, 5 };

// letter offset of a chord-degree number (1 -> same letter, 3 -> +2, 9 -> +1, ...)
int letterOffset(int chordDegree) {
    switch (chordDegree) {
        case 1: return 0;
        case 2: case 9: return 1;
        case 3: return 2;
        case 4: case 11: return 3;
        case 5: return 4;
        case 6: case 13: return 5;
        case 7: return 6;
        default: return 0;
    }
}

// semitone difference pc - natural(letter), in -6..5
int accidentalFor(int pc, int letter) {
    int d = wrap12(pc - kLetterPc[letter]);
    if (d > 6) d -= 12;
    return d;
}

std::vector<QualityInfo> buildQualities() {
    std::vector<QualityInfo> q((size_t) Quality::Count);
    auto set = [&](Quality k, const char* sym, std::vector<int> iv, std::vector<int> dg, bool dom = false) {
        auto& x = q[(size_t) k];
        x.symbol = sym;
        x.intervals = std::move(iv);
        x.degrees = std::move(dg);
        x.minorThird = std::find(x.intervals.begin(), x.intervals.end(), 3) != x.intervals.end();
        x.majorThird = std::find(x.intervals.begin(), x.intervals.end(), 4) != x.intervals.end();
        x.dominant = dom;
        x.diminished = std::find(x.intervals.begin(), x.intervals.end(), 6) != x.intervals.end() && x.minorThird;
        x.complexity = (int) x.intervals.size();
    };
    set(Quality::Major, "", { 0, 4, 7 }, { 1, 3, 5 });
    set(Quality::Minor, "m", { 0, 3, 7 }, { 1, 3, 5 });
    set(Quality::Dim, "\xc2\xb0", { 0, 3, 6 }, { 1, 3, 5 });
    set(Quality::Aug, "+", { 0, 4, 8 }, { 1, 3, 5 });
    set(Quality::Sus2, "sus2", { 0, 2, 7 }, { 1, 2, 5 });
    set(Quality::Sus4, "sus4", { 0, 5, 7 }, { 1, 4, 5 });
    set(Quality::Maj7, "maj7", { 0, 4, 7, 11 }, { 1, 3, 5, 7 });
    set(Quality::Min7, "m7", { 0, 3, 7, 10 }, { 1, 3, 5, 7 });
    set(Quality::Dom7, "7", { 0, 4, 7, 10 }, { 1, 3, 5, 7 }, true);
    set(Quality::HalfDim7, "m7\xe2\x99\xad" "5", { 0, 3, 6, 10 }, { 1, 3, 5, 7 });
    set(Quality::Dim7, "\xc2\xb0" "7", { 0, 3, 6, 9 }, { 1, 3, 5, 7 });
    set(Quality::MinMaj7, "mMaj7", { 0, 3, 7, 11 }, { 1, 3, 5, 7 });
    set(Quality::Maj6, "6", { 0, 4, 7, 9 }, { 1, 3, 5, 6 });
    set(Quality::Min6, "m6", { 0, 3, 7, 9 }, { 1, 3, 5, 6 });
    set(Quality::Add9, "add9", { 0, 4, 7, 14 }, { 1, 3, 5, 9 });
    set(Quality::MinAdd9, "madd9", { 0, 3, 7, 14 }, { 1, 3, 5, 9 });
    set(Quality::Maj9, "maj9", { 0, 4, 7, 11, 14 }, { 1, 3, 5, 7, 9 });
    set(Quality::Min9, "m9", { 0, 3, 7, 10, 14 }, { 1, 3, 5, 7, 9 });
    set(Quality::Dom9, "9", { 0, 4, 7, 10, 14 }, { 1, 3, 5, 7, 9 }, true);
    set(Quality::Min11, "m11", { 0, 3, 7, 10, 14, 17 }, { 1, 3, 5, 7, 9, 11 });
    set(Quality::Maj7Sharp11, "maj7\xe2\x99\xaf" "11", { 0, 4, 7, 11, 18 }, { 1, 3, 5, 7, 11 });
    set(Quality::SixNine, "6/9", { 0, 4, 7, 9, 14 }, { 1, 3, 5, 6, 9 });
    set(Quality::Dom7Sus4, "7sus4", { 0, 5, 7, 10 }, { 1, 4, 5, 7 }, true);
    set(Quality::Dom9Sus4, "9sus4", { 0, 5, 7, 10, 14 }, { 1, 4, 5, 7, 9 }, true);
    set(Quality::Dom13, "13", { 0, 4, 7, 10, 14, 21 }, { 1, 3, 5, 7, 9, 13 }, true);
    set(Quality::Maj13, "maj13", { 0, 4, 7, 11, 14, 21 }, { 1, 3, 5, 7, 9, 13 });
    set(Quality::Min7Add11, "m7add11", { 0, 3, 7, 10, 17 }, { 1, 3, 5, 7, 11 });
    set(Quality::Power, "5", { 0, 7 }, { 1, 5 });
    return q;
}

std::string lower(std::string s) {
    for (auto& c : s) c = (char) std::tolower((unsigned char) c);
    return s;
}

const char* kNumerals[7] = { "I", "II", "III", "IV", "V", "VI", "VII" };

std::string numeralFor(int degree, bool lowerCase) {
    std::string n = kNumerals[((degree % 7) + 7) % 7];
    return lowerCase ? lower(n) : n;
}

const char* numeralSuffix(Quality q) {
    switch (q) {
        case Quality::Major: case Quality::Minor: return "";
        case Quality::Dim: return "\xc2\xb0";             // °
        case Quality::Aug: return "+";
        case Quality::Sus2: return "sus2";
        case Quality::Sus4: return "sus4";
        case Quality::Maj7: return "maj7";
        case Quality::Min7: case Quality::Dom7: return "7";
        case Quality::HalfDim7: return "\xc3\xb8" "7";   // ø7
        case Quality::Dim7: return "\xc2\xb0" "7";       // °7
        case Quality::MinMaj7: return "Maj7";
        case Quality::Maj6: case Quality::Min6: return "6";
        case Quality::Add9: case Quality::MinAdd9: return "add9";
        case Quality::Maj9: return "maj9";
        case Quality::Min9: case Quality::Dom9: return "9";
        case Quality::Min11: return "11";
        case Quality::Maj7Sharp11: return "maj7\xe2\x99\xaf" "11";
        case Quality::SixNine: return "6/9";
        case Quality::Dom7Sus4: return "7sus4";
        case Quality::Dom9Sus4: return "9sus4";
        case Quality::Dom13: return "13";
        case Quality::Maj13: return "maj13";
        case Quality::Min7Add11: return "7add11";
        case Quality::Power: return "5";
        default: return "";
    }
}

} // namespace

const char* modeName(Mode m) {
    static const char* names[] = { "major", "minor", "dorian", "phrygian", "lydian", "mixolydian", "harmonic minor" };
    return names[(size_t) m];
}

const std::array<int, 7>& modeSteps(Mode m) { return kSteps[(size_t) m]; }

bool modeIsMinor(Mode m) { return kSteps[(size_t) m][2] == 3; }

bool Key::inScale(int pc) const { return degreeOf(pc) >= 0; }

int Key::degreeOf(int pc) const {
    const auto& s = modeSteps(mode);
    for (int d = 0; d < 7; ++d)
        if (wrap12(tonic + s[(size_t) d]) == wrap12(pc)) return d;
    return -1;
}

int Key::accidentals() const {
    // the parent major's tonic, and its signature (F# / Gb: sharps for major-ish modes)
    const int parentDeg = kParentDegree[(size_t) mode];
    const int parent = wrap12(tonic - kSteps[0][(size_t) parentDeg]);
    static const int sig[12] = { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
    int s = sig[parent];
    if (parent == 6 && modeIsMinor(mode)) s = -6; // Eb minor, Ab dorian rather than D# minor
    return s;
}

int Key::tonicLetter() const {
    const int parentDeg = kParentDegree[(size_t) mode];
    const int parent = wrap12(tonic - kSteps[0][(size_t) parentDeg]);
    // parent major's letter from its signature
    const int acc = accidentals();
    int parentLetter = 0;
    for (int l = 0; l < 7; ++l) {
        const int a = accidentalFor(parent, l);
        if ((acc > 0 && (a == 0 || a == 1)) || (acc < 0 && (a == 0 || a == -1)) || (acc == 0 && a == 0)) {
            // prefer the natural letter, then the one with the key's accidental
            if (a == 0) { parentLetter = l; break; }
            parentLetter = l;
        }
    }
    return (parentLetter + parentDeg) % 7;
}

std::string Key::spell(int pc, int letter) {
    letter = ((letter % 7) + 7) % 7;
    const int a = accidentalFor(pc, letter);
    std::string s(1, kLetters[letter]);
    if (a == 1) s += kSharp;
    else if (a >= 2) s += kDoubleSharp;
    else if (a == -1) s += kFlat;
    else if (a <= -2) s += kDoubleFlat;
    return s;
}

std::string Key::tonicName() const { return spell(tonic, tonicLetter()); }

std::string Key::name() const { return tonicName() + " " + modeName(mode); }

std::string Key::spellPc(int pc) const {
    const int d = degreeOf(pc);
    if (d >= 0) return spell(pc, (tonicLetter() + d) % 7);
    const bool flats = accidentals() < 0 || (accidentals() == 0 && wrap12(pc - tonic) != 11);
    for (int l = 0; l < 7; ++l)
        if (accidentalFor(pc, l) == (flats ? -1 : 1)) return spell(pc, l);
    for (int l = 0; l < 7; ++l)
        if (std::abs(accidentalFor(pc, l)) == 1) return spell(pc, l);
    return spell(pc, 0);
}

const QualityInfo& qualityInfo(Quality q) {
    static const std::vector<QualityInfo> table = buildQualities();
    return table[(size_t) q];
}

const char* sourceName(Source s) {
    switch (s) {
        case Source::Diatonic: return "diatonic";
        case Source::Borrowed: return "borrowed";
        case Source::Secondary: return "secondary dominant";
        case Source::TritoneSub: return "tritone sub";
        case Source::Chromatic: return "chromatic mediant";
    }
    return "";
}

std::vector<int> Chord::pcs() const {
    std::vector<int> out;
    for (int iv : qualityInfo(quality).intervals) {
        const int pc = wrap12(root + iv);
        if (std::find(out.begin(), out.end(), pc) == out.end()) out.push_back(pc);
    }
    return out;
}

bool Chord::has(int pc) const { return intervalOf(pc) >= 0; }

int Chord::intervalOf(int pc) const {
    for (int iv : qualityInfo(quality).intervals)
        if (wrap12(root + iv) == wrap12(pc)) return wrap12(iv);
    return -1;
}

std::string Chord::rootName() const { return Key::spell(root, rootLetter); }

std::string Chord::symbol() const { return rootName() + qualityInfo(quality).symbol; }

std::string Chord::simpleSymbol() const {
    const char* q = "";
    switch (quality) {
        case Quality::Minor:
        case Quality::Min6:
        case Quality::Min7:
        case Quality::MinAdd9:
        case Quality::Min9:
        case Quality::Min11:
        case Quality::Min7Add11:
        case Quality::MinMaj7: q = "m"; break;
        case Quality::Dim:
        case Quality::Dim7: q = kDim; break;
        case Quality::HalfDim7: q = kHalfDim; break;
        case Quality::Aug: q = "+"; break;
        case Quality::Sus2:
        case Quality::Sus4:
        case Quality::Dom7Sus4:
        case Quality::Dom9Sus4: q = "sus"; break;
        default: q = ""; break;
    }
    return rootName() + q;
}

std::vector<std::string> Chord::spelledNotes() const {
    const auto& q = qualityInfo(quality);
    std::vector<std::string> out;
    for (size_t i = 0; i < q.intervals.size(); ++i) out.push_back(Key::spell(wrap12(root + q.intervals[i]), rootLetter + letterOffset(q.degrees[i])));
    return out;
}

namespace {
// degree (0..6) and alteration of a chord root, read from its letter
void degreeAndAlteration(const Chord& c, const Key& k, int& degree, int& alt) {
    degree = ((c.rootLetter - k.tonicLetter()) % 7 + 7) % 7;
    alt = wrap12(c.root - k.degreePc(degree));
    if (alt > 6) alt -= 12;
}
std::string accidentalPrefix(int alt) {
    if (alt == -1) return kFlat;
    if (alt == 1) return kSharp;
    if (alt == -2) return kDoubleFlat;
    if (alt == 2) return kDoubleSharp;
    return "";
}
} // namespace

std::string romanNumeral(const Chord& c, const Key& k) {
    const auto& q = qualityInfo(c.quality);
    const bool lowerCase = q.minorThird;
    if ((c.source == Source::Secondary || c.source == Source::TritoneSub) && c.target >= 0) {
        const bool toTonic = wrap12(c.target - k.tonic) == 0;
        std::string head = c.source == Source::Secondary ? std::string("V") : std::string(kFlat) + "II";
        head += numeralSuffix(c.quality);
        if (toTonic) return head;
        // the target's numeral: its degree and whether the scale makes it minor
        int td = c.targetDegree >= 0 ? c.targetDegree : k.degreeOf(c.target);
        if (td < 0) td = 0;
        const bool targetMinor = wrap12(k.degreePc(td + 2) - k.degreePc(td)) == 3;
        int talt = wrap12(c.target - k.degreePc(td));
        if (talt > 6) talt -= 12;
        return head + "/" + accidentalPrefix(talt) + numeralFor(td, targetMinor);
    }
    int degree = 0, alt = 0;
    degreeAndAlteration(c, k, degree, alt);
    return accidentalPrefix(alt) + numeralFor(degree, lowerCase) + numeralSuffix(c.quality);
}

int functionOf(const Chord& c, const Key& k) {
    if (c.source == Source::Secondary || c.source == Source::TritoneSub) return 2;
    static const int byInterval[12] = { 0, 1, 1, 0, 0, 1, 3, 2, 1, 0, 2, 2 };
    return byInterval[wrap12(c.root - k.tonic)];
}

bool chordInScale(const Chord& c, const Key& k) {
    for (int pc : c.pcs())
        if (!k.inScale(pc)) return false;
    return true;
}

Chord makeChord(const Key& k, int degree, int alteration, Quality q, Source s) {
    Chord c;
    c.root = wrap12(k.degreePc(degree) + alteration);
    c.rootLetter = (k.tonicLetter() + ((degree % 7) + 7) % 7) % 7;
    c.quality = q;
    c.source = s;
    return c;
}

Chord makeChordOnRoot(const Key& k, int rootPc, Quality q, Source s) {
    Chord c;
    c.root = wrap12(rootPc);
    c.quality = q;
    c.source = s;
    const int d = k.degreeOf(rootPc);
    if (d >= 0) { c.rootLetter = (k.tonicLetter() + d) % 7; return c; }
    // the letter that spells the whole chord with the fewest accidentals
    int best = 0, bestCost = 1 << 20;
    const auto& info = qualityInfo(q);
    for (int l = 0; l < 7; ++l) {
        const int a = accidentalFor(rootPc, l);
        if (std::abs(a) > 1) continue;
        int cost = 0;
        for (size_t i = 0; i < info.intervals.size(); ++i) {
            const int acc = accidentalFor(wrap12(rootPc + info.intervals[i]), (l + letterOffset(info.degrees[i])) % 7);
            cost += std::abs(acc) * (std::abs(acc) > 1 ? 10 : 2);
            // the key's direction reads better
            if ((acc > 0 && k.accidentals() < 0) || (acc < 0 && k.accidentals() > 0)) cost += 1;
        }
        if (cost < bestCost) { bestCost = cost; best = l; }
    }
    c.rootLetter = best;
    return c;
}

// ------------------------------------------------------------------------------------ file names

namespace {
std::vector<std::string> tokens(const std::string& name) {
    std::vector<std::string> out;
    std::string cur;
    for (char ch : name) {
        if (ch == '_' || ch == '-' || ch == ' ' || ch == '.' || ch == '(' || ch == ')' || ch == '[' || ch == ']' || ch == ',') {
            if (!cur.empty()) out.push_back(cur);
            cur.clear();
        } else {
            cur += ch;
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

bool parseKeyToken(const std::string& t, const std::string& next, Key& out, bool bareLetterOk) {
    if (t.empty()) return false;
    const char L = t[0];
    if (L < 'A' || L > 'G') {
        if (L < 'a' || L > 'g') return false;
    }
    const int letter = std::string("CDEFGAB").find((char) std::toupper((unsigned char) L));
    int pc = kLetterPc[letter];
    size_t i = 1;
    bool hasAccidental = false;
    if (i < t.size() && (t[i] == '#' || t[i] == 's' || t.compare(i, 3, kSharp) == 0)) {
        if (t[i] == 's' && t.compare(i, 5, "sharp") == 0) i += 5;
        else if (t[i] == '#') ++i;
        else if (t.compare(i, 3, kSharp) == 0) i += 3;
        else return false;
        pc += 1;
        hasAccidental = true;
    } else if (i < t.size() && t.compare(i, 3, kFlat) == 0) {
        i += 3;
        pc -= 1;
        hasAccidental = true;
    } else if (i < t.size() && t[i] == 'b' && (t.size() == 2 || t.compare(i, 2, "bm") == 0 || t.compare(i, 4, "bmin") == 0 || t.compare(i, 4, "bmaj") == 0 ||
                                              t.compare(i, 6, "bminor") == 0 || t.compare(i, 6, "bmajor") == 0)) {
        ++i;
        pc -= 1;
        hasAccidental = true;
    }
    const std::string rest = t.substr(i);
    const std::string restL = lower(rest);
    const std::string nextL = lower(next);
    auto isMinorWord = [](const std::string& w) { return w == "m" || w == "min" || w == "minor" || w == "mi"; };
    auto isMajorWord = [](const std::string& w) { return w == "maj" || w == "major" || w == "ma"; };
    Mode mode;
    bool found = false;
    if (rest == "M" || isMajorWord(restL)) { mode = Mode::Major; found = true; }
    else if (isMinorWord(restL)) { mode = Mode::Minor; found = true; }
    else if (rest.empty()) {
        if (isMinorWord(nextL)) { mode = Mode::Minor; found = true; }
        else if (isMajorWord(nextL)) { mode = Mode::Major; found = true; }
        else if (std::isupper((unsigned char) L) && (hasAccidental || bareLetterOk)) { mode = Mode::Major; found = true; }
    }
    if (!found) return false;
    // a lower-case letter only with a spelled-out quality ("amin", "c#minor"), never "am" (a word)
    if (!std::isupper((unsigned char) L) && (rest.empty() || restL == "m" || restL == "mi" || restL == "ma")) return false;
    out.tonic = wrap12(pc);
    out.mode = mode;
    return true;
}
} // namespace

bool bpmFromName(const std::string& name, double& out) {
    const auto t = tokens(name);
    for (size_t i = 0; i < t.size(); ++i) {
        const auto s = lower(t[i]);
        size_t digits = 0;
        while (digits < s.size() && std::isdigit((unsigned char) s[digits])) ++digits;
        if (digits < 2 || digits > 3) continue;
        const double v = std::atof(s.substr(0, digits).c_str());
        const std::string rest = s.substr(digits);
        const bool tagged = rest == "bpm" || (rest.empty() && i + 1 < t.size() && lower(t[i + 1]) == "bpm");
        if (tagged && v >= 50 && v <= 220) { out = v; return true; }
    }
    for (size_t i = 1; i < t.size(); ++i) { // an untagged tempo, not the first token (often a take number)
        const auto& s = t[i];
        if (s.size() < 2 || s.size() > 3 || !std::all_of(s.begin(), s.end(), [](char c) { return std::isdigit((unsigned char) c); })) continue;
        const double v = std::atof(s.c_str());
        if (v >= 70 && v <= 180) { out = v; return true; }
    }
    return false;
}

bool keyFromName(const std::string& name, Key& out) {
    const auto t = tokens(name);
    double bpm = 0.0;
    const bool hasTempo = bpmFromName(name, bpm);
    // tokens like "Cm", "F#min", "Eb", "A minor"; a bare capital letter only next to a tempo
    for (size_t i = 0; i < t.size(); ++i) {
        const std::string next = i + 1 < t.size() ? t[i + 1] : std::string();
        if (parseKeyToken(t[i], next, out, false)) return true;
    }
    if (hasTempo)
        for (size_t i = 0; i < t.size(); ++i)
            if (t[i].size() == 1 && parseKeyToken(t[i], i + 1 < t.size() ? t[i + 1] : std::string(), out, true)) return true;
    return false;
}

std::string pcName(int pc, bool preferFlats) {
    static const char* sharps[12] = { "C", "C\xe2\x99\xaf", "D", "D\xe2\x99\xaf", "E", "F", "F\xe2\x99\xaf", "G", "G\xe2\x99\xaf", "A", "A\xe2\x99\xaf", "B" };
    static const char* flats[12]  = { "C", "D\xe2\x99\xad", "D", "E\xe2\x99\xad", "E", "F", "G\xe2\x99\xad", "G", "A\xe2\x99\xad", "A", "B\xe2\x99\xad", "B" };
    return preferFlats ? flats[wrap12(pc)] : sharps[wrap12(pc)];
}

} // namespace pryzm
