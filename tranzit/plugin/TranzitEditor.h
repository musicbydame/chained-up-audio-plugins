#pragma once

#include "ChainedUpTheme.h"
#include "TranzitProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

using TzAPVTS = juce::AudioProcessorValueTreeState;

// Caption, dial, value pill.
struct TzKnob : juce::Component {
    TzKnob(const juce::String& caption, TzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    TzAPVTS::SliderAttachment attachment;
};

// A draggable value field ("mix 100 %").
struct TzField : juce::Component {
    TzField(const juce::String& caption, TzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    TzAPVTS::SliderAttachment attachment;
};

struct TzToggle : juce::TextButton {
    TzToggle(const juce::String& text, TzAPVTS& state, const char* id, const juce::String& tip);
    TzAPVTS::ButtonAttachment attachment;
};

// The waveform view: time runs left to right, one bar (or the chosen length) wide, locked to
// the host's beat while it plays. Three lanes: how deep the cut is, the kick's waveform, and the
// bass waveform before ducking (light) with the ducked bass (purple) on top.
class TranzitScope : public juce::Component {
public:
    explicit TranzitScope(TranzitAudioProcessor&);
    void paint(juce::Graphics&) override;
    void tick(); // pull new columns from the engine and repaint
    void setBeats(double beatsInWindow);

private:
    static constexpr int kBins = 2048;
    struct Bin { float inMin = 0, inMax = 0, outMin = 0, outMax = 0, kickMin = 0, kickMax = 0, cut = 0; bool set = false; };

    juce::Rectangle<float> plot() const;
    void add(const tranzit::ScopeFrame&);

    TranzitAudioProcessor& proc;
    std::vector<Bin> bins = std::vector<Bin>(kBins);
    std::vector<tranzit::ScopeFrame> scratch = std::vector<tranzit::ScopeFrame>(tranzit::Ducker::kScopeCapacity);
    int lastBin = -1;
    double beats = 4.0;
    float bpm = 120.0f;
    float kickScale = 0.0f, bassScale = 0.0f; // lane zoom, eased so it doesn't jump (0 = not set yet)
    juce::VBlankAttachment vblank { this, [this](double) { tick(); } };
};

// The whole UI at its design size; the editor scales it uniformly.
class TranzitPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = 1000, kHeight = 600;
    explicit TranzitPanel(TranzitAudioProcessor&);
    ~TranzitPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh() { scope.tick(); repaint(); }

private:
    void timerCallback() override { repaint(268, 16, 168, 28); } // sidechain status pill
    TranzitAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    TzKnob depth, threshold, range, precision, attack, hold, release;
    TranzitScope scope;
    TzToggle bypass, delta, listen;
    TzField focusLo, focusHi, mix, output;
    juce::ComboBox view;
    juce::Label viewLabel;
    juce::ComboBox lookahead;
    juce::Label lookaheadLabel;
    std::unique_ptr<TzAPVTS::ComboBoxAttachment> lookaheadAttachment;
};

class TranzitEditor : public juce::AudioProcessorEditor {
public:
    explicit TranzitEditor(TranzitAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); } // for the snapshot tool

private:
    TranzitPanel panel;
};
