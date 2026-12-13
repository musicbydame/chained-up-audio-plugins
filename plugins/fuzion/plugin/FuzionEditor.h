#pragma once

#include "ChainedUpAnalyzer.h"
#include "ChainedUpLicense.h"
#include "ChainedUpMeter.h"
#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"
#include "ChainedUpV6.h"
#include "ChainedUpWaveform.h"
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
    juce::Rectangle<float> wavesArea() const;
    juce::Rectangle<float> spectrumArea() const;
    juce::Rectangle<float> gainsArea() const;
    void paintStatic(juce::Graphics&) const;
    void paintWaves(juce::Graphics&, juce::Rectangle<float> lane);
    void paintSpectrum(juce::Graphics&, juce::Rectangle<float> lane);
    void paintGains(juce::Graphics&, juce::Rectangle<float> lane);
    void paintCohesion(juce::Graphics&, juce::Rectangle<float> box);
    bool updateSpectrum(float dt); // true when the spectrum or spectrogram visibly moved
    int framesShown() const;

    FuzionAudioProcessor& proc;
    std::vector<fuzion::ScopeFrame> ring = std::vector<fuzion::ScopeFrame>(kCap);
    cua::v6::WaveTrace waveTrace;
    int head = 0, filled = 0;
    bool wasConstant = false;
    int stillRun = 0; // newest frames in a row identical to the one before (silence, settled gains)
    float scale = 0.0f; // eased vertical zoom
    float cohIn = -1.0f, cohOut = -1.0f;
    double lastTick = 0.0;
    juce::Image staticLayer;
    float staticScale = 0.0f;
    float lastCrossover = 0.0f, lastBridge = 0.0f;

    // crossover spectrum: sub, top and summed output, analysed from the engine's band tap
    static constexpr int kSpecPts = cua::RingSpectrum::kPoints, kSpecRows = 96;
    fuzion::BandTap::Snapshot spectrumHistory;
    cua::RingSpectrum analyzer;
    cua::spec::SpectroImage spectro { kSpecPts, kSpecRows };
    float tSub[kSpecPts] {}, tTop[kSpecPts] {}, tOut[kSpecPts] {}, sSub[kSpecPts] {}, sTop[kSpecPts] {}, sOut[kSpecPts] {};
    long long specPos = -1, lastWritten = -1;
    bool specReady = false;
    cua::spec::RedrawGate specGate;
    cua::v6::PocketGlow pocket;
    cua::AdaptiveRate specRate;
    bool specPending = false;
    double lastSpecPaint = 0.0;
    cua::VBlank60 vblank { this, [this](double t) { tick(t); } };
};

// The whole UI at its V6 design size, scaled uniformly by the editor.
class FuzionPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = cua::v6::kW, kHeight = cua::v6::kH;

    explicit FuzionPanel(FuzionAudioProcessor&);
    ~FuzionPanel() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void refresh(); // for the snapshot tool

private:
    void timerCallback() override;
    void updateRotateState();

    static constexpr cua::v6::Button::Style deckToggle { 11, 9, 26, 6, true };
    static constexpr cua::v6::Button::Style footerToggle { 10.5f, 10, 24 };

    FuzionAudioProcessor& proc;
    cua::v6::Header header;
    cua::v6::Footer footer;
    juce::TooltipWindow tooltips { this, 600 };
    cua::v6::FooterBar xover { "XO", false };
    cua::v6::Seg mode { { "BUS", "LAYERS" }, {} };
    FzScope scope;

    cua::v6::Button autoRel { "AUTO REL", deckToggle };
    cua::v6::Knob thresh { "THRESH", 76, true }, ratio { "RATIO", 64 };
    cua::v6::Knob attack { "ATTACK", 64 }, release { "RELEASE", 64 };
    cua::v6::Knob link { "LINK", 64 }, follow { "FOLLOW", 64 };
    cua::v6::Button autoPhase { "AUTO PHASE", deckToggle };
    cua::v6::Knob rotate { "ROTATE", 64 }, bridge { "BRIDGE", 64 }, glue { "GLUE", 64 };
    cua::v6::Button monoSub { "MONO SUB", deckToggle };
    cua::v6::Knob taper { "TAPER", 64 };
    cua::v6::Seg listen { { "BOTH", "SUB", "TOP" }, { 11.5f, 10, 30 } };

    cua::v6::Button bypass { "BYPASS", footerToggle }, autoGain { "AUTO GAIN", footerToggle };
    cua::v6::FooterBar mix { "MIX", false }, output { "OUT", false };
    cua::v6::Leds leds;
    cua::VBlank60 meterClock { this, [this] { leds.step(1.0f / 30.0f); } };

    int lastUndoCount = 0, quietTicks = 0;
    bool autoPhaseArmed = false, autoPhasePending = false;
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
    cua::LicenseOverlay licenseOverlay { "fuzion", "Weld" };
    bool constructed = false;
};
