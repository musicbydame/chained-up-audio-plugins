#pragma once

#include "ChainedUpPresets.h"

namespace chronoz {

inline std::vector<cua::FactoryPreset> factoryPresets() {
    return {
        { "Auto Vocal Lock", "Vocal", {
            { "grid_snap", 4.0f },        // Auto
            { "tighten", 100.0f },
            { "swing", 0.0f },
            { "engine", 0.0f },           // Vocal Pro
            { "transients", 85.0f },
            { "pitch", 0.0f },
            { "formant", 0.0f },
            { "preserve_formant", 1.0f },
            { "phase_nudge", 0.0f },
            { "bpm_mult", 1.0f }          // 1x
        } },
        { "Tight House Chop", "Electronic", {
            { "grid_snap", 3.0f },        // 1/16
            { "tighten", 100.0f },
            { "swing", 18.0f },
            { "engine", 0.0f },           // Vocal Pro
            { "transients", 95.0f },
            { "pitch", 0.0f },
            { "formant", 0.0f },
            { "preserve_formant", 1.0f },
            { "phase_nudge", 0.0f },
            { "bpm_mult", 1.0f }
        } },
        { "Dry Solo Studio", "Vocal", {
            { "grid_snap", 4.0f },        // Auto
            { "tighten", 100.0f },
            { "swing", 0.0f },
            { "engine", 1.0f },           // Solo (WSOLA)
            { "transients", 90.0f },
            { "pitch", 0.0f },
            { "formant", 0.0f },
            { "preserve_formant", 1.0f },
            { "phase_nudge", 0.0f },
            { "bpm_mult", 1.0f }
        } },
        { "Stacked / Reverb Stem", "Stems", {
            { "grid_snap", 2.0f },        // 1/8
            { "tighten", 92.0f },
            { "swing", 0.0f },
            { "engine", 2.0f },           // Complex
            { "transients", 65.0f },
            { "pitch", 0.0f },
            { "formant", 0.0f },
            { "preserve_formant", 1.0f },
            { "phase_nudge", 0.0f },
            { "bpm_mult", 1.0f }
        } },
        { "Natural Pocket", "Vocal", {
            { "grid_snap", 1.0f },        // 1/4 Beat
            { "tighten", 70.0f },
            { "swing", 0.0f },
            { "engine", 0.0f },           // Vocal Pro
            { "transients", 85.0f },
            { "pitch", 0.0f },
            { "formant", 0.0f },
            { "preserve_formant", 1.0f },
            { "phase_nudge", 0.0f },
            { "bpm_mult", 1.0f }
        } },
        { "Constant Tempo", "Utility", {
            { "grid_snap", 0.0f },        // Off (linear BPM lock)
            { "tighten", 100.0f },
            { "swing", 0.0f },
            { "engine", 0.0f },
            { "transients", 85.0f },
            { "pitch", 0.0f },
            { "formant", 0.0f },
            { "preserve_formant", 1.0f },
            { "phase_nudge", 0.0f },
            { "bpm_mult", 1.0f }
        } }
    };
}

} // namespace chronoz
