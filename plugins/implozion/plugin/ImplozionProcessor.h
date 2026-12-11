#pragma once

#include "ChainedUpPresets.h"
#include "ImplozionEngine.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include "ChainedUpLicense.h"
#include "ChainedUpState.h"
#include "ChainedUpMeter.h"
#include <juce_audio_processors/juce_audio_processors.h>

namespace IzIds {
inline constexpr const char* liveListen = "live_listen"; // off: sample mode (the default)
inline constexpr const char* trigger = "trigger";
inline constexpr const char* space = "space";
inline constexpr const char* decay = "decay";
inline constexpr const char* tone = "tone";
inline constexpr const char* width = "width";
inline constexpr const char* lowCut = "low_cut";
inline constexpr const char* length = "length";
inline constexpr const char* freeTime = "time";
inline constexpr const char* tension = "tension";
inline constexpr const char* sweep = "sweep";
inline constexpr const char* gap = "gap";
inline constexpr const char* source = "source";
inline constexpr const char* threshold = "threshold";
inline constexpr const char* spacing = "spacing";
inline constexpr const char* level = "level";
inline constexpr const char* hit = "hit";
inline constexpr const char* output = "output";
inline constexpr const char* maxLen = "max_length";
inline constexpr const char* bypass = "bypass";
inline constexpr const char* fx = "fx";
inline constexpr const char* fxAmount = "fx_amount";
inline constexpr const char* tremDepth = "trem_depth";
inline constexpr const char* tremRate = "trem_rate";
inline constexpr const char* tremShape = "trem_shape";
inline constexpr const char* tremAccel = "trem_accel";
} // namespace IzIds

// IMPLOZION: reverse-reverb risers that land exactly on the hit (see ImplozionEngine.h).
class ImplozionAudioProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    static constexpr double kMaxLengths[] = { 2.0, 4.0, 8.0 };
    static constexpr double kLengthBeats[] = { 0.25, 0.5, 1.0, 2.0, 4.0, 8.0, 0.0 }; // last = free (seconds)
    static constexpr double kMaxSampleSeconds = 20.0;
    static constexpr double kTremBeats[] = { 1.0, 0.5, 1.0 / 3.0, 0.25, 1.0 / 6.0, 0.125 }; // 1/4 .. 1/32

    ImplozionAudioProcessor();
    ~ImplozionAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override { latencyReporter.release(); }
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
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::UndoManager undo;
    cua::OutputLevel outLevel; // footer LED meter
    juce::AudioProcessorValueTreeState apvts;
    mutable cua::RawParams rawParam { apvts }; // cached lookups: the audio thread reads these every block
    cua::PresetManager& presetManager() { return *presets; }

    // ---- sample mode (message thread) ----
    void loadSample(const juce::File&);                  // decodes and renders in the background
    void previewSample() { engine.previewSample(); }
    bool hasSample() const { return current != nullptr; }
    bool sampleBusy() const { return busy; }
    juce::String sampleName() const { return sampleFile.getFileNameWithoutExtension(); }
    juce::String lastError() const { return error; }
    // Writes the current riser (and the sample after it if withHit) as a 24-bit WAV in
    // ~/Music/Chained Up Audio/IMPLOZION and returns it (an invalid File on failure).
    juce::File exportRiser(bool withHit);
    struct SampleView {
        std::vector<float> riserLo, riserHi, hitLo, hitHi;
        std::vector<float> specDb;    // the riser's average spectrum (implozion::kSpecPoints)
        std::vector<uint8_t> spectro; // its spectrogram (kSpecCols x kSpecPoints)
        double riserSec = 0.0, hitSec = 0.0;
        int serial = 0;
    };
    const SampleView& sampleView() const { return view; }
    juce::ChangeBroadcaster sampleChanged;

    // ---- display (any thread) ----
    implozion::Engine::Ui& ui() { return engine.ui; }
    implozion::Engine::Shown liveShown() const { return engine.shown(); }
    int liveShownSerial() const { return engine.shownSerial(); }
    double riserSeconds() const;      // the riser length the settings give now
    double bpmNow() const { return bpm.load(); }
    double latencySeconds() const { return engine.latencySamples() / juce::jmax(1.0, getSampleRate()); }
    bool sampleMode() const { return apvts.getRawParameterValue(IzIds::liveListen)->load() < 0.5f; }

private:
    void run(juce::AudioBuffer<float>&, juce::MidiBuffer&, bool bypassed);
    implozion::RenderParams readRender() const;
    implozion::LiveParams readLive(bool bypassed) const;
    void timerCallback() override; // re-renders the sample's riser when settings change; frees old ones
    void decodeSample(const juce::File&);
    void startSampleRender(const juce::File&, std::shared_ptr<const implozion::SampleAudio>);
    void sampleFailed(const juce::String&);
    void install(std::unique_ptr<implozion::SampleSource>);
    uint64_t renderSignature() const;

    implozion::Engine engine;
    juce::AudioParameterBool* bypassParam = nullptr;
    std::unique_ptr<cua::PresetManager> presets; // after apvts, so it goes first
    std::atomic<double> bpm { 120.0 };
    int appliedMaxLen = -1;
    std::array<int, 256> notePositions {};

    // sample mode
    juce::File sampleFile;
    std::unique_ptr<implozion::SampleSource> current;
    std::vector<std::unique_ptr<implozion::SampleSource>> graveyard;
    bool busy = false;
    uint64_t renderedSignature = 0, pendingSignature = 0;
    int stableTicks = 0;
    uint64_t generation = 0;
    juce::String error;
    SampleView view;
    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName("IMPLOZION render").withNumberOfThreads(1) };

    JUCE_DECLARE_WEAK_REFERENCEABLE(ImplozionAudioProcessor)
    cua::LatencyReporter latencyReporter { *this };
};
