#pragma once

#include "Ducker.h"

#include "ChainedUpLicense.h"
#include "ChainedUpMeter.h"
#include "ChainedUpPresets.h"
#include "ChainedUpState.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace TzIds {
inline constexpr const char* depth = "depth";
inline constexpr const char* threshold = "threshold";
inline constexpr const char* range = "range";
inline constexpr const char* precision = "precision";
inline constexpr const char* attack = "attack";
inline constexpr const char* hold = "hold";
inline constexpr const char* release = "release";
inline constexpr const char* lookahead = "lookahead";
inline constexpr const char* mix = "mix";
inline constexpr const char* delta = "delta";
inline constexpr const char* listen = "listen";
inline constexpr const char* output = "output";
inline constexpr const char* bypass = "bypass";
inline constexpr const char* trigger = "trigger";
inline constexpr const char* curve = "curve";
inline constexpr const char* length = "length";
inline constexpr const char* split = "split";
inline constexpr const char* splitFreq = "split_freq";
} // namespace TzIds

// Presets and A/B. The drawn curve is not a parameter, so redrawing it has to set the "*" itself.
class TranzitPresets : public cua::PresetManager {
public:
    using PresetManager::PresetManager;
    bool edited() const override { return PresetManager::edited() || curveEdited.load(); }
    void loadFactory(int i) override { PresetManager::loadFactory(i); curveEdited = false; }
    bool loadUser(const juce::File& f) override { const bool ok = PresetManager::loadUser(f); if (ok) curveEdited = false; return ok; }
    bool saveUser(const juce::String& n) override { const bool ok = PresetManager::saveUser(n); if (ok) curveEdited = false; return ok; }
    std::atomic<bool> curveEdited { false };
};

class TranzitAudioProcessor : public juce::AudioProcessor {
public:
    // Lookahead choices (ms). Index is the parameter value.
    static constexpr float kLookaheads[] = { 0.0f, 2.0f, 5.0f, 10.0f, 20.0f };
    // Curve lengths in beats, for "1/16" .. "1/1" (a quarter note is one beat).
    static constexpr float kLengths[] = { 0.25f, 0.5f, 1.0f, 2.0f, 4.0f };

    TranzitAudioProcessor();

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    cua::LicenceGate licence; // locked until activated (or on trial)
    void reset() override { ducker.reset(); }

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
    cua::OutputLevel outLevel; // footer LED meter
    juce::UndoManager undo; // before apvts, which keeps a pointer to it
    juce::AudioProcessorValueTreeState apvts;
    TranzitPresets& presetManager() { return *presets; }
    const tranzit::Ducker& engine() const { return ducker; }
    int popScope(tranzit::ScopeFrame* out, int maxFrames) { return ducker.popScope(out, maxFrames); }

    // The curve shown in the editor (message thread): the selected preset, or the drawn one.
    tranzit::CurveShape shapeForDisplay() const;
    // The editor drew a new curve (message thread): it becomes the Custom curve.
    void editCurve(const tranzit::CurveShape& shape);
    // The Custom curve as text ("" = the default Pump shape). Setting it leaves the curve
    // parameter alone and goes into the current undo transaction.
    juce::String drawnCurve() const { return apvts.state.getProperty("curvePoints").toString(); }
    void setDrawnCurve(const juce::String&);
    void recordCurveEdit(const juce::String& before); // after editCurve calls: one undo step back to `before`
    tranzit::Curve selectedCurve() const;
    bool sidechainConnected() const { return scConnected.load(std::memory_order_relaxed); }
    double currentSampleRate() const { return sampleRateForUi.load(); }

    // Raw audio for the spectrum view: mono bass in (before ducking), bass out and the kick
    // (sidechain), in rings the editor reads from the message thread. The audio thread only
    // copies samples in and bumps 'written'; the FFTs run in the editor.
    struct SpectrumTap {
        static constexpr int kSize = 65536, kMask = kSize - 1; // ~1.4 s at 48 kHz
        std::vector<float> in = std::vector<float>(kSize), out = std::vector<float>(kSize), kick = std::vector<float>(kSize);
        std::atomic<long long> written { 0 };
    };
    const SpectrumTap& spectrumTap() const { return tap; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

private:
    void run(juce::AudioBuffer<float>&, bool forceBypass);
    tranzit::DuckerParams readParams(bool bypassed) const;

    tranzit::Ducker ducker;
    cua::CleanSidechain scClean;
    std::atomic<float>* depth = nullptr; std::atomic<float>* threshold = nullptr; std::atomic<float>* range = nullptr;
    std::atomic<float>* precision = nullptr;
    std::atomic<float>* attack = nullptr; std::atomic<float>* hold = nullptr; std::atomic<float>* release = nullptr;
    std::atomic<float>* lookahead = nullptr; std::atomic<float>* mix = nullptr; std::atomic<float>* delta = nullptr;
    std::atomic<float>* listen = nullptr; std::atomic<float>* output = nullptr; std::atomic<float>* bypass = nullptr;
    std::atomic<float>* trigger = nullptr; std::atomic<float>* curve = nullptr; std::atomic<float>* length = nullptr;
    std::atomic<float>* split = nullptr; std::atomic<float>* splitFreq = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    void storeCustom(const tranzit::CurveShape& shape);
    struct CurveEdit;
    void applyDrawnCurve(const juce::String&);

    // curves: preset tables built once; the drawn curve's table is written by the message thread
    float presetTables[(int) tranzit::Curve::Count][tranzit::CurveShape::kTableSize] {};
    tranzit::CurveShape customShape;
    std::array<std::atomic<float>, tranzit::CurveShape::kTableSize> customTable {};
    std::atomic<bool> customDirty { true };
    int lastTableCurve = -1;

    int reportedLatency = -1;
    std::atomic<bool> scConnected { false };
    std::atomic<double> sampleRateForUi { 48000.0 };
    SpectrumTap tap;
    std::unique_ptr<TranzitPresets> presets; // after apvts, so it goes first
};
