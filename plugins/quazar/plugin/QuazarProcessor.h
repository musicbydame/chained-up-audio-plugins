#pragma once

#include "BassFit.h"
#include "QuazarEngine.h"
#include "QuazarPresets.h"

#include "ChainedUpLicense.h"
#include <juce_audio_processors/juce_audio_processors.h>

// QUAZAR: pitch-tracking bass enhancer (see QuazarEngine.h for the signal flow).
class QuazarAudioProcessor : public juce::AudioProcessor,
                             private juce::AudioProcessorValueTreeState::Listener,
                             private juce::Timer {
public:
    static constexpr float kLookaheads[] = { 0.0f, 5.0f, 10.0f, 20.0f };

    QuazarAudioProcessor();
    ~QuazarAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    cua::LicenceGate licence; // locked until activated (or on trial)
    void reset() override { engine.reset(); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.1; }

    // factory presets double as host programs
    int getNumPrograms() override { return qzpresets::kCount; }
    int getCurrentProgram() override { return juce::jmax(0, factoryIndex); }
    void setCurrentProgram(int index) override { loadFactoryPreset(index); }
    const juce::String getProgramName(int index) override;
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;

    // ---- presets (message thread) ----
    void loadFactoryPreset(int index);
    bool loadUserPreset(const juce::File&);
    bool saveUserPreset(const juce::String& name); // into userPresetFolder()
    static juce::File userPresetFolder();
    juce::Array<juce::File> userPresets() const;
    juce::String presetName() const { return currentName; }
    bool presetEdited() const { return edited.load(); }
    int factoryPresetIndex() const { return factoryIndex; }

    // ---- listen & fit (message thread) ----
    // Captures up to kFitSeconds of the bass as it plays (silence is skipped), then analyses it and
    // applies the settings it picks as the "Auto fit" preset (one undo step).
    static constexpr double kFitSeconds = 8.0;
    void startFit();
    void stopFit();                 // early stop: fits what it heard if that's enough, else cancels
    bool fitListening() const { return fitState.load() == 1; }
    float fitProgress() const;      // 0..1 while listening
    const quazar::FitResult& lastFit() const { return fit; }
    int fitSerial() const { return fitCount; } // goes up each time a fit finishes (ok or not)

    // ---- display (any thread) ----
    // the tracker's state, field by field (written by the audio thread each block)
    quazar::TrackState trackState() const {
        quazar::TrackState t;
        t.hz = uiHz.load(std::memory_order_relaxed);
        t.confidence = uiConfidence.load(std::memory_order_relaxed);
        t.level = uiLevel.load(std::memory_order_relaxed);
        t.voiced = uiVoiced.load(std::memory_order_relaxed);
        t.autoGainDb = uiAutoGainDb.load(std::memory_order_relaxed);
        return t;
    }
    double sampleRateNow() const { return rateForUi.load(); }
    // The spectrum's feed: the delayed dry signal and what QUAZAR adds (both mono).
    static constexpr int kFifo = 1 << 15;
    juce::AbstractFifo fifo { kFifo };
    juce::AudioBuffer<float> fifoData { 2, kFifo };
    std::atomic<bool> midiActive { false };

private:
    void parameterChanged(const juce::String&, float) override;
    void timerCallback() override; // finishes a fit once enough was captured
    void finishFit();
    void applyParams(const quazar::Params&);
    void run(juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);
    quazar::Params readParams(bool bypassed) const;
    void applyValues(const std::function<float(juce::RangedAudioParameter&)>& valueFor);
    void setPresetName(const juce::String& name, int factory);

    quazar::Engine engine;
    std::atomic<float> uiHz { 0.0f }, uiConfidence { 0.0f }, uiLevel { 0.0f }, uiAutoGainDb { 0.0f };
    std::atomic<bool> uiVoiced { false };
    juce::AudioParameterBool* bypassParam = nullptr;
    juce::AudioBuffer<float> taps { 2, 512 };
    int reportedLatency = -1;
    std::atomic<double> rateForUi { 48000.0 };

    // MIDI mode: the notes held (lowest wins, as a bass would)
    std::vector<int> held;
    int heldVel[128] {};

    juce::String currentName { "Init" };
    int factoryIndex = 0;
    std::atomic<bool> edited { false };
    std::atomic<bool> applyingPreset { false }; // read on the audio thread when host automation arrives

    // fit capture: written by the audio thread while fitState == 1 (allocated in prepareToPlay)
    void sizeCapture(double sampleRate);
    std::vector<float> capMid, capSide; // empty until listen & fit is first used
    std::atomic<int> fitState { 0 }, capWrite { 0 }, capLen { 0 }; // fitState: 0 idle, 1 listening, 2 full
    quazar::FitResult fit;
    int fitCount = 0;
};
