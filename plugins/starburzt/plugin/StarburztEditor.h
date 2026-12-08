#pragma once
#include "ChainedUpLicense.h"

#include "ChainedUpPresets.h"
#include "ChainedUpWidgets.h"
#include "LookAndFeel.h"
#include "StarburztDisplay.h"
#include "StarburztProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sbui {
using Knob = cua::ui::Knob;
using Toggle = cua::ui::Toggle;
using Choice = cua::ui::Choice;
using Field = cua::ui::Field;
using Segmented = cua::ui::Segmented;
} // namespace sbui

class StarburztPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = Cua::studio::kW, kHeight = Cua::studio::kH;

    explicit StarburztPanel(StarburztProcessor&);
    ~StarburztPanel() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void tick();
    void timerCallback() override;
    void selectBand(int b);

    StarburztProcessor& proc;
    UmbraLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    cua::ChromeCache chrome;
    juce::TooltipWindow tooltips { this, 600 };
    StarburztDisplay display;
    cua::PresetBar presetBar;

    // transients module
    sbui::Segmented mode;
    sbui::Knob depth { "depth", true }, sensitivity { "sens" }, sharpness { "sharp" }, decay { "decay" }, tilt { "lf / hf" };

    // header
    juce::String latencyText;
    sbui::Choice window { "window", { "short window", "medium window", "long window" } };
    sbui::Toggle hires { "hi-res" };

    // footer
    sbui::Toggle bypass { "bypass" }, delta { "delta" };
    sbui::Field mix { "mix" }, trim { "trim" };
    cua::OutputLeds leds;

    // band + stereo card
    juce::TextButton bandButtons[StarburztProcessor::kBands];
    sbui::Toggle bandOn { "on" }, listen { "listen" };
    sbui::Choice bandType { "type", { "Bell", "Low Shelf", "High Shelf", "Tilt" } };
    sbui::Choice bandSlope { "slope", { "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct" } };
    sbui::Knob bandFreq { "freq" }, bandGain { "weight" }, bandQ { "width" };
    sbui::Choice stereo { "stereo", { "L/R", "M/S" } };
    sbui::Knob link { "link" }, balA { "mid" }, balB { "side" };

    int selectedBand = 2;
    juce::Rectangle<int> aperture, latencyArea, peakMeter;

    float peakShown = 0.0f, peakDrawn = 1e9f;
    bool lastBoost = false;
    int lastUndoCount = 0, quietTicks = 0;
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
