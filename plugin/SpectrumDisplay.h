#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// The main display: input/output spectrum, live resonance gain reduction hanging from the top,
// the EQ curve with draggable band nodes, and the two focus handles.
//
//   drag node          frequency / gain          double-click empty   add a band
//   wheel over node    Q                         double-click node    remove band
//   right-click node   type / dynamic menu       drag focus handles   focus range
class SpectrumDisplay : public juce::Component, private juce::Timer {
public:
    explicit SpectrumDisplay(QuellAudioProcessor&);
    ~SpectrumDisplay() override;

    std::function<void(int)> onBandSelected;
    void setSelectedBand(int b) { selected = b; repaint(); }
    // Deepest current resonance cut, in dB (<= 0), from the smoothed display data.
    float maxCutDb() const;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    void timerCallback() override;

    juce::Rectangle<float> plot() const;
    float xForFreq(double f) const;
    double freqForX(float x) const;
    float yForEqDb(double db) const;
    double eqDbForY(float y) const;
    float yForSpecDb(double db) const;
    float yForGr(double db) const;

    juce::Point<float> nodePosition(int b) const;
    int hitBand(juce::Point<float>) const;
    int hitFocus(juce::Point<float>) const;
    double eqCurveDb(double f, bool includeDynamic) const;

    juce::RangedAudioParameter* param(int band, const char* name) const;
    juce::RangedAudioParameter* param(const char* id) const;
    void setParam(juce::RangedAudioParameter*, float value);
    void showBandMenu(int b);

    QuellAudioProcessor& proc;
    quell::BandParams bands[quell::DynamicEq::kNumBands];
    float dyn[quell::DynamicEq::kNumBands] {};

    static constexpr int P = quell::AnalysisFrame::kPoints;
    float specIn[P], specOut[P], gr[P];
    bool haveFrame = false;

    int selected = 0, hover = -1, dragBand = -1, dragFocus = -1;
    juce::Point<float> mousePos { -1, -1 };
    bool mouseInside = false;
    std::vector<juce::RangedAudioParameter*> gestureParams;
};
