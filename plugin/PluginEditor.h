#pragma once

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

class QuellAudioProcessorEditor : public juce::AudioProcessorEditor, private juce::Timer {
public:
    explicit QuellAudioProcessorEditor(QuellAudioProcessor&);
    ~QuellAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void selectBand(int b);
    void paintCard(juce::Graphics&, juce::Rectangle<int> r, juce::Colour tint) const;

    QuellAudioProcessor& proc;
    QuellLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };

    SpectrumDisplay display;

    // header
    Toggle bypass { "BYPASS" };
    Choice quality { "QUALITY", { "Low-latency", "Standard", "High" } };
    juce::Label latency;

    // resonance section
    Toggle resOn { "ON", true };
    Knob depth { "DEPTH" }, sharpness { "SHARPNESS" }, selectivity { "SELECTIVITY" }, attack { "ATTACK" },
         release { "RELEASE" }, mix { "MIX" }, output { "OUTPUT" }, link { "LINK" };
    Choice mode { "MODE", { "Soft", "Hard" } };
    Choice stereo { "STEREO", { "L/R", "M/S", "Mid", "Side" } };
    Toggle sidechain { "SIDECHAIN" }, delta { "DELTA" };

    // band section
    juce::TextButton bandButtons[quell::DynamicEq::kNumBands];
    Toggle bandOn { "ON" }, bandDyn { "DYNAMIC" };
    Choice bandType { "TYPE", { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" } };
    Choice bandSlope { "SLOPE", { "12 dB/oct", "24 dB/oct", "48 dB/oct" } };
    Knob bandFreq { "FREQ" }, bandGain { "GAIN" }, bandQ { "Q" }, bandThr { "THRESHOLD" }, bandRange { "RANGE" },
         bandAtt { "ATTACK" }, bandRel { "RELEASE" };

    int selectedBand = 0;
    juce::Rectangle<int> displayCard, resPanel, bandPanel;
    juce::Rectangle<int> latencyChip, qualityCaption, cutChip, liveCell, dynHeader, resDivider, bandDivider;

    // live readouts (smoothed in the timer)
    float cutShown = 0.0f, liveGainShown = 0.0f;
};
