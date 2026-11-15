#pragma once

#include "ChainedUpTheme.h"

// UMBRA draws with the shared Chained Up Audio theme. These names map UMBRA's drawing code onto
// the shared palette: white surfaces, lavender wells, purple accents and a dark-purple cut.
namespace Palette {
inline const juce::Colour face    = Cua::bg;
inline const juce::Colour panel   = Cua::bg;
inline const juce::Colour raised  = Cua::well;
inline const juce::Colour line    = Cua::line;
inline const juce::Colour border  = Cua::line;
inline const juce::Colour divider { 0xffefeafb };
inline const juce::Colour track   = Cua::track;
inline const juce::Colour grid    = Cua::grid;
inline const juce::Colour gridMaj = Cua::gridMaj;
inline const juce::Colour ink     = Cua::ink;
inline const juce::Colour curve   { 0xff221944 }; // EQ curve
inline const juce::Colour dim     = Cua::dim;
inline const juce::Colour faint   = Cua::faint;
inline const juce::Colour blue    = Cua::purple;   // spectrum, focus handles
inline const juce::Colour coral   = Cua::shade;    // resonance cut
inline const juce::Colour orange  = Cua::purpleLo;
inline const juce::Colour amber   = Cua::purpleHi;

// One colour per EQ band, picked to sit with the purple theme and stay distinct from each other.
inline juce::Colour band(int i) {
    static const juce::uint32 c[] = { 0xff7c3aed, 0xff3b82f6, 0xff0ea5a4, 0xff22a06b,
                                      0xffd99a0b, 0xffec6a3d, 0xffe0457b, 0xffb055f5 };
    return juce::Colour(c[i & 7]);
}

// Light -> deep purple ramp for the resonance controls (t = 0..1).
inline juce::Colour resonance(float t) { return Cua::purpleHi.interpolatedWith(Cua::purpleLo, juce::jlimit(0.0f, 1.0f, t)); }
} // namespace Palette

using UmbraLookAndFeel = ChainedUpLookAndFeel;
