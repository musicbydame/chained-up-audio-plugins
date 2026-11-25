#pragma once
// PRYZM's music theory: keys and modes, chord qualities, correctly spelled note and chord
// names (Bb in F major, never A#), and Roman numerals relative to the key's own scale.
//
// No JUCE: the plug-in, the tools and the tests share it.

#include <array>
#include <string>
#include <vector>

namespace pryzm {

inline int pcOf(int midi) { return ((midi % 12) + 12) % 12; }
inline int wrap12(int v) { return ((v % 12) + 12) % 12; }

enum class Mode { Major = 0, Minor, Dorian, Phrygian, Lydian, Mixolydian, HarmonicMinor, Count };

const char* modeName(Mode);                 // "major", "minor", "dorian", ...
const std::array<int, 7>& modeSteps(Mode);  // semitones of the 7 degrees from the tonic
bool modeIsMinor(Mode);                     // minor third over the tonic

struct Key {
    int tonic = 0; // pitch class
    Mode mode = Mode::Minor;
    bool operator==(const Key& o) const { return tonic == o.tonic && mode == o.mode; }
    bool operator!=(const Key& o) const { return !(*this == o); }

    int degreePc(int degree) const { return wrap12(tonic + modeSteps(mode)[(size_t) (((degree % 7) + 7) % 7)]); }
    bool inScale(int pc) const;
    int degreeOf(int pc) const;           // 0..6, or -1 if pc isn't in the scale
    int tonicLetter() const;              // 0 = C, 1 = D, ... 6 = B
    std::string tonicName() const;        // "Eb", "F#", "C"
    std::string name() const;             // "Eb minor", "D dorian"
    // A pitch class spelled with a given letter (0 = C .. 6 = B): "Bb", "A#", "Cb", "F##".
    static std::string spell(int pc, int letter);
    // A pitch class spelled for this key: scale notes by their degree's letter; others by the
    // nearest scale letter, flats in flat keys and sharps in sharp keys.
    std::string spellPc(int pc) const;
    int accidentals() const;              // key signature: +sharps / -flats (of the parent major)
};

// ---- chords

enum class Quality {
    Major = 0, Minor, Dim, Aug, Sus2, Sus4,
    Maj7, Min7, Dom7, HalfDim7, Dim7, MinMaj7, Maj6, Min6,
    Add9, MinAdd9, Maj9, Min9, Dom9, Min11, Maj7Sharp11, SixNine, Dom7Sus4, Dom9Sus4, Dom13, Maj13, Min7Add11,
    Power, // root + fifth: only as a last resort when the melody rules everything else out
    Count
};

struct QualityInfo {
    const char* symbol;          // after the root: "", "m", "maj7", "m9", "7sus4", ...
    std::vector<int> intervals;  // semitones above the root, root first (may exceed 12)
    std::vector<int> degrees;    // chord-degree number of each interval (1, 3, 5, 7, 9, 11, 13; 2/4 for sus, 6)
    bool minorThird, majorThird, dominant, diminished;
    int complexity;              // 3 = triad, 4 = seventh / added note, 5+ = extended
};
const QualityInfo& qualityInfo(Quality);

enum class Source { Diatonic = 0, Borrowed, Secondary, TritoneSub, Chromatic };
const char* sourceName(Source);   // "diatonic", "borrowed", "secondary dominant", ...

struct Chord {
    int root = 0;                 // pitch class
    Quality quality = Quality::Major;
    Source source = Source::Diatonic;
    int rootLetter = 0;           // letter used to spell the root (0 = C)
    int target = -1;              // secondary / tritone sub: the pitch class it resolves to
    int targetDegree = -1;        // and that chord's degree (for "V7/ii")

    std::vector<int> pcs() const; // pitch classes, root first, no duplicates
    bool has(int pc) const;
    int intervalOf(int pc) const; // semitones above the root (0..11) for a chord tone, -1 otherwise
    std::string rootName() const;
    std::string symbol() const;       // full theory symbol ("E♭maj9", "F♯m7♭5")
    std::string simpleSymbol() const; // clean notation with no extension numbers ("E♭", "F♯ø", "A♭m")
    std::vector<std::string> spelledNotes() const; // "E♭", "G", "B♭", "D", "F"
    bool operator==(const Chord& o) const { return root == o.root && quality == o.quality; }
    bool operator!=(const Chord& o) const { return !(*this == o); }
};

// The chord's Roman numeral in this key ("i9", "bVImaj7", "V7/iv", "bII7", "iiø7").
std::string romanNumeral(const Chord&, const Key&);
// The chord's function family: 0 tonic, 1 predominant, 2 dominant, 3 other / colour.
int functionOf(const Chord&, const Key&);

// Every pitch class of the chord lies in the scale.
bool chordInScale(const Chord&, const Key&);

// Spells a chord built on scale degree `degree` (alteration in semitones: -1 = flat degree).
Chord makeChord(const Key&, int degree, int alteration, Quality, Source);
// Spells a chord on any root, choosing the root letter that reads best in the key.
Chord makeChordOnRoot(const Key&, int rootPc, Quality, Source);

// Parses a key from a sample's file name ("Vox_Cm_124bpm", "lead F# minor", "Ebmaj"); also the
// tempo ("124bpm", "124 BPM"). Returns false for parts it can't find.
bool keyFromName(const std::string& name, Key& out);
bool bpmFromName(const std::string& name, double& out);

std::string pcName(int pc, bool preferFlats); // plain names for UI lists

} // namespace pryzm
