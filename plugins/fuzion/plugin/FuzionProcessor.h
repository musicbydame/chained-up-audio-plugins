#pragma once

#include "ChainedUpPresets.h"
#include "FuzionEngine.h"

#include "ChainedUpLicense.h"
#include "ChainedUpState.h"
#include "ChainedUpMeter.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace FzIds {
inline constexpr const char* mode = "mode";
inline constexpr const char* xover = "xover";
inline constexpr const char* thresh = "threshold";
inline constexpr const char* ratio = "ratio";
inline constexpr const char* attack = "attack";
inline constexpr const char* release = "release";
inline constexpr const char* autoRel = "auto_release";
inline constexpr const char* link = "link";
inline constexpr const char* focus = "focus";
inline constexpr const char* follow = "follow";
inline constexpr const char* smooth = "smooth";
inline constexpr const char* align = "align";
inline constexpr const char* bridge = "bridge";
inline constexpr const char* glue = "glue";
inline constexpr const char* monoSub = "mono_sub";
inline constexpr const char* taper = "taper";
inline constexpr const char* mix = "mix";
inline constexpr const char* output = "output";
inline constexpr const char* autoGain = "auto_gain";
inline constexpr const char* listen = "listen";
inline constexpr const char* bypass = "bypass";
} // namespace FzIds

// FUZION: glues a sub and a mid/top bass into one sound (see FuzionEngine.h for the signal flow).
class FuzionAudioProcessor : public juce::AudioProcessor {
public:
    FuzionAudioProcessor();
    ~FuzionAudioProcessor() override = default;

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
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::UndoManager undo;
    cua::OutputLevel outLevel; // footer LED meter
    juce::AudioProcessorValueTreeState apvts;
    mutable cua::RawParams rawParam { apvts }; // cached lookups: the audio thread reads these every block
    cua::PresetManager& presetManager() { return *presets; }

    // ---- UI (message thread) ----
    int popScope(fuzion::ScopeFrame* out, int maxFrames) { return engine.popScope(out, maxFrames); }
    const fuzion::Meters& meters() const { return engine.meters; }
    const fuzion::BandTap& bandTap() const { return engine.bandTap(); } // band audio for the spectrum lane
    double sampleRateNow() const { return rateForUi.load(); }
    bool sidechainConnected() const { return scConnected.load(); }
    bool layersMode() const { return apvts.getRawParameterValue(FzIds::mode)->load() > 0.5f; }
    // Sets ALIGN to the rotation that lines the layers up best right now (one undo step).
    // False if there isn't enough of both layers playing to tell.
    bool autoAlign();

private:
    void run(juce::AudioBuffer<float>&, bool forceBypass);
    fuzion::Params readParams() const;

    fuzion::Engine engine;
    juce::AudioParameterBool* bypassParam = nullptr;
    std::unique_ptr<cua::PresetManager> presets; // after apvts, so it goes first
    std::atomic<double> rateForUi { 48000.0 };
    std::atomic<bool> scConnected { false };
    // bypass crossfade (the engine keeps running so switching back is seamless)
    juce::AudioBuffer<float> dryCopy;
    cua::CleanSidechain scClean;
    float bypassMix = 0.0f, bypassStep = 0.001f;
};
