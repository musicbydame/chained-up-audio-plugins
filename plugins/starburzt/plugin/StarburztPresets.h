#pragma once
// STARBURZT's factory presets. Each lists only what differs from the defaults ("Init": depth 0,
// nothing processes). Choices are by index: mode 0 Cut 1 Boost; stereo 0 L/R 1 M/S;
// curve type 0 Bell 1 Low Shelf 2 High Shelf 3 Tilt; slope 0 6, 1 12, 2 24, 3 48 dB/oct.
// Curve bands are "c<1..5>_<name>": c1 lo cut, c2..c4 the shaped bands, c5 hi cut.
// Bypass, window, resolution, delta and band listen are left alone by presets.

#include "ChainedUpPresets.h"

namespace starburzt_presets {

using Values = std::vector<std::pair<juce::String, float>>;

inline std::vector<cua::FactoryPreset> factory() {
    constexpr int Cut = 0, Boost = 1, Bell = 0, LowShelf = 1, HighShelf = 2, Tilt = 3;
    [[maybe_unused]] constexpr int s6 = 0, s12 = 1, s24 = 2, s48 = 3;

    // main section: mode, depth, sensitivity, sharpness, decay, decay lf/hf
    auto tr = [](int mode, float depth, float sens, float sharp, float decay, float tilt = 5.0f) {
        return Values { { "mode", (float) mode }, { "depth", depth }, { "sensitivity", sens }, { "sharpness", sharp },
                        { "decay", decay }, { "decay_tilt", tilt } };
    };
    auto loCut = [](float hz, int slope) { return Values { { "c1_on", 1 }, { "c1_freq", hz }, { "c1_slope", (float) slope } }; };
    auto hiCut = [](float hz, int slope) { return Values { { "c5_on", 1 }, { "c5_freq", hz }, { "c5_slope", (float) slope } }; };
    // shaped band n = 1..3 (c2..c4)
    auto band = [](int n, int type, float hz, float gain, float q = 1.0f) {
        const juce::String p = "c" + juce::String(n + 1) + "_";
        return Values { { p + "on", 1 }, { p + "type", (float) type }, { p + "freq", hz }, { p + "gain", gain }, { p + "q", q } };
    };
    auto set = [](std::initializer_list<std::pair<juce::String, float>> v) { return Values(v); };
    auto join = [](std::initializer_list<Values> parts) {
        Values v;
        for (const auto& p : parts) v.insert(v.end(), p.begin(), p.end());
        return v;
    };

    return {
        { "Init", "Basics", {} },
        { "Gentle Tame", "Basics", tr(Cut, 4, 5, 3, 2) },
        { "Firm Tame", "Basics", tr(Cut, 9, 6.5f, 2, 3) },
        { "Gentle Snap", "Basics", tr(Boost, 4, 5, 3, 1.5f) },
        { "Big Punch", "Basics", tr(Boost, 9, 6, 1.5f, 2.5f) },
        { "Surgical Clicks", "Basics", tr(Cut, 12, 6, 8, 0.5f) },

        { "Mouth Click Remover", "Vocals", join({ tr(Cut, 14, 6.5f, 7.5f, 0.3f), loCut(1800, s12) }) },
        { "Plosive Softener", "Vocals", join({ tr(Cut, 9, 5, 1.5f, 2.5f, 3), hiCut(300, s24) }) },
        { "Consonant Tamer", "Vocals", join({ tr(Cut, 6, 5.5f, 4, 1.2f), loCut(2500, s12) }) },
        { "Vocal Presence Lift", "Vocals", join({ tr(Boost, 4, 4.5f, 3, 1.5f), loCut(1500, s12), band(2, Bell, 4000, 3, 1.2f) }) },
        { "Rap Vocal Bite", "Vocals", join({ tr(Boost, 6, 5.5f, 2.5f, 1), loCut(800, s12), band(3, HighShelf, 6000, -3, 0.8f) }) },

        { "Snare Snap", "Drums", join({ tr(Boost, 8, 6, 2, 2), loCut(150, s12), band(1, LowShelf, 250, 2, 0.8f), band(3, HighShelf, 5000, 3, 0.8f) }) },
        { "Kick Click", "Drums", join({ tr(Boost, 7, 6, 2.5f, 1.2f), band(2, Bell, 3500, 5, 1.0f), band(1, LowShelf, 120, -6, 0.8f) }) },
        { "Kick Thump", "Drums", join({ tr(Boost, 6, 5.5f, 1, 3, 3), hiCut(450, s24) }) },
        { "Tom Attack", "Drums", join({ tr(Boost, 6, 5.5f, 2, 2.5f, 4), loCut(70, s12), band(2, Bell, 2500, 3, 0.9f) }) },
        { "Overhead Tamer", "Drums", join({ tr(Cut, 8, 6, 4, 3), loCut(2000, s12), set({ { "stereo", 1 }, { "link", 50 } }) }) },
        { "Hi-Hat Softener", "Drums", join({ tr(Cut, 7, 6, 3, 1), loCut(5000, s24) }) },
        { "More Room", "Drums", tr(Cut, 10, 7, 1.5f, 4) },
        { "Drum Bus Punch", "Drums", join({ tr(Boost, 5, 5, 1, 3), set({ { "mix", 70 } }) }) },

        { "Tech House Kick Snap", "Tech House", join({ tr(Boost, 6, 6, 2, 1, 6), loCut(1200, s12), band(3, HighShelf, 6000, 2, 0.8f) }) },
        { "Clap Crack", "Tech House", join({ tr(Boost, 7, 6.5f, 2.5f, 1.5f), loCut(600, s12), band(2, Bell, 2200, 3, 1.0f) }) },
        { "Shaker Tamer", "Tech House", join({ tr(Cut, 8, 6.5f, 4, 0.8f), loCut(4000, s24) }) },
        { "Top Loop Polish", "Tech House", join({ tr(Cut, 4, 5, 3, 1.5f), loCut(3000, s12), set({ { "stereo", 1 } }) }) },
        { "Bassline Pluck Tamer", "Tech House", join({ tr(Cut, 6, 5.5f, 2, 2), loCut(350, s12), hiCut(5000, s12) }) },

        { "Slap Bass Control", "Bass", join({ tr(Cut, 9, 7, 2.5f, 1.5f), loCut(300, s12) }) },
        { "808 Click Lift", "Bass", join({ tr(Boost, 5, 5.5f, 3, 1), loCut(900, s12) }) },
        { "Pick Attack Smooth", "Bass", join({ tr(Cut, 6, 6, 3, 1.5f), loCut(700, s12) }) },

        { "Acoustic Pick Softener", "Instruments", join({ tr(Cut, 7, 6, 4, 1), loCut(2000, s12) }) },
        { "Strum Sparkle", "Instruments", join({ tr(Boost, 4, 5, 3, 1.2f), loCut(3000, s12) }) },
        { "Piano Hammer Tamer", "Instruments", join({ tr(Cut, 6, 5.5f, 6, 2), loCut(1500, s12) }) },
        { "Piano Attack Lift", "Instruments", join({ tr(Boost, 4, 5, 6, 1.5f), loCut(400, s12) }) },
        { "Synth Pluck Snap", "Instruments", tr(Boost, 6, 5, 2.5f, 1.5f) },

        { "Loop Punch", "Mix Bus", join({ tr(Boost, 4, 5, 1.5f, 2), set({ { "mix", 80 } }) }) },
        { "Soft Glue", "Mix Bus", tr(Cut, 3, 4, 1, 3) },
        { "Sample De-Click", "Mix Bus", tr(Cut, 12, 8, 9, 0) },
        { "Wide Snap (Sides)", "Mix Bus", join({ tr(Boost, 6, 5.5f, 2, 1.5f), set({ { "stereo", 1 }, { "bal_a", 0 }, { "link", 0 } }) }) },

        { "Master Transient Polish", "Mastering", join({ tr(Cut, 2, 4, 2, 2.5f), set({ { "stereo", 1 } }) }) },
        { "Master Punch", "Mastering", join({ tr(Boost, 2, 4, 1, 2), loCut(30, s12) }) },
        { "Master Harsh Attack Tamer", "Mastering", join({ tr(Cut, 3, 4.5f, 4, 1.5f), loCut(2000, s12) }) },

        { "Transient Shredder", "Creative", join({ tr(Boost, 16, 9, 9, 0), band(2, Tilt, 1000, 8, 0.8f) }) },
        { "Ghost Hits", "Creative", tr(Cut, 20, 9, 0, 6, 4) },
        { "Lows Swell, Highs Snap", "Creative", join({ tr(Boost, 8, 6, 2, 4, 1), band(2, Tilt, 600, -6, 0.8f) }) },
    };
}

} // namespace starburzt_presets
