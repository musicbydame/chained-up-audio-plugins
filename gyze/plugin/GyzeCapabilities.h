#pragma once
// Compile-time target capability descriptors for the 3 GYZE plugin builds:
//  1. Gyze       (Main Instrument: VST3, AU aumu, Standalone) — GYZE_IS_FX=0, GYZE_IS_AU_MIDIFX=0
//  2. GyzeFxVst3 (Ableton/DAW Live MIDI FX: VST3 synth+dummy stereo out) — GYZE_IS_FX=1, GYZE_IS_AU_MIDIFX=0
//  3. GyzeFxAu   (Logic Pro Live MIDI FX: AU aumi, zero audio buses)     — GYZE_IS_FX=1, GYZE_IS_AU_MIDIFX=1

#ifndef GYZE_IS_FX
#define GYZE_IS_FX 0
#endif

#ifndef GYZE_IS_AU_MIDIFX
#define GYZE_IS_AU_MIDIFX 0
#endif

namespace gyze {

struct BuildCaps {
    bool isFxBuild;       // True for GyzeFxVst3 & GyzeFxAu (host-transport locked live MIDI FX)
    bool isAuMidiFx;      // True only for GyzeFxAu (kAudioUnitType_MIDIProcessor, zero audio buses)
    bool hasAudioPreview; // True for Main GYZE (internal synth + drum reference preview)
    bool hasAudioOutBus;  // True for Main GYZE and GyzeFxVst3 (dummy silent stereo bus for Ableton)
    bool wantsSpacebar;   // True for Main GYZE only; FX builds never steal DAW transport Spacebar
};

inline constexpr BuildCaps kCaps {
    /* isFxBuild       */ (GYZE_IS_FX != 0),
    /* isAuMidiFx      */ (GYZE_IS_AU_MIDIFX != 0),
    /* hasAudioPreview */ (GYZE_IS_FX == 0),
    /* hasAudioOutBus  */ (GYZE_IS_AU_MIDIFX == 0),
    /* wantsSpacebar   */ (GYZE_IS_FX == 0),
};

} // namespace gyze
