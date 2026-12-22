#pragma once
// Velvet's factory presets. Each lists only what differs from the defaults ("Init": the V6 defaults,
// suppressor on). Choices are by index: mode 0 Soft 1 Hard; stereo 0 L/R 1 M/S 2 Mid 3 Side.
// focus lo / hi is the low / high cut of the range resonances are suppressed in.
// Bypass, quality, sidechain and delta are left alone by presets.

#include "ChainedUpPresets.h"

namespace velvet_presets {

inline std::vector<cua::FactoryPreset> factory() {
    // resonance section shorthand: depth, sharpness, selectivity, attack, release, mode, focus lo/hi
    auto res = [](float depth, float sharp, float sel, float att, float rel, int mode, float lo, float hi) {
        return std::vector<std::pair<juce::String, float>> { { "res_on", 1 }, { "depth", depth }, { "sharpness", sharp }, { "selectivity", sel },
                                                            { "attack", att }, { "release", rel }, { "mode", (float) mode },
                                                            { "focus_lo", lo }, { "focus_hi", hi } };
    };
    auto plus = [](std::vector<std::pair<juce::String, float>> a, std::initializer_list<std::pair<juce::String, float>> b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    };
    return {
        { "Init", "Basics", {} },
        { "Gentle Tame", "Basics", res(4, 4, 5, 5, 120, 0, 200, 18000) },
        { "Resonance Hunter", "Basics", res(10, 7, 8, 3, 80, 1, 150, 18000) },
        { "Smooth Operator", "Basics", res(8, 2, 3, 15, 250, 0, 200, 18000) },
        { "Deep Clean", "Basics", res(14, 8, 9, 2, 60, 1, 100, 18000) },

        { "Vocal Smooth", "Vocals", res(6, 5, 6, 4, 90, 0, 300, 12000) },
        { "Harsh Vocal Fix", "Vocals", res(9, 6, 7, 2, 70, 0, 1500, 10000) },
        { "De-Ess", "Vocals", res(4, 5, 6, 2, 60, 0, 4000, 14000) },
        { "Boxy Vocal Fix", "Vocals", res(7, 5, 6, 5, 110, 0, 250, 1200) },
        { "Vocal Air & Polish", "Vocals", res(4, 5, 6, 4, 100, 0, 2000, 16000) },

        { "Snare Ring Control", "Drums", res(10, 8, 8, 2, 150, 1, 150, 2000) },
        { "Overhead Smooth", "Drums", plus(res(6, 5, 6, 4, 100, 0, 2000, 16000), { { "stereo", 1 }, { "link", 50 } }) },
        { "Kick Box Clean", "Drums", res(5, 5, 6, 5, 100, 0, 150, 800) },
        { "Drum Bus Glue", "Drums", res(4, 3, 4, 10, 200, 0, 200, 12000) },

        { "Bass Mud Control", "Bass", res(5, 5, 6, 5, 120, 0, 100, 1000) },
        { "808 Clean Top", "Bass", res(6, 5, 6, 4, 100, 0, 300, 4000) },
        { "Growl Tamer", "Bass", res(8, 6, 6, 3, 90, 1, 500, 5000) },

        { "Guitar Fizz Tamer", "Instruments", res(8, 6, 7, 3, 90, 0, 3000, 12000) },
        { "Acoustic Body Balance", "Instruments", res(5, 5, 6, 5, 110, 0, 150, 6000) },
        { "Synth Lead Smooth", "Instruments", res(7, 5, 6, 4, 100, 0, 1000, 14000) },
        { "Pad Soften", "Instruments", res(5, 3, 3, 20, 300, 0, 400, 16000) },
        { "Piano Ring Control", "Instruments", res(6, 7, 7, 5, 140, 0, 300, 6000) },

        { "Mix Bus Polish", "Mix Bus", res(3, 4, 4, 8, 150, 0, 300, 16000) },
        { "Low-Mid Cleanup", "Mix Bus", res(2, 4, 5, 8, 150, 0, 150, 1000) },
        { "Wide Harshness (Sides)", "Mix Bus", plus(res(6, 5, 6, 4, 100, 0, 2000, 16000), { { "stereo", 3 } }) },

        { "Master Harshness", "Mastering", plus(res(3, 5, 6, 5, 120, 0, 2000, 10000), { { "stereo", 1 } }) },
        { "Master Top Smooth", "Mastering", res(2, 5, 6, 5, 120, 0, 3000, 16000) },
    };
}

} // namespace velvet_presets
