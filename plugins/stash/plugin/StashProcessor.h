#pragma once

#include "AuditionEngine.h"
#include "ChainedUpLicense.h"
#include "ChainedUpPresets.h"
#include "ChainedUpState.h"
#include "LibraryExporter.h"
#include "LibraryIndex.h"
#include "LibraryScanner.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include "ChainedUpMeter.h"
#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace VzIds {
inline constexpr const char* dawSync      = "daw_sync";
inline constexpr const char* targetBpm    = "target_bpm";
inline constexpr const char* loopMode     = "loop_mode";     // 0=Auto, 1=Loop, 2=One-Shot
inline constexpr const char* autoPlay     = "auto_play";
inline constexpr const char* pitch        = "pitch";         // -12..+12 st
inline constexpr const char* auditionGain = "audition_gain"; // -36..+6 dB
inline constexpr const char* output       = "output";        // -24..+12 dB
inline constexpr const char* bypass       = "bypass";
} // namespace VzIds

class StashAudioProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    StashAudioProcessor();
    ~StashAudioProcessor() override;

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

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Default"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override { return bypassParam_; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    cua::LicenceGate licence;
    cua::OutputLevel outLevel; // footer LED meter
    juce::UndoManager undo; // before apvts, which keeps a pointer to it
    juce::AudioProcessorValueTreeState apvts;
    mutable cua::RawParams rawParam { apvts }; // cached lookups: the audio thread reads these every block
    cua::PresetManager& presetManager() { return *presets_; }

    // ---- Default macOS folders ----
    static juce::File defaultSpliceDir();
    static juce::File defaultICloudDir();
    static juce::File storageDir();

    // ---- Source management (thread-safe snapshot read + message thread edits) ----
    std::vector<stash::SourceFolder> getSources() const;
    std::vector<int> getSourceCounts() const;
    bool hasSourcePath(const juce::File& dir) const;
    bool addSourceFolder(const juce::File& dir, const juce::String& label = {});
    void removeSourceFolder(std::size_t index);

    // ---- Library query & overrides ----
    struct LibrarySnapshot {
        std::vector<stash::FacetItem> authors;
        std::vector<stash::FacetItem> packs;
        std::vector<stash::FacetItem> forms;
        std::vector<stash::FacetItem> categories;
        std::vector<int> matchingIndices;
        std::vector<stash::SampleRecord> records; // full records (kept concise per snapshot only when serial changes)
        std::vector<std::string> uniquePackTypes;
        std::vector<std::string> uniqueKeys;
        int totalCount = 0;
        int authorCount = 0;
        int packCount = 0;
        int loopCount = 0;
        int oneShotCount = 0;
        int cloudOnlyCount = 0;
    };

    void queryLibrary(const stash::FilterState& filter,
                      std::vector<stash::FacetItem>& outAuthors,
                      std::vector<stash::FacetItem>& outPacks,
                      std::vector<stash::FacetItem>& outForms,
                      std::vector<stash::FacetItem>& outCategories,
                      std::vector<stash::FacetItem>& outSubTypes,
                      std::vector<stash::SampleRecord>& outMatchingRows,
                      std::vector<std::string>& outPackTypes,
                      std::vector<std::string>& outKeys,
                      int& outTotal,
                      int& outAuthorsTotal,
                      int& outPacksTotal) const;

    bool findSampleById(const std::string& id, stash::SampleRecord& out) const;
    std::vector<stash::SampleRecord> collectExportRecords(const stash::FilterState& filter,
                                                           int scopeMode,
                                                           const std::string& selectedAuthor,
                                                           const std::string& selectedPack) const;

    void applySampleOverride(const std::string& id, const stash::SampleOverride& ov);
    void applyPackOverride(const std::string& oldAuthor,
                           const std::string& oldPack,
                           const std::string& newAuthor,
                           const std::string& newPack,
                           const std::string& newPackType);
    bool toggleFavorite(const std::string& id);

    // ---- Background scanning ----
    void startScan();
    void cancelScan();
    void rescanIfOutdated(); // sorts a library from an older version again, once
    bool isScanning() const { return scanning_.load(std::memory_order_relaxed); }
    stash::ScanProgress scanProgress() const;
    juce::String lastScanSummary() const;

    // ---- Background organized export ----
    void startExport(const juce::File& destDir,
                     std::vector<stash::SampleRecord> records,
                     stash::ExportLayout layout,
                     stash::ExportMode mode);
    void cancelExport();
    bool isExporting() const { return exporting_.load(std::memory_order_relaxed); }
    stash::ExportProgress exportProgress() const;
    stash::ExportStats lastExportStats() const;

    // ---- Auditioning & waveform display ----
    void selectSample(const std::string& id, bool triggerPlayback);
    void togglePlay();
    void stopPreview();
    void seekNormalized(double norm01);
    bool isPreviewPlaying() const { return engine_.isPlaying(); }

    std::string selectedSampleId() const;
    bool selectedSampleRecord(stash::SampleRecord& out) const;
    juce::String auditionStatus() const;

    struct WaveformSnapshot {
        std::vector<float> waveLo;
        std::vector<float> waveHi;
        std::vector<float> waveRms;
        double durationSec = 0.0;
        int sampleRate = 0;
        int numChannels = 0;
        int serial = 0;
    };
    WaveformSnapshot waveformSnapshot() const;

    stash::AuditionEngine::UiState& uiState() { return engine_.ui; }
    double activeTargetBpm() const;
    double hostBpmNow() const { return hostBpm_.load(std::memory_order_relaxed); }

    int librarySerial() const { return librarySerial_.load(std::memory_order_relaxed); }
    stash::FilterState currentFilterState() const;
    void setFilterState(const stash::FilterState& fs);

    /// Deterministic snapshot / headless verification demo population
    void loadDemoLibraryForSnapshot();

    juce::ChangeBroadcaster libraryChanged;
    juce::ChangeBroadcaster waveformChanged;

private:
    void timerCallback() override;
    void persistSourcesLocked() const;
    void persistLibraryLocked() const;
    void persistOverridesLocked() const;
    void reloadOverridesLocked();
    void decodeLoop();
    void installCompletedScan();
    void installCompletedExport();
    void run(juce::AudioBuffer<float>&, bool forceBypass);
    void publishClipLocked(std::unique_ptr<stash::AuditionClip> clip, bool startNow); // hold clipMutex_

    juce::AudioParameterBool* bypassParam_ = nullptr;
    std::unique_ptr<cua::PresetManager> presets_; // after apvts, so it goes first
    juce::AudioFormatManager formatManager_;
    stash::AuditionEngine engine_;

    std::atomic<double> hostBpm_ { 128.0 };
    double sampleRate_ = 48000.0;

    mutable std::mutex libraryMutex_;
    stash::LibraryIndex index_;
    stash::FilterState filterState_;
    std::atomic<int> librarySerial_ { 1 };

    // Selected sample & audition clips
    mutable std::mutex clipMutex_;
    std::string selectedId_;
    juce::String auditionStatus_;
    WaveformSnapshot waveform_;
    bool hasPreview_ = false;

    // Background audio decode worker
    std::thread decodeThread_;
    std::mutex decodeMutex_;
    std::condition_variable decodeWake_;
    std::atomic<bool> stopDecode_ { false };
    std::atomic<unsigned> decodeReqGen_ { 0 };
    struct DecodeJob {
        std::string sampleId;
        std::string filePath;
        double bpm = 0.0;
        bool isLoop = false;
        bool autoTrigger = false;
        unsigned gen = 0;
    };
    bool hasPendingDecode_ = false;
    DecodeJob pendingDecode_;
    std::unique_ptr<stash::AuditionClip> decodedClip_;
    WaveformSnapshot decodedWave_;
    std::string decodedId_;
    juce::String decodedErr_;
    bool decodedAutoTrigger_ = false;
    bool hasDecodedResult_ = false;

    // Background scan worker
    std::thread scanThread_;
    std::atomic<bool> scanning_ { false };
    std::atomic<bool> cancelScan_ { false };
    std::atomic<bool> scanReady_ { false };
    mutable std::mutex scanMutex_;
    stash::ScanProgress scanProg_;
    stash::ScanResult pendingScanResult_;
    juce::String lastScanSummary_;

    // Background export worker
    std::thread exportThread_;
    std::atomic<bool> exporting_ { false };
    std::atomic<bool> cancelExport_ { false };
    std::atomic<bool> exportReady_ { false };
    mutable std::mutex exportMutex_;
    stash::ExportProgress exportProg_;
    stash::ExportStats lastExportStats_;

    bool snapshotMode_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StashAudioProcessor)
};
