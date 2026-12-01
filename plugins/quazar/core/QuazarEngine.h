#pragma once
// QUAZAR: a pitch-tracking bass enhancer. It follows the note being played and adds low end that
// stays in tune with it.
//
//   in ──► pitch tracker (or a MIDI note) ──► pitch, with glide
//   in ──► lookahead delay ──► ROOT boost (a bell that follows the note)
//                         ├──► RESONANCE (a resonant band pass tuned above the note)
//      + SUB (a clean oscillator 0 / 1 / 2 octaves down, phase-locked to the bass's own
//        fundamental, at the input's level measured over exactly one period of the note)
//      + HARMONICS (2nd-4th harmonics of the note, so the low end reads on small speakers)
//   ──► saturation ──► compression ──► 3-band EQ ──► low cut ──► mono below ──► mix ──► output ──► auto gain
//
// The tracker reads the input as it arrives while the audio is delayed by the lookahead, so new
// notes are tracked before they sound. Everything at its neutral setting is a pure delay.

#include "PitchTracker.h"

#include <cmath>
#include <vector>

namespace quazar {

enum class SatType { Warm, Tube, Fuzz };
enum class Range { Low, Mid, Wide }; // 25-250 Hz, 35-500 Hz, 50-1000 Hz

struct Params {
    // tracking
    bool midiMode = false;
    Range range = Range::Mid;
    float sensitivity = 0.5f;  // 0..1: how readily a sound counts as a note
    float glideMs = 10.0f;
    float lookaheadMs = 10.0f;
    // SUB
    bool subOn = true;
    float subDb = 0.0f;
    int subOctave = -1;        // 0, -1, -2
    float subShape = 0.0f;     // 0 sine .. 1 rounded square
    // ROOT boost
    bool rootOn = false;
    float rootDb = 6.0f;       // 0..18
    float rootWidth = 0.5f;    // 0 narrow .. 1 wide
    // RESONANCE
    bool resOn = false;
    float resDb = -6.0f;
    float resTune = 12.0f;     // semitones above the note
    float resQ = 0.6f;         // 0..1; 1 rings on its own
    // HARMONICS
    bool harmOn = false;
    float harmDb = -6.0f;
    float harmTone = 0.4f;     // 0 mostly the 2nd .. 1 more 3rd/4th
    // processing
    SatType satType = SatType::Warm;
    float drive = 0.0f;        // 0..1 (0 = off)
    float comp = 0.0f;         // 0..1 (0 = off)
    float eqLowDb = 0.0f, eqMidDb = 0.0f, eqHighDb = 0.0f;
    float lowCutHz = 0.0f;     // 0 = off
    float monoBelowHz = 0.0f;  // 0 = off
    float mix = 1.0f;
    float outputDb = 0.0f;
    bool autoGain = true;
};

// What the display needs (written by the audio thread, read anywhere).
struct TrackState {
    float hz = 0.0f, confidence = 0.0f, level = 0.0f;
    bool voiced = false;
    float autoGainDb = 0.0f;
};

class Engine {
public:
    static constexpr float kMaxLookaheadMs = 20.0f;

    void prepare(double sampleRate, int numChannels);
    void reset();
    void setParams(const Params& p);
    int latencySamples() const { return delay; }

    // MIDI mode: the note to play (0 = none). Velocity 0..1 scales the generated layers.
    void setMidiNote(float hz, float velocity) { midiHz = hz; midiVel = velocity; }

    // In place. dryTap/addTap (optional, n samples): the delayed dry (mid) and what QUAZAR adds
    // to it (the generated layers and the root boost, mid, before saturation onward), for the spectrum.
    void process(float* const* channels, int numChannels, int numSamples, float* dryTap = nullptr, float* addTap = nullptr);

    const TrackState& state() const { return track; }
    const PitchTracker& tracker() const { return pitch; }

private:
    void updateFilters(bool force);

    double fs = 48000.0;
    int numCh = 2;
    Params p;
    PitchTracker pitch;
    // lookahead delay (per channel)
    std::vector<float> line[2];
    int delay = 0, writePos = 0, lineLen = 1;
    std::vector<float> mono; // scratch for the tracker

    // pitch and envelopes
    double logHz = std::log2(55.0), phase0 = 0.0, phaseSub = 0.0;
    float gate = 0.0f, env = 0.0f, midiHz = 0.0f, midiVel = 1.0f;
    Biquad envLp[2];
    float lastFilterHz = -1.0f;
    int filterCountdown = 0;
    long long counter = 0;
    bool heldOn = false;
    double heldLog = std::log2(55.0);

    // the generated layers' level: mean square of the low band over exactly one period of the
    // note (no ripple on a held note), from prefix sums in a ring
    std::vector<double> sqCum;
    double cum = 0.0;
    int sqPos = 0, sqMask = 0;
    float level = 0.0f;
    // phase lock: a band pass tuned to the note gives the fundamental's phase (band + low pass are
    // in quadrature at the centre); the sub's fundamental-rate phase is steered onto it
    double bpA1 = 0, bpA2 = 0, bpA3 = 0, bpIc1 = 0, bpIc2 = 0, lockErr = 0;

    // engines
    Biquad root[2], rootTarget;
    struct Svf { double ic1 = 0, ic2 = 0; } svf;
    // processing
    Biquad eqLow[2], eqMid[2], eqHigh[2], lowCut[2][2], monoHp[2];
    double dcX[2] {}, dcY[2] {};
    float compEnv = 0.0f;
    double agIn = 0.0, agOut = 0.0;
    float agGain = 1.0f;
    float mixSmooth = 1.0f, outSmooth = 1.0f;

    TrackState track;
};

} // namespace quazar
