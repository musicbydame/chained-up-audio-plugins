#pragma once
// Compile-time target capability descriptors for the 3 SEIZMIC plugin builds:
//  1. Seizmic       (Main Instrument: VST3, AU aumu) — SEIZMIC_IS_FX=0, SEIZMIC_IS_AU_MIDIFX=0
//  2. SeizmicFxVst3 (Ableton/DAW Live MIDI FX: VST3 synth+dummy stereo out) — SEIZMIC_IS_FX=1, SEIZMIC_IS_AU_MIDIFX=0
//  3. SeizmicFxAu   (Logic Pro Live MIDI FX: AU aumi, zero audio buses)     — SEIZMIC_IS_FX=1, SEIZMIC_IS_AU_MIDIFX=1

#ifndef SEIZMIC_IS_FX
#define SEIZMIC_IS_FX 0
#endif

#ifndef SEIZMIC_IS_AU_MIDIFX
#define SEIZMIC_IS_AU_MIDIFX 0
#endif

namespace seizmic {

struct BuildCaps {
    bool isFxBuild;       // True for SeizmicFxVst3 & SeizmicFxAu (host-transport locked live MIDI FX)
    bool isAuMidiFx;      // True only for SeizmicFxAu (kAudioUnitType_MIDIProcessor, zero audio buses)
    bool hasAudioPreview; // True for Main SEIZMIC (internal synth + drum reference preview)
    bool hasAudioOutBus;  // True for Main SEIZMIC and SeizmicFxVst3 (dummy silent stereo bus for Ableton)
    bool wantsSpacebar;   // True for Main SEIZMIC only; FX builds never steal DAW transport Spacebar
};

inline constexpr BuildCaps kCaps {
    /* isFxBuild       */ (SEIZMIC_IS_FX != 0),
    /* isAuMidiFx      */ (SEIZMIC_IS_AU_MIDIFX != 0),
    /* hasAudioPreview */ (SEIZMIC_IS_FX == 0),
    /* hasAudioOutBus  */ (SEIZMIC_IS_AU_MIDIFX == 0),
    /* wantsSpacebar   */ (SEIZMIC_IS_FX == 0),
};

} // namespace seizmic
