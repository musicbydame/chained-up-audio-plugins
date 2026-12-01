#pragma once
#include "ChainedUpLicense.h"

#include "ChainedUpFrameRate.h"
#include "ChainedUpPresets.h"
#include "LookAndFeel.h"
#include "StarburztDisplay.h"
#include "StarburztProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace sbui {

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
    explicit Toggle(const juce::String& text);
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

// Side-by-side tabs bound to a choice parameter (cut | boost).
struct Segmented : juce::Component {
    Segmented(APVTS& state, const char* id, const juce::StringArray& labels);
    void resized() override;
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ParameterAttachment attachment;
};

} // namespace sbui

class StarburztPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = 1200, kHeight = 800;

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
    juce::TooltipWindow tooltips { this, 600 };
    StarburztDisplay display;
    cua::PresetBar presetBar;

    // sidebar
    sbui::Segmented mode;
    sbui::Knob depth { "depth" }, sensitivity { "sensitivity" }, sharpness { "sharpness" }, decay { "decay" }, tilt { "decay lf/hf" };

    // top bar
    juce::Label latency;
    sbui::Choice window { "window", { "short window", "medium window", "long window" } };
    sbui::Toggle hires { "hi-res" };

    // bottom bar
    sbui::Toggle bypass { "bypass" }, delta { "delta" };
    sbui::Field mix { "mix" }, trim { "trim" };

    // band + stereo card
    juce::TextButton bandButtons[StarburztProcessor::kBands];
    sbui::Toggle bandOn { "on" }, listen { "listen" };
    sbui::Choice bandType { "type", { "Bell", "Low Shelf", "High Shelf", "Tilt" } };
    sbui::Choice bandSlope { "slope", { "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct" } };
    sbui::Knob bandFreq { "freq" }, bandGain { "weight" }, bandQ { "width" };
    sbui::Choice stereo { "stereo", { "L/R", "M/S" } };
    sbui::Knob link { "link" }, balA { "mid" }, balB { "side" };

    int selectedBand = 2;
    juce::Rectangle<int> displayCard, bandCard, latencyPill, peakChip, divider, stereoCaption;

    float peakShown = 0.0f, peakDrawn = 1e9f;
    bool lastBoost = false;
    int lastUndoCount = 0, quietTicks = 0;
    double lastTickMs = 0.0;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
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
