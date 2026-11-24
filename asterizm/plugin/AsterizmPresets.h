#pragma once
// ASTERIZM's factory presets. Each lists only what differs from the defaults (Init: Deep, density
// 45, colour 40, auto rate, 4-bar phrases, open voicing, root bass, hold, pad).
// Flavour: 0 Deep, 1 Soul, 2 Cinematic, 3 Dark, 4 Dreamy, 5 Pop Art. Rate: 0 Auto, 1 2 bars,
// 2 1 bar, 3 1/2 bar, 4 1 beat. Phrase: 0 off, 1, 2, 4, 8 bars. Voicing: 0 close, 1 open, 2 wide.
// Bass: 0 root, 1 smooth, 2 pedal, 3 off. Rhythm: 0 hold, 1 stabs, 2 pulse, 3 3-3-2, 4 arp.
// Sound: 0 pad, 1 keys, 2 pluck.
// Presets never change the key, scale, material type, capture length, preview, level or output.

#include "AsterizmProcessor.h"
#include "ChainedUpPresets.h"

namespace asterizm_presets {

inline std::vector<cua::FactoryPreset> factory() {
    using namespace AzIds;
    return {
        // ---- Basics
        { "Init", "Basics", {} },
        { "Simple & Clean", "Basics", { { density, 12 }, { colour, 10 }, { flavour, 5 }, { voicing, 0 } } },
        { "Rich & Moving", "Basics", { { density, 70 }, { colour, 55 }, { bass, 1 } } },
        { "Strictly In Key", "Basics", { { colour, 0 }, { density, 40 } } },

        // ---- Tech House
        { "Deep Stabs", "Tech House", { { density, 55 }, { colour, 30 }, { rhythm, 1 }, { sound, 2 }, { voicing, 0 }, { reg, 2 } } },
        { "Minor 9 Pads", "Tech House", { { density, 60 }, { colour, 25 }, { voicing, 1 } } },
        { "Organ Pulse", "Tech House", { { density, 50 }, { colour, 20 }, { rhythm, 2 }, { sound, 1 }, { voicing, 0 } } },
        { "Pedal Groove", "Tech House", { { density, 45 }, { colour, 35 }, { bass, 2 }, { rhythm, 3 }, { sound, 2 } } },
        { "Two-Chord Vamp", "Tech House", { { density, 30 }, { colour, 20 }, { rate, 1 }, { phrase, 2 }, { rhythm, 1 }, { sound, 2 } } },

        // ---- Soul & R&B
        { "Neo Soul Keys", "Soul & R&B", { { flavour, 1 }, { density, 75 }, { colour, 55 }, { sound, 1 }, { bass, 1 } } },
        { "Gospel Turns", "Soul & R&B", { { flavour, 1 }, { density, 90 }, { colour, 75 }, { sound, 1 }, { bass, 1 }, { voicing, 2 } } },
        { "Late Night R&B", "Soul & R&B", { { flavour, 1 }, { density, 60 }, { colour, 40 }, { voicing, 1 }, { reg, -2 } } },

        // ---- Cinematic
        { "Epic Borrowed", "Cinematic", { { flavour, 2 }, { density, 35 }, { colour, 70 }, { voicing, 2 }, { rate, 2 } } },
        { "Mediant Drift", "Cinematic", { { flavour, 2 }, { density, 50 }, { colour, 90 }, { voicing, 2 }, { bass, 1 } } },
        { "Slow Swell", "Cinematic", { { flavour, 2 }, { density, 25 }, { colour, 50 }, { rate, 1 }, { voicing, 2 }, { phrase, 4 } } },

        // ---- Dark
        { "Phrygian Shadow", "Dark", { { flavour, 3 }, { density, 40 }, { colour, 60 }, { voicing, 0 }, { reg, -3 } } },
        { "Warehouse Minor", "Dark", { { flavour, 3 }, { density, 50 }, { colour, 35 }, { rhythm, 1 }, { sound, 2 }, { bass, 2 } } },
        { "Tension Arp", "Dark", { { flavour, 3 }, { density, 65 }, { colour, 55 }, { rhythm, 4 }, { sound, 2 } } },

        // ---- Dreamy
        { "Lydian Haze", "Dreamy", { { flavour, 4 }, { density, 65 }, { colour, 45 }, { voicing, 2 } } },
        { "Floating Add9", "Dreamy", { { flavour, 4 }, { density, 40 }, { colour, 30 }, { voicing, 1 }, { rhythm, 4 }, { sound, 1 } } },
        { "Sunrise", "Dreamy", { { flavour, 4 }, { density, 55 }, { colour, 60 }, { bass, 1 }, { reg, 3 } } },

        // ---- Pop
        { "Pop, Not Generic", "Pop", { { flavour, 5 }, { density, 30 }, { colour, 35 } } },
        { "Anthem Lift", "Pop", { { flavour, 5 }, { density, 40 }, { colour, 55 }, { voicing, 2 }, { bass, 1 } } },
        { "Bedroom Pluck", "Pop", { { flavour, 5 }, { density, 45 }, { colour, 30 }, { rhythm, 3 }, { sound, 2 } } },
    };
}

} // namespace asterizm_presets
