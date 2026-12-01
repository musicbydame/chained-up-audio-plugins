#pragma once
// IMPLOZION's factory presets. Each lists only what differs from the defaults (Init: a hall,
// 3 s, half a bar). Spaces by index: 0 Hall, 1 Plate, 2 Cathedral, 3 Room, 4 Dark, 5 Shimmer,
// 6 Air. Lengths by index: 0 1/16, 1 1/8, 2 1/4, 3 1/2, 4 1 bar, 5 2 bars, 6 free.
// FX: 0 Off, 1 Chorus, 2 Flanger, 3 Telephone, 4 Lo-Fi, 5 Underwater, 6 Pitch Rise, 7 Ping-Pong.
// Tremolo rate: 0 1/4, 1 1/8, 2 1/8T, 3 1/16, 4 1/16T, 5 1/32; shape: 0 Smooth, 1 Gate, 2 Ramp.
// Presets never change live listen, trigger, max length (latency) or bypass.

#include "ChainedUpPresets.h"
#include "ImplozionProcessor.h"

namespace implozion_presets {

inline std::vector<cua::FactoryPreset> factory() {
    using namespace IzIds;
    return {
        // ---- Basics
        { "Init", "Basics", {} },
        { "Hall Swell", "Basics", { { decay, 3.5f } } },
        { "Plate Suck", "Basics", { { space, 1 }, { decay, 1.6f }, { length, 2 }, { tension, 20 } } },
        { "Cathedral Rise", "Basics", { { space, 2 }, { decay, 6.0f }, { length, 4 }, { tension, 25 } } },
        { "Air Lift", "Basics", { { space, 6 }, { decay, 3.0f }, { sweep, 30 } } },
        { "Dark Matter", "Basics", { { space, 4 }, { decay, 4.0f }, { length, 4 }, { tension, 30 }, { lowCut, 250 } } },
        { "Shimmer Ascend", "Basics", { { space, 5 }, { decay, 5.0f }, { length, 4 }, { sweep, 20 }, { tension, 20 } } },

        // ---- Vocals
        { "Vocal Pre-Verb", "Vocals", { { decay, 2.8f }, { source, 0.4f }, { tension, 15 }, { lowCut, 200 } } },
        { "Chop Inhale", "Vocals", { { space, 1 }, { decay, 1.4f }, { length, 1 }, { source, 0.15f }, { tension, 30 }, { gap, 10 } } },
        { "Ghost Vocal", "Vocals", { { space, 6 }, { decay, 5.0f }, { length, 4 }, { source, 0.6f }, { width, 100 }, { tone, 20 } } },

        // ---- Drums
        { "Snare Suck", "Drums", { { space, 1 }, { decay, 1.2f }, { length, 1 }, { source, 0.12f }, { tension, 35 }, { lowCut, 300 } } },
        { "Clap Reverse", "Drums", { { decay, 2.2f }, { length, 2 }, { source, 0.15f }, { tension, 25 }, { lowCut, 250 } } },
        { "Kick Inhale", "Drums", { { space, 3 }, { decay, 0.8f }, { length, 1 }, { source, 0.1f }, { lowCut, 60 }, { tone, -30 } } },

        // ---- Transitions
        { "1-Bar Build", "Transitions", { { decay, 5.0f }, { length, 4 }, { sweep, 60 }, { tension, 40 } } },
        { "2-Bar Build", "Transitions", { { space, 2 }, { decay, 8.0f }, { length, 5 }, { sweep, 75 }, { tension, 50 } } },
        { "Drop Vacuum", "Transitions", { { space, 4 }, { decay, 6.0f }, { tension, 70 }, { sweep, 40 }, { level, 3 } } },
        { "Riser Only", "Transitions", { { decay, 4.0f }, { length, 4 }, { hit, 0 } } },

        // ---- Creative FX
        { "Telephone Suck", "Creative FX", { { space, 1 }, { decay, 1.6f }, { length, 2 }, { fx, 3 }, { fxAmount, 100 }, { tension, 20 } } },
        { "Radio Ghost", "Creative FX", { { space, 6 }, { decay, 5.0f }, { length, 4 }, { fx, 3 }, { fxAmount, 70 }, { tremDepth, 50 }, { tremRate, 1 } } },
        { "Chorus Bloom", "Creative FX", { { decay, 3.5f }, { length, 4 }, { fx, 1 }, { fxAmount, 60 } } },
        { "Flanged Rise", "Creative FX", { { decay, 4.0f }, { length, 4 }, { fx, 2 }, { fxAmount, 70 }, { sweep, 40 } } },
        { "Lo-Fi Inhale", "Creative FX", { { space, 3 }, { decay, 1.2f }, { length, 2 }, { fx, 4 }, { fxAmount, 70 } } },
        { "Underwater Swell", "Creative FX", { { space, 4 }, { decay, 4.0f }, { length, 4 }, { fx, 5 }, { fxAmount, 80 } } },
        { "Pitch Riser", "Creative FX", { { decay, 3.0f }, { length, 4 }, { fx, 6 }, { fxAmount, 100 }, { tension, 20 } } },
        { "Ping-Pong Build", "Creative FX", { { space, 1 }, { decay, 2.5f }, { length, 4 }, { fx, 7 }, { fxAmount, 90 }, { tremDepth, 40 }, { tremRate, 3 } } },

        // ---- Tremolo
        { "Tremolo Build", "Tremolo", { { decay, 4.0f }, { length, 4 }, { tremDepth, 100 }, { tremRate, 3 }, { tremShape, 1 }, { tremAccel, 80 }, { tension, 30 } } },
        { "Stutter Inhale", "Tremolo", { { space, 1 }, { decay, 1.5f }, { tremDepth, 100 }, { tremRate, 5 }, { tremShape, 1 } } },
        { "Pulse Swell", "Tremolo", { { decay, 3.0f }, { length, 4 }, { tremDepth, 70 }, { tremRate, 2 }, { tremShape, 2 } } },
        { "Snare Roll Riser", "Tremolo", { { space, 1 }, { decay, 2.0f }, { length, 5 }, { tremDepth, 100 }, { tremRate, 5 }, { tremShape, 1 }, { tremAccel, 100 }, { sweep, 50 } } },
    };
}

} // namespace implozion_presets
