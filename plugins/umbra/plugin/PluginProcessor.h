#pragma once

#include "ChainedUpPresets.h"
#include "Suppressor.h"

#include "ChainedUpLicense.h"
#include "ChainedUpMeter.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace ParamIDs {
inline constexpr const char* resOn = "res_on";
inline constexpr const char* depth = "depth";
inline constexpr const char* sharpness = "sharpness";
inline constexpr const char* selectivity = "selectivity";
inline constexpr const char* attack = "attack";
inline constexpr const char* release = "release";
inline constexpr const char* mode = "mode";
inline constexpr const char* focusLo = "focus_lo";
inline constexpr const char* focusHi = "focus_hi";
// each range edge can be switched off (on by default, as the range always used to apply)
inline constexpr const char* focusLoOn = "focus_lo_on";
inline constexpr const char* focusHiOn = "focus_hi_on";
inline constexpr const char* mix = "mix";
inline constexpr const char* delta = "delta";
inline constexpr const char* output = "output";
inline constexpr const char* stereo = "stereo";
inline constexpr const char* link = "link";
inline constexpr const char* sidechain = "sidechain";
inline constexpr const char* quality = "quality";
inline constexpr const char* bypass = "bypass";
inline constexpr const char* skirt = "focus_skirt"; // V6: range edge steepness, 0 = "12", 1 = "24"
} // namespace ParamIDs

class UmbraAudioProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    UmbraAudioProcessor();
    ~UmbraAudioProcessor() override { stopTimer(); }

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { stopTimer(); }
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

    // the factory presets double as host programs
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
    juce::UndoManager undo; // before apvts, which records into it
    cua::OutputLevel outLevel; // footer LED meter
    juce::AudioProcessorValueTreeState apvts;
    cua::PresetManager& presetManager() { return *presets; }
    umbra::TripleBuffer<umbra::AnalysisFrame>& analysis() { return suppressor.analysis(); }
    double currentSampleRate() const { return sampleRateForUi.load(); }

    // V6 has no resonance on/off button. Sessions saved with it off must stay silent-neutral, so
    // BYPASS reads as lit while res_on is off, and un-bypassing switches res_on on.
    bool bypassLit() const { return p[pBypassIdx]->load() > 0.5f || p[pResOnIdx]->load() < 0.5f; }
    void setBypassLit(bool on);
    static constexpr int pResOnIdx = 0, pBypassIdx = 16; // order of kGlobalIds in the .cpp

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void process(juce::AudioBuffer<float>& buffer, bool forceBypass);
    void processChunk(float* const* io, int numCh, const float* const* sc, int numSc, int n, bool bypassed);
    umbra::SuppressorParams readSuppressor() const;
    void applyQuality();
    void timerCallback() override;
    std::atomic<int> pendingLatency { -1 };
    juce::CriticalSection latencyReportLock; // only prepareToPlay and the message thread

    umbra::Suppressor suppressor;
    std::atomic<float>* p[20] {};
    juce::AudioParameterBool* bypassParam = nullptr;
    std::unique_ptr<cua::PresetManager> presets; // after apvts, so it goes first

    // dry path for bypass, delayed by the plug-in latency so bypass never shifts timing
    std::vector<std::vector<float>> bypassRing, bypassScratch;
    int bypassPos = 0, scratchSize = 0, numMainChannels = 2;
    double bypassMix = 0.0, bypassStep = 0.0;
    std::atomic<double> sampleRateForUi { 48000.0 };
};
