#pragma once

#include "ChainedUpFrameRate.h"
#include "ChainedUpSpectrum.h"
#include "StarburztProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// The main display:
//   top     input spectrum, the live cut (hanging from the top) or boost (rising under it) per
//           frequency, and the sensitivity curve with its five draggable nodes
//   bottom  the activity lane: the last few seconds of input level with what was cut / boosted
//
//   drag node        frequency / weight          double-click node   band on / off
//   wheel over node  width (slope on the cuts)   right-click node    type menu
//   alt + drag       band listen while dragging
class StarburztDisplay : public juce::Component, private juce::Timer {
public:
    explicit StarburztDisplay(StarburztProcessor&);
    ~StarburztDisplay() override;

    std::function<void(int)> onBandSelected;
    void setSelectedBand(int b) { selected = b; repaint(); }
    // Largest current change in dB (signed: < 0 cut, > 0 boost), smoothed as drawn.
    float peakChangeDb() const;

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
    void timerCallback() override;
    void paintStatic(juce::Graphics&) const;
    void updateCurve();
    bool boostMode() const;
    float maxDepth() const;

    juce::Rectangle<float> plot() const;
    juce::Rectangle<float> lane() const;
    float xForFreq(double f) const;
    double freqForX(float x) const;
    float yForCurveDb(double db) const;
    double curveDbForY(float y) const;
    float yForSpecDb(double db) const;
    float hForChange(double db) const; // height of a cut / boost of db in the plot

    juce::Point<float> nodePosition(int b) const;
    int hitBand(juce::Point<float>) const;

    juce::RangedAudioParameter* param(int band, const char* name) const;
    void setParam(juce::RangedAudioParameter*, float value);
    void setListen(int band); // -1 = off
    void showBandMenu(int b);

    StarburztProcessor& proc;
    starburzt::Curve curve;

    static constexpr int P = starburzt::Frame::kPoints;
    float specIn[P], change[P];
    bool haveFrame = false;
    cua::spec::PeakHold peak;

    // activity lane history (one entry per ~6 ms analysis interval)
    static constexpr int kLane = 600; // ~3.6 s
    float laneGain[kLane] {}, laneLevel[kLane] {};
    int laneHead = 0, lastHistEnd = -1;

    int selected = 2, hover = -1, dragBand = -1, listenWhileDrag = -1;
    juce::Point<float> mousePos { -1, -1 };
    bool mouseInside = false;
    double lastTick = 0.0;

    static constexpr int kCurvePts = 384;
    float curveHz[kCurvePts] {}, curveSum[kCurvePts] {}, curveSel[kCurvePts] {};
    starburzt::Curve curveKey;
    int curveKeySel = -1;
    double curveKeyFs = 0.0;
    bool curveValid = false;

    juce::Image staticLayer;
    float staticScale = 0.0f;
    int staticGen = -1;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
    std::vector<juce::RangedAudioParameter*> gestureParams;
};
