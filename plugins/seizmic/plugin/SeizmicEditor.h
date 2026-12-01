#pragma once
#include "ChainedUpLicense.h"
// SEIZMIC / SEIZMIC FX Editor (1120x680 locked aspect ratio) in the Chained Up Audio 2027 hardware theme.
// Supports Chrome / Frost / Lime live finish switching, interactive 16th-grid note editing,
// drag-out MIDI export with self-drop protection, drag-in FROM MIDI import, favorites, and roll history.

#include "ChainedUpFrameRate.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "SeizmicProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <functional>
#include <utility>
#include <vector>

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

// Caption beside a value bar you drag (the bottom-bar fields in PRYZM and IMPLOZION).
struct GzField : juce::Component {
    GzField(const juce::String& caption, GzAPVTS& state, const char* id, const juce::String& tip, int captionWidth);
    void resized() override;

    const int captionW;
    juce::Slider slider;
    juce::Label label;
    GzAPVTS::SliderAttachment attachment;
};

// Takes the style menu's place in FROM MIDI mode: the imported clip's name.
struct GzSource : juce::Component, juce::SettableTooltipClient {
    void setText(const juce::String& t);
    void paint(juce::Graphics&) override;

    juce::String text;
};

// Solid accent means "do this" (ROLL, drag MIDI out); an accent outline means "this is on".
//  - "primary" property: solid, in the display face
//  - "grip" property: solid, with the drag dots
struct GzLookAndFeel : ChainedUpLookAndFeel {
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
};

// Cards draw their own captions: painted over the panel's children, they would show through the
// finish menu when it slides over the sidebar.
class GzCard : public juce::Component {
public:
    explicit GzCard(const juce::String& title = {});
    void setTitleText(const juce::String& text);
    void addCaption(const juce::String& text, int x, int y) { captions.push_back({ text, { x, y } }); }
    void paint(juce::Graphics&) override;

private:
    juce::String title;
    std::vector<std::pair<juce::String, juce::Point<int>>> captions;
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
    explicit PatternView(SeizmicAudioProcessor& processor);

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
    // What the mouse can do right now, in one line.
    juce::String hint() const;
    std::function<void()> onHintChanged;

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
        juce::Rectangle<float> rectForNote(const seizmic::BassNote& n) const;
    };

    GridMetrics computeMetrics() const;
    int findNoteAt(juce::Point<float> pt, bool* onRightEdge = nullptr) const;
    int findSuppressedStepAt(juce::Point<float> pt) const;
    bool stepHasNote(int step) const;
    void updateHover(juce::Point<float> pt);
    void hintMayHaveChanged() { if (onHintChanged) onHintChanged(); }

    SeizmicAudioProcessor& proc;
    int lastSerial = -1;
    double lastBeat = -2.0;
    int lastBpm = 0;
    bool dropHover = false;

    int hoverNoteIdx = -1;
    bool hoverEdge = false;
    int hoverCellStep = -1;
    int hoverCellMidi = -1;
    bool hoverSuppressed = false;
    juce::Point<float> hoverPt;

    // Active drag state
    DragKind dragKind = DragKind::None;
    juce::Point<float> dragStartPt;
    seizmic::BassNote dragOriginalNote;
    int dragPreviewMidi = 48;
    double dragPreviewLen = 0.25;
    bool dragDidExternalExport = false;

    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
};

class SeizmicPanel : public juce::Component,
                  public juce::DragAndDropContainer,
                  public juce::FileDragAndDropTarget,
                  private juce::ChangeListener,
                  private juce::Timer {
public:
    static constexpr int kWidth = 1120;
    static constexpr int kHeight = 680;
    static constexpr int kSideW = 250;

    explicit SeizmicPanel(SeizmicAudioProcessor& processor);
    ~SeizmicPanel() override;

    void paint(juce::Graphics&) override;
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
    void importClip(const juce::File& file);
    void paintLegend(juce::Graphics&) const;
    void paintFxStatus(juce::Graphics&) const;
    int legendY() const { return patternView.getBottom() + 4; }
    juce::Rectangle<int> hintArea() const { return { 744, legendY(), 358, 28 }; }
    juce::Rectangle<int> fxArea() const { return { 352, 606, 750, 60 }; }

    SeizmicAudioProcessor& proc;
    GzLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    cua::PresetBar presets;

    // Sidebar, in the order you use it: pick a style and roll, shape the groove, export
    GzCard styleCard { "STYLE" };
    GzCombo styleBox;
    GzSource sourceName;
    juce::TextButton rollBtn { "ROLL" };
    juce::TextEditor seedEditor;
    juce::TextButton histBackBtn { "<" }, histFwdBtn { ">" };

    GzCard grooveCard { "GROOVE" };
    GzKnob densityKnob, lengthKnob, slideKnob, swingKnob, varyKnob;

    GzCard exportCard { "EXPORT" };
    juce::TextButton dragMidiBtn { "Drag MIDI to your DAW" };
    juce::TextButton saveMidiBtn { "SAVE .MID" };
    GzCombo dragOctaveBox;

    // Top bar, right of the presets
    juce::TextButton importClearBtn { "IMPORT MIDI" };
    juce::TextButton starBtn { "FAVORITE" };
    juce::TextButton savedBtn { "LIBRARY" };

    // Pitch and length strip above the piano roll
    GzCard pitchCard;
    GzCombo keyBox, scaleBox, octaveBox, rangeBox;
    juce::TextButton bars1Btn { "1 BAR" }, bars2Btn { "2 BARS" }, bars4Btn { "4 BARS" };

    PatternView patternView;
    juce::TextButton clearLocksBtn { "RESET NOTES" };

    // Bottom bar (SEIZMIC FX shows the host's state and routing help instead of the preview controls)
    GzToggle bypassBtn;
    juce::TextButton previewBtn { "PLAY" };
    GzToggle drumsBtn;
    juce::TextButton muteBtn { "MUTE" };
    GzCombo soundBox;
    GzField bassLevel, drumsLevel;

    // Drag-out self-drop guard (prevents SPIT v1.2 self-reimport bug)
    bool isDraggingOut = false;
    bool dragBtnStarted = false;
    juce::Point<int> dragBtnDownPos;

    // Toast feedback & async file chooser
    juce::String toastMsg;
    double toastUntilMs = 0.0;
    juce::String shownError; // so one failed import doesn't hide the hints for good
    std::unique_ptr<juce::FileChooser> chooser;
};

class SeizmicEditor : public juce::AudioProcessorEditor {
public:
    explicit SeizmicEditor(SeizmicAudioProcessor& processor);
    void resized() override;
    void refresh() { panel.refresh(); }

private:
    SeizmicAudioProcessor& proc;
    SeizmicPanel panel;
    cua::LicenseOverlay licenseOverlay { "seizmic", "SEIZMIC" };
    bool constructed = false;
};
