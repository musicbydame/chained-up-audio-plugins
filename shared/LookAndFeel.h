#pragma once

#include "ChainedUpTheme.h"

// Velvet draws with the shared Chained Up Audio theme. These names map Velvet's drawing code onto
// the shared palette (references, so they follow the finish the user picks).
namespace Palette {
inline const juce::Colour& face    = Cua::bg;
inline const juce::Colour& panel   = Cua::bg;
inline const juce::Colour& raised  = Cua::well;
inline const juce::Colour& line    = Cua::line;
inline const juce::Colour& border  = Cua::line;
inline const juce::Colour& divider = Cua::line;
inline const juce::Colour& track   = Cua::track;
inline const juce::Colour& grid    = Cua::grid;
inline const juce::Colour& gridMaj = Cua::gridMaj;
inline const juce::Colour& ink     = Cua::ink;
inline const juce::Colour& curve   = Cua::ink;  // EQ curve
inline const juce::Colour& dim     = Cua::dim;
inline const juce::Colour& faint   = Cua::faint;
inline const juce::Colour& blue    = Cua::purple;   // spectrum, focus handles
inline const juce::Colour& coral   = Cua::shade;    // resonance cut
inline const juce::Colour& orange  = Cua::purpleLo;
inline const juce::Colour& amber   = Cua::purpleHi;

// One colour per EQ band, picked to sit with the purple theme and stay distinct from each other.
inline juce::Colour band(int i) {
    if ((i & 7) == 0) return Cua::purple; // band 1 wears the finish's accent
    static const juce::uint32 c[] = { 0xffa288e3, 0xff8da7ff, 0xff4fd1c5, 0xff68d391,
                                      0xffe8b968, 0xfff08a6a, 0xfff062a8, 0xffc7b3f2 };
    return juce::Colour(c[i & 7]);
}

// Light -> deep purple ramp for the resonance controls (t = 0..1).
inline juce::Colour resonance(float t) { return Cua::purpleHi.interpolatedWith(Cua::purpleLo, juce::jlimit(0.0f, 1.0f, t)); }
} // namespace Palette

using VelvetLookAndFeel = ChainedUpLookAndFeel;
