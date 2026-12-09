#pragma once
// UMBRA V6: design-system/prototype/umbra.html, plus the resonance on/off toggle (owner's request).

#include "ChainedUpLicense.h"
#include "ChainedUpV6.h"
#include "PluginProcessor.h"
#include "SpectrumDisplay.h"

#include <juce_audio_processors/juce_audio_processors.h>

class UmbraPanel : public juce::Component {
public:
    static constexpr int kWidth = cua::v6::kW, kHeight = cua::v6::kH;

    explicit UmbraPanel(UmbraAudioProcessor&);
    ~UmbraPanel() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    void frame(float dt);
    void paintGrMeter(juce::Graphics&) const;

    UmbraAudioProcessor& proc;
    juce::TooltipWindow tooltips { this, 600 };
    cua::v6::Header header;
    cua::v6::Footer footer;
    SpectrumDisplay display;

    // header right
    cua::v6::LatencyLabel latency;
    cua::v6::Seg quality { { "LOW", "STD", "HIGH" }, {} };
    cua::v6::Button sidechain { "SIDECHAIN", {} };

    // deck left
    cua::v6::Knob depth { "DEPTH", 76, true };
    cua::v6::Seg mode { { "SOFT", "HARD" }, { 11.5f, 10, 30 } };
    cua::v6::Seg stereo { { "L/R", "M/S" }, { 11.5f, 10, 30 } };
    // deck middle
    cua::v6::Button resOn { "RESONANCE", { 11, 9, 26, 6, true } };
    cua::v6::Knob sharpness { "SHARP", 64 }, selectivity { "SELECT", 64 }, link { "LINK", 64 }, attack { "ATTACK", 64 }, release { "RELEASE", 64 };
    // deck right
    cua::v6::Button loCutOn { "LOW CUT", { 11, 9, 26, 6, true } }, hiCutOn { "HIGH CUT", { 11, 9, 26, 6, true } };
    cua::v6::Seg skirt { { "12", "24" }, { 10.5f, 8, 26, true } };
    cua::v6::PassbandGraph passband;
    cua::v6::RangeReadout loRead, hiRead;

    // footer
    cua::v6::Button bypass { "BYPASS", { 10.5f, 10, 24 } }, delta { "DELTA", { 10.5f, 10, 24 } };
    cua::v6::FooterBar mix { "MIX", false }, output { "OUT", true };
    cua::v6::Leds leds;

    float grFill = -1, grHoldPos = -1, grCeil = -1; // drawn GR meter state
    juce::String grText;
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
