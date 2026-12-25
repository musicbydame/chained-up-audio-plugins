#pragma once
// Weld's factory presets. Each lists only what differs from the defaults ("Init", where nothing
// processes). Bypass, mode (bus / layers), listen and align are never touched by presets: align
// belongs to your two layers, not to a sound.

#include "ChainedUpPresets.h"
#include "WeldProcessor.h"

namespace weld_presets {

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

        // ---- Bass Styles
        { "Riddim Chop", "Bass Styles",
          plus(comp(-20, 4, 3, 60, 90, 60), { { xover, 100 }, { autoRel, 0 }, { follow, 90 }, { smooth, 6 }, { bridge, 30 }, { glue, 30 }, { monoSub, 1 }, { taper, 1 } }) },
        { "Reese Bind", "Bass Styles",
          plus(comp(-20, 3, 20, 200, 80, 30), { { xover, 90 }, { follow, 30 }, { smooth, 40 }, { bridge, 40 }, { glue, 35 }, { monoSub, 1 }, { taper, 2 } }) },

        // ---- Layers (switch Weld to layers mode and press auto align)
        { "Lock & Align", "Layers",
          plus(comp(-18, 3, 10, 120, 100, 40), { { follow, 60 }, { smooth, 15 }, { bridge, 25 }, { glue, 30 }, { monoSub, 1 }, { taper, 1 } }) },
    };
}

} // namespace weld_presets
