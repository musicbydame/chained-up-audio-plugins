#pragma once
// SEIZMIC music theory: six house scales, Ableton/Yamaha octave naming (C3 = MIDI 60),
// scale snapping, and key/scale detection for FROM MIDI mode.
// Pure C++17, zero JUCE dependencies.

#include <cstdint>
#include <string>
#include <vector>

namespace seizmic {

enum class Scale : int {
    Minor = 0,      // Natural Minor (Aeolian): 0, 2, 3, 5, 7, 8, 10
    Phrygian,       // Dark Minor (b2):         0, 1, 3, 5, 7, 8, 10
    Dorian,         // Groovy Minor (nat 6):    0, 2, 3, 5, 7, 9, 10
    HarmonicMinor,  // Tension Minor (maj 7):   0, 2, 3, 5, 7, 8, 11
    Pentatonic,     // Minor Pentatonic:        0, 3, 5, 7, 10
    Major,          // Major (Ionian):          0, 2, 4, 5, 7, 9, 11
    Count
};

struct ScaleDef {
    Scale scale;
    const char* id;
    const char* name;
    const char* shortName;
    int degreeCount;
    int intervals[7];
};

inline int wrap12(int v) { return ((v % 12) + 12) % 12; }
inline int pcOf(int midi) { return wrap12(midi); }

// Ableton / Yamaha standard: C3 = MIDI 60 (C-2 = 0, C1 = 36, C2 = 48, C3 = 60).
inline int octaveOf(int midi) { return (midi / 12) - 2; }
inline int midiForPitchClassOctave(int pc, int abletonOctave) { return (abletonOctave + 2) * 12 + wrap12(pc); }

const ScaleDef& scaleDef(Scale s);
const char* scaleName(Scale s);
const char* scaleId(Scale s);
Scale scaleFromId(const std::string& id, Scale fallback = Scale::Minor);

const char* keyName(int keyPc);           // "C", "C#", "D", "Eb", ..., "B"
const char* keyNameAscii(int keyPc);      // Filename-safe ASCII name
std::string midiNoteName(int midi, bool preferFlats = true); // e.g. "C2", "Eb2", "G1"

bool isInScale(int midi, int keyPc, Scale scale);
int scaleDegreeOf(int midi, int keyPc, Scale scale); // 0..degreeCount-1 or -1
int degreeToMidi(int keyPc, Scale scale, int baseOctaveMidi, int degree, int octaveOffset = 0);

// Snaps any MIDI note to the nearest pitch inside (keyPc, scale), clamped to [loMidi, hiMidi].
int snapToScale(int midi, int keyPc, Scale scale, int loMidi = 12, int hiMidi = 108);

// Steps up/down by `deltaDegrees` scale degrees from `midi` (used by vertical in-grid drag).
int stepScaleDegrees(int midi, int deltaDegrees, int keyPc, Scale scale, int loMidi = 24, int hiMidi = 84);

struct DetectedKey {
    int key = 0;
    Scale scale = Scale::Minor;
    double confidence = 0.0;
};

struct RawMidiNote {
    double startBeat = 0.0;
    double lengthBeats = 0.25;
    int midi = 48;
    float velocity = 0.85f;
};

// Detects the most likely (key, scale) for an imported bassline MIDI clip.
DetectedKey detectKeyAndScale(const std::vector<RawMidiNote>& notes);

} // namespace seizmic
