#pragma once
// QUAZAR's factory presets. Each lists only what differs from the defaults (the "Init" sound);
// choices are given by index, everything else in the parameter's own units.

#include <initializer_list>
#include <utility>

namespace QzIds {
inline constexpr const char* mode = "mode";          // 0 Audio, 1 MIDI
inline constexpr const char* range = "range";        // 0 Low, 1 Mid, 2 Wide
inline constexpr const char* sens = "sens";          // %
inline constexpr const char* glide = "glide";        // ms
inline constexpr const char* look = "look";          // 0 Off, 1 5 ms, 2 10 ms, 3 20 ms
inline constexpr const char* subOn = "sub_on";
inline constexpr const char* subLvl = "sub_lvl";     // dB
inline constexpr const char* subOct = "sub_oct";     // 0 "0", 1 "-1", 2 "-2"
inline constexpr const char* subShape = "sub_shape"; // %
inline constexpr const char* rootOn = "root_on";
inline constexpr const char* rootGain = "root_gain"; // dB
inline constexpr const char* rootWidth = "root_width"; // %
inline constexpr const char* resOn = "res_on";
inline constexpr const char* resLvl = "res_lvl";     // dB
inline constexpr const char* resTune = "res_tune";   // semitones
inline constexpr const char* resQ = "res_q";         // %
inline constexpr const char* harmOn = "harm_on";
inline constexpr const char* harmLvl = "harm_lvl";   // dB
inline constexpr const char* harmTone = "harm_tone"; // %
inline constexpr const char* satType = "sat_type";   // 0 Warm, 1 Tube, 2 Fuzz
inline constexpr const char* drive = "drive";        // %
inline constexpr const char* comp = "comp";          // %
inline constexpr const char* eqLow = "eq_low";       // dB
inline constexpr const char* eqMid = "eq_mid";
inline constexpr const char* eqHigh = "eq_high";
inline constexpr const char* lowCut = "lowcut";      // Hz, 0 off
inline constexpr const char* mono = "mono";          // Hz, 0 off
inline constexpr const char* mix = "mix";            // %
inline constexpr const char* output = "output";      // dB
inline constexpr const char* autoGain = "autogain";
inline constexpr const char* bypass = "bypass";
} // namespace QzIds

struct QzPreset {
    const char* name;
    const char* category;
    std::initializer_list<std::pair<const char*, float>> values;
};

namespace qzpresets {
using namespace QzIds;

inline const QzPreset kFactory[] = {
    { "Init", "Basics", {} },
    { "Sub Foundation", "Basics", { { mono, 120 } } },
    { "Gentle Enhance", "Basics", { { subLvl, -9 }, { rootOn, 1 }, { rootGain, 3 }, { harmOn, 1 }, { harmLvl, -15 } } },
    { "Fundamental Fix", "Basics", { { subOn, 0 }, { rootOn, 1 }, { rootGain, 8 }, { rootWidth, 30 } } },

    { "Deep Octave", "Bass", { { subOct, 2 }, { subLvl, -3 }, { subShape, 10 }, { lowCut, 22 } } },
    { "Round & Warm", "Bass", { { subLvl, -3 }, { rootOn, 1 }, { rootGain, 4 }, { rootWidth, 60 }, { drive, 25 }, { comp, 30 } } },
    { "Club Weight", "Bass", { { subLvl, 2 }, { rootOn, 1 }, { rootGain, 6 }, { rootWidth, 40 }, { harmOn, 1 }, { harmLvl, -12 }, { harmTone, 30 },
                               { comp, 40 }, { mono, 150 }, { lowCut, 28 } } },
    { "Tight Sub", "Bass", { { glide, 0 }, { look, 3 }, { subShape, 20 }, { comp, 50 }, { lowCut, 30 } } },
    { "Growl Layer", "Bass", { { resOn, 1 }, { resLvl, -3 }, { resTune, 19 }, { resQ, 70 }, { satType, 2 }, { drive, 35 }, { rootOn, 1 }, { rootGain, 4 } } },
    { "Reese Thickener", "Bass", { { subLvl, -4 }, { subShape, 30 }, { resOn, 1 }, { resLvl, -9 }, { resTune, 12 }, { resQ, 50 }, { satType, 1 }, { drive, 30 },
                                   { mono, 200 } } },
    { "Dub Pressure", "Bass", { { subLvl, 3 }, { glide, 30 }, { eqHigh, -4 }, { comp, 30 } } },
    { "Bass Guitar DI", "Bass", { { range, 0 }, { rootOn, 1 }, { rootGain, 5 }, { rootWidth, 50 }, { subLvl, -6 }, { comp, 45 }, { eqHigh, 2 } } },

    { "808 Glue", "808", { { subOct, 0 }, { subLvl, -2 }, { subShape, 15 }, { glide, 40 }, { comp, 40 }, { drive, 20 } } },
    { "808 Distorted", "808", { { subOct, 0 }, { subLvl, -4 }, { satType, 2 }, { drive, 55 }, { harmOn, 1 }, { harmLvl, -10 }, { harmTone, 60 }, { comp, 35 } } },
    { "808 Slide Tracker", "808", { { glide, 80 }, { subLvl, -6 }, { rootOn, 1 }, { rootGain, 5 }, { sens, 70 } } },

    { "Analog Mono Sub", "Synth", { { subLvl, -2 }, { subShape, 5 }, { satType, 1 }, { drive, 15 } } },
    { "Acid Rumble", "Synth", { { resOn, 1 }, { resLvl, 0 }, { resTune, 24 }, { resQ, 85 }, { subLvl, -6 }, { satType, 2 }, { drive, 40 } } },
    { "Pluck Body", "Synth", { { rootOn, 1 }, { rootGain, 6 }, { rootWidth, 50 }, { subLvl, -8 }, { look, 3 }, { glide, 0 }, { comp, 20 } } },
    { "Lead Sub Octave", "Synth", { { range, 2 }, { subLvl, -6 }, { mono, 150 } } },

    { "Guitar Octaver", "Guitar & Keys", { { range, 2 }, { subShape, 40 }, { satType, 1 }, { drive, 30 } } },
    { "Keys Low Shadow", "Guitar & Keys", { { range, 2 }, { subLvl, -12 }, { rootOn, 1 }, { rootGain, 3 }, { rootWidth, 70 } } },

    { "Vocal Sub Octave", "Vocal", { { range, 2 }, { subLvl, -10 }, { lowCut, 60 }, { mono, 300 } } },
    { "Deep Voice Double", "Vocal", { { range, 2 }, { subLvl, -4 }, { subShape, 20 }, { drive, 15 }, { lowCut, 50 } } },

    { "Kick Sub Tail", "Drums", { { range, 0 }, { subOct, 0 }, { look, 1 }, { glide, 0 }, { sens, 70 } } },
    { "Tom Boom", "Drums", { { subLvl, -6 }, { rootOn, 1 }, { rootGain, 6 }, { sens, 60 } } },

    { "Self-Oscillator", "FX", { { subOn, 0 }, { resOn, 1 }, { resLvl, 0 }, { resQ, 100 }, { resTune, 7 }, { mix, 60 } } },
    { "Harmonic Bloom", "FX", { { harmOn, 1 }, { harmLvl, 0 }, { harmTone, 90 }, { resOn, 1 }, { resLvl, -6 }, { resTune, 24 }, { resQ, 60 }, { satType, 1 }, { drive, 20 } } },
    { "Sub Drop Glide", "FX", { { glide, 200 }, { subOct, 2 } } },
    { "Fuzz Octave", "FX", { { subShape, 100 }, { satType, 2 }, { drive, 70 } } },

    { "Phone Translator", "Mix Tools", { { subOn, 0 }, { harmOn, 1 }, { harmLvl, 0 }, { harmTone, 50 }, { rootOn, 1 }, { rootGain, 3 }, { eqMid, 1 } } },
    { "Mono Low End", "Mix Tools", { { subOn, 0 }, { mono, 150 } } },
    { "Master Bass Tilt", "Mix Tools", { { subOn, 0 }, { rootOn, 1 }, { rootGain, 3 }, { rootWidth, 80 }, { eqLow, 2 }, { comp, 20 } } },
};

inline constexpr int kCount = (int) (sizeof(kFactory) / sizeof(kFactory[0]));
} // namespace qzpresets
