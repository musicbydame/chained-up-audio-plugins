#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ChainedUpTheme.h"

namespace cua {

// Paints the host's plug-in window title bar (macOS) with the editor's own top edge and hides the
// title text, so the close/minimise buttons sit on the plug-in instead of a grey strip.
#if JUCE_MAC
void blendHostTitleBar(juce::Component& editor);
#else
inline void blendHostTitleBar(juce::Component&) {}
#endif

// Re-blends when the editor lands in a host window, resizes, or the finish changes; deletes itself with the editor.
struct HostTitleBarSync : juce::ComponentListener, Cua::FinishListener {
    explicit HostTitleBarSync(juce::Component& c) : ed(c) { ed.addComponentListener(this); Cua::addListener(this); }
    void componentParentHierarchyChanged(juce::Component&) override { blendHostTitleBar(ed); }
    void componentMovedOrResized(juce::Component&, bool, bool wasResized) override { if (wasResized) blendHostTitleBar(ed); }
    void finishChanged() override { blendHostTitleBar(ed); }
    void componentBeingDeleted(juce::Component&) override { Cua::removeListener(this); delete this; }
    juce::Component& ed;
};

// Every Chained Up editor scales freely but keeps its design proportions: drag the corner (or let
// the host resize it) to any size and the whole UI scales uniformly, never stretched or cropped.
inline void lockAspect(juce::AudioProcessorEditor& ed, int designW, int designH, int minW) {
    const double aspect = (double) designW / (double) designH;
    ed.setResizable(true, true);
    ed.setResizeLimits(minW, juce::roundToInt(minW / aspect), 5120, juce::roundToInt(5120 / aspect));
    if (auto* c = ed.getConstrainer()) c->setFixedAspectRatio(aspect);
    new HostTitleBarSync(ed); // every editor calls lockAspect once, so this is the shared hook
}

// A saved width (older versions let the window take any shape) back at the design proportions.
inline int heightFor(int width, int designW, int designH) { return juce::roundToInt(width * (double) designH / (double) designW); }

} // namespace cua
