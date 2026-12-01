#pragma once
// SEIZMIC deterministic bassline generator:
// - 6 distinct rule-based house styles (Tech House, Latin Tech, Min Deep Tech, Minimal Bass, Funk / Disco, UK Garage)
// - Pure function: Pattern = f(Style, Controls, Seed, KeptNotes, ImportedMidi)
// - Non-destructive knob edits (domain-separated PRNG streams)
// - FROM MIDI variation mode (VARY control)
// - Mandatory post-generation canonicalizeAndValidate invariant gate
// Pure C++17, zero JUCE dependencies.

#include "Pattern.h"

#include <vector>

namespace seizmic {

// Exact slide overlap exported as MIDI legato (30 ticks at 960 TPQ = 1/32 beat).
inline constexpr double kSlideOverlapBeats = 30.0 / 960.0;
// Minimum non-slide separation before the next note onset (16 ticks at 960 TPQ).
inline constexpr double kMinNoteGapBeats   = 16.0 / 960.0;
// Minimum audible note duration (24 ticks at 960 TPQ).
inline constexpr double kMinNoteLenBeats   = 24.0 / 960.0;

// Quantizes raw MIDI events from a dropped .mid clip into normalized 16th-grid notes.
struct ImportedClip {
    std::vector<BassNote> notes;
    int bars = 2;
    int detectedKey = 0;
    Scale detectedScale = Scale::Minor;
    int detectedBaseOctave = 48; // Ableton C2
    bool valid() const { return !notes.empty(); }
};

ImportedClip quantizeImportedMidi(const std::vector<RawMidiNote>& rawNotes, double clipLengthBeats = 0.0);

// Pure deterministic generator entry point.
BassPattern generatePattern(const GenParams& params,
                            const std::vector<KeptNote>& keptNotes = {},
                            const ImportedClip* imported = nullptr);

// Mandatory invariant enforcement (unique sorted steps, valid MIDI, clean non-slide gaps & slide overlaps).
void canonicalizeAndValidate(BassPattern& pattern, const GenParams& params);

} // namespace seizmic
