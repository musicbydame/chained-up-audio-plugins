#pragma once

#include "ChainedUpLicense.h"
#include "ChainedUpV6.h"
#include "ChainedUpWindow.h"
#include "InhaleProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

// A parameter choice with a V6 face and the standard JUCE pop-up.
class InhaleChoice : public juce::Component, public juce::SettableTooltipClient {
public:
    void attach(cua::v6::APVTS&, const char* id, juce::UndoManager*);
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { if (isEnabled()) hover.highlight(0); }
    void mouseExit(const juce::MouseEvent&) override { hover.highlight(-1); }

private:
    cua::v6::HoverFade hover { *this };
    cua::v6::Binding binding;
};

// Drag this into the DAW to get the riser as a WAV.
class DragHandle : public juce::Component, public juce::SettableTooltipClient {
public:
    explicit DragHandle(InhaleAudioProcessor& p) : proc(p) { setMouseCursor(juce::MouseCursor::DraggingHandCursor); }
    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override { hovered = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override { hovered = false; repaint(); }
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { dragging = false; repaint(); }
    std::function<bool()> withHit;

private:
    InhaleAudioProcessor& proc;
    bool dragging = false;
    bool hovered = false;
};

// Plays the swell into its hit; a stop button while it sounds.
class PlayButton : public juce::Button {
public:
    PlayButton() : juce::Button("Play swell") {}
    void paintButton(juce::Graphics&, bool highlighted, bool down) override;
};

// The riser and hit on a beat grid, with a playhead and spectrum.
class RiserView : public juce::Component {
public:
    explicit RiserView(InhaleAudioProcessor&);
    void paint(juce::Graphics&) override;
    void tick();
    void setDragHover(bool h) { hover = h; repaint(); }
    void mouseDown(const juce::MouseEvent&) override;
    std::function<void()> onEmptyClick;

private:
    void paintBackdrop(juce::Graphics&);
    juce::Rectangle<int> playheadArea(float progress, float hitProgress) const;
    juce::Rectangle<float> content() const;      // the whole display area below the legend
    juce::Rectangle<float> plot() const;         // the waveform (top half)
    juce::Rectangle<float> spectrumLane() const; // the riser's spectrum (bottom half)
    void paintSpectrum(juce::Graphics&, const std::vector<float>& db, const std::vector<uint8_t>& cells);

    InhaleAudioProcessor& proc;
    juce::Image backdrop;
    cua::v6::PocketGlow pocket;
    float backdropScale = 0.0f;
    bool backdropDirty = true;
    int liveSerial = -1, sampleSerial = -1;
    inhale::Engine::Shown shownLive;
    float lastProgress = -2.0f, lastHitProgress = -2.0f;
    float hitX = 0.0f, hitWidth = 0.0f;
    double shownHitSecs = 0.0, fullHitSecs = 0.0;
    uint64_t lastParamHash = 0;
    bool empty = true;
    bool hover = false;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

class InhalePanel : public juce::Component,
                       public juce::DragAndDropContainer,
                       public juce::FileDragAndDropTarget,
                       private juce::ChangeListener,
                       private juce::Timer {
public:
    static constexpr int kWidth = cua::v6::kW, kHeight = cua::v6::kH;

    explicit InhalePanel(InhaleAudioProcessor&);
    ~InhalePanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void paintOverChildren(juce::Graphics&) override;
    void refresh() { view.tick(); timerCallback(); leds.step(0.1f); repaint(); }

    bool isInterestedInFileDrag(const juce::StringArray&) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { view.setDragHover(true); }
    void fileDragExit(const juce::StringArray&) override { view.setDragHover(false); }
    void filesDropped(const juce::StringArray&, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override { timerCallback(); }
    void browse();

    static constexpr cua::v6::Button::Style deckButton { 11, 9, 26, 6, true };
    static constexpr cua::v6::Button::Style footerButton { 10.5f, 10, 24 };

    InhaleAudioProcessor& proc;
    juce::TooltipWindow tooltips { this, 600 };
    cua::v6::Header header;
    cua::v6::Seg triggerSeg { { "AUDIO", "MIDI" }, {} };
    cua::v6::Button liveListen { "LIVE LISTEN", { 11, 11, 28, 7, true } };
    juce::Label telemetry;
    bool telemetryLive = false;
    RiserView view;
    PlayButton play;

    InhaleChoice spaceBox;
    cua::v6::Knob decay { "DECAY", 64 }, tone { "TONE", 64 }, width { "WIDTH", 64 }, lowCut { "LO CUT", 64 };

    InhaleChoice lengthBox;
    cua::v6::Knob freeTime { "TIME", 64 }, tension { "TENSION", 76, true }, sweep { "SWEEP", 64 }, gap { "GAP", 64 };

    InhaleChoice fxBox, tremRate;
    cua::v6::Seg tremShape { { "SMOOTH", "GATE", "RAMP" }, { 11.5f, 7, 30 } };
    cua::v6::Knob fxAmount { "FX AMT", 64 }, tremDepth { "DEPTH", 64 }, tremAccel { "ACCEL", 64 };

    cua::v6::Button withHit { "WITH HIT", deckButton };
    cua::v6::Button load { "LOAD", { 11, 9, 26 } }, save { "SAVE .WAV", { 11, 9, 26 } };
    DragHandle drag;

    cua::v6::Footer footer;
    cua::v6::Button bypass { "BYPASS", footerButton }, hits { "HITS", footerButton };
    cua::v6::FooterBar level { "RISER", false }, output { "OUT", false };
    cua::v6::Leds leds;
    cua::VBlank60 meterClock { this, [this] { leds.step(1.0f / 30.0f); } };

    std::unique_ptr<juce::FileChooser> chooser;
    juce::String note;
    double noteAt = 0.0;
    int lastUndoCount = 0, quietTicks = 0;
};

class InhaleEditor : public juce::AudioProcessorEditor {
public:
    explicit InhaleEditor(InhaleAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); }

private:
    InhaleAudioProcessor& proc;
    InhalePanel panel;
    cua::LicenseOverlay licenseOverlay { "inhale", "Inhale" };
    // with a sample loaded, space plays and stops the swell instead of the DAW
    cua::SpaceKey space { *this, [this](bool isRepeat) {
        if (licenseOverlay.isVisible() || !proc.sampleMode() || !proc.hasSample()) return false;
        if (!isRepeat && !proc.sampleBusy()) proc.togglePreview();
        return true;
    } };
    bool constructed = false;
};
