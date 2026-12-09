#pragma once
// STARBURZT's factory presets. Each lists only what differs from the defaults ("Init": depth 0,
// nothing processes). Choices are by index: mode 0 Cut 1 Boost; stereo 0 L/R 1 M/S.
// loCut / hiCut set the multiband range: transients are only processed between them.
// Bypass, window, resolution and delta are left alone by presets.

#include "ChainedUpPresets.h"

namespace starburzt_presets {

using Values = std::vector<std::pair<juce::String, float>>;

inline std::vector<cua::FactoryPreset> factory() {
    constexpr int Cut = 0, Boost = 1;

    // main section: mode, depth, sensitivity, sharpness, decay, decay lf/hf
    auto tr = [](int mode, float depth, float sens, float sharp, float decay, float tilt = 5.0f) {
        return Values { { "mode", (float) mode }, { "depth", depth }, { "sensitivity", sens }, { "sharpness", sharp },
                        { "decay", decay }, { "decay_tilt", tilt } };
    };
    auto loCut = [](float hz) { return Values { { "lo_cut_on", 1 }, { "lo_cut", hz } }; };
    auto hiCut = [](float hz) { return Values { { "hi_cut_on", 1 }, { "hi_cut", hz } }; };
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

        { "Mouth Click Remover", "Vocals", join({ tr(Cut, 14, 6.5f, 7.5f, 0.3f), loCut(1800) }) },
        { "Plosive Softener", "Vocals", join({ tr(Cut, 9, 5, 1.5f, 2.5f, 3), hiCut(300) }) },
        { "Consonant Tamer", "Vocals", join({ tr(Cut, 6, 5.5f, 4, 1.2f), loCut(2500) }) },
        { "Vocal Presence Lift", "Vocals", join({ tr(Boost, 4, 4.5f, 3, 1.5f), loCut(1500) }) },
        { "Rap Vocal Bite", "Vocals", join({ tr(Boost, 6, 5.5f, 2.5f, 1), loCut(800) }) },

        { "Snare Snap", "Drums", join({ tr(Boost, 8, 6, 2, 2), loCut(150) }) },
        { "Kick Click", "Drums", join({ tr(Boost, 7, 6, 2.5f, 1.2f), loCut(1500), hiCut(8000) }) }, // the beater, not the body
        { "Kick Thump", "Drums", join({ tr(Boost, 6, 5.5f, 1, 3, 3), hiCut(450) }) },
        { "Tom Attack", "Drums", join({ tr(Boost, 6, 5.5f, 2, 2.5f, 4), loCut(70) }) },
        { "Overhead Tamer", "Drums", join({ tr(Cut, 8, 6, 4, 3), loCut(2000), set({ { "stereo", 1 }, { "link", 50 } }) }) },
        { "Hi-Hat Softener", "Drums", join({ tr(Cut, 7, 6, 3, 1), loCut(5000) }) },
        { "More Room", "Drums", tr(Cut, 10, 7, 1.5f, 4) },
        { "Drum Bus Punch", "Drums", join({ tr(Boost, 5, 5, 1, 3), set({ { "mix", 70 } }) }) },

        { "Tech House Kick Snap", "Tech House", join({ tr(Boost, 6, 6, 2, 1, 6), loCut(1200) }) },
        { "Clap Crack", "Tech House", join({ tr(Boost, 7, 6.5f, 2.5f, 1.5f), loCut(600) }) },
        { "Shaker Tamer", "Tech House", join({ tr(Cut, 8, 6.5f, 4, 0.8f), loCut(4000) }) },
        { "Top Loop Polish", "Tech House", join({ tr(Cut, 4, 5, 3, 1.5f), loCut(3000), set({ { "stereo", 1 } }) }) },
        { "Bassline Pluck Tamer", "Tech House", join({ tr(Cut, 6, 5.5f, 2, 2), loCut(350), hiCut(5000) }) },

        { "Slap Bass Control", "Bass", join({ tr(Cut, 9, 7, 2.5f, 1.5f), loCut(300) }) },
        { "808 Click Lift", "Bass", join({ tr(Boost, 5, 5.5f, 3, 1), loCut(900) }) },
        { "Pick Attack Smooth", "Bass", join({ tr(Cut, 6, 6, 3, 1.5f), loCut(700) }) },

        { "Acoustic Pick Softener", "Instruments", join({ tr(Cut, 7, 6, 4, 1), loCut(2000) }) },
        { "Strum Sparkle", "Instruments", join({ tr(Boost, 4, 5, 3, 1.2f), loCut(3000) }) },
        { "Piano Hammer Tamer", "Instruments", join({ tr(Cut, 6, 5.5f, 6, 2), loCut(1500) }) },
        { "Piano Attack Lift", "Instruments", join({ tr(Boost, 4, 5, 6, 1.5f), loCut(400) }) },
        { "Synth Pluck Snap", "Instruments", tr(Boost, 6, 5, 2.5f, 1.5f) },

        { "Loop Punch", "Mix Bus", join({ tr(Boost, 4, 5, 1.5f, 2), set({ { "mix", 80 } }) }) },
        { "Soft Glue", "Mix Bus", tr(Cut, 3, 4, 1, 3) },
        { "Sample De-Click", "Mix Bus", tr(Cut, 12, 8, 9, 0) },
        { "Wide Snap (Sides)", "Mix Bus", join({ tr(Boost, 6, 5.5f, 2, 1.5f), set({ { "stereo", 1 }, { "bal_a", 0 }, { "link", 0 } }) }) },

        { "Master Transient Polish", "Mastering", join({ tr(Cut, 2, 4, 2, 2.5f), set({ { "stereo", 1 } }) }) },
        { "Master Punch", "Mastering", join({ tr(Boost, 2, 4, 1, 2), loCut(30) }) },
        { "Master Harsh Attack Tamer", "Mastering", join({ tr(Cut, 3, 4.5f, 4, 1.5f), loCut(2000) }) },

        { "Transient Shredder", "Creative", join({ tr(Boost, 16, 9, 9, 0), loCut(1000) }) },
        { "Ghost Hits", "Creative", tr(Cut, 20, 9, 0, 6, 4) },
        { "Lows Swell, Highs Snap", "Creative", tr(Boost, 8, 6, 2, 4, 1) },
    };
}

} // namespace starburzt_presets
