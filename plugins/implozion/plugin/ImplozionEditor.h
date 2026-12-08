#pragma once

#include "ChainedUpLicense.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "ChainedUpWidgets.h"
#include "ImplozionProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace IzColours {
inline const juce::Colour& hit = Cua::refTone; // the hit / sample: the finish's complement
} // namespace IzColours

// Drag this into the DAW to get the riser as a WAV.
class DragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit DragHandle(ImplozionAudioProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hovered = false; repaint(); }
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; repaint(); }
    std::function<bool()> withHit;

private:
    ImplozionAudioProcessor& proc;
    bool dragging = false;
    bool hovered = false;
};

// The riser (purple, swelling) leading into the hit (refTone), on a beat grid, with a play head and spectrum.
class RiserView : public juce::Component {
public:
    explicit RiserView(ImplozionAudioProcessor&);
    void paint(juce::Graphics&) override;
    void tick();
    void setDragHover(bool h) { hover = h; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    std::function<void()> onEmptyClick;

private:
    juce::Rectangle<float> content() const;      // the whole display area below the legend
    juce::Rectangle<float> plot() const;         // the waveform (top half)
    juce::Rectangle<float> spectrumLane() const; // the riser's spectrum (bottom half)
    void paintSpectrum(juce::Graphics&, const std::vector<float>& db, const std::vector<uint8_t>& cells, int serial);

    ImplozionAudioProcessor& proc;
    juce::Image spectroImage;
    int spectroSerial = -1, spectroGen = -1;
    bool spectroSample = false;
    int liveSerial = -1, sampleSerial = -1;
    implozion::Engine::Shown shownLive;
    float lastProgress = -2.0f, lastHitProgress = -2.0f;
    uint64_t lastParamHash = 0;
    bool hover = false;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

class ImplozionPanel : public juce::Component,
                       public juce::DragAndDropContainer,
                       public juce::FileDragAndDropTarget,
                       private juce::ChangeListener,
                       private juce::Timer {
public:
    static constexpr int kWidth = Cua::studio::kW, kHeight = Cua::studio::kH;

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
    void changeListenerCallback(juce::ChangeBroadcaster*) override { timerCallback(); }
    void browse();

    using Knob = cua::ui::Knob;
    using Toggle = cua::ui::Toggle;
    using Choice = cua::ui::Choice;
    using Field = cua::ui::Field;
    using Segmented = cua::ui::Segmented;

    ImplozionAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    cua::ChromeCache chrome;
    juce::TooltipWindow tooltips { this, 600 };
    cua::PresetBar presets;

    // header
    Segmented triggerSeg;
    Toggle liveListen { "live listen", true };
    juce::String telemetryText;
    bool telemetryLive = false;
    juce::Rectangle<int> telemetryArea;

    // visual stage
    juce::Rectangle<int> aperture;
    RiserView view;

    // control deck — SPACE
    Choice spaceBox;
    Knob decay { "decay" }, tone { "tone" }, width { "width" }, lowCut { "lo cut" };

    // control deck — RISER
    Choice lengthBox;
    Knob freeTime { "time" }, tension { "tens" }, sweep { "sweep" }, gap { "gap" };

    // control deck — FX & TREMOLO
    Choice fxBox;
    Segmented tremShape;
    Knob fxAmount { "fx amt" }, tremDepth { "depth" }, tremAccel { "accel" };
    juce::Label rateLabel;
    Choice tremRate;

    // control deck — SAMPLE
    Toggle withHit { "with hit" };
    juce::TextButton load { "load" }, save { "save .wav" };
    DragHandle drag;

    // footer
    Toggle bypass { "bypass" }, hits { "hits" };
    Field level { "riser" }, output { "out" };
    cua::OutputLeds leds;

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
