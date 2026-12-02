#pragma once

#include "DeMaster.h"
#include "Loudness.h"
#include "RefPlayer.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include "ChainedUpLicense.h"
#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

namespace EzIds {
inline constexpr const char* ab = "ab";             // false: your mix, true: the reference
inline constexpr const char* slot = "slot";
inline constexpr const char* demaster = "demaster";
inline constexpr const char* amount = "amount";
inline constexpr const char* match = "match";      // off: the reference plays at its own level
inline constexpr const char* trim = "trim";
inline constexpr const char* window = "window";
inline constexpr const char* mono = "mono";
inline constexpr const char* bypass = "bypass";
} // namespace EzIds

// One loaded reference: the decoded audio, a waveform overview and its whole-song loudness.
struct RefTrack {
    static constexpr int kOverview = 1600; // overview columns
    eclipze::RefAudio audio;
    eclipze::RefPlayer player; // prepared for the host's rate
    juce::String name, path;
    double wholeLufs = eclipze::kSilenceLufs;
    std::vector<float> peakLo, peakHi, rms; // overview, per column (mono sum)

    // Builds the overview and measures the loudness (any thread).
    static std::unique_ptr<RefTrack> make(eclipze::RefAudio&& audio, const juce::String& name, const juce::String& path);
    // Decodes a file (any thread). Empty with `error` set on failure.
    static std::unique_ptr<RefTrack> decode(const juce::File& file, juce::String& error);
};

// ECLIPZE: an insert for the end of the master chain. It plays a reference track in time with
// the host, and switches between your mix and the reference with both at the same loudness.
// With level match on, the louder of the two is turned down to the quieter, measured the same way
// (EBU R128 over a sliding window) on what you actually hear. With it off (the default) the
// reference goes straight to the output at its own level, the way it was released. De-master takes some of the reference's mastering
// back out first, so an unmastered mix is compared with something closer to its own stage.
class EclipzeAudioProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    static constexpr int kSlots = 4;
    static constexpr double kWindows[] = { 3.0, 10.0, 30.0 }; // "match over" choices, seconds

    EclipzeAudioProcessor();
    ~EclipzeAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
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

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    juce::AudioProcessorValueTreeState apvts;

    // ---- references (message thread) ----
    void loadReference(int index, const juce::File& file, double startOffset = 0.0); // decodes in the background
    void installReference(int index, std::unique_ptr<RefTrack>, double startOffset = 0.0); // takes effect at the next block
    void clearReference(int index);
    const RefTrack* track(int index) const { return owned[(size_t) index].get(); }
    bool isLoading(int index) const { return loading[(size_t) index]; }
    juce::String lastError() const { return error; }
    // Line the reference up so that `refSeconds` plays at the host's current position.
    void cueReference(int index, double refSeconds);
    int currentSlot() const;
    juce::ChangeBroadcaster tracksChanged;

    // ---- meters (any thread) ----
    struct Readout {
        std::atomic<float> mixLufs { -200 }, refLufs { -200 };    // over the match window
        std::atomic<float> mixShort { -200 }, refShort { -200 };  // short-term, before matching
        std::atomic<float> mixGainDb { 0 }, refGainDb { 0 };      // what matching applies
        std::atomic<float> boostDb { 0 };                         // de-master's gain right now
        std::atomic<float> refPos { -1 };                         // seconds into the reference, -1 if none
        std::atomic<float> refOverMixDb { 0 };                    // how much louder the reference is (measured)
        std::atomic<bool> playing { false }, matched { false }, matchOn { false };
    } readout;

    // Copies of the mix and the reference as you hear them (mono, after matching), for the
    // editor's spectrum. Written by the audio thread before the output is mixed; only read by
    // the UI, so it never changes the sound.
    struct SpectrumTap {
        static constexpr int kSize = 32768, kMask = kSize - 1; // ~0.7 s at 48 kHz
        std::vector<float> mix = std::vector<float>(kSize), ref = std::vector<float>(kSize);
        std::atomic<long long> written { 0 };
    };
    const SpectrumTap& spectrumTap() const { return tap; }
    double sampleRateNow() const { return hostRate.load(); }

private:
    void run(juce::AudioBuffer<float>&, bool bypassed);
    void timerCallback() override; // frees replaced tracks once the audio thread is done with them
    void retire(std::unique_ptr<RefTrack>);

    std::atomic<float>* ab = nullptr; std::atomic<float>* slot = nullptr; std::atomic<float>* demaster = nullptr;
    std::atomic<float>* amount = nullptr; std::atomic<float>* match = nullptr; std::atomic<float>* trim = nullptr; std::atomic<float>* window = nullptr;
    std::atomic<float>* mono = nullptr; std::atomic<float>* bypass = nullptr;
    juce::AudioParameterBool* bypassParam = nullptr;

    // tracks: owned by the message thread; the audio thread reads `live`
    std::array<std::unique_ptr<RefTrack>, kSlots> owned;
    std::array<std::atomic<RefTrack*>, kSlots> live {};
    std::array<std::atomic<double>, kSlots> offset {}; // host seconds where the reference starts
    std::array<bool, kSlots> loading {};
    std::array<int, kSlots> loadGen {};
    std::vector<std::unique_ptr<RefTrack>> graveyard;
    std::atomic<bool> inBlock { false };
    juce::String error;
    juce::ThreadPool loader { juce::ThreadPoolOptions().withThreadName("ECLIPZE loader").withNumberOfThreads(1) };

    // audio thread state
    eclipze::LoudnessMeter mixMeter, refMeter;
    eclipze::DeMaster deMaster;
    static constexpr int kChunk = 256;
    juce::AudioBuffer<float> refBuf { 2, kChunk };
    double fs = 48000.0;
    std::atomic<double> hostRate { 48000.0 }, hostSeconds { 0.0 };
    double freeRunSeconds = 0.0;
    float gMix = 1.0f, gRef = 1.0f, xfade = 0.0f;
    double targetMixDb = 0.0, targetRefDb = 0.0;
    int lastSlot = -1;
    const RefTrack* lastTrack = nullptr;
    SpectrumTap tap;

    JUCE_DECLARE_WEAK_REFERENCEABLE(EclipzeAudioProcessor)
};
