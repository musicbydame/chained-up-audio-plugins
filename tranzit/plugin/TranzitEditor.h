#pragma once

#include "TranzitLookAndFeel.h"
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

// The graph: bass and kick levels per band, the threshold, the focus range and the live cut.
class TranzitGraph : public juce::Component {
public:
    explicit TranzitGraph(TranzitAudioProcessor&);
    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hover = None; repaint(); }
    void tick(); // pull the latest levels and cuts from the engine and repaint

private:
    enum Target { None, FocusLo, FocusHi, Threshold };
    juce::Rectangle<float> plot() const;
    float xOf(double hz) const;
    double hzAt(float x) const;
    float yLevel(double db) const;  // spectra and threshold: -60..0 dBFS
    float yCut(double db) const;    // cut curve: 0..-24 dB hanging from the top
    double levelAt(float y) const;
    float handleY() const;
    Target hit(juce::Point<float>) const;
    juce::RangedAudioParameter* paramFor(Target) const;

    TranzitAudioProcessor& proc;
    juce::RangedAudioParameter* thrParam;
    juce::RangedAudioParameter* rangeParam;
    juce::RangedAudioParameter* loParam;
    juce::RangedAudioParameter* hiParam;
    float kick[tranzit::Ducker::kBands] {}, bass[tranzit::Ducker::kBands] {}, cut[tranzit::Ducker::kBands] {};
    bool kickPresent = false;
    Target hover = None, drag = None;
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
    void refresh() { graph.tick(); repaint(); }

private:
    void timerCallback() override { repaint(268, 16, 168, 28); } // sidechain status pill
    TranzitAudioProcessor& proc;
    TranzitLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    TzKnob depth, threshold, range, precision, attack, hold, release;
    TranzitGraph graph;
    TzToggle bypass, delta, listen;
    TzField mix, output;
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
