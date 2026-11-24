#pragma once

#include "PryzmProcessor.h"
#include "ChainedUpFrameRate.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"

#include <juce_audio_processors/juce_audio_processors.h>

using PzAPVTS = juce::AudioProcessorValueTreeState;

namespace PzColours {
// dominants (secondary, tritone sub) and chromatic mediants: a warm amber that stays apart from the
// accent and the pink in every finish (Frost's complement is the same pink as its alt colour)
inline juce::Colour dominant() { return juce::Colour(0xfff2b65a); }
inline juce::Colour forSource(pryzm::Source s) {
    switch (s) {
        case pryzm::Source::Diatonic: return Cua::purple;
        case pryzm::Source::Borrowed: return Cua::alt;   // pink in every finish
        case pryzm::Source::Secondary:
        case pryzm::Source::TritoneSub:
        case pryzm::Source::Chromatic: return dominant();
    }
    return Cua::purple;
}
inline const juce::Colour& melody() { return Cua::ink; }   // the material: bone white, apart from every chord colour
} // namespace PzColours

struct PzKnob : juce::Component {
    PzKnob(const juce::String& caption, PzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    PzAPVTS::SliderAttachment attachment;
};

struct PzField : juce::Component {
    PzField(const juce::String& caption, PzAPVTS& state, const char* id, const juce::String& tip, int captionWidth);
    void resized() override;
    int captionW;
    juce::Slider slider;
    juce::Label label;
    PzAPVTS::SliderAttachment attachment;
};

struct PzToggle : juce::TextButton {
    PzToggle(const juce::String& text, PzAPVTS& state, const char* id, const juce::String& tip);
    PzAPVTS::ButtonAttachment attachment;
};

class PzTabs : public juce::Component {
public:
    PzTabs(PzAPVTS& state, const char* id, const juce::StringArray& labels, const juce::String& tip);
    void resized() override;
private:
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ParameterAttachment attachment;
};

struct PzCombo : juce::Component {
    PzCombo(PzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override { box.setBounds(getLocalBounds()); }
    juce::ComboBox box;
    PzAPVTS::ComboBoxAttachment attachment;
};

class PzCard : public juce::Component {
public:
    explicit PzCard(const juce::String& title);
    void setHeader(juce::Component* c, int width) { header = c; headerW = width; addAndMakeVisible(c); }
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    juce::String title;
    juce::Component* header = nullptr;
    int headerW = 0;
};

// Drag this into Live to get the progression as a MIDI clip.
class MidiDragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit MidiDragHandle(PryzmAudioProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void paint(juce::Graphics&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; repaint(); }
private:
    PryzmAudioProcessor& proc;
    bool dragging = false;
};

// One option as a card: its chords, a mini piano roll, and where it comes from. Click to pick it
// (the detail view below shows it, the preview plays it); drag it onto a MIDI track in Live.
class MidiCard : public juce::Component, public juce::TooltipClient {
public:
    MidiCard(PryzmAudioProcessor&, int index);
    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override { hover = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hover = false; repaint(); }
    void mouseDown(const juce::MouseEvent&) override { dragged = false; }
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    juce::String getTooltip() override;
private:
    PryzmAudioProcessor& proc;
    int index;
    bool hover = false, dragged = false;
};

// The progression: chord blocks (symbol, numeral, colour by where the chord comes from) over a
// piano roll of the melody and the voicings, on the bar grid, with the play head. Long material
// pages 8 bars at a time (the overview strip at the bottom picks the page).
class ProgressionView : public juce::Component, public juce::TooltipClient {
public:
    explicit ProgressionView(PryzmAudioProcessor&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hovered = -1; repaint(); }
    juce::String getTooltip() override;
    void tick();
    void setDragHover(bool h) { dropHover = h; repaint(); }
    std::function<void()> onEmptyClick;

private:
    juce::Rectangle<float> strip() const;     // chord blocks
    juce::Rectangle<float> roll() const;      // piano roll
    juce::Rectangle<float> overview() const;  // page picker (long material only)
    int barsTotal() const;
    int barsShown() const; // 8 bars a page, 4 when the chords change often
    float xOf(double beat) const;
    int chordAt(juce::Point<float>) const;
    void showAlternatives(int index);
    PryzmAudioProcessor& proc;
    int page = 0, hovered = -1, lastSerial = -1;
    double lastBeat = -2.0;
    bool dropHover = false;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
};

class PryzmPanel : public juce::Component,
                      public juce::DragAndDropContainer,
                      public juce::FileDragAndDropTarget,
                      private juce::ChangeListener,
                      private juce::Timer {
public:
    static constexpr int kWidth = 1200, kHeight = 760; // like UMBRA: room for all eight options at once
    explicit PryzmPanel(PryzmAudioProcessor&);
    ~PryzmPanel() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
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
    void caption(juce::Graphics&, const juce::String&, int x, int y, int w = 200) const;

    PryzmAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    cua::PresetBar presets;
    PzCard keyCard, shapeCard, sourceCard, midiCard, voiceCard, fitCard;
    PzCombo keyBox, scaleBox, flavourBox, rateBox, phraseBox, captureBars, rhythmBox, voicingBox, soundBox;
    PzKnob density, colour;
    PzTabs materialTabs, bassTabs;
    PzField registerField, level, output;
    ProgressionView view;
    juce::OwnedArray<MidiCard> cards;
    juce::TextButton fit { "fit" }, newIdeas { "new ideas" }, load { "load..." }, capture { "capture" }, save { "save .mid" }, play { "play" };
    MidiDragHandle drag;
    juce::Label status;
    PzToggle bypass, preview;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String note;
    double noteAt = 0.0;
    int lastUndoCount = 0, quietTicks = 0;
};

class PryzmEditor : public juce::AudioProcessorEditor {
public:
    explicit PryzmEditor(PryzmAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); }
private:
    PryzmAudioProcessor& proc;
    PryzmPanel panel;
    bool constructed = false;
};
