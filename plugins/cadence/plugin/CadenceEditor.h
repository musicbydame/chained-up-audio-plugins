#pragma once

#include "ChainedUpLicense.h"
#include "ChainedUpMeter.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "ChainedUpV6.h"
#include "CadenceProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

// Drag pad: drag straight onto a DAW audio track to drop the warped bar-aligned WAV.
class CzDragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit CzDragHandle(CadenceAudioProcessor& p) : proc(p) {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    }
    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hovered = false; repaint(); }
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; repaint(); }
private:
    CadenceAudioProcessor& proc;
    bool hovered = false;
    bool dragging = false;
};

// Interactive beat-locked waveform display with HUD pills, bar/beat grid, draggable warp markers,
// onset P-center indicators, playhead, and page overview.
class WarpView : public juce::Component, public juce::TooltipClient {
public:
    explicit WarpView(CadenceAudioProcessor&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hoveredMarker = -1; repaint(); }
    juce::String getTooltip() override;

    void setDragHover(bool h) { if (dropHover != h) { dropHover = h; repaint(); } }
    void setStatusNote(const juce::String& note) { if (statusNote != note) { statusNote = note; repaint(hudArea().getSmallestIntegerContainer()); } }
    void tick();
    std::function<void()> onEmptyClick;

private:
    void paintBackdrop(juce::Graphics&);
    void paintHud(juce::Graphics&);
    juce::Rectangle<int> playheadStrip(double beat) const;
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

    CadenceAudioProcessor& proc;
    int page = 0;
    int hoveredMarker = -1;
    int draggingMarker = -1;
    double dragBeatPreview = 0.0;
    bool dropHover = false;
    bool lastBusy = false;
    int lastSerial = -1;
    double lastPlayBeat = -2.0;
    juce::String statusNote;
    juce::Image backdrop;
    float backdropScale = 0.0f;
    int backdropSerial = -1;
    int backdropPage = -1;
    bool backdropHasVocal = false;
    cua::VBlank60 vblank { this, [this] { tick(); } };
};

class CadencePanel : public juce::Component,
                     public juce::DragAndDropContainer,
                     public juce::FileDragAndDropTarget,
                     private juce::ChangeListener,
                     private juce::Timer {
public:
    static constexpr int kWidth = cua::v6::kW, kHeight = cua::v6::kH;
    explicit CadencePanel(CadenceAudioProcessor&);
    ~CadencePanel() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { view.setDragHover(true); }
    void fileDragExit(const juce::StringArray&) override { view.setDragHover(false); }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    void changeListenerCallback(juce::ChangeBroadcaster*) override { syncControls(); view.repaint(); }
    void timerCallback() override;
    void syncControls();
    void openFileChooser();
    void saveWavDialog();

    CadenceAudioProcessor& proc;
    static constexpr cua::v6::Button::Style deckToggle { 11, 9, 26, 6, true };
    static constexpr cua::v6::Button::Style deckButton { 11, 9, 26 };
    static constexpr cua::v6::Seg::Style deckSeg { 11.5f, 10, 30 };

    cua::v6::Header header;
    cua::v6::Footer footer;

    cua::v6::Button loopBtn { "LOOP", { 11, 11, 28, 7, true } };
    cua::v6::Button clickBtn { "CLICK", { 11, 11, 28, 7, true } };
    cua::v6::Button playBtn { "PLAY", { 11, 11, 28, 7, true } };
    cua::v6::Button stopBtn { "STOP", { 11, 11, 28, 7, true } };

    WarpView view;

    cua::v6::Button dawSyncBtn { "DAW SYNC", deckToggle };
    cua::v6::FooterBar targetBpmField { "BPM", false };
    cua::v6::Seg bpmMultTabs, gridSnapCombo, engineCombo;
    cua::v6::Knob tightenKnob { "TIGHTEN", 76, true };
    cua::v6::Knob transientsKnob { "TRANS", 64 };
    cua::v6::Knob swingKnob { "SWING", 64 };
    cua::v6::Knob phaseKnob { "PHASE", 64 };

    cua::v6::Button resetMarkersBtn { "RESET MARKERS", deckButton };
    cua::v6::Button nudgeBack16 { "-1/16", deckButton }, nudgeFwd16 { "+1/16", deckButton };
    cua::v6::Button nudgeBackBeat { "-1 BEAT", deckButton }, nudgeFwdBeat { "+1 BEAT", deckButton };

    cua::v6::Button formantLockBtn { "LOCK", deckToggle };
    cua::v6::Button pitchEnableBtn { "PITCH ON", deckToggle };
    cua::v6::Knob pitchKnob { "PITCH", 64 };
    cua::v6::Knob formantKnob { "FORM", 64 };
    cua::v6::Button loadBtn { "LOAD", deckButton };
    cua::v6::Button saveBtn { "SAVE", deckButton };
    CzDragHandle dragHandle;

    cua::v6::Button bypassBtn { "BYPASS", { 10.5f, 10, 24 } };
    cua::v6::FooterBar clickLevelField { "CLICK", false };
    cua::v6::FooterBar outputField { "OUT", false };
    cua::v6::Leds leds;
    cua::VBlank60 meterClock { this, [this] { leds.step(1.0f / 30.0f); } };

    juce::TooltipWindow tooltips { this, 500 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String transientNote;
    double transientNoteAt = 0.0;
    int lastUndoCount = 0;
    int quietTicks = 0;
};

class CadenceEditor : public juce::AudioProcessorEditor {
public:
    explicit CadenceEditor(CadenceAudioProcessor&);
    ~CadenceEditor() override = default;
    void resized() override;
private:
    CadenceAudioProcessor& proc;
    CadencePanel panel;
    cua::LicenseOverlay licenseOverlay;
    bool constructed = false;
};
