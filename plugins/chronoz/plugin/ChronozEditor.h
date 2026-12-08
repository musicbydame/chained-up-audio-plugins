#pragma once

#include "ChainedUpLicense.h"
#include "ChainedUpMeter.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "ChainedUpWidgets.h"
#include "ChronozProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Drag pad: drag straight onto a DAW audio track to drop the warped bar-aligned WAV.
class CzDragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit CzDragHandle(ChronozAudioProcessor& p) : proc(p) {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hovered = false; repaint(); }
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; repaint(); }
private:
    ChronozAudioProcessor& proc;
    bool hovered = false;
    bool dragging = false;
};

// Interactive beat-locked waveform display with HUD pills, bar/beat grid, draggable warp markers,
// onset P-center indicators, playhead, and page overview.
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

    void setDragHover(bool h) { if (dropHover != h) { dropHover = h; repaint(); } }
    void setStatusNote(const juce::String& note) { if (statusNote != note) { statusNote = note; repaint(); } }
    void tick();
    std::function<void()> onEmptyClick;

private:
    juce::Rectangle<float> hudArea() const;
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
    bool lastBusy = false;
    int lastSerial = -1;
    double lastPlayBeat = -2.0;
    juce::String statusNote;
    cua::VBlank60 vblank { this, [this] { tick(); } };
};

class ChronozPanel : public juce::Component,
                     public juce::DragAndDropContainer,
                     public juce::FileDragAndDropTarget,
                     private juce::ChangeListener,
                     private juce::Timer,
                     private Cua::FinishListener {
public:
    static constexpr int kWidth = Cua::studio::kW, kHeight = Cua::studio::kH;
    explicit ChronozPanel(ChronozAudioProcessor&);
    ~ChronozPanel() override;

    void paint(juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { view.setDragHover(true); }
    void fileDragExit(const juce::StringArray&) override { view.setDragHover(false); }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override { syncControls(); view.repaint(); }
    void timerCallback() override;
    void finishChanged() override { Cua::refreshTree(*this); }
    void syncControls();
    void openFileChooser();
    void saveWavDialog();

    ChronozAudioProcessor& proc;
    ChainedUpLookAndFeel laf;
    cua::FinishPicker finishPicker;
    cua::ChromeCache chrome;
    cua::PresetBar presets;

    // Header transport
    cua::ui::Toggle loopBtn { "LOOP" };
    cua::ui::Toggle clickBtn { "CLICK" };
    juce::TextButton playBtn { "PLAY" };

    // Visual stage
    juce::Rectangle<int> aperture;
    WarpView view;

    // Deck Module 1: TEMPO
    cua::ui::Toggle dawSyncBtn { "DAW SYNC" };
    cua::ui::Field targetBpmField { "" };
    cua::ui::Segmented bpmMultTabs;
    cua::ui::Choice gridSnapCombo;

    // Deck Module 2: WARP ENGINE
    cua::ui::Choice engineCombo;
    cua::ui::Knob tightenKnob { "TIGHTEN" };
    cua::ui::Knob transientsKnob { "TRANS" };
    cua::ui::Knob swingKnob { "SWING" };
    cua::ui::Knob phaseKnob { "PHASE" };

    // Deck Module 3: PHASE NUDGE
    juce::TextButton resetMarkersBtn { "RESET" };
    juce::TextButton nudgeBack16 { "-1/16" }, nudgeFwd16 { "+1/16" };
    juce::TextButton nudgeBackBeat { "-1 BEAT" }, nudgeFwdBeat { "+1 BEAT" };

    // Deck Module 4: PITCH
    cua::ui::Toggle formantLockBtn { "LOCK" };
    cua::ui::Toggle pitchEnableBtn { "ON" };
    cua::ui::Knob pitchKnob { "PITCH" };
    cua::ui::Knob formantKnob { "FORM" };

    // Deck Module 5: EXPORT
    juce::TextButton loadBtn { "LOAD" };
    juce::TextButton saveBtn { "SAVE" };
    CzDragHandle dragHandle;

    // Footer
    cua::ui::Toggle bypassBtn { "BYPASS" };
    cua::ui::Field clickLevelField { "CLICK" };
    cua::ui::Field outputField { "OUT" };
    cua::OutputLeds leds;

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
