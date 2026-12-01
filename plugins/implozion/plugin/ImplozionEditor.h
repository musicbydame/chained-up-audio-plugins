#pragma once
#include "ChainedUpLicense.h"

#include "ChainedUpFrameRate.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "ImplozionProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

using IzAPVTS = juce::AudioProcessorValueTreeState;

namespace IzColours {
inline const juce::Colour& hit = Cua::refTone; // the hit / sample: the finish's complement
} // namespace IzColours

struct IzKnob : juce::Component {
    IzKnob(const juce::String& caption, IzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    IzAPVTS::SliderAttachment attachment;
};

struct IzField : juce::Component {
    IzField(const juce::String& caption, IzAPVTS& state, const char* id, const juce::String& tip, int captionWidth);
    void resized() override;
    int captionW;
    juce::Slider slider;
    juce::Label label;
    IzAPVTS::SliderAttachment attachment;
};

struct IzToggle : juce::TextButton {
    IzToggle(const juce::String& text, IzAPVTS& state, const char* id, const juce::String& tip);
    IzAPVTS::ButtonAttachment attachment;
};

class IzTabs : public juce::Component {
public:
    IzTabs(IzAPVTS& state, const char* id, const juce::StringArray& labels, const juce::String& tip);
    void resized() override;
private:
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ParameterAttachment attachment;
};

struct IzCombo : juce::Component {
    IzCombo(IzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override { box.setBounds(getLocalBounds()); }
    juce::ComboBox box;
    IzAPVTS::ComboBoxAttachment attachment;
};

// A white card with a title, an optional control in its header, and knobs in rows.
class IzCard : public juce::Component {
public:
    IzCard(const juce::String& title, int knobsPerRow);
    void addKnob(std::unique_ptr<IzKnob>);
    IzKnob* knob(int i) { return knobs[i]; }
    void setHeader(juce::Component* c, int width) { header = c; headerW = width; addAndMakeVisible(c); }
    void paint(juce::Graphics&) override;
    void resized() override;
protected:
    juce::String title;
    int perRow;
    juce::Component* header = nullptr;
    int headerW = 0;
    juce::OwnedArray<IzKnob> knobs;
};

// Drag this into the DAW to get the riser as a WAV.
class DragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit DragHandle(ImplozionAudioProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void paint(juce::Graphics&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; repaint(); }
    std::function<bool()> withHit;
private:
    ImplozionAudioProcessor& proc;
    bool dragging = false;
};

// The riser (purple, swelling) leading into the hit (pink), on a beat grid, with a play head.
class RiserView : public juce::Component {
public:
    explicit RiserView(ImplozionAudioProcessor&);
    void paint(juce::Graphics&) override;
    void tick();
    void setDragHover(bool h) { hover = h; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    std::function<void()> onEmptyClick;

private:
    juce::Rectangle<float> content() const; // the whole display area
    juce::Rectangle<float> plot() const;    // the waveform (top half)
    juce::Rectangle<float> spectrumLane() const; // the riser's spectrum (bottom half)
    void paintSpectrum(juce::Graphics&, const std::vector<float>& db, const std::vector<uint8_t>& cells, int serial);
    ImplozionAudioProcessor& proc;
    juce::Image spectroImage;
    int spectroSerial = -1, spectroGen = -1;
    bool spectroSample = false;
    int liveSerial = -1, sampleSerial = -1;
    implozion::Engine::Shown shownLive;
    float lastProgress = -2.0f, lastHitProgress = -2.0f, lastInput = -200.0f;
    int lastRisers = -1;
    bool hover = false;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
};

class ImplozionPanel : public juce::Component,
                       public juce::DragAndDropContainer,
                       public juce::FileDragAndDropTarget,
                       private juce::ChangeListener,
                       private juce::Timer {
public:
    static constexpr int kWidth = 1000, kHeight = 640;
    explicit ImplozionPanel(ImplozionAudioProcessor&);
    ~ImplozionPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh() { view.tick(); timerCallback(); repaint(); }

    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { view.setDragHover(true); }
    void fileDragExit(const juce::StringArray&) override { view.setDragHover(false); }
    void filesDropped(const juce::StringArray&, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override { timerCallback(); repaint(); }
    void browse();
    void caption(juce::Graphics&, const juce::String&, int x, int y) const;

    ImplozionAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    cua::PresetBar presets;
    IzToggle liveListen;
    IzCard space, riser, trigger, sample, fxCard, tremCard;
    IzCombo spaceBox, lengthBox, maxLen, fxBox, tremRate;
    IzTabs triggerTabs, tremShape;
    RiserView view;
    juce::TextButton load { "load..." }, play { "play" }, save { "save .wav" }, withHit { "with hit" };
    DragHandle drag;
    juce::Label status, rateLabel;
    IzToggle bypass, hits;
    IzField level, output;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String note;
    double noteAt = 0.0;
    int lastUndoCount = 0, quietTicks = 0;
};

class ImplozionEditor : public juce::AudioProcessorEditor {
public:
    explicit ImplozionEditor(ImplozionAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); }
private:
    ImplozionAudioProcessor& proc;
    ImplozionPanel panel;
    cua::LicenseOverlay licenseOverlay { "implozion", "IMPLOZION" };
    bool constructed = false;
};
