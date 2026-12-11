#pragma once

#include "ChainedUpPresets.h"
#include "TransientEngine.h"

#include "ChainedUpLicense.h"
#include "ChainedUpMeter.h"
#include "ChainedUpState.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace SbIDs {
inline constexpr const char* mode = "mode";
inline constexpr const char* depth = "depth";
inline constexpr const char* sensitivity = "sensitivity";
inline constexpr const char* sharpness = "sharpness";
inline constexpr const char* decay = "decay";
inline constexpr const char* tilt = "decay_tilt";
inline constexpr const char* stereo = "stereo";
inline constexpr const char* link = "link";
inline constexpr const char* balA = "bal_a";
inline constexpr const char* balB = "bal_b";
inline constexpr const char* mix = "mix";
inline constexpr const char* trim = "trim";
inline constexpr const char* delta = "delta";
inline constexpr const char* window = "window";
inline constexpr const char* hires = "hires";
inline constexpr const char* bypass = "bypass";
// multiband range: transients are only processed between the low and high cut (each can be off)
inline constexpr const char* loCutOn = "lo_cut_on";
inline constexpr const char* loCut = "lo_cut";
inline constexpr const char* hiCutOn = "hi_cut_on";
inline constexpr const char* hiCut = "hi_cut";
} // namespace SbIDs

class StarburztProcessor : public juce::AudioProcessor {
public:
    StarburztProcessor();
    ~StarburztProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { latencyReporter.release(); }
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    cua::LicenceGate licence; // locked until activated (or on trial)
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return presets->numFactory(); }
    int getCurrentProgram() override { return juce::jmax(0, presets->factoryIndex()); }
    void setCurrentProgram(int index) override { presets->loadFactory(index); }
    const juce::String getProgramName(int index) override {
        return juce::isPositiveAndBelow(index, presets->numFactory()) ? presets->factoryPreset(index).name : juce::String();
    }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    // ---- for the editor ----
    cua::OutputLevel outLevel; // footer LED meter
    juce::AudioProcessorValueTreeState apvts;
    juce::UndoManager undo;
    cua::PresetManager& presetManager() { return *presets; }
    umbra::TripleBuffer<starburzt::Frame>& analysis() { return engine.analysis(); }
    double currentSampleRate() const { return sampleRateForUi.load(); }
    starburzt::Params readParams() const;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void process(juce::AudioBuffer<float>& buffer, bool forceBypass);
    void applyWindow();

    starburzt::TransientEngine engine;

    std::atomic<float>* p[20] {};
    juce::AudioParameterBool* bypassParam = nullptr;
    std::unique_ptr<cua::PresetManager> presets; // after apvts, so it goes first

    // dry path for bypass, delayed by the latency so bypass never shifts timing
    std::vector<std::vector<float>> bypassRing, bypassScratch;
    int bypassPos = 0, scratchSize = 0, numMainChannels = 2;
    double bypassMix = 0.0, bypassStep = 0.0;
    std::atomic<double> sampleRateForUi { 48000.0 };
    cua::LatencyReporter latencyReporter { *this };
};
