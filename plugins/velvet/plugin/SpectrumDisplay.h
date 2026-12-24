#pragma once
// Velvet V6 optical stage: a port of drawStage() and friends in design-system/prototype/velvet.html
// (Adaptive contour), plus the deck's passband graph and LOW / HIGH readouts, which share its range.

#include "ChainedUpRangeBars.h"
#include "ChainedUpShapingSpectrum.h"
#include "ChainedUpV6.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

class SpectrumDisplay : public juce::Component, private juce::Timer {
public:
    explicit SpectrumDisplay(VelvetAudioProcessor&);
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

    static constexpr int P = velvet::AnalysisFrame::kPoints;

private:
    void tick();
    void timerCallback() override;
    void paintStatic(juce::Graphics&) const;
    void paintMarker(juce::Graphics&);
    void paintHover(juce::Graphics&, bool res);
    bool res() const;

    VelvetAudioProcessor& proc;
    cua::v6::Seg util; // HOLD / FREEZE
    cua::spec::RangeBars range;

    // display model (D in the prototype)
    float specIn[P], specOut[P], gr[P], hold[P], holdT[P];
    float smHold[P], yHold[P];
    bool have = false, holdEnabled = false, isFrozen = false;
    float grShownDb = 0, grHoldDb = 0, grHoldT = 0;
    struct { int idx = -1; float x = 0, a = 0; } marker;
    struct { bool on = false; float x = 0, y = 0; } hover;
    double lastTick = 0;

    cua::spec::RedrawGate gate;
    cua::AdaptiveRate rate;
    juce::Image staticLayer;
    float staticScale = 0;
    cua::spec::ShapingSpectrum spectrum;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

namespace velvet_ui {
juce::String noteOf(double f);
}
