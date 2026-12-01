#pragma once

#include "ChainedUpFrameRate.h"
#include "ChainedUpSpectrum.h"
#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// The main display: input/output spectrum, live resonance gain reduction hanging from the top,
// the EQ curve with draggable band nodes, and the two focus handles.
//
//   drag node          frequency / gain          double-click empty   add a band
//   wheel over node    Q                         double-click node    turn band off
//   right-click node   type / dynamic menu       drag focus handles   focus range (resonance on)
class SpectrumDisplay : public juce::Component, private juce::Timer {
public:
    explicit SpectrumDisplay(UmbraAudioProcessor&);
    ~SpectrumDisplay() override;

    std::function<void(int)> onBandSelected;
    void setSelectedBand(int b) { selected = b; repaint(); }
    // Deepest current resonance cut, in dB (<= 0), from the smoothed display data.
    float maxCutDb() const;
    // The dynamic gain of a band as drawn (smoothed), so readouts move with the display.
    float shownDynamicGainDb(int b) const { return dyn[b & 7]; }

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
    void tick();
    void paintStatic(juce::Graphics&, bool resOn) const;
    void updateCurves();
    void timerCallback() override; // fallback when vblank callbacks are not arriving
    bool resonanceOn() const;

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

    UmbraAudioProcessor& proc;
    umbra::BandParams bands[umbra::DynamicEq::kNumBands];
    float dyn[umbra::DynamicEq::kNumBands] {};

    static constexpr int P = umbra::AnalysisFrame::kPoints;
    float specIn[P], specOut[P], gr[P];
    bool haveFrame = false;
    cua::spec::PeakHold peak; // of the main trace (output with resonance on, else input)

    int selected = 0, hover = -1, dragBand = -1, dragFocus = -1;
    juce::Point<float> mousePos { -1, -1 };
    bool mouseInside = false;
    double lastTick = 0.0;
    // EQ curves, cached per band and recomputed only when that band (or its live gain) changes
    static constexpr int kCurvePts = 384;
    float curveHz[kCurvePts] {};
    float bandLive[umbra::DynamicEq::kNumBands][kCurvePts] {}, bandStatic[umbra::DynamicEq::kNumBands][kCurvePts] {};
    float liveSum[kCurvePts] {}, staticSum[kCurvePts] {};
    struct CurveKey { bool valid = false; umbra::BandType type {}; umbra::CutSlope slope {}; float freq = 0, q = 0, gain = 0, dyn = 0; double fs = 0; };
    CurveKey liveKey[umbra::DynamicEq::kNumBands], staticKey[umbra::DynamicEq::kNumBands];

    juce::Image staticLayer, sweepStrip; // sweepStrip: 1 px tall, stretched
    float staticScale = 0.0f;
    bool staticResOn = false;
    int staticGen = -1; // theme generation the static layer was drawn with
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
    std::vector<juce::RangedAudioParameter*> gestureParams;
};
