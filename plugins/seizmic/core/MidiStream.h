#pragma once
// Sample-accurate, loop-safe MIDI & preview scheduler for SEIZMIC and SEIZMIC FX.
//
// Prevents all known DAW cycle-loop MIDI bugs:
// - Active notes are tracked via activeNoteCount[128] + sample-decremented remainingSamples
//   (never unwrapped host PPQ deltas across a loop wrap), so notes stay full length on pass #2..#N.
// - Playhead jumps or transport stops release ONLY actually sounding notes (zero stray noteOffs).
// - Zero heap allocations or locks on the audio thread.
// Pure C++17, zero JUCE dependencies.

#include "Pattern.h"

#include <array>
#include <cstdint>
#include <vector>

namespace seizmic {

// Immutable snapshot published from message thread -> audio thread via std::atomic<const PlayData*>.
struct PlayData {
    BassPattern pattern;
    float swing = 0.0f;
};

struct ScheduledMidiEvent {
    int sampleOffset = 0; // 0 .. numSamples - 1
    int midi = 48;        // 0 .. 127
    float velocity = 0.0f;
    bool isNoteOn = false;
};

struct ScheduledDrumEvent {
    enum class Kind { Kick, Clap, HatClosed, HatOpen };
    int sampleOffset = 0;
    Kind kind = Kind::Kick;
    float velocity = 0.85f;
};

class MidiStream {
public:
    static constexpr int kMaxActiveNotes = 16;

    void prepare(double sampleRate);
    void reset();

    // Processes one audio block when transport is running.
    // - startPpq: host song PPQ (FX build) or free-running preview beat (Main build)
    // - bpm: tempo in BPM (> 0)
    // - isPlaying: true while playing; false emits noteOffs ONLY for active notes and resets tracking
    // - emitDrums: when true, also populates outDrums with swung house reference groove
    void process(const PlayData* data,
                 int numSamples,
                 double startPpq,
                 double bpm,
                 bool isPlaying,
                 bool emitDrums,
                 std::vector<ScheduledMidiEvent>& outMidi,
                 std::vector<ScheduledDrumEvent>* outDrums = nullptr);

    // Current wrapped beat position in [0, loopBeats), or -1.0 when stopped.
    double currentLoopBeat() const { return lastWrappedBeat; }
    int activeCount() const;

private:
    struct ActiveNote {
        bool used = false;
        int midi = -1;
        int64_t remainingSamples = 0;
    };

    void releaseAllActive(int sampleOffset, std::vector<ScheduledMidiEvent>& outMidi);
    void emitNoteOn(int sampleOffset, int midi, float vel, int64_t durationSamples, std::vector<ScheduledMidiEvent>& outMidi);
    void emitNoteOff(int sampleOffset, int midi, std::vector<ScheduledMidiEvent>& outMidi);
    void schedulePatternRange(const PlayData& data,
                              double fromBeat,
                              double toBeat,
                              double blockStartBeat,
                              double samplesPerBeat,
                              int numSamples,
                              std::vector<ScheduledMidiEvent>& outMidi);
    void scheduleDrumRange(float swing01,
                           double fromBeat,
                           double toBeat,
                           double blockStartBeat,
                           double samplesPerBeat,
                           int numSamples,
                           std::vector<ScheduledDrumEvent>& outDrums);

    double fs = 48000.0;
    bool wasPlaying = false;
    double expectedNextPpq = -1.0;
    double lastWrappedBeat = -1.0;

    std::array<ActiveNote, kMaxActiveNotes> active {};
    std::array<uint8_t, 128> activeNoteCount {};
};

} // namespace seizmic
