#pragma once
// UMBRA's factory presets. Each lists only what differs from the defaults ("Init", where nothing
// processes). Choices are by index: mode 0 Soft 1 Hard; stereo 0 L/R 1 M/S 2 Mid 3 Side;
// band type 0 Bell 1 Low Shelf 2 High Shelf 3 Low Cut 4 High Cut 5 Notch; slope 0 12, 1 24, 2 48 dB/oct.
// Band ids are "b<1..8>_<name>". Bypass, quality, sidechain and delta are left alone by presets.

#include "ChainedUpPresets.h"

namespace umbra_presets {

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
    // EQ band shorthand: a static band, or a dynamic one (threshold, range, attack, release)
    auto eq = [](int b, int type, float freq, float gain, float q, int slope = 1) {
        const juce::String p = "b" + juce::String(b) + "_";
        return std::vector<std::pair<juce::String, float>> { { p + "on", 1 }, { p + "type", (float) type }, { p + "freq", freq },
                                                            { p + "gain", gain }, { p + "q", q }, { p + "slope", (float) slope } };
    };
    auto dyn = [&eq](int b, int type, float freq, float q, float thr, float range, float att, float rel, bool autoRel) {
        const juce::String p = "b" + juce::String(b) + "_";
        auto v = eq(b, type, freq, 0.0f, q);
        v.insert(v.end(), { { p + "dyn", 1 }, { p + "thr", thr }, { p + "range", range }, { p + "att", att }, { p + "rel", rel },
                            { p + "autorel", autoRel ? 1.0f : 0.0f } });
        return v;
    };
    auto join = [](std::initializer_list<std::vector<std::pair<juce::String, float>>> parts) {
        std::vector<std::pair<juce::String, float>> v;
        for (const auto& p : parts) v.insert(v.end(), p.begin(), p.end());
        return v;
    };
    constexpr int Bell = 0, LowShelf = 1, HighShelf = 2, LowCut = 3;

    return {
        { "Init", "Basics", {} },
        { "Gentle Tame", "Basics", res(4, 4, 5, 5, 120, 0, 200, 18000) },
        { "Resonance Hunter", "Basics", res(10, 7, 8, 3, 80, 1, 150, 18000) },
        { "Smooth Operator", "Basics", res(8, 2, 3, 15, 250, 0, 200, 18000) },
        { "Deep Clean", "Basics", join({ res(14, 8, 9, 2, 60, 1, 100, 18000), eq(1, LowCut, 30, 0, 0.707f) }) },

        { "Vocal Smooth", "Vocals", join({ res(6, 5, 6, 4, 90, 0, 300, 12000), eq(1, LowCut, 90, 0, 0.707f) }) },
        { "Harsh Vocal Fix", "Vocals", join({ res(9, 6, 7, 2, 70, 0, 1500, 10000), dyn(5, Bell, 3200, 1.5f, -28, -5, 5, 90, true),
                                              eq(1, LowCut, 80, 0, 0.707f) }) },
        { "De-Ess", "Vocals", join({ res(4, 5, 6, 2, 60, 0, 4000, 14000), dyn(6, Bell, 6500, 2.5f, -30, -8, 1, 60, true) }) },
        { "Boxy Vocal Fix", "Vocals", join({ res(7, 5, 6, 5, 110, 0, 250, 1200), dyn(3, Bell, 400, 1.2f, -24, -4, 10, 120, true) }) },
        { "Vocal Air & Polish", "Vocals", join({ res(4, 5, 6, 4, 100, 0, 2000, 16000), eq(7, HighShelf, 10000, 2.5f, 0.707f),
                                                 eq(1, LowCut, 100, 0, 0.707f) }) },

        { "Snare Ring Control", "Drums", res(10, 8, 8, 2, 150, 1, 150, 2000) },
        { "Overhead Smooth", "Drums", plus(res(6, 5, 6, 4, 100, 0, 2000, 16000), { { "stereo", 1 }, { "link", 50 } }) },
        { "Kick Box Clean", "Drums", join({ res(5, 5, 6, 5, 100, 0, 150, 800), dyn(3, Bell, 350, 1.5f, -26, -5, 5, 100, true) }) },
        { "Drum Bus Glue", "Drums", res(4, 3, 4, 10, 200, 0, 200, 12000) },

        { "Bass Mud Control", "Bass", join({ res(5, 5, 6, 5, 120, 0, 100, 1000), dyn(2, Bell, 220, 1.0f, -22, -4, 10, 150, true),
                                             eq(1, LowCut, 30, 0, 0.707f, 0) }) },
        { "808 Clean Top", "Bass", res(6, 5, 6, 4, 100, 0, 300, 4000) },
        { "Growl Tamer", "Bass", res(8, 6, 6, 3, 90, 1, 500, 5000) },

        { "Guitar Fizz Tamer", "Instruments", res(8, 6, 7, 3, 90, 0, 3000, 12000) },
        { "Acoustic Body Balance", "Instruments", join({ res(5, 5, 6, 5, 110, 0, 150, 6000), dyn(2, Bell, 200, 1.0f, -26, -4, 10, 150, true) }) },
        { "Synth Lead Smooth", "Instruments", res(7, 5, 6, 4, 100, 0, 1000, 14000) },
        { "Pad Soften", "Instruments", res(5, 3, 3, 20, 300, 0, 400, 16000) },
        { "Piano Ring Control", "Instruments", res(6, 7, 7, 5, 140, 0, 300, 6000) },

        { "Mix Bus Polish", "Mix Bus", res(3, 4, 4, 8, 150, 0, 300, 16000) },
        { "Low-Mid Cleanup", "Mix Bus", join({ res(2, 4, 5, 8, 150, 0, 150, 1000), dyn(3, Bell, 300, 0.9f, -24, -3, 15, 200, true) }) },
        { "Wide Harshness (Sides)", "Mix Bus", plus(res(6, 5, 6, 4, 100, 0, 2000, 16000), { { "stereo", 3 } }) },

        { "Master Harshness", "Mastering", plus(res(3, 5, 6, 5, 120, 0, 2000, 10000), { { "stereo", 1 } }) },
        { "Master Air Lift", "Mastering", join({ res(2, 5, 6, 5, 120, 0, 3000, 16000), eq(8, HighShelf, 12000, 1.5f, 0.707f) }) },
        { "Master Low End Control", "Mastering", join({ eq(1, LowCut, 25, 0, 0.707f, 2), dyn(2, LowShelf, 100, 0.707f, -20, -3, 20, 250, true) }) },

        { "Sibilance Catcher", "Dynamic EQ", dyn(6, Bell, 7000, 3.0f, -32, -9, 0.5f, 50, true) },
        { "Boom Catcher", "Dynamic EQ", dyn(2, Bell, 90, 1.4f, -18, -6, 10, 150, true) },
        { "Mud & Harsh Duo", "Dynamic EQ", join({ dyn(3, Bell, 300, 1.0f, -24, -4, 10, 150, true), dyn(5, Bell, 3000, 1.5f, -28, -4, 3, 90, true) }) },
    };
}

} // namespace umbra_presets
