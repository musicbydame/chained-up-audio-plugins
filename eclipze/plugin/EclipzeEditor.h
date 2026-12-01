#pragma once
#include "ChainedUpLicense.h"

#include "ChainedUpFrameRate.h"
#include "ChainedUpTheme.h"
#include "EclipzeProcessor.h"
#include "ChainedUpAnalyzer.h"

#include <juce_audio_processors/juce_audio_processors.h>

using EzAPVTS = juce::AudioProcessorValueTreeState;

namespace EzColours {
inline const juce::Colour& mix = Cua::purple;
inline const juce::Colour& ref = Cua::refTone; // the reference: the finish's complement
} // namespace EzColours

// Caption, dial, value pill.
struct EzKnob : juce::Component {
    EzKnob(const juce::String& caption, EzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    EzAPVTS::SliderAttachment attachment;
};

// A draggable value field ("ref trim  +0.0 dB").
struct EzField : juce::Component {
    EzField(const juce::String& caption, EzAPVTS& state, const char* id, const juce::String& tip, int captionWidth);
    void resized() override;
    int captionW;
    juce::Slider slider;
    juce::Label label;
    EzAPVTS::SliderAttachment attachment;
};

struct EzToggle : juce::TextButton {
    EzToggle(const juce::String& text, EzAPVTS& state, const char* id, const juce::String& tip);
    EzAPVTS::ButtonAttachment attachment;
};

// The big MIX | REF switch.
class AbSwitch : public juce::Component, public juce::SettableTooltipClient {
public:
    AbSwitch(EclipzeAudioProcessor&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void setRefName(const juce::String& n) { refName = n; repaint(); }

private:
    juce::ParameterAttachment attachment;
    bool onRef = false;
    juce::String refName;
};

// The card: the reference's waveform (click to cue it to where your song is now) and the
// loudness both sides are heard at over the last 30 seconds.
class EclipzeView : public juce::Component {
public:
    explicit EclipzeView(EclipzeAudioProcessor&);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void pushHistory(); // 10 Hz
    // Analyses the latest mix and reference audio; true when the spectrum moved (repaint).
    bool tickSpectrum(double now);
    void setDragHover(bool h) { dragHover = h; repaint(); }
    std::function<void()> onBrowse;

private:
    juce::Rectangle<float> overviewArea() const;
    juce::Rectangle<float> historyArea() const;
    juce::Rectangle<float> spectrumArea() const;
    void paintSpectrum(juce::Graphics&);
    void cueAt(float x);
    void paintOverview(juce::Graphics&, const RefTrack*);
    void paintHistory(juce::Graphics&);

    EclipzeAudioProcessor& proc;
    static constexpr int kHist = 300; // 30 s at 10 Hz
    struct Point2 { float mix = -200, ref = -200; };
    std::vector<Point2> hist = std::vector<Point2>(kHist);
    int histPos = 0;
    // the overview's bars, built once per track and size (drawing ~1,600 single rectangles a
    // frame cost ~6 ms); per frame they're filled in two colours, clipped at the play head
    struct OverviewCache {
        const RefTrack* track = nullptr; // plus name and loudness, in case a new track reuses the address
        juce::String name;
        double lufs = 0.0;
        juce::Rectangle<float> area;
        juce::RectangleList<float> peaks, rms;
    } overview;
    float hoverX = -1.0f;
    bool dragHover = false;

    // mix vs reference spectrum, from the processor's tap (copies of the audio as you hear it)
    static constexpr int kSpecPts = cua::RingSpectrum::kPoints, kSpecRows = 96;
    cua::RingSpectrum analyzer;
    cua::SpectroImage spectro { kSpecPts, kSpecRows };
    float tMix[kSpecPts] {}, tRef[kSpecPts] {}, sMix[kSpecPts] {}, sRef[kSpecPts] {};
    long long specPos = -1, lastWritten = -1;
    double lastSpecTime = 0.0;
    bool specReady = false;
};

// The whole UI at its design size; the editor scales it uniformly.
class EclipzePanel : public juce::Component,
                     public juce::FileDragAndDropTarget,
                     private juce::ChangeListener,
                     private juce::Timer {
public:
    static constexpr int kWidth = 1000, kHeight = 640;
    explicit EclipzePanel(EclipzeAudioProcessor&);
    ~EclipzePanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh(); // for the snapshot tool
    void pushHistory() { view.pushHistory(); }

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void fileDragEnter(const juce::StringArray&, int, int) override { view.setDragHover(true); }
    void fileDragExit(const juce::StringArray&) override { view.setDragHover(false); }
    void filesDropped(const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void changeListenerCallback(juce::ChangeBroadcaster*) override;
    void updateSlots();
    void browse();
    void paintMatch(juce::Graphics&, juce::Rectangle<float>);
    void paintMeters(juce::Graphics&, juce::Rectangle<float>);
    void frame(double now); // once per screen refresh
    juce::Rectangle<float> matchArea() const { return { 20.0f, 176.0f, 210.0f, 66.0f }; }
    juce::Rectangle<float> metersArea() const { return { 20.0f, (float) getHeight() - 172.0f, 210.0f, 104.0f }; }

    EclipzeAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::FinishPicker finishPicker;
    juce::TooltipWindow tooltips { this, 600 };
    AbSwitch abSwitch;
    EzToggle demaster;
    EzKnob amount;
    EclipzeView view;
    juce::TextButton slotTabs[EclipzeAudioProcessor::kSlots];
    juce::TextButton load { "load..." }, clear { "clear" };
    juce::ComboBox window;
    juce::Label windowLabel;
    std::unique_ptr<EzAPVTS::ComboBoxAttachment> windowAttachment;
    EzToggle matchToggle, bypass, mono;
    EzField trim;
    std::unique_ptr<juce::FileChooser> chooser;
    double lastHistory = 0.0;
    float lastSignature = 0.0f;
    juce::VBlankAttachment vblank { this, cua::capFps([this](double t) { frame(t); }) };
};

class EclipzeEditor : public juce::AudioProcessorEditor {
public:
    explicit EclipzeEditor(EclipzeAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); }
    void pushHistory() { panel.pushHistory(); } // for the snapshot tool (normally a timer does it)

private:
    EclipzeAudioProcessor& proc;
    EclipzePanel panel;
    cua::LicenseOverlay licenseOverlay { "eclipze", "ECLIPZE" };
    bool constructed = false;
};
