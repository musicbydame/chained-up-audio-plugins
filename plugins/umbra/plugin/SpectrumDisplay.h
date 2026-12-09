#pragma once
// UMBRA V6 optical stage: a port of drawStage() and friends in design-system/prototype/umbra.html
// (Adaptive contour), plus the deck's passband graph and LOW / HIGH readouts, which share its range.

#include "ChainedUpSpectrum.h"
#include "ChainedUpV6.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

class SpectrumDisplay : public juce::Component, private juce::Timer {
public:
    explicit SpectrumDisplay(UmbraAudioProcessor&);
    ~SpectrumDisplay() override;

    // the deck's GR meter reads these (the prototype's D.grShown / D.grHold), frozen with the display
    float grShown() const { return grShownDb; }
    float grHeld() const { return grHoldDb; }
    bool holdOn() const { return holdEnabled; }
    bool frozen() const { return isFrozen; }
    void toggleHold();
    void toggleFreeze();
    std::function<void(float dt)> onFrame; // the editor's meters step on the same frame

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;

    static constexpr int P = umbra::AnalysisFrame::kPoints;

private:
    void tick();
    void timerCallback() override;
    void paintStatic(juce::Graphics&) const;
    void strokeGlowPasses(juce::Graphics&, const float* ys, float width);
    void paintMarker(juce::Graphics&);
    void paintHover(juce::Graphics&, bool res);
    int handleNear(float x) const;
    bool res() const;
    float sampleAt(const float* arr, float x) const;

    UmbraAudioProcessor& proc;
    cua::v6::Seg util; // HOLD / FREEZE
    cua::v6::Binding lo, hi;

    // display model (D in the prototype)
    float specIn[P], specOut[P], gr[P], hold[P], holdT[P];
    float smIn[P], smOut[P], smGr[P], smHold[P];
    float yIn[P], yOut[P], yGr[P], yHold[P], act[P];
    bool have = false, holdEnabled = false, isFrozen = false;
    float grShownDb = 0, grHoldDb = 0, grHoldT = 0;
    struct { int idx = -1; float x = 0, a = 0; } marker;
    struct { bool on = false; float x = 0, y = 0; } hover;
    int dragHandle = -1;
    double lastTick = 0;

    cua::spec::RedrawGate gate;
    cua::AdaptiveRate rate;
    juce::Image staticLayer;
    float staticScale = 0;
    cua::v6::PocketGlow pocket;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

// The deck's range graph (.pb): focusWeight across 20 Hz - 20 kHz, drag either edge.


namespace umbra_ui {
juce::String noteOf(double f);
}
