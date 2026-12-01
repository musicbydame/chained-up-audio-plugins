#pragma once
#include "ChainedUpLicense.h"

#include "ChainedUpFrameRate.h"
#include "ChainedUpTheme.h"
#include "Fft.h"
#include "QuazarProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

using QzAPVTS = juce::AudioProcessorValueTreeState;

namespace QzColours {
inline const juce::Colour& added = Cua::purple;          // what QUAZAR adds
inline const juce::Colour& dry = Cua::bass;           // the input, behind
inline const juce::Colour& res = Cua::alt;           // resonance marker (pink, as elsewhere)
} // namespace QzColours

// Caption, dial, value pill.
struct QzKnob : juce::Component {
    QzKnob(const juce::String& caption, QzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    QzAPVTS::SliderAttachment attachment;
};

// A draggable value field ("glide  10 ms").
struct QzField : juce::Component {
    QzField(const juce::String& caption, QzAPVTS& state, const char* id, const juce::String& tip, int captionWidth);
    void resized() override;
    int captionW;
    juce::Slider slider;
    juce::Label label;
    QzAPVTS::SliderAttachment attachment;
};

struct QzToggle : juce::TextButton {
    QzToggle(const juce::String& text, QzAPVTS& state, const char* id, const juce::String& tip);
    QzAPVTS::ButtonAttachment attachment;
};

// A choice parameter as a row of small tabs.
class QzTabs : public juce::Component {
public:
    QzTabs(QzAPVTS& state, const char* id, const juce::StringArray& labels, const juce::String& tip);
    void resized() override;

private:
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ParameterAttachment attachment;
    int selected = 0;
};

// One engine: a card with its on/off pill, optional tabs in the header, and knobs.
class EngineCard : public juce::Component {
public:
    EngineCard(QzAPVTS& state, const char* onId, const juce::String& title, const juce::String& tip);
    void addKnob(std::unique_ptr<QzKnob>);
    void setHeaderTabs(std::unique_ptr<QzTabs>, int width);
    void paint(juce::Graphics&) override;
    void resized() override;
    void refreshEnabled();

private:
    QzAPVTS& apvts;
    const char* onId;
    QzToggle power;
    std::unique_ptr<QzTabs> headerTabs;
    int tabsWidth = 0;
    juce::OwnedArray<QzKnob> knobs;
};

// The spectrum: the input behind, what QUAZAR adds in front, and where each engine is working.
class QzSpectrum : public juce::Component {
public:
    explicit QzSpectrum(QuazarAudioProcessor&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override { fitShownSerial = -1; repaint(); } // dismiss the fit card
    void pull();      // read new audio from the processor and update the curves
    void settle();    // snapshot tool: analyse what's there now, without waiting for frames

private:
    static constexpr int kFftSize = 8192, kBins = kFftSize / 2 + 1;
    juce::Rectangle<float> plot() const;
    float xOf(float hz) const;
    float yOf(float db) const;
    void analyse(bool realTime = true); // false: a fixed step (the snapshot tool calls it per block)
    juce::Path curve(const std::vector<float>& db, bool closed) const;
    void paintFit(juce::Graphics&, juce::Rectangle<float> below);

    QuazarAudioProcessor& proc;
    umbra::Fft fft;
    std::vector<float> ringDry = std::vector<float>(kFftSize), ringAdd = std::vector<float>(kFftSize);
    int ringPos = 0;
    bool fresh = false;
    std::vector<float> window = std::vector<float>(kFftSize), work = std::vector<float>(kFftSize);
    std::vector<float> re = std::vector<float>(kBins), im = std::vector<float>(kBins);
    std::vector<float> dbDry = std::vector<float>(kBins, -120.0f), dbAdd = std::vector<float>(kBins, -120.0f);
    int seenSerial = 0, fitShownSerial = -1;
    double lastAnalyse = 0.0;
    double fitShownAt = 0.0;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { pull(); }) };
};

// ◀ preset ▾ ▶  save   undo redo
class PresetBar : public juce::Component, private juce::Timer {
public:
    explicit PresetBar(QuazarAudioProcessor&);
    void resized() override;
    void paint(juce::Graphics&) override;

private:
    void timerCallback() override { repaint(); }
    void showMenu();
    void step(int delta);
    void save();

    QuazarAudioProcessor& proc;
    juce::TextButton prev { "<" }, next { ">" }, name, saveButton { "save" }, undoButton { "undo" }, redoButton { "redo" };
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

// The whole UI at its design size; the editor scales it uniformly.
class QuazarPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = 1000, kHeight = 640;
    explicit QuazarPanel(QuazarAudioProcessor&);
    ~QuazarPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void settle() { spectrum.settle(); repaint(); }

private:
    void timerCallback() override;
    void caption(juce::Graphics&, const juce::String&, int x, int y) const;

    QuazarAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    PresetBar presets;
    juce::TextButton fitButton;
    QzTabs mode;
    EngineCard sub, root, res, harm;
    QzSpectrum spectrum;
    QzTabs satType;
    QzKnob drive, comp, eqLow, eqMid, eqHigh;
    QzField lowCut, mono, sens, glide;
    juce::ComboBox range, look;
    juce::Label rangeLabel, lookLabel;
    std::unique_ptr<QzAPVTS::ComboBoxAttachment> rangeAttachment, lookAttachment;
    QzToggle bypass, autoGain;
    QzField mix, output;
    int lastUndoCount = 0, quietTicks = 0;
};

class QuazarEditor : public juce::AudioProcessorEditor {
public:
    explicit QuazarEditor(QuazarAudioProcessor&);
    void resized() override;
    void settle() { panel.settle(); }

private:
    QuazarAudioProcessor& proc;
    QuazarPanel panel;
    cua::LicenseOverlay licenseOverlay { "quazar", "QUAZAR" };
    bool constructed = false;
};
