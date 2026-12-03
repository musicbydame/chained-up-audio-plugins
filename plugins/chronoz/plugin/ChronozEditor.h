#pragma once

#include "ChainedUpLicense.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "ChronozProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

using CzAPVTS = juce::AudioProcessorValueTreeState;

struct CzKnob : juce::Component {
    CzKnob(const juce::String& caption, CzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    CzAPVTS::SliderAttachment attachment;
};

struct CzField : juce::Component {
    CzField(const juce::String& caption, CzAPVTS& state, const char* id, const juce::String& tip, int captionWidth);
    void resized() override;
    int captionW;
    juce::Slider slider;
    juce::Label label;
    CzAPVTS::SliderAttachment attachment;
};

struct CzToggle : juce::TextButton {
    CzToggle(const juce::String& text, CzAPVTS& state, const char* id, const juce::String& tip);
    CzAPVTS::ButtonAttachment attachment;
};

class CzTabs : public juce::Component {
public:
    CzTabs(CzAPVTS& state, const char* id, const juce::StringArray& labels, const juce::String& tip);
    void resized() override;
private:
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ParameterAttachment attachment;
};

struct CzCombo : juce::Component {
    CzCombo(CzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override { box.setBounds(getLocalBounds()); }
    juce::ComboBox box;
    CzAPVTS::ComboBoxAttachment attachment;
};

class CzCard : public juce::Component {
public:
    explicit CzCard(const juce::String& title);
    void setHeader(juce::Component* c, int width) { header = c; headerW = width; addAndMakeVisible(c); }
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    juce::String title;
    juce::Component* header = nullptr;
    int headerW = 0;
};

// Drag handle: drag straight onto an Ableton Live audio track to drop the warped bar-aligned WAV.
class CzDragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit CzDragHandle(ChronozAudioProcessor& p) : proc(p) {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
    void paint(juce::Graphics&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; repaint(); }
private:
    ChronozAudioProcessor& proc;
    bool dragging = false;
};

// Interactive beat-locked waveform display with bar/beat grid, draggable warp markers, playhead, and page overview.
class WarpView : public juce::Component, public juce::TooltipClient {
public:
    explicit WarpView(ChronozAudioProcessor&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hoveredMarker = -1; repaint(); }
    juce::String getTooltip() override;

    void setDragHover(bool h) { dropHover = h; repaint(); }
    void tick();
    std::function<void()> onEmptyClick;

private:
    juce::Rectangle<float> headerArea() const;
    juce::Rectangle<float> rulerArea() const;
    juce::Rectangle<float> waveArea() const;
    juce::Rectangle<float> overviewArea() const;

    double totalBeats() const;
    double viewStartBeat() const;
    double viewBeats() const;
    float xForBeat(double beat) const;
    double beatForX(float x) const;
    int hitTestMarker(juce::Point<float> pt) const;

    ChronozAudioProcessor& proc;
    int page = 0;
    int hoveredMarker = -1;
    int draggingMarker = -1;
    double dragBeatPreview = 0.0;
    bool dropHover = false;
    int lastSerial = -1;
    double lastPlayBeat = -2.0;
    juce::VBlankAttachment vblank { this, [this] { tick(); } };
};

class ChronozPanel : public juce::Component,
                     public juce::DragAndDropContainer,
                     public juce::FileDragAndDropTarget,
                     private juce::ChangeListener,
                     private juce::Timer,
                     private Cua::FinishListener {
public:
    static constexpr int kWidth = 1040, kHeight = 640, kSide = 250;
    explicit ChronozPanel(ChronozAudioProcessor&);
    ~ChronozPanel() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { view.setDragHover(true); }
    void fileDragExit(const juce::StringArray&) override { view.setDragHover(false); }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override { repaint(); }
    void timerCallback() override;
    void finishChanged() override { Cua::refreshTree(*this); }
    void openFileChooser();
    void saveWavDialog();

    ChronozAudioProcessor& proc;
    ChainedUpLookAndFeel laf;
    cua::FinishPicker finishPicker;
    cua::PresetBar presets;

    // Top bar transport
    juce::TextButton playBtn { "PLAY" };
    CzToggle clickBtn;
    CzToggle loopBtn;

    // Sidebar: TEMPO card
    CzCard tempoCard { "TEMPO" };
    CzToggle dawSyncBtn;
    CzField targetBpmField;
    CzCombo bpmModeCombo;
    CzField sourceBpmField;
    CzTabs bpmMultTabs;
    juce::Label tempoReadout;

    // Sidebar: WARP card
    CzCard warpCard { "WARP" };
    CzCombo engineCombo;
    juce::Label gridLabel;
    CzCombo gridSnapCombo;
    CzKnob tightenKnob;
    CzKnob transientsKnob;
    CzKnob swingKnob;
    CzKnob phaseKnob;

    // Main display
    WarpView view;

    // Bottom cards
    CzCard nudgeCard { "PHASE" };
    juce::TextButton nudgeBack16 { "-1/16" }, nudgeFwd16 { "+1/16" };
    juce::TextButton nudgeBackBeat { "-1 BEAT" }, nudgeFwdBeat { "+1 BEAT" };
    juce::TextButton resetMarkersBtn { "RESET MARKERS" };

    CzCard pitchCard { "PITCH / FORMANT" };
    CzToggle pitchEnableBtn;
    CzToggle formantLockBtn;
    CzKnob pitchKnob;
    CzKnob formantKnob;

    CzCard exportCard { "VOCAL" };
    juce::TextButton loadBtn { "LOAD..." };
    juce::TextButton saveBtn { "SAVE .WAV" };
    CzDragHandle dragHandle;

    // Bottom bar
    CzToggle bypassBtn;
    juce::Label statusLabel;
    CzField clickLevelField;
    CzField outputField;

    juce::TooltipWindow tooltips { this, 500 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String transientNote;
    double transientNoteAt = 0.0;
    int lastUndoCount = 0;
    int quietTicks = 0;
};

class ChronozEditor : public juce::AudioProcessorEditor {
public:
    explicit ChronozEditor(ChronozAudioProcessor&);
    ~ChronozEditor() override = default;
    void resized() override;
private:
    ChronozAudioProcessor& proc;
    ChronozPanel panel;
    cua::LicenseOverlay licenseOverlay;
    bool constructed = false;
};
