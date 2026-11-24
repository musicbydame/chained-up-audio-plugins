#pragma once
// ASTERIZM's listening: what the vocal / lead / sample plays, on the song's beat grid.
//
// Melodies (vocals, leads): YIN pitch tracking on an 11 kHz copy, the recording's own tuning
// measured and taken out (a sample 30 cents flat still reads as the right notes), then notes cut
// where the pitch moves or the voice stops.
// Chord samples and loops: iterative multi-pitch estimation on an FFT (the strongest fundamental,
// its harmonics removed, the next...), so the notes of a chord come out with their octaves.
// Either way the result is a list of notes in beats, plus per-beat pitch-class evidence (chroma).
//
// No JUCE: the plug-in, the tools and the tests share it.

#include "Theory.h"

#include <array>
#include <string>
#include <vector>

namespace asterizm {

struct Note {
    double start = 0.0, length = 0.0; // beats
    int midi = 60;
    float strength = 1.0f;            // 0..1: level x pitch confidence
};

enum class SourceKind { Auto = 0, Melody, Chords };

struct Analysis {
    double bpm = 120.0;
    double lengthBeats = 0.0;
    int beatsPerBar = 4;
    std::vector<Note> notes;                     // sorted by start
    std::vector<std::array<float, 12>> chroma;   // per beat, summing to 1 (all zero when silent)
    bool polyphonic = false;                     // a chord sample rather than a single line
    float tuningCents = 0.0f;                    // how far the recording sits from A440
    float voicedFraction = 0.0f;
    std::vector<float> overview;                 // waveform peaks, kOverviewPerBeat per beat
    static constexpr int kOverviewPerBeat = 24;

    bool empty() const { return notes.empty(); }
    int bars() const;                            // whole bars that hold the material (1..64)
    int lowestNote() const;
    int highestNote() const;
};

// mono audio at fs. bpm: the song's tempo; the audio's first sample sits on beat offsetBeats.
Analysis analyseAudio(const float* mono, int n, double fs, double bpm, double offsetBeats = 0.0, SourceKind = SourceKind::Auto);
// MIDI notes (a lead from a clip): already exact; adds chroma and the length.
Analysis analyseNotes(std::vector<Note> notes, double bpm, double lengthBeats = 0.0);

struct KeyGuess {
    Key key;
    float score = 0.0f;
    float confidence = 0.0f; // 0..1
};
// Ranked keys (best first). hint: a key read from the file name, trusted unless the notes disagree.
std::vector<KeyGuess> detectKey(const Analysis&, const Key* hint = nullptr);

// Duration-weighted pitch-class profile of the material (notes and chroma), summing to 1.
std::array<float, 12> pitchProfile(const Analysis&);

} // namespace asterizm
