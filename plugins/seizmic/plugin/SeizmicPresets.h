#pragma once
// Curated factory presets for SEIZMIC and SEIZMIC FX across all 6 house styles.

#include "ChainedUpPresets.h"

namespace seizmic {

inline std::vector<cua::FactoryPreset> factoryPresets() {
    return {
        { "Init", "Tech House", {} },
        { "Tech Pocket", "Tech House", {
            { "style", 0.0f }, { "density", 52.0f }, { "length", 34.0f }, { "slide", 22.0f }, { "swing", 14.0f }, { "range", 1.0f }, { "bars", 1.0f }, { "sound", 1.0f }
        } },
        { "Rolling 16ths", "Tech House", {
            { "style", 0.0f }, { "density", 86.0f }, { "length", 24.0f }, { "slide", 15.0f }, { "swing", 18.0f }, { "range", 1.0f }, { "bars", 1.0f }, { "sound", 1.0f }
        } },
        { "Sub Bounce", "Tech House", {
            { "style", 0.0f }, { "density", 36.0f }, { "length", 48.0f }, { "slide", 40.0f }, { "swing", 10.0f }, { "range", 0.0f }, { "bars", 1.0f }, { "sound", 0.0f }
        } },
        { "Latin Tumbao", "Latin Tech", {
            { "style", 1.0f }, { "density", 58.0f }, { "length", 38.0f }, { "slide", 20.0f }, { "swing", 24.0f }, { "range", 1.0f }, { "bars", 1.0f }, { "sound", 2.0f }
        } },
        { "Clave Drive", "Latin Tech", {
            { "style", 1.0f }, { "density", 74.0f }, { "length", 30.0f }, { "slide", 12.0f }, { "swing", 30.0f }, { "range", 1.0f }, { "bars", 2.0f }, { "sound", 2.0f }
        } },
        { "Dark Phrygian", "Min Deep Tech", {
            { "style", 2.0f }, { "density", 46.0f }, { "length", 54.0f }, { "slide", 48.0f }, { "swing", 18.0f }, { "range", 1.0f }, { "bars", 1.0f }, { "sound", 0.0f }
        } },
        { "Afterhours Deep", "Min Deep Tech", {
            { "style", 2.0f }, { "density", 38.0f }, { "length", 68.0f }, { "slide", 62.0f }, { "swing", 28.0f }, { "range", 1.0f }, { "bars", 2.0f }, { "sound", 4.0f }
        } },
        { "Hypnotic Minimal", "Minimal Bass", {
            { "style", 3.0f }, { "density", 40.0f }, { "length", 44.0f }, { "slide", 30.0f }, { "swing", 12.0f }, { "range", 0.0f }, { "bars", 1.0f }, { "sound", 0.0f }
        } },
        { "Berlin Lock", "Minimal Bass", {
            { "style", 3.0f }, { "density", 58.0f }, { "length", 28.0f }, { "slide", 18.0f }, { "swing", 22.0f }, { "range", 1.0f }, { "bars", 0.0f }, { "sound", 4.0f }
        } },
        { "Disco Octaves", "Funk / Disco", {
            { "style", 4.0f }, { "density", 68.0f }, { "length", 42.0f }, { "slide", 32.0f }, { "swing", 20.0f }, { "range", 1.0f }, { "bars", 1.0f }, { "sound", 2.0f }
        } },
        { "Nu-Disco Slap", "Funk / Disco", {
            { "style", 4.0f }, { "density", 80.0f }, { "length", 30.0f }, { "slide", 25.0f }, { "swing", 26.0f }, { "range", 2.0f }, { "bars", 2.0f }, { "sound", 3.0f }
        } },
        { "UKG 2-Step", "UK Garage", {
            { "style", 5.0f }, { "density", 48.0f }, { "length", 64.0f }, { "slide", 68.0f }, { "swing", 56.0f }, { "range", 1.0f }, { "bars", 1.0f }, { "sound", 5.0f }
        } },
        { "London Warp", "UK Garage", {
            { "style", 5.0f }, { "density", 64.0f }, { "length", 58.0f }, { "slide", 75.0f }, { "swing", 62.0f }, { "range", 1.0f }, { "bars", 2.0f }, { "sound", 5.0f }
        } },
    };
}

} // namespace seizmic
