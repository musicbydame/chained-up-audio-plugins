#pragma once
// PRYZM's auto fit: settings chosen from what the material is, before any preset is picked.
// Rule-based listening, not machine learning: tempo (house, techno, R&B, ballad...), the mode,
// how busy and how long the melody's notes are, its range, how chromatic it is, whether it
// repeats, and whether it's a single line or a chord loop.
//
// No JUCE: the plug-in and the tests share it.

#include "Analyzer.h"
#include "Generator.h"

#include <string>

namespace pryzm {

struct Fit {
    Flavour flavour = Flavour::Deep;
    float density = 0.45f, colour = 0.4f;
    Rate rate = Rate::Auto;
    int phraseBars = 4;
    VoicingStyle voicing = VoicingStyle::Open;
    BassMode bass = BassMode::Root;
    int registerShift = 0;      // semitones from C4
    Rhythm rhythm = Rhythm::Hold;
    int sound = 0;              // 0 pad, 1 keys, 2 pluck
    std::string name;           // short, for the preset bar: "Auto: Deep stabs"
    std::string reason;         // what it heard and why: "124 bpm minor hook, sparse -> ..."
};

Fit suggestSettings(const Analysis&, const Key&);

} // namespace pryzm
