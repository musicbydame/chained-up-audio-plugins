#pragma once

#include "ChainedUpAnalyzer.h"
#include "ChainedUpLicense.h"
#include "ChainedUpMeter.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "ChainedUpWidgets.h"
#include "FuzionProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

// The display: sub + top waveforms, crossover + harmonic bridge spectrum, gain reduction lane,
// and the floating cohesion HUD card.
class FzScope : public juce::Component {
public:
    explicit FzScope(FuzionAudioProcessor&);
    void paint(juce::Graphics&) override;
    void tick(double now = 0.0); // 0: jump to the current values (snapshot tool)

private:
    static constexpr int kCap = 1 << 14;
    juce::Rectangle<float> plot() const;
    void paintWaves(juce::Graphics&, juce::Rectangle<float> lane);
    void paintSpectrum(juce::Graphics&, juce::Rectangle<float> lane);
    void paintGains(juce::Graphics&, juce::Rectangle<float> lane);
    void paintCohesion(juce::Graphics&, juce::Rectangle<float> box);
    bool updateSpectrum(float dt); // true when the spectrum or spectrogram visibly moved
    int framesShown() const;

    FuzionAudioProcessor& proc;
    std::vector<fuzion::ScopeFrame> ring = std::vector<fuzion::ScopeFrame>(kCap);
    int head = 0, filled = 0;
    int stillRun = 0; // newest frames in a row identical to the one before (silence, settled gains)
    float scale = 0.0f; // eased vertical zoom
    float cohIn = -1.0f, cohOut = -1.0f;
    double lastTick = 0.0;

    // crossover spectrum: sub, top and summed output, analysed from the engine's band tap
    static constexpr int kSpecPts = cua::RingSpectrum::kPoints, kSpecRows = 96;
    cua::RingSpectrum analyzer;
    cua::SpectroImage spectro { kSpecPts, kSpecRows };
    float tSub[kSpecPts] {}, tTop[kSpecPts] {}, tOut[kSpecPts] {}, sSub[kSpecPts] {}, sTop[kSpecPts] {}, sOut[kSpecPts] {};
    long long specPos = -1, lastWritten = -1;
    bool specReady = false;
    cua::spec::RedrawGate specGate;
    cua::VBlank60 vblank { this, [this](double t) { tick(t); } };
};

// The whole UI at its Studio V5 design size (1160 x 740); the editor scales it uniformly.
class FuzionPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = Cua::studio::kW, kHeight = Cua::studio::kH;

    explicit FuzionPanel(FuzionAudioProcessor&);
    ~FuzionPanel() override;

    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh(); // for the snapshot tool

private:
    void timerCallback() override;
    void updateRotateState();

    FuzionAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::ChromeCache chrome;
    juce::TooltipWindow tooltips { this, 600 };

    // header
    cua::PresetBar presets;
    cua::ui::Field xover { "xo" };
    cua::ui::Segmented mode;

    // visual stage
    FzScope scope;
    juce::Rectangle<int> aperture;

    // control deck: Compress
    cua::ui::Toggle autoRel { "Auto Rel" };
    cua::ui::Knob thresh { "thresh" }, ratio { "ratio" }, attack { "attack" }, release { "release" };

    // control deck: Link & Follow
    cua::ui::Knob link { "link" }, follow { "follow" };

    // control deck: Align & Bind
    juce::TextButton autoPhase { "Auto Phase" };
    cua::ui::Knob rotate { "rotate" }, bridge { "bridge" }, glue { "glue" };

    // control deck: Stereo
    cua::ui::Toggle monoSub { "Mono Sub" };
    cua::ui::Knob taper { "taper" };
    cua::ui::Segmented listen;

    // footer
    cua::ui::Toggle bypass { "Bypass" }, autoGain { "Auto Gain" };
    cua::ui::Field mix { "mix" }, output { "out" };
    cua::OutputLeds leds;

    int lastUndoCount = 0, quietTicks = 0;
    bool autoPhasePending = false;
    bool lastRotateDimmed = false;
    bool rotateStateInit = false;
};

class FuzionEditor : public juce::AudioProcessorEditor {
public:
    explicit FuzionEditor(FuzionAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); } // for the snapshot tool

private:
    FuzionAudioProcessor& proc;
    FuzionPanel panel;
    cua::LicenseOverlay licenseOverlay { "fuzion", "FUZION" };
    bool constructed = false;
};
