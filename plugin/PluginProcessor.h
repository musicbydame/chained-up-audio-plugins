#pragma once

#include "DynamicEq.h"
#include "Suppressor.h"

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
inline constexpr const char* mix = "mix";
inline constexpr const char* delta = "delta";
inline constexpr const char* output = "output";
inline constexpr const char* stereo = "stereo";
inline constexpr const char* link = "link";
inline constexpr const char* sidechain = "sidechain";
inline constexpr const char* quality = "quality";
inline constexpr const char* bypass = "bypass";

// Band parameters: "b<n>_<name>", n = 1..8
inline juce::String band(int index, const char* name) { return "b" + juce::String(index + 1) + "_" + name; }
} // namespace ParamIDs

class UmbraAudioProcessor : public juce::AudioProcessor {
public:
    UmbraAudioProcessor();
    ~UmbraAudioProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }

    // ---- for the editor ----
    juce::AudioProcessorValueTreeState apvts;
    umbra::TripleBuffer<umbra::AnalysisFrame>& analysis() { return suppressor.analysis(); }
    float bandDynamicGainDb(int i) const { return eq.dynamicGainDb(i); }
    double currentSampleRate() const { return sampleRateForUi.load(); }
    umbra::BandParams readBand(int i) const;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void process(juce::AudioBuffer<float>& buffer, bool forceBypass);
    void processChunk(float* const* io, int numCh, const float* const* sc, int numSc, int n, bool bypassed);
    umbra::SuppressorParams readSuppressor() const;
    void applyQuality();

    umbra::Suppressor suppressor;
    umbra::DynamicEq eq;

    struct BandRefs {
        std::atomic<float>* on; std::atomic<float>* type; std::atomic<float>* freq; std::atomic<float>* gain;
        std::atomic<float>* q; std::atomic<float>* slope; std::atomic<float>* dyn; std::atomic<float>* thr;
        std::atomic<float>* range; std::atomic<float>* att; std::atomic<float>* rel; std::atomic<float>* autorel;
    };
    BandRefs bandRefs[umbra::DynamicEq::kNumBands] {};
    std::atomic<float>* p[17] {};
    juce::AudioParameterBool* bypassParam = nullptr;

    // dry path for bypass, delayed by the plug-in latency so bypass never shifts timing
    std::vector<std::vector<float>> bypassRing, bypassScratch;
    int bypassPos = 0, scratchSize = 0, numMainChannels = 2;
    double bypassMix = 0.0, bypassStep = 0.0;
    std::atomic<double> sampleRateForUi { 48000.0 };
};
