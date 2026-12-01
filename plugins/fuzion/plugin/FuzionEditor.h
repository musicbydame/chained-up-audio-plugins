#pragma once
#include "ChainedUpLicense.h"

#include "ChainedUpFrameRate.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "FuzionProcessor.h"
#include "ChainedUpAnalyzer.h"

#include <juce_audio_processors/juce_audio_processors.h>

using FzAPVTS = juce::AudioProcessorValueTreeState;

namespace FzColours {
inline const juce::Colour& sub = Cua::alt;    // the sub (pink, as in TRANZIT)
inline const juce::Colour& subPale = Cua::altPale;
inline const juce::Colour& top = Cua::purple;     // the mid/top
inline const juce::Colour& topPale = Cua::bass;
} // namespace FzColours

// Caption, dial, value pill.
struct FzKnob : juce::Component {
    FzKnob(const juce::String& caption, FzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    FzAPVTS::SliderAttachment attachment;
};

// A draggable value field ("crossover  110 Hz").
struct FzField : juce::Component {
    FzField(const juce::String& caption, FzAPVTS& state, const char* id, const juce::String& tip, int captionWidth);
    void resized() override;
    int captionW;
    juce::Slider slider;
    juce::Label label;
    FzAPVTS::SliderAttachment attachment;
};

struct FzToggle : juce::TextButton {
    FzToggle(const juce::String& text, FzAPVTS& state, const char* id, const juce::String& tip);
    FzAPVTS::ButtonAttachment attachment;
};

// A choice parameter as a row of small tabs.
class FzTabs : public juce::Component {
public:
    FzTabs(FzAPVTS& state, const char* id, const juce::StringArray& labels, const juce::String& tip);
    void resized() override;

private:
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ParameterAttachment attachment;
    int selected = 0;
};

// A white card with a title, an optional control in its header, and knobs in rows.
class FzCard : public juce::Component {
public:
    FzCard(const juce::String& title, int knobsPerRow);
    void addKnob(std::unique_ptr<FzKnob>);
    void setHeader(juce::Component* c, int width) { header = c; headerW = width; addAndMakeVisible(c); }
    void paint(juce::Graphics&) override;
    void resized() override;
    juce::Rectangle<int> knobArea() const { return getLocalBounds().withTrimmedTop(36).reduced(10, 0).withTrimmedBottom(4); }
    void setKnobArea(juce::Rectangle<int> r) { customArea = r; }

protected:
    juce::String title;
    int perRow;
    juce::Component* header = nullptr;
    int headerW = 0;
    juce::OwnedArray<FzKnob> knobs;
    juce::Rectangle<int> customArea;
};

// ALIGN: the rotation knob, and a meter of how the layers line up at the crossover.
class AlignCard : public FzCard {
public:
    explicit AlignCard(FuzionAudioProcessor&);
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh(double now = 0.0); // 0: jump to the current value (snapshot tool)

private:
    FuzionAudioProcessor& proc;
    juce::TextButton autoButton { "auto" };
    float shownPhase = 0.0f, drawnPhase = -9.0f;
    bool drawnOn = false, msgWasShown = false;
    double lastRefresh = 0.0;
    juce::String message;
    double messageAt = 0.0;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double t) { refresh(t); }) };
};

// The display: the sub (pink) and the top (purple) as waveforms, newest on the right, with the
// input ghosted behind; underneath, the gain each band gets; top right, the cohesion meter.
class FzScope : public juce::Component {
public:
    explicit FzScope(FuzionAudioProcessor&);
    void paint(juce::Graphics&) override;
    void tick(double now = 0.0); // 0: jump to the current values (snapshot tool)

private:
    static constexpr int kCap = 1 << 14;
    juce::Rectangle<float> plot() const;
    void paintWaves(juce::Graphics&, juce::Rectangle<float> lane);
    void paintGains(juce::Graphics&, juce::Rectangle<float> lane);
    void paintCohesion(juce::Graphics&, juce::Rectangle<float> box);
    void paintSpectrum(juce::Graphics&, juce::Rectangle<float> lane);
    void updateSpectrum(float dt);
    int framesShown() const;

    FuzionAudioProcessor& proc;
    std::vector<fuzion::ScopeFrame> ring = std::vector<fuzion::ScopeFrame>(kCap); // the engine's frames pop straight in here
    int head = 0, filled = 0;
    float scale = 0.0f; // eased vertical zoom
    float cohIn = -1.0f, cohOut = -1.0f;
    double lastTick = 0.0;
    // crossover spectrum: sub, top and the summed output, analysed from the engine's band tap
    static constexpr int kSpecPts = cua::RingSpectrum::kPoints, kSpecRows = 96;
    cua::RingSpectrum analyzer;
    cua::SpectroImage spectro { kSpecPts, kSpecRows };
    float tSub[kSpecPts] {}, tTop[kSpecPts] {}, tOut[kSpecPts] {}, sSub[kSpecPts] {}, sTop[kSpecPts] {}, sOut[kSpecPts] {};
    long long specPos = -1;
    bool specReady = false;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double t) { tick(t); }) };
};

// The whole UI at its design size; the editor scales it uniformly.
class FuzionPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = 1000, kHeight = 640;
    explicit FuzionPanel(FuzionAudioProcessor&);
    ~FuzionPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh() { scope.tick(); align.refresh(); repaint(); }

private:
    void timerCallback() override;

    FuzionAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    cua::PresetBar presets;
    FzTabs mode;
    FzCard compress, link, follow;
    FzToggle autoRel;
    FzField xover;
    AlignCard align;
    FzCard bind, stereo;
    FzToggle monoSub;
    FzScope scope;
    FzToggle bypass, autoGain;
    FzTabs listen;
    FzField mix, output;
    int lastUndoCount = 0, quietTicks = 0, shownWarning = -1;
};

class FuzionEditor : public juce::AudioProcessorEditor {
public:
    explicit FuzionEditor(FuzionAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); } // for the snapshot tool

private:
    FuzionAudioProcessor& proc;
    FuzionPanel panel;
    cua::LicenseOverlay licenseOverlay { "fuzion", "FUZION" };
    bool constructed = false;
};
