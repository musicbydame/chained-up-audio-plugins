#pragma once

#include "ChainedUpLicense.h"
#include "ChainedUpState.h"
#include "ChainedUpPresets.h"
#include "ChronozEngine.h"
#include "VocalAnalyzer.h"
#include "VocalStretcher.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include "ChainedUpMeter.h"
#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace CzIds {
inline constexpr const char* dawSync         = "daw_sync";
inline constexpr const char* targetBpm       = "target_bpm";
inline constexpr const char* bpmMode         = "bpm_mode";         // 0=Auto, 1=Manual
inline constexpr const char* sourceBpm       = "source_bpm";
inline constexpr const char* bpmMult         = "bpm_mult";         // 0=0.5x, 1=1x, 2=2x
inline constexpr const char* gridSnap        = "grid_snap";        // 0=Off, 1=1/4, 2=1/8, 3=1/16, 4=Auto
inline constexpr const char* tighten         = "tighten";          // 0..100%
inline constexpr const char* swing           = "swing";            // 0..100%
inline constexpr const char* phaseNudge      = "phase_nudge";      // -4..+4 beats
inline constexpr const char* engine          = "engine";           // 0=Vocal Pro, 1=Solo, 2=Complex
inline constexpr const char* transients      = "transients";       // 0..100%
inline constexpr const char* pitchEnable     = "pitch_enable";     // bool (default false: pure time-warp)
inline constexpr const char* pitch           = "pitch";            // -12..+12 st
inline constexpr const char* formant         = "formant";          // -12..+12 st
inline constexpr const char* preserveFormant = "preserve_formant"; // bool
inline constexpr const char* metronome       = "metronome";        // bool
inline constexpr const char* clickLevel      = "click_level";      // -24..0 dB
inline constexpr const char* loop            = "loop";             // bool
inline constexpr const char* output          = "output";           // -24..+12 dB
inline constexpr const char* bypass          = "bypass";           // bool
} // namespace CzIds

class ChronozAudioProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    static constexpr double kMaxVocalSeconds = 300.0; // up to 5-minute full acapellas

    ChronozAudioProcessor();
    ~ChronozAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void reset() override { engine_.reset(); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return presets_->numFactory(); }
    int getCurrentProgram() override { return juce::jmax(0, presets_->factoryIndex()); }
    void setCurrentProgram(int index) override { presets_->loadFactory(index); }
    const juce::String getProgramName(int index) override {
        return juce::isPositiveAndBelow(index, presets_->numFactory()) ? presets_->factoryPreset(index).name : juce::String();
    }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam_; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    cua::LicenceGate licence;
    juce::UndoManager undo;
    cua::OutputLevel outLevel; // footer LED meter
    juce::AudioProcessorValueTreeState apvts;
    mutable cua::RawParams rawParam { apvts }; // cached lookups: the audio thread reads these every block
    cua::PresetManager& presetManager() { return *presets_; }

    // ---- vocal loading & warping (message thread) ----
    void loadVocalFile(const juce::File& file, std::vector<chronoz::WarpMarker> markers = {});
    bool hasVocal() const { return sourceAudio_ != nullptr && !sourceAudio_->empty(); }
    bool isBusy() const { return loading_ || busy_.load(std::memory_order_relaxed) || resultReady_.load(); }
    juce::String vocalName() const { return sourceFile_.getFileNameWithoutExtension(); }
    juce::String lastError() const { return error_; }

    // Interactive warp marker editing (message thread)
    void moveMarker(int index, double newTargetBeat);
    void addMarkerAtBeat(double beat);
    void removeMarker(int index);
    void resetUserMarkers();
    void nudgePhase(double deltaBeats);

    // Playback / preview controls
    void togglePreview() { engine_.togglePreview(); }
    void stopPreview() { engine_.stopPreview(); }
    void seekBeat(double beat) { engine_.seekBeat(beat); }
    bool isPreviewPlaying() const { return engine_.isPreviewPlaying(); }

    // Export warped vocal as 24-bit WAV (bar-aligned for drag-and-drop into Ableton)
    juce::File exportWarpedWav();
    bool saveWarpedWavTo(const juce::File& dest);

    // Display snapshot (message thread)
    struct DisplayData {
        std::vector<float> waveLo;
        std::vector<float> waveHi;
        std::vector<chronoz::WarpMarker> markers;
        std::vector<double> onsetBeats; // warped onset beat positions
        double detectedBpm = 120.0;
        double effectiveSourceBpm = 120.0;
        double targetBpm = 128.0;
        double confidence = 0.0;
        double totalBeats = 16.0;
        double preErrMs = 0.0;
        double postErrMs = 0.0;
        int serial = 0;
    };
    const DisplayData& displayData() const { return display_; }
    juce::ChangeBroadcaster stateChanged;

    chronoz::ChronozEngine::UiState& uiState() { return engine_.ui; }
    double activeTargetBpm() const;
    double hostBpmNow() const { return hostBpm_.load(std::memory_order_relaxed); }

private:
    struct RenderKey {
        double targetBpm = 128.0;
        int bpmMode = 0;
        double sourceBpm = 120.0;
        int bpmMult = 1;
        int gridSnap = 4;
        float tighten = 100.0f;
        float swing = 0.0f;
        float phaseNudge = 0.0f;
        int engine = 0;
        float transients = 85.0f;
        bool pitchEnable = false;
        float pitch = 0.0f;
        float formant = 0.0f;
        bool preserveFormant = true;
        int userMarkerSerial = 0;
        int sourceSerial = 0;

        bool operator==(const RenderKey& o) const;
        bool operator!=(const RenderKey& o) const { return !(*this == o); }
    };

    RenderKey currentRenderKey() const;
    chronoz::AnalysisConfig readAnalysisConfig() const;
    chronoz::StretchConfig readStretchConfig() const;
    void timerCallback() override;
    void startBackgroundWarp(const RenderKey& key, bool fullAnalysis);
    void installCompletedClip();
    void updateDisplayFrom(const chronoz::WarpedClip& clip, const chronoz::AnalysisResult& analysis);

    juce::AudioParameterBool* bypassParam_ = nullptr;
    std::unique_ptr<cua::PresetManager> presets_;
    // The decoder owns its buffers until publication. No job retains a processor pointer.
    struct Load {
        juce::File file;
        std::vector<chronoz::WarpMarker> markers;
        std::shared_ptr<chronoz::AudioData> audio;
        juce::String error;
        std::atomic<bool> cancelled { false }, done { false };
        void decode();
    };
    std::unique_ptr<juce::ThreadPool> decoder_;
    std::shared_ptr<Load> loading_;
    void finishLoading();
    chronoz::ChronozEngine engine_;

    std::atomic<double> hostBpm_ { 128.0 };
    double sampleRate_ = 48000.0;

    // Source & analysis state (message thread owns writes)
    juce::File sourceFile_;
    juce::String error_;
    std::shared_ptr<chronoz::AudioData> sourceAudio_;
    chronoz::AnalysisResult analysis_;
    std::vector<chronoz::WarpMarker> userMarkers_;
    int sourceSerial_ = 0;
    int userMarkerSerial_ = 0;
    // Host saves read the queued restore, pending load or active file and markers under this lock.
    // Message-thread writers hold it for changes to those fields. The audio thread never takes it.
    std::mutex vocalMutex_;
    void startLoading(const juce::File& file, std::vector<chronoz::WarpMarker> markers);
    // Session restore: the vocal and its markers change together. A missing or unreadable file (or no
    // path) clears the vocal but keeps the path and markers, so the next save doesn't lose them.
    void restoreVocal(const juce::String& path, std::vector<chronoz::WarpMarker> markers);
    void clearVocal();

    // A restore waiting for the message thread: saves made before it runs write this instead
    bool restorePending_ = false;
    int restoreGen_ = 0;
    juce::String restorePath_;
    std::vector<chronoz::WarpMarker> restoreMarkers_;

    // Active & retired warped clips (lock-free audio thread handoff): a retired one is freed once no block runs
    std::atomic<bool> inBlock_ { false };
    std::unique_ptr<chronoz::WarpedClip> activeClip_;
    std::vector<std::unique_ptr<chronoz::WarpedClip>> retiredClips_;

    // Background worker
    std::thread worker_;
    std::atomic<bool> cancelWorker_ { false };
    std::atomic<bool> busy_ { false };
    std::atomic<bool> resultReady_ { false };
    std::mutex resultMutex_;
    std::unique_ptr<chronoz::WarpedClip> pendingClip_;
    chronoz::AnalysisResult pendingAnalysis_;
    juce::String pendingError_;

    RenderKey lastRenderedKey_;
    RenderKey lastSeenKey_;
    int debounceTicks_ = 0;
    bool pendingFullAnalysis_ = false; // until a clip made from the current vocal is installed
    DisplayData display_;

    JUCE_DECLARE_WEAK_REFERENCEABLE(ChronozAudioProcessor)
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ChronozAudioProcessor)
};
