#pragma once
// SEIZMIC / SEIZMIC FX AudioProcessor (JUCE 8).
// Single clean implementation parameterized by seizmic::BuildCaps (Main Instrument, VST3 Live MIDI FX, AU MIDI FX).
// Audio thread is strictly lock-free and zero-allocation after prepareToPlay().

#include "BassSynth.h"
#include "BassTheory.h"
#include "ChainedUpPresets.h"
#include "Generator.h"
#include "SeizmicCapabilities.h"
#include "SeizmicFavorites.h"
#include "MidiStream.h"
#include "Pattern.h"

#include "ChainedUpLicense.h"
#include <juce_audio_processors/juce_audio_processors.h>

#include <atomic>
#include <memory>
#include <vector>

namespace GzIds {
inline constexpr const char* style      = "style";
inline constexpr const char* density    = "density";
inline constexpr const char* length     = "length";
inline constexpr const char* slide      = "slide";
inline constexpr const char* swing      = "swing";
inline constexpr const char* vary       = "vary";
inline constexpr const char* key        = "key";
inline constexpr const char* scale      = "scale";
inline constexpr const char* octave     = "octave";
inline constexpr const char* dragOctave = "drag_octave";
inline constexpr const char* range      = "range";
inline constexpr const char* bars       = "bars";
inline constexpr const char* sound      = "sound";
inline constexpr const char* drums      = "drums";
inline constexpr const char* bassLevel  = "bass_level";
inline constexpr const char* drumsLevel = "drums_level";
inline constexpr const char* bypass     = "bypass";
} // namespace GzIds

class SeizmicAudioProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    static constexpr int kMaxHistory = 64;

    // `fxModeOverride` defaults to compile-time seizmic::kCaps.isFxBuild; only SeizmicSnapshot --fx overrides it.
    explicit SeizmicAudioProcessor(bool fxModeOverride = seizmic::kCaps.isFxBuild);
    ~SeizmicAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    cua::LicenceGate licence; // locked until activated (or on trial)

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return fxMode ? "SEIZMIC FX" : "SEIZMIC"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
    bool isMidiEffect() const override { return seizmic::kCaps.isAuMidiFx; }
    double getTailLengthSeconds() const override { return seizmic::kCaps.hasAudioPreview ? 0.35 : 0.0; }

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

    bool isFxMode() const { return fxMode; }
    bool wantsSpacebar() const { return !fxMode && seizmic::kCaps.wantsSpacebar; }

    juce::UndoManager undo;
    juce::AudioProcessorValueTreeState apvts;
    cua::PresetManager& presetManager() { return *presets; }
    seizmic::FavoritesStore& favorites() { return favStore; }

    // ---- Pattern & Controls Snapshot (message thread)
    seizmic::GenParams currentGenParams() const;
    const seizmic::BassPattern& pattern() const { return currentPattern; }
    uint32_t currentSeed() const;
    std::vector<seizmic::KeptNote> keptNotesCopy() const;
    int lockedCount() const;
    bool isFromMidi() const;
    juce::String importedMidiName() const;
    juce::String lastError() const { return errorMsg; }

    // ---- Roll / Seed / History (message thread, undoable)
    void rollNewSeed();
    void setSeed(uint32_t newSeed, bool pushHistory = true);
    bool canHistoryBack() const { return historyIdx > 0; }
    bool canHistoryForward() const { return historyIdx >= 0 && historyIdx + 1 < (int) history.size(); }
    void historyBack();
    void historyForward();
    int historyPosition() const { return historyIdx + 1; }
    int historySize() const { return (int) history.size(); }

    // ---- In-Grid Note Editing API (message thread, all undoable via `undo`)
    void toggleLockStep(int step);
    void addOrEditNote(int step, int midi, double lengthBeats, bool slide, bool customLength, const juce::String& actionName = "Edit Note");
    void suppressStep(int step);
    void toggleSlideStep(int step);
    void clearAllLocks();

    // ---- Favorites (message thread)
    bool isCurrentStarred() const;
    bool toggleStarCurrent();
    void loadFavorite(int index);

    // ---- FROM MIDI Import & SMF Export (message thread)
    bool importMidiFile(const juce::File& file);
    void clearImportedMidi();
    juce::File exportMidi(bool forDrag = false);
    juce::String suggestedMidiFilename() const;
    static juce::File exportFolder();
    static juce::File dragTempFolder();
    static bool isOwnExportFile(const juce::File& file);

    // ---- Transport / Preview (thread-safe atomics)
    void setPreviewPlaying(bool shouldPlay);
    void togglePreviewPlaying();
    bool isPreviewPlaying() const { return previewPlaying.load(std::memory_order_acquire); }
    void setPreviewMuted(bool muted) { previewMuted.store(muted, std::memory_order_release); notify(); }
    void togglePreviewMuted() { setPreviewMuted(!isPreviewMuted()); }
    bool isPreviewMuted() const { return previewMuted.load(std::memory_order_acquire); }
    bool isHostPlaying() const { return hostPlaying.load(std::memory_order_acquire); }
    double playBeat() const { return shownBeat.load(std::memory_order_acquire); }
    double bpmNow() const { return currentBpm.load(std::memory_order_acquire); }
    int serial() const { return changeSerial; }
    void forceRegenerate();

    juce::ChangeBroadcaster changed;

    // Internal undo helpers (used by UndoableAction subclasses in SeizmicProcessor.cpp)
    struct HistoryEntry {
        uint32_t seed = 482913;
        int style = 0;
        int key = 0;
        int scale = 0;
        int octave = 1;
        int range = 1;
        int bars = 1;
        float density = 50.0f;
        float length = 35.0f;
        float slide = 25.0f;
        float swing = 0.0f;
        float vary = 35.0f;
        bool fromMidi = false;
        std::vector<seizmic::KeptNote> keptNotes;
    };

    void applyKeptNotesInternal(std::vector<seizmic::KeptNote> next);
    void applySeedAndKeptInternal(uint32_t nextSeed, std::vector<seizmic::KeptNote> nextKept);

private:
    static BusesProperties makeBusesProperties();
    void timerCallback() override;
    void regenerateAndPublish();
    void pushCurrentToHistory();
    void restoreHistoryEntry(const HistoryEntry& e);
    HistoryEntry captureHistoryEntry() const;
    uint64_t computeParamSignature() const;
    void setParamValue(const char* id, float plainValue);
    void notify() { ++changeSerial; changed.sendChangeMessage(); }
    void pruneOldDragFiles() const;

    void storeExtraState(juce::ValueTree& state) const;
    void restoreExtraState(const juce::ValueTree& state);

    const bool fxMode;
    juce::AudioParameterBool* bypassParam = nullptr;
    std::unique_ptr<cua::PresetManager> presets;
    seizmic::FavoritesStore favStore;

    // Non-APVTS pattern state (guarded by stateLock for thread-safe getState/setState)
    mutable juce::SpinLock stateLock;
    uint32_t seed = 482913;
    std::vector<seizmic::KeptNote> keptNotes;
    bool fromMidi = false;
    seizmic::ImportedClip importedClip;
    juce::String importedName;
    juce::String errorMsg;

    // Session roll history (message thread)
    std::vector<HistoryEntry> history;
    int historyIdx = -1;
    uint64_t lastParamSig = 0;
    uint64_t rngRollCounter = 1;
    int changeSerial = 0;

    // Current message-thread copy of the pattern for editor painting/export
    seizmic::BassPattern currentPattern;

    // Lock-free message-thread -> audio-thread PlayData publication (RCU graveyard)
    std::unique_ptr<seizmic::PlayData> activePlayData;
    std::vector<std::unique_ptr<seizmic::PlayData>> graveyard;
    std::atomic<const seizmic::PlayData*> live { nullptr };
    std::atomic<bool> inBlock { false };
    std::atomic<bool> stateDirty { false };

    // Audio-thread playback state (never touched on message thread after prepareToPlay)
    double fs = 48000.0;
    seizmic::MidiStream midiStream;
    seizmic::MonoBassSynth bassSynth;
    seizmic::DrumGroove drumGroove;
    std::vector<seizmic::ScheduledMidiEvent> midiScratch;
    std::vector<seizmic::ScheduledDrumEvent> drumScratch;
    juce::MidiBuffer incomingMidiScratch;
    double previewBeat = 0.0;
    bool previewWasRunning = false;

    // Runtime-only transport/preview flags (deliberately NEVER serialized to DAW session)
    std::atomic<bool> previewPlaying { false };
    std::atomic<bool> previewMuted { false };
    std::atomic<bool> hostPlaying { false };
    std::atomic<double> currentBpm { 126.0 };
    std::atomic<double> shownBeat { -1.0 };

    JUCE_DECLARE_WEAK_REFERENCEABLE(SeizmicAudioProcessor)
};
