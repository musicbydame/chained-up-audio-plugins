#pragma once
// GYZE / GYZE FX Editor (1120x680 locked aspect ratio) in the Chained Up Audio 2027 hardware theme.
// Supports Chrome / Frost / Lime live finish switching, interactive 16th-grid note editing,
// drag-out MIDI export with self-drop protection, drag-in FROM MIDI import, favorites, and roll history.

#include "ChainedUpFrameRate.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "GyzeProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>

using GzAPVTS = juce::AudioProcessorValueTreeState;

struct GzKnob : juce::Component {
    GzKnob(const juce::String& caption, GzAPVTS& state, const char* id, const juce::String& tip);
    void setCaption(const juce::String& text);
    void resized() override;

    juce::Slider slider;
    juce::Label label;
    GzAPVTS::SliderAttachment attachment;
};

struct GzCombo : juce::Component {
    GzCombo(GzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override { box.setBounds(getLocalBounds()); }

    juce::ComboBox box;
    GzAPVTS::ComboBoxAttachment attachment;
};

struct GzToggle : juce::TextButton {
    GzToggle(const juce::String& text, GzAPVTS& state, const char* id, const juce::String& tip);
    GzAPVTS::ButtonAttachment attachment;
};

class GzCard : public juce::Component {
public:
    explicit GzCard(const juce::String& title = {});
    void paint(juce::Graphics&) override;

private:
    juce::String title;
};

// Interactive 16th-note piano-roll bassline grid:
// - Click note: lock/keep (bone white) or unlock
// - Double-click empty cell: add locked note (scale-snapped)
// - Right-click note: delete / suppress step
// - Vertical drag on note: transpose scale-snapped (Shift = chromatic)
// - Horizontal drag on right edge of note: resize gate length
// - Alt/Option+Click on note: toggle slide stub
// - Drag empty background: export MIDI clip directly to DAW
class PatternView : public juce::Component, public juce::TooltipClient {
public:
    explicit PatternView(GyzeAudioProcessor& processor);

    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    juce::String getTooltip() override;

    void tick();
    void setDropHover(bool h) { dropHover = h; repaint(); }

    std::function<void()> onRequestExternalMidiDrag;

private:
    enum class DragKind { None, PendingNote, PitchDrag, LengthDrag, BackgroundDrag };

    struct GridMetrics {
        juce::Rectangle<float> well;
        juce::Rectangle<float> header;
        juce::Rectangle<float> rail;
        juce::Rectangle<float> grid;
        int totalSteps = 32;
        int loMidi = 36;
        int hiMidi = 72;
        float stepW = 10.0f;
        float rowH = 8.0f;

        float xForBeat(double beat) const;
        float yForMidi(int midi) const;
        int stepAtX(float x) const;
        int midiAtY(float y) const;
        juce::Rectangle<float> rectForNote(const gyze::BassNote& n) const;
    };

    GridMetrics computeMetrics() const;
    int findNoteAt(juce::Point<float> pt, bool* onRightEdge = nullptr) const;
    int findSuppressedStepAt(juce::Point<float> pt) const;

    GyzeAudioProcessor& proc;
    int lastSerial = -1;
    double lastBeat = -2.0;
    bool dropHover = false;

    int hoverNoteIdx = -1;
    bool hoverEdge = false;
    int hoverCellStep = -1;
    int hoverCellMidi = -1;

    // Active drag state
    DragKind dragKind = DragKind::None;
    juce::Point<float> dragStartPt;
    gyze::BassNote dragOriginalNote;
    int dragPreviewMidi = 48;
    double dragPreviewLen = 0.25;
    bool dragDidExternalExport = false;

    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
};

class GyzePanel : public juce::Component,
                  public juce::DragAndDropContainer,
                  public juce::FileDragAndDropTarget,
                  private juce::ChangeListener,
                  private juce::Timer {
public:
    static constexpr int kWidth = 1120;
    static constexpr int kHeight = 680;
    static constexpr int kSideW = 250;

    explicit GyzePanel(GyzeAudioProcessor& processor);
    ~GyzePanel() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void refresh();

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { patternView.setDropHover(true); }
    void fileDragExit(const juce::StringArray&) override { patternView.setDropHover(false); }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void syncUiFromProcessor();
    void startExternalMidiDrag();
    void browseImportMidi();
    void showFavoritesMenu();
    void commitSeedText();
    void showToast(const juce::String& text);
    void paintSidebarCaption(juce::Graphics& g, const juce::String& text, int x, int y, int w) const;

    GyzeAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    cua::PresetBar presets;

    // Sidebar cards & controls
    GzCard styleCard { "STYLE" };
    GzCard pitchCard { "PITCH & GRID" };
    GzCard exportCard { "EXPORT" };

    GzCombo styleBox;
    juce::TextButton rollBtn { "ROLL" };
    juce::TextButton importClearBtn { "IMPORT" };

    GzCombo keyBox, scaleBox, octaveBox, rangeBox, dragOctaveBox;
    juce::TextButton bars1Btn { "1 BAR" }, bars2Btn { "2 BARS" }, bars4Btn { "4 BARS" };

    juce::TextButton dragMidiBtn { "DRAG MIDI OUT" };
    juce::TextButton saveMidiBtn { "SAVE .MID" };
    GzToggle bypassBtn;

    // Seed & history toolbar card
    GzCard seedCard;
    juce::TextEditor seedEditor;
    juce::TextButton histBackBtn { "<" }, histFwdBtn { ">" };
    juce::TextButton starBtn { "STAR" };
    juce::TextButton savedBtn { "SAVED" };
    juce::TextButton clearLocksBtn { "CLEAR LOCKS" };
    juce::TextButton muteBtn { "MUTE" };

    // Center interactive piano roll
    PatternView patternView;

    // Bottom row cards
    GzCard grooveCard { "GROOVE" };
    GzKnob densityKnob, lengthKnob, slideKnob, swingKnob, varyKnob;

    GzCard previewCard { "PREVIEW" };
    juce::TextButton previewBtn { "PREVIEW" };
    GzToggle drumsBtn;
    GzCombo soundBox;

    GzCard levelsCard { "LEVELS" };
    GzKnob bassLevelKnob, drumsLevelKnob;

    GzCard fxInfoCard { "LIVE MIDI FX" };

    // Drag-out self-drop guard (prevents SPIT v1.2 self-reimport bug)
    bool isDraggingOut = false;
    bool dragBtnStarted = false;
    juce::Point<int> dragBtnDownPos;

    // Toast feedback & async file chooser
    juce::String toastMsg;
    double toastUntilMs = 0.0;
    std::unique_ptr<juce::FileChooser> chooser;
};

class GyzeEditor : public juce::AudioProcessorEditor {
public:
    explicit GyzeEditor(GyzeAudioProcessor& processor);
    void resized() override;
    void refresh() { panel.refresh(); }

private:
    GyzeAudioProcessor& proc;
    GyzePanel panel;
    bool constructed = false;
};
