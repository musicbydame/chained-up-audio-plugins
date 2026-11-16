#pragma once
// "Listen & fit": QUAZAR listens to a few seconds of the bass and picks settings for it.
//
// It measures, over the notes it can track:
//   - the notes played (median, lowest, highest) and whether they slide into each other
//   - how much sub the sound already has under its fundamental, and how many overtones above it
//   - how punchy it is (crest factor) and how steady the tracking is
//   - stereo content in the low end, and rumble under 25 Hz
// and turns that into settings with mixing rules: a sub an octave under notes that lack one, the
// fundamental reinforced on sounds that already have deep sub, harmonics for pure sine-like bass
// so it reads on small speakers, a root boost where the fundamental is weak next to its overtones,
// compression and lookahead to match the attack, glide to match slides, mono lows when the low
// end is wide. Everything else starts from the Init settings.
//
// No JUCE: the plug-in and the tests share it.

#include "QuazarEngine.h"

#include <string>
#include <vector>

namespace quazar {

struct FitResult {
    bool ok = false;
    Params params;                  // the suggested settings
    std::vector<std::string> heard; // what it measured, in plain words
    std::vector<std::string> did;   // what it set, and why
    // the raw measurements (for tests and the readout)
    float medianHz = 0, lowHz = 0, highHz = 0;
    float subRelDb = 0, harmRelDb = 0, crestDb = 0, sideLowRelDb = -120, rumbleRelDb = -120;
    float slideRatio = 0, confidence = 0, voicedSeconds = 0;
};

// mid and side (side may be null), n samples at fs.
FitResult fitBass(const float* mid, const float* side, long n, double fs);

} // namespace quazar
