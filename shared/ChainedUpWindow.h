#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ChainedUpTheme.h"

namespace cua {

// macOS: paints the host's plug-in window title bar as the top of the chassis (atmosphere and top
// rim continued upward, title text hidden), so the close/minimise buttons sit on the plug-in.
// False until the editor is inside a titled window.
#if JUCE_MAC
bool blendHostTitleBar(juce::Component& editor, int designW, int designH);
#else
inline bool blendHostTitleBar(juce::Component&, int, int) { return true; }
#endif

// Re-blends when the editor lands in a host window, resizes, or the finish changes; deletes itself
// with the editor. Polls briefly because AU hosts attach the view to its window after creating it.
struct HostTitleBarSync : juce::ComponentListener, Cua::FinishListener, juce::Timer {
    HostTitleBarSync(juce::Component& c, int w, int h) : ed(c), designW(w), designH(h) { ed.addComponentListener(this); Cua::addListener(this); }
    void blend() { tries = 0; if (!blendHostTitleBar(ed, designW, designH)) startTimer(100); }
    void timerCallback() override { if (blendHostTitleBar(ed, designW, designH) || ++tries > 50) stopTimer(); }
    void componentParentHierarchyChanged(juce::Component&) override { blend(); }
    void componentMovedOrResized(juce::Component&, bool, bool wasResized) override { if (wasResized) blend(); }
    void finishChanged() override { blend(); }
    void componentBeingDeleted(juce::Component&) override { Cua::removeListener(this); delete this; }
    juce::Component& ed;
    const int designW, designH;
    int tries = 0;
};

// Every Chained Up editor scales freely but keeps its design proportions: drag the corner (or let
// the host resize it) to any size and the whole UI scales uniformly, never stretched or cropped.
inline void lockAspect(juce::AudioProcessorEditor& ed, int designW, int designH, int minW) {
    const double aspect = (double) designW / (double) designH;
    ed.setResizable(true, true);
    ed.setResizeLimits(minW, juce::roundToInt(minW / aspect), 5120, juce::roundToInt(5120 / aspect));
    if (auto* c = ed.getConstrainer()) c->setFixedAspectRatio(aspect);
    new HostTitleBarSync(ed, designW, designH); // every editor calls lockAspect once, so this is the shared hook
}

// A saved width (older versions let the window take any shape) back at the design proportions.
inline int heightFor(int width, int designW, int designH) { return juce::roundToInt(width * (double) designH / (double) designW); }

} // namespace cua
