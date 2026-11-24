#pragma once

#include "AsterizmProcessor.h"
#include "ChainedUpFrameRate.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"

#include <juce_audio_processors/juce_audio_processors.h>

using AzAPVTS = juce::AudioProcessorValueTreeState;

namespace AzColours {
// dominants (secondary, tritone sub) and chromatic mediants: a warm amber that stays apart from the
// accent and the pink in every finish (Frost's complement is the same pink as its alt colour)
inline juce::Colour dominant() { return juce::Colour(0xfff2b65a); }
inline juce::Colour forSource(asterizm::Source s) {
    switch (s) {
        case asterizm::Source::Diatonic: return Cua::purple;
        case asterizm::Source::Borrowed: return Cua::alt;   // pink in every finish
        case asterizm::Source::Secondary:
        case asterizm::Source::TritoneSub:
        case asterizm::Source::Chromatic: return dominant();
    }
    return Cua::purple;
}
inline const juce::Colour& melody() { return Cua::ink; }   // the material: bone white, apart from every chord colour
} // namespace AzColours

struct AzKnob : juce::Component {
    AzKnob(const juce::String& caption, AzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    AzAPVTS::SliderAttachment attachment;
};

struct AzField : juce::Component {
    AzField(const juce::String& caption, AzAPVTS& state, const char* id, const juce::String& tip, int captionWidth);
    void resized() override;
    int captionW;
    juce::Slider slider;
    juce::Label label;
    AzAPVTS::SliderAttachment attachment;
};

struct AzToggle : juce::TextButton {
    AzToggle(const juce::String& text, AzAPVTS& state, const char* id, const juce::String& tip);
    AzAPVTS::ButtonAttachment attachment;
};

class AzTabs : public juce::Component {
public:
    AzTabs(AzAPVTS& state, const char* id, const juce::StringArray& labels, const juce::String& tip);
    void resized() override;
private:
    juce::OwnedArray<juce::TextButton> tabs;
    juce::ParameterAttachment attachment;
};

struct AzCombo : juce::Component {
    AzCombo(AzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override { box.setBounds(getLocalBounds()); }
    juce::ComboBox box;
    AzAPVTS::ComboBoxAttachment attachment;
};

class AzCard : public juce::Component {
public:
    explicit AzCard(const juce::String& title);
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
    explicit MidiDragHandle(AsterizmAudioProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void paint(juce::Graphics&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; repaint(); }
private:
    AsterizmAudioProcessor& proc;
    bool dragging = false;
};

// The progression: chord blocks (symbol, numeral, colour by where the chord comes from) over a
// piano roll of the melody and the voicings, on the bar grid, with the play head. Long material
// pages 8 bars at a time (the overview strip at the bottom picks the page).
class ProgressionView : public juce::Component, public juce::TooltipClient {
public:
    explicit ProgressionView(AsterizmAudioProcessor&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override { hovered = -1; repaint(); }
    juce::String getTooltip() override;
    void tick();
    void setDragHover(bool h) { dropHover = h; repaint(); }
    std::function<void()> onEmptyClick;
    static constexpr int kHeaderH = 44; // the option tabs sit here (children of the panel)

private:
    juce::Rectangle<float> strip() const;     // chord blocks
    juce::Rectangle<float> roll() const;      // piano roll
    juce::Rectangle<float> overview() const;  // page picker (long material only)
    int barsTotal() const;
    int barsShown() const; // 8 bars a page, 4 when the chords change often
    float xOf(double beat) const;
    int chordAt(juce::Point<float>) const;
    void showAlternatives(int index);
    AsterizmAudioProcessor& proc;
    int page = 0, hovered = -1, lastSerial = -1;
    double lastBeat = -2.0;
    bool dropHover = false;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
};

class AsterizmPanel : public juce::Component,
                      public juce::DragAndDropContainer,
                      public juce::FileDragAndDropTarget,
                      private juce::ChangeListener,
                      private juce::Timer {
public:
    static constexpr int kWidth = 1000, kHeight = 640;
    explicit AsterizmPanel(AsterizmAudioProcessor&);
    ~AsterizmPanel() override;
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

    AsterizmAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    cua::PresetBar presets;
    AzCard keyCard, shapeCard, sourceCard, midiCard, voiceCard;
    AzCombo keyBox, scaleBox, flavourBox, rateBox, phraseBox, captureBars, rhythmBox, voicingBox, soundBox;
    AzKnob density, colour;
    AzTabs materialTabs, bassTabs;
    AzField registerField, level, output;
    ProgressionView view;
    juce::OwnedArray<juce::TextButton> optionTabs;
    juce::TextButton newIdeas { "new ideas" }, load { "load..." }, capture { "capture" }, save { "save .mid" }, play { "play" };
    MidiDragHandle drag;
    juce::Label status;
    AzToggle bypass, preview;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::String note;
    double noteAt = 0.0;
    int lastUndoCount = 0, quietTicks = 0;
};

class AsterizmEditor : public juce::AudioProcessorEditor {
public:
    explicit AsterizmEditor(AsterizmAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); }
private:
    AsterizmAudioProcessor& proc;
    AsterizmPanel panel;
    bool constructed = false;
};
