#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ChainedUpTheme.h"

namespace cua {

// macOS: paints the host's plug-in window title bar as the top of the panel (v6::titleStrip,
// title text hidden), so the close/minimise buttons sit on the plug-in.
// False until the editor is inside a titled window.
#if JUCE_MAC
bool blendHostTitleBar(juce::Component& editor, int designW);
#else
inline bool blendHostTitleBar(juce::Component&, int) { return true; }
#endif

// macOS: offers the plug-in window's space bar to onSpace before the host sees it. onSpace returns
// true to keep the key from the host. Typing in a text field is left alone.
// shortcut: a host that docks editors inside its main window loses space there too; check the mouse position if one turns up
class SpaceKey {
public:
    SpaceKey(juce::Component& editor, std::function<bool(bool isRepeat)> onSpace);
    ~SpaceKey();

private:
    void* monitor = nullptr;
    bool held = false;
    JUCE_DECLARE_NON_COPYABLE(SpaceKey)
};
#if ! JUCE_MAC
inline SpaceKey::SpaceKey(juce::Component&, std::function<bool(bool)>) {}
inline SpaceKey::~SpaceKey() {}
#endif

// Re-blends when the editor lands in a host window, or resizes; deletes itself
// with the editor. Polls briefly because AU hosts attach the view to its window after creating it.
struct HostTitleBarSync : juce::ComponentListener, juce::Timer {
    HostTitleBarSync(juce::Component& c, int w) : ed(c), designW(w) { ed.addComponentListener(this); }
    void blend() { tries = 0; if (!blendHostTitleBar(ed, designW)) startTimer(100); }
    void timerCallback() override { if (blendHostTitleBar(ed, designW) || ++tries > 50) stopTimer(); }
    void componentParentHierarchyChanged(juce::Component&) override { blend(); }
    void componentMovedOrResized(juce::Component&, bool, bool wasResized) override { if (wasResized) blend(); }
    void componentBeingDeleted(juce::Component&) override { delete this; }
    juce::Component& ed;
    const int designW;
    int tries = 0;
};

// Every Chained Up editor scales freely but keeps its design proportions: drag the corner (or let
// the host resize it) to any size and the whole UI scales uniformly, never stretched or cropped.
inline void lockAspect(juce::AudioProcessorEditor& ed, int designW, int designH, int minW) {
    const double aspect = (double) designW / (double) designH;
    ed.setResizable(true, true);
    ed.setResizeLimits(minW, juce::roundToInt(minW / aspect), 5120, juce::roundToInt(5120 / aspect));
    if (auto* c = ed.getConstrainer()) c->setFixedAspectRatio(aspect);
    new HostTitleBarSync(ed, designW); // every editor calls lockAspect once, so this is the shared hook
}

// A saved width (older versions let the window take any shape) back at the design proportions.
inline int heightFor(int width, int designW, int designH) { return juce::roundToInt(width * (double) designH / (double) designW); }

// Fractional transforms are expensive on dense panels. Open near-native
// windows at exact design scale. Explicit resizes and saved widths still win.
inline juce::Rectangle<int> defaultEditorSize(int designW, int designH, int minW) {
    auto area = juce::Rectangle<int>(0, 0, 1600, 1000);
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (!d->userBounds.isEmpty()) area = d->userBounds.toNearestInt();
    int w = juce::jmin(juce::roundToInt(juce::roundToInt(area.getHeight() * 0.93) * (double) designW / designH),
                       juce::roundToInt(area.getWidth() * 0.94));
    if (w <= designW * 1.1 && designW <= area.getWidth() && designH <= area.getHeight()) w = designW;
    w = juce::jmax(minW, w);
    return { w, heightFor(w, designW, designH) };
}

} // namespace cua
