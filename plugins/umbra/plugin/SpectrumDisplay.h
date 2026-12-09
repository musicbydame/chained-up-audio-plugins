#pragma once

#include "ChainedUpRangeBars.h"
#include "ChainedUpSpectrum.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// The main display: input/output spectrum, live resonance gain reduction hanging from the top,
// and the multiband range: drag the low / high cut bars (resonance on, edge switched on).
class SpectrumDisplay : public juce::Component, private juce::Timer {
public:
    explicit SpectrumDisplay(UmbraAudioProcessor&);
    ~SpectrumDisplay() override;

    // Deepest current resonance cut, in dB (<= 0), from the smoothed display data.
    float maxCutDb() const;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    void tick();
    void paintStatic(juce::Graphics&, bool resOn) const;
    void timerCallback() override; // fallback when vblank callbacks are not arriving
    bool resonanceOn() const;

    juce::Rectangle<float> plot() const;
    float xForFreq(double f) const;
    double freqForX(float x) const;
    float yForSpecDb(double db) const;
    float yForGr(double db) const;

    UmbraAudioProcessor& proc;
    cua::spec::RangeBars range;

    static constexpr int P = umbra::AnalysisFrame::kPoints;
    float specIn[P], specOut[P], gr[P];
    bool haveFrame = false;
    cua::spec::RedrawGate gate;

    juce::Point<float> mousePos { -1, -1 };
    bool mouseInside = false;
    double lastTick = 0.0;

    juce::Image staticLayer;
    cua::spec::ChangeCache glowCache; // images the spectrum glow reuses every frame
    float staticScale = 0.0f;
    bool staticResOn = false;
    int staticGen = -1; // theme generation the static layer was drawn with
    cua::AdaptiveRate rate;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};
