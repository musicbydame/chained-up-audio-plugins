#pragma once

#include "ChainedUpLicense.h"
#include "ChainedUpWidgets.h"
#include "ChainedUpPresets.h"
#include "LookAndFeel.h"
#include "PluginProcessor.h"
#include "SpectrumDisplay.h"

#include <juce_audio_processors/juce_audio_processors.h>

using APVTS = juce::AudioProcessorValueTreeState;

using Knob = cua::ui::Knob;
using Toggle = cua::ui::Toggle;
using Choice = cua::ui::Choice;
using Field = cua::ui::Field;

// The whole UI. It has a design size; the editor scales it uniformly by the tighter axis and the
// layout absorbs the spare room on the other axis (the graph takes it).
class UmbraPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = Cua::studio::kW, kHeight = Cua::studio::kH;

    explicit UmbraPanel(UmbraAudioProcessor&);
    ~UmbraPanel() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void tick(); // once per screen refresh (vblank), so the meters run at the display rate
    void timerCallback() override; // fallback when vblank callbacks are not arriving

    UmbraAudioProcessor& proc;
    UmbraLookAndFeel lnf;
    cua::ChromeCache chrome;
    juce::TooltipWindow tooltips { this, 600 };
    SpectrumDisplay display;
    cua::PresetBar presetBar;

    // resonance module
    Toggle resOn { "on", true };
    Choice mode { "mode", { "Soft", "Hard" } };
    Choice stereo { "stereo", { "L/R", "M/S", "Mid", "Side" } };
    Knob depth { "depth", true }, sharpness { "sharp" }, selectivity { "select" }, link { "link" },
         attack { "attack" }, release { "release" };

    // header
    juce::String latencyText;
    Choice quality { "quality", { "Low-latency", "Standard", "High" } };
    Toggle sidechain { "sidechain" };

    // footer
    Toggle bypass { "bypass" }, delta { "delta" };
    Field mix { "mix" }, output { "out" };
    cua::OutputLeds leds;

    // multiband module: each range edge is a switch and a frequency
    Toggle loCutOn { "low cut" }, hiCutOn { "high cut" };
    Knob loCut { "low freq" }, hiCut { "high freq" };

    juce::Rectangle<int> aperture, cutMeter, latencyArea;

    // live readout (smoothed in tick)
    float cutShown = 0.0f, cutDrawn = 1.0f;
    double lastTickMs = 0.0;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

class UmbraAudioProcessorEditor : public juce::AudioProcessorEditor {
public:
    explicit UmbraAudioProcessorEditor(UmbraAudioProcessor&);
    void resized() override;

private:
    UmbraAudioProcessor& proc;
    UmbraPanel panel;
    cua::LicenseOverlay licenseOverlay { "umbra", "UMBRA" };
    bool constructed = false;
};
