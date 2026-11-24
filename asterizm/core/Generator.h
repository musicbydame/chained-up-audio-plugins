#pragma once
// ASTERIZM's progression writer.
//
//  1. Candidates: every chord the key offers in the flavour's palette (diatonic sevenths, ninths,
//     elevenths, sus and add chords), plus, as colour rises, chords borrowed from the parallel
//     modes, secondary dominants, tritone substitutions and chromatic mediants.
//  2. Fit: each chord is held against what the melody sings in its span. A held melody note may be
//     a chord tone or a compatible tension (9, 11, 13), never a semitone from a chord tone; a
//     chord that would clash is rejected outright, not just scored down.
//  3. Search: a beam search over the slots scores melody fit, the flavour's chord colours, root
//     motion (falling fifths, step and mediant moves, resolutions of secondary dominants), common
//     tones, phrase repetition and the loop's turnaround, and penalises the stock four-chord loops
//     (I-V-vi-IV and its rotations, i-VI-III-VII...) so the result is never the generic one.
//     Every option is searched again with its own noise and a penalty for copying the others.
//  4. Voicing: bass (root, smooth inversions or a tonic pedal) and upper voices chosen for voice
//     leading, spread and register, with no minor second or minor ninth between any two notes,
//     chord or melody.
//
// No JUCE: the plug-in, the tools and the tests share it.

#include "Analyzer.h"
#include "Theory.h"

#include <cstdint>
#include <string>
#include <vector>

namespace asterizm {

enum class Flavour { Deep = 0, Soul, Cinematic, Dark, Dreamy, PopArt, Count };
enum class Rate { Auto = 0, TwoBars, OneBar, HalfBar, Beat };
enum class VoicingStyle { Close = 0, Open, Wide };
enum class BassMode { Root = 0, Smooth, Pedal, Off };
enum class Rhythm { Hold = 0, Stabs, Pulse, Syncopated, Arp, Count };

const char* flavourName(Flavour);

struct Settings {
    float density = 0.5f;   // 0 simple (triads, a chord a bar) .. 1 dense (extended chords, faster changes, passing chords)
    float colour = 0.4f;    // 0 strictly in the key .. 1 borrowed, secondary, chromatic
    Flavour flavour = Flavour::Deep;
    Rate rate = Rate::Auto;
    int phraseBars = 4;     // repeat the harmony every this many bars where the melody repeats (0 = off)
    VoicingStyle voicing = VoicingStyle::Open;
    BassMode bass = BassMode::Root;
    int centre = 60;        // the middle of the chord register (MIDI note)
    uint32_t seed = 1;
};

struct VoicedChord {
    Chord chord;
    double start = 0.0, length = 0.0; // beats
    int bass = -1;                     // MIDI note, -1 for none
    std::vector<int> notes;            // upper voices, MIDI, ascending
    bool passing = false;              // a passing / approach chord added by density
    float fit = 0.0f;                  // how well it carries the melody (0..1)
    std::string symbol;                // "Cm9/Eb"
    std::string roman;                 // "i9"
};

struct Progression {
    Key key;
    std::vector<VoicedChord> chords;
    double lengthBeats = 16.0;
    uint32_t seed = 1;
    int option = 0;                    // 0 = A, 1 = B ...
    std::string summary;               // "2 borrowed, 1 secondary dominant"
};

// `options` distinct progressions for the analysed material in `key` (the material may be empty:
// then it writes freely over settings.phraseBars bars).
std::vector<Progression> generate(const Analysis&, const Key&, const Settings&, int options = 4);

// Other chords that carry the melody at chord `index` and connect to its neighbours, best first.
std::vector<Chord> alternatives(const Analysis&, const Progression&, int index, const Settings&, int max = 10);
// Puts chord c at `index` and voices the progression again.
void replaceChord(Progression&, int index, const Chord& c, const Analysis&, const Settings&);
// Voices (or re-voices) every chord: bass, upper voices, symbols and numerals.
void voiceProgression(Progression&, const Analysis&, const Settings&);

// Every way the progression could sound wrong against the material: a minor second / minor ninth
// between two chord notes or between a chord note and a held melody note, or an out-of-key note
// in a chord marked diatonic. Empty when it's clean.
std::string findClash(const Progression&, const Analysis&);

struct NoteEvent {
    double start = 0.0, length = 0.0; // beats
    int midi = 60;
    float velocity = 0.8f;
    bool bass = false;
};
// The progression played in a rhythm (hold, off-beat stabs, 1/8 pulse, 3-3-2, arpeggio).
std::vector<NoteEvent> renderEvents(const Progression&, Rhythm, bool withBass = true);
const char* rhythmName(Rhythm);

} // namespace asterizm
