#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace cua {

// Every Chained Up editor scales freely but keeps its design proportions: drag the corner (or let
// the host resize it) to any size and the whole UI scales uniformly, never stretched or cropped.
inline void lockAspect(juce::AudioProcessorEditor& ed, int designW, int designH, int minW) {
    const double aspect = (double) designW / (double) designH;
    ed.setResizable(true, true);
    ed.setResizeLimits(minW, juce::roundToInt(minW / aspect), 5120, juce::roundToInt(5120 / aspect));
    if (auto* c = ed.getConstrainer()) c->setFixedAspectRatio(aspect);
}

// A saved width (older versions let the window take any shape) back at the design proportions.
inline int heightFor(int width, int designW, int designH) { return juce::roundToInt(width * (double) designH / (double) designW); }

} // namespace cua
