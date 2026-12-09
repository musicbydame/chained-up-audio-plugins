#pragma once

#include "ChainedUpRangeBars.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpV6.h"
#include "StarburztProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

// The activity lane: the last few seconds of input level with what was cut / boosted, newest at
// the right. Its own opaque component so it can redraw at 30 fps, independently of the spectrum
// above it: it scrolls slowly, and at 60 fps it would only double the cost.
class StarburztLane : public juce::Component {
public:
    explicit StarburztLane(StarburztProcessor&);
    void push(const starburzt::Frame&); // the display hands over each analysis frame
    void paint(juce::Graphics&) override;

private:
    void tick();
    StarburztProcessor& proc;
    static constexpr int kLane = 600; // ~3.6 s, one entry per ~6 ms analysis interval
    float laneGain[kLane] {}, laneLevel[kLane] {};
    int laneHead = 0, lastHistEnd = -1;
    cua::spec::RedrawGate gate;
    cua::AdaptiveRate rate;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

// The main display:
//   top     input spectrum, the live cut (hanging from the top) or boost (rising under it) per
//           frequency, and the multiband range: drag the low / high cut bars (when switched on)
//   bottom  the activity lane: the last few seconds of input level with what was cut / boosted
class StarburztDisplay : public juce::Component, private juce::Timer {
public:
    explicit StarburztDisplay(StarburztProcessor&);
    ~StarburztDisplay() override;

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

private:
    void tick();
    void timerCallback() override;
    void paintStatic(juce::Graphics&) const;
    bool boostMode() const;

    juce::Rectangle<float> plot() const;
    juce::Rectangle<float> lane() const;
    float xForFreq(double f) const;
    double freqForX(float x) const;
    float yForSpecDb(double db) const;
    float hForChange(double db) const; // height of a cut / boost of db in the plot

    StarburztProcessor& proc;
    cua::spec::RangeBars range;

    static constexpr int P = starburzt::Frame::kPoints;
    float specIn[P], change[P];
    bool haveFrame = false;
    cua::spec::RedrawGate gate;

    StarburztLane activity;
    juce::Rectangle<int> spectrumArea() const; // everything above the lane: what the spectrum repaints

    juce::Point<float> mousePos { -1, -1 };
    bool mouseInside = false;
    double lastTick = 0.0;

    juce::Image staticLayer;
    cua::v6::PocketGlow pocket;
    float staticScale = 0.0f;
    cua::AdaptiveRate rate;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};
