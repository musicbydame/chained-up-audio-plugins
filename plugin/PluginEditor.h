#pragma once

#include "ChainedUpFrameRate.h"
#include "ChainedUpLicense.h"
#include "ChainedUpPresets.h"
#include "LookAndFeel.h"
#include "PluginProcessor.h"
#include "SpectrumDisplay.h"

#include <juce_audio_processors/juce_audio_processors.h>

using APVTS = juce::AudioProcessorValueTreeState;

// Caption on top, dial, value pill underneath.
struct Knob : juce::Component {
    explicit Knob(const juce::String& name);
    void attach(APVTS& state, const juce::String& id);
    void setAccent(juce::Colour c);
    void resized() override;

    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

struct Toggle : juce::TextButton {
    explicit Toggle(const juce::String& text, bool pill = false);
    void attach(APVTS& state, const juce::String& id);
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

struct Choice : juce::Component {
    Choice(const juce::String& name, const juce::StringArray& items);
    void attach(APVTS& state, const juce::String& id);
    void resized() override;

    juce::ComboBox box;
    juce::Label label;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

// A value field you drag sideways ("mix 100 %").
struct Field : juce::Component {
    explicit Field(const juce::String& name);
    void attach(APVTS& state, const juce::String& id);
    void resized() override;

    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// The whole UI. It has a design size; the editor scales it uniformly by the tighter axis and the
// layout absorbs the spare room on the other axis (the graph takes it).
class UmbraPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = 1200, kHeight = 800;

    explicit UmbraPanel(UmbraAudioProcessor&);
    ~UmbraPanel() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void tick(); // once per screen refresh (vblank), so the meters run at the display rate
    void timerCallback() override; // fallback when vblank callbacks are not arriving
    void selectBand(int b);

    UmbraAudioProcessor& proc;
    UmbraLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    SpectrumDisplay display;
    cua::PresetBar presetBar;

    // sidebar: resonance section
    Toggle resOn { "on" };
    Choice mode { "mode", { "Soft", "Hard" } };
    Choice stereo { "stereo", { "L/R", "M/S", "Mid", "Side" } };
    Knob depth { "depth" }, sharpness { "sharpness" }, selectivity { "selectivity" }, link { "link" },
         attack { "attack" }, release { "release" };

    // top bar
    juce::Label latency;
    Choice quality { "quality", { "Low-latency", "Standard", "High" } };
    Toggle sidechain { "sidechain" };

    // bottom bar
    Toggle bypass { "bypass" }, delta { "delta" };
    Field mix { "mix" }, output { "out" };

    // band strip
    juce::TextButton bandButtons[umbra::DynamicEq::kNumBands];
    Toggle bandOn { "on" }, bandDyn { "dynamic" }, bandAutoRel { "auto release" };
    Choice bandType { "type", { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" } };
    Choice bandSlope { "slope", { "12 dB/oct", "24 dB/oct", "48 dB/oct" } };
    Knob bandFreq { "freq" }, bandGain { "gain" }, bandQ { "q" }, bandThr { "threshold" }, bandRange { "range" },
         bandAtt { "attack" }, bandRel { "release" };

    int selectedBand = 0;
    juce::Rectangle<int> displayCard, bandCard, latencyPill, qualityCaption, cutChip, liveCell, dynDivider;

    // live readouts (smoothed in tick)
    float cutShown = 0.0f, liveGainShown = 0.0f, cutDrawn = 1.0f, liveDrawn = 1e9f;
    double lastTickMs = 0.0;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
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
