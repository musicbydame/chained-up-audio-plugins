#pragma once
// STARBURZT in Studio V6 (design-system/prototype/umbra.html): shared header, deck and footer parts,
// its own display and controls.

#include "ChainedUpLicense.h"
#include "ChainedUpTheme.h"
#include "ChainedUpV6.h"
#include "StarburztDisplay.h"
#include "StarburztProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

class StarburztPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = cua::v6::kW, kHeight = cua::v6::kH;

    explicit StarburztPanel(StarburztProcessor&);
    ~StarburztPanel() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

private:
    void tick();
    void timerCallback() override;

    StarburztProcessor& proc;
    juce::TooltipWindow tooltips { this, 600 };
    cua::v6::Header header;
    cua::v6::Footer footer;
    StarburztDisplay display;

    // header right
    cua::v6::LatencyLabel latency;
    cua::v6::Seg window { { "SHORT", "MEDIUM", "LONG" }, {} };
    cua::v6::Button hires { "HI-RES", {} };

    // deck left: the transient amount, its direction and the stereo mode
    cua::v6::Knob depth { "DEPTH", 76, true };
    cua::v6::Seg mode { { "CUT", "BOOST" }, { 11.5f, 10, 30 } };
    cua::v6::Seg stereo { { "L/R", "M/S" }, { 11.5f, 10, 30 } };
    // deck middle: transient shape, then the stereo amounts
    cua::v6::Knob sensitivity { "SENS", 64 }, sharpness { "SHARP", 64 }, decay { "DECAY", 64 }, tilt { "LF/HF", 64 };
    cua::v6::Knob link { "LINK", 64 }, balA { "MID", 64 }, balB { "SIDE", 64 };
    // deck right: the multiband range
    cua::v6::Button loCutOn { "LOW CUT", { 11, 9, 26, 6, true } }, hiCutOn { "HIGH CUT", { 11, 9, 26, 6, true } };
    cua::v6::PassbandGraph passband;
    cua::v6::RangeReadout loRead, hiRead;

    // footer
    cua::v6::Button bypass { "BYPASS", { 10.5f, 10, 24 } }, delta { "DELTA", { 10.5f, 10, 24 } };
    cua::v6::FooterBar mix { "MIX", false }, trim { "TRIM", true };
    cua::v6::Leds leds;

    float peakShown = 0.0f, peakDrawn = -1.0f;
    bool lastBoost = false;
    double lastTickMs = 0.0;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

class StarburztEditor : public juce::AudioProcessorEditor {
public:
    explicit StarburztEditor(StarburztProcessor&);
    void resized() override;

private:
    StarburztProcessor& proc;
    StarburztPanel panel;
    cua::LicenseOverlay licenseOverlay { "starburzt", "STARBURZT" };
    bool constructed = false;
};
