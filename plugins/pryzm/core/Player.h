#pragma once
// PRYZM's preview: a small polyphonic synth (pad, keys, pluck, with a sine-and-saw bass) and a
// player that runs a progression's note events on the song's beat, looping over its length.
// Real-time safe after prepare(): no allocation, no locks.
//
// No JUCE: the plug-in, the tools and the tests share it.

#include "Generator.h"

#include <array>
#include <cstdint>
#include <memory>
#include <vector>

namespace pryzm {

enum class Sound { Pad = 0, Keys, Pluck, Count };

class Synth {
public:
    void prepare(double sampleRate);
    void noteOn(int midi, float velocity, bool bass);
    void noteOff(int midi, bool bass);
    void allOff();      // release everything
    void kill();        // silence now
    void setSound(Sound s) { sound = s; }
    // adds into out[0], out[1]
    void render(float* l, float* r, int n);
    int activeVoices() const;

private:
    struct Voice {
        bool on = false, held = false, bass = false, attacking = true;
        int midi = -1;
        float vel = 0.0f;
        double ph[4] {};
        double inc = 0.0;
        float env = 0.0f, fenv = 0.0f;
        float lp1 = 0.0f, lp2 = 0.0f;
        float modEnv = 0.0f;
        float pan = 0.5f;
        uint32_t age = 0;
        Sound sound = Sound::Pad;
    };
    static constexpr int kVoices = 24;
    std::array<Voice, kVoices> voices;
    double fs = 48000.0;
    Sound sound = Sound::Pad;
    uint32_t clock = 0;
    float panFlip = 0.0f;
};

// One immutable bundle the audio thread plays: events (beats) over a loop, and optionally the
// source audio (at the session's rate) for auditioning chords and sample together.
struct AudioClip {
    std::vector<float> mono;       // the source at the session's rate, starting on beat 0
    double rate = 48000.0;
};

struct PlayData {
    std::vector<NoteEvent> events;           // sorted by start
    double loopBeats = 16.0;
    std::shared_ptr<const AudioClip> clip;   // shared, not copied, between versions (may be null)
};

class Player {
public:
    void prepare(double sampleRate);
    void setData(const PlayData* d) { data = d; } // audio thread only (see the processor)
    // Plays [beat, beat + beats per sample * n). jump: the position isn't continuous with the
    // last block (relocate / start), so held notes are released first.
    // audioBpm: the source audio's own tempo (0: the same as bpm); it's varispeeded to follow bpm.
    void process(float* l, float* r, int n, double startBeat, double bpm, bool jump, bool withAudio, float chordGain, float audioGain, double audioBpm = 0.0);
    void stop();
    Synth& synth() { return syn; }
    double lastBeat() const { return last; }

private:
    void fire(double from, double to); // wrapped positions inside the loop
    const PlayData* data = nullptr;
    Synth syn;
    double fs = 48000.0, last = -1.0;
    struct Active { int midi; bool bass; double end; };
    std::array<Active, 64> active {};
    int nActive = 0;
    std::vector<float> scratchL, scratchR;
};

} // namespace pryzm
