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

// Fade the previous frame over the live editor so controls remain interactive during a change.
class FinishFade : public juce::ImageComponent, private juce::Timer {
public:
    FinishFade() { setInterceptsMouseClicks(false, false); setAccessible(false); }
    void capture(juce::Component& ed) {
        if (!ed.isShowing() || ed.getPeer() == nullptr || ed.getLocalBounds().isEmpty()) return;
        const float scale = juce::jlimit(1.0f, 2.0f, (float) ed.getPeer()->getPlatformScaleFactor());
        auto frame = ed.createComponentSnapshot(ed.getLocalBounds(), true, scale);
        setImage(frame, juce::RectanglePlacement::stretchToFit);
        setBounds(ed.getLocalBounds());
        setAlpha(1.0f);
        ed.addAndMakeVisible(this);
        toFront(false);
        started = juce::Time::getMillisecondCounterHiRes();
        startTimerHz(60);
    }
private:
    void timerCallback() override {
        const float t = juce::jlimit(0.0f, 1.0f, (float) (juce::Time::getMillisecondCounterHiRes() - started) / 220.0f);
        setAlpha(1.0f - t * t * (3.0f - 2.0f * t));
        if (t >= 1.0f) {
            stopTimer();
            setVisible(false);
            setImage({});
        }
    }
    double started = 0;
};

// Re-blends when the editor lands in a host window, resizes, or the finish changes; deletes itself
// with the editor. Polls briefly because AU hosts attach the view to its window after creating it.
struct HostTitleBarSync : juce::ComponentListener, Cua::FinishListener, juce::Timer {
    HostTitleBarSync(juce::Component& c, int w) : ed(c), designW(w) { ed.addComponentListener(this); Cua::addListener(this); }
    void blend() { tries = 0; if (!blendHostTitleBar(ed, designW)) startTimer(100); }
    void timerCallback() override { if (blendHostTitleBar(ed, designW) || ++tries > 50) stopTimer(); }
    void componentParentHierarchyChanged(juce::Component&) override { blend(); }
    void componentMovedOrResized(juce::Component&, bool, bool wasResized) override { if (wasResized) blend(); }
    void finishChanging() override { fade.capture(ed); }
    void finishChanged() override { Cua::refreshTree(ed); blend(); }
    void componentBeingDeleted(juce::Component&) override { Cua::removeListener(this); delete this; }
    juce::Component& ed;
    const int designW;
    int tries = 0;
    FinishFade fade;
    juce::SharedResourcePointer<HubFinishWatcher> watcher;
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
