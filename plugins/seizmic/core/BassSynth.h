#pragma once
// SEIZMIC pure-C++ preview audio engine:
// - MonoBassSynth: 6 studio-clean mono-legato bass voices with true portamento glide on overlap
// - DrumGroove: fixed house reference beat (4-on-floor kick, 2&4 clap, offbeat 8th + swung 16th hats)
// Real-time safe after prepare(): zero heap allocations, zero locks.
// Pure C++17, zero JUCE dependencies.

#include "Pattern.h"

#include <cstdint>

namespace seizmic {

class MonoBassSynth {
public:
    void prepare(double sampleRate);
    void reset();
    void setVoice(BassVoice v) { voice = v; }
    BassVoice getVoice() const { return voice; }

    // Mono legato: if a note is already sounding when noteOn arrives, pitch glides smoothly
    // without re-triggering the clicky transient (mirrors DAW synth mono-legato glide).
    void noteOn(int midi, float velocity);
    void noteOff(int midi);
    void allNotesOff();
    void kill();

    // Adds stereo bass preview into outL/outR (gain applied smoothly).
    void render(float* outL, float* outR, int numSamples, float gain);

private:
    double fs = 48000.0;
    BassVoice voice = BassVoice::DeepSub;

    bool gate = false;
    int heldMidi = -1;
    int heldStack[8] {};
    int heldCount = 0;

    double currentHz = 65.406;
    double targetHz = 65.406;
    double phase1 = 0.0;
    double phase2 = 0.0;
    double phaseMod = 0.0;

    float velocity = 0.85f;
    float ampEnv = 0.0f;
    float filtEnv = 0.0f;
    float fmEnv = 0.0f;

    // 2-pole SVF low-pass filter state
    float svfLow = 0.0f;
    float svfBand = 0.0f;
    float dcX1 = 0.0f;
    float dcY1 = 0.0f;
    float gainSmooth = 0.8f;
};

class DrumGroove {
public:
    void prepare(double sampleRate);
    void reset();

    void triggerKick(float vel = 1.0f);
    void triggerClap(float vel = 0.85f);
    void triggerHat(bool open, float vel = 0.75f);

    // Adds stereo reference house groove into outL/outR.
    void render(float* outL, float* outR, int numSamples, float gain);

private:
    double fs = 48000.0;
    uint32_t noiseState = 0x12345678u;

    // Kick state (punchy 909-style sine pitch sweep + click)
    bool kickOn = false;
    double kickPhase = 0.0;
    float kickEnv = 0.0f;
    float kickPitchEnv = 0.0f;
    float kickClickEnv = 0.0f;
    float kickVel = 1.0f;

    // Clap state (multi-tap bandpassed noise burst)
    bool clapOn = false;
    double clapTime = 0.0;
    float clapVel = 0.85f;
    float clapBp1 = 0.0f, clapBp2 = 0.0f;

    // Hat state (metallic 6-osc + HP noise)
    bool hatOn = false;
    bool hatOpen = false;
    float hatEnv = 0.0f;
    float hatVel = 0.75f;
    float hatHp1 = 0.0f, hatHp2 = 0.0f;
    double hatPh[4] {};

    float gainSmooth = 0.6f;

    float nextNoise();
};

} // namespace seizmic
