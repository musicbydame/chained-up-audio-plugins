#pragma once
// FUZION's factory presets. Each lists only what differs from the defaults ("Init", where nothing
// processes). Bypass, mode (bus / layers), listen and align are never touched by presets: align
// belongs to your two layers, not to a sound.

#include "ChainedUpPresets.h"
#include "FuzionProcessor.h"

namespace fuzion_presets {

inline std::vector<cua::FactoryPreset> factory() {
    using namespace FzIds;
    using V = std::vector<std::pair<juce::String, float>>;
    // compressor shorthand: threshold, ratio, attack, release, link, focus
    auto comp = [](float thr, float r, float att, float rel, float lnk, float foc) {
        return V { { thresh, thr }, { ratio, r }, { attack, att }, { release, rel }, { link, lnk }, { focus, foc } };
    };
    auto plus = [](V a, std::initializer_list<std::pair<juce::String, float>> b) {
        a.insert(a.end(), b.begin(), b.end());
        return a;
    };
    return {
        // ---- Basics
        { "Init", "Basics", {} },
        { "Gentle Glue", "Basics", plus(comp(-18, 2, 10, 120, 80, 20), { { glue, 30 }, { monoSub, 1 } }) },
        { "One Unit", "Basics", plus(comp(-20, 3, 10, 120, 100, 30), { { follow, 50 }, { bridge, 25 }, { glue, 35 }, { monoSub, 1 }, { taper, 1 } }) },
        { "Follow Only", "Basics", { { follow, 80 }, { smooth, 15 }, { monoSub, 1 } } },
        { "Bridge the Gap", "Basics", { { bridge, 60 }, { monoSub, 1 } } },
        { "Locked Balance", "Basics", comp(-22, 4, 15, 150, 100, 0) },

        // ---- Dubstep & Riddim
        { "Riddim Chop", "Dubstep & Riddim",
          plus(comp(-20, 4, 3, 60, 90, 60), { { xover, 100 }, { autoRel, 0 }, { follow, 90 }, { smooth, 6 }, { bridge, 30 }, { glue, 30 }, { monoSub, 1 }, { taper, 1 } }) },
        { "Wobble Lock", "Dubstep & Riddim",
          plus(comp(-18, 3, 10, 120, 85, 50), { { follow, 70 }, { smooth, 25 }, { bridge, 35 }, { glue, 40 }, { monoSub, 1 }, { taper, 1.5f } }) },
        { "Growl Weight", "Dubstep & Riddim",
          plus(comp(-16, 2.5f, 10, 120, 70, 40), { { xover, 120 }, { follow, 40 }, { bridge, 55 }, { glue, 30 }, { monoSub, 1 } }) },
        { "Tearout Squash", "Dubstep & Riddim",
          plus(comp(-26, 6, 1, 50, 100, 50), { { xover, 100 }, { autoRel, 0 }, { follow, 60 }, { smooth, 5 }, { bridge, 45 }, { glue, 60 }, { monoSub, 1 }, { taper, 1 } }) },

        // ---- DnB & Neuro
        { "Reese Bind", "DnB & Neuro",
          plus(comp(-20, 3, 20, 200, 80, 30), { { xover, 90 }, { follow, 30 }, { smooth, 40 }, { bridge, 40 }, { glue, 35 }, { monoSub, 1 }, { taper, 2 } }) },
        { "Neuro Punch", "DnB & Neuro",
          plus(comp(-22, 4, 2, 80, 90, 60), { { xover, 120 }, { follow, 75 }, { smooth, 8 }, { bridge, 30 }, { glue, 45 }, { monoSub, 1 }, { taper, 1 } }) },
        { "Rolling Sub", "DnB & Neuro",
          plus(comp(-16, 2, 25, 250, 60, 10), { { xover, 80 }, { follow, 25 }, { smooth, 50 }, { glue, 25 }, { monoSub, 1 } }) },

        // ---- House & Bass House
        { "Bass House Bounce", "House & Bass House",
          plus(comp(-18, 3, 5, 90, 85, 50), { { xover, 120 }, { follow, 65 }, { smooth, 10 }, { bridge, 35 }, { glue, 35 }, { monoSub, 1 }, { taper, 1 } }) },
        { "Organ Bass Glue", "House & Bass House",
          plus(comp(-16, 2.5f, 10, 120, 80, 20), { { xover, 140 }, { follow, 30 }, { bridge, 20 }, { glue, 40 }, { monoSub, 1 }, { taper, 1 } }) },
        { "Tech House Rumble", "House & Bass House",
          plus(comp(-14, 2, 30, 300, 70, 0), { { xover, 100 }, { bridge, 15 }, { glue, 25 }, { monoSub, 1 } }) },

        // ---- Melodic & Future
        { "Future Pluck Bass", "Melodic & Future",
          plus(comp(-18, 3, 4, 100, 80, 50), { { xover, 130 }, { follow, 55 }, { smooth, 12 }, { bridge, 25 }, { glue, 30 }, { monoSub, 1 }, { taper, 1.5f } }) },
        { "Wide & Together", "Melodic & Future",
          plus(comp(-16, 2, 10, 120, 70, 20), { { xover, 120 }, { follow, 20 }, { bridge, 30 }, { glue, 30 }, { monoSub, 1 }, { taper, 2.5f } }) },
        { "Soft Saw Bass", "Melodic & Future",
          plus(comp(-15, 2, 20, 180, 75, 10), { { follow, 15 }, { smooth, 40 }, { bridge, 20 }, { glue, 25 }, { monoSub, 1 }, { taper, 1.5f } }) },

        // ---- Layers (switch FUZION to layers mode and press auto align)
        { "Lock & Align", "Layers",
          plus(comp(-18, 3, 10, 120, 100, 40), { { follow, 60 }, { smooth, 15 }, { bridge, 25 }, { glue, 30 }, { monoSub, 1 }, { taper, 1 } }) },
        { "Sub Follows Top", "Layers", plus(comp(-20, 3, 10, 120, 100, 70), { { follow, 100 }, { smooth, 10 }, { monoSub, 1 } }) },
        { "Gentle Blend", "Layers", plus(comp(-14, 2, 10, 120, 80, 0), { { bridge, 20 }, { glue, 25 }, { monoSub, 1 } }) },
    };
}

} // namespace fuzion_presets
