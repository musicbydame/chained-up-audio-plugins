#pragma once

#include "Analyzer.h"
#include "Fit.h"
#include "ChainedUpPresets.h"
#include "Generator.h"
#include "Player.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include "ChainedUpLicense.h"
#include <juce_audio_processors/juce_audio_processors.h>

#include <map>

namespace PzIds {
inline constexpr const char* key = "key";
inline constexpr const char* scale = "scale";
inline constexpr const char* flavour = "flavour";
inline constexpr const char* density = "density";
inline constexpr const char* colour = "colour";
inline constexpr const char* rate = "rate";
inline constexpr const char* phrase = "phrase";
inline constexpr const char* voicing = "voicing";
inline constexpr const char* bass = "bass";
inline constexpr const char* reg = "register";
inline constexpr const char* rhythm = "rhythm";
inline constexpr const char* sound = "sound";
inline constexpr const char* preview = "preview";
inline constexpr const char* level = "chord_level";
inline constexpr const char* source = "source";
inline constexpr const char* captureBars = "capture_bars";
inline constexpr const char* output = "output";
inline constexpr const char* bypass = "bypass";
} // namespace PzIds

// PRYZM: listens to a vocal, lead or sample and writes chord progressions under it (see
// pryzm/core/Generator.h). Sits on the vocal's track: the audio passes through, the chords
// can be previewed in time with Live, and the chosen progression drags out as a MIDI clip.
class PryzmAudioProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    static constexpr int kOptions = 8;
    static constexpr double kMaxSeconds = 180.0;
    static constexpr double kMaxAuditionSeconds = 120.0;
    static constexpr int kMaxBars = 8; // material is cut to this; the chords never run longer

    PryzmAudioProcessor();
    ~PryzmAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    cua::LicenceGate licence; // locked until activated (or on trial)

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.5; }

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
    juce::AudioProcessorValueTreeState apvts;
    cua::PresetManager& presetManager() { return *presets; }

    // ---- material (message thread)
    void loadFile(const juce::File&);    // audio or .mid, analysed in the background
    void armCapture();                   // records the track from the next bar line while Live plays
    void cancelCapture();
    bool captureArmed() const { return captureState.load() == 1; }
    bool capturing() const { return captureState.load() == 2; }
    float captureProgress() const;       // 0..1 while capturing
    bool busy() const { return analysing || generating; }
    bool hasMaterial() const { return analysis != nullptr; }
    const pryzm::Analysis* material() const { return analysis.get(); }
    juce::String materialName() const { return sourceName; }
    juce::String lastError() const { return error; }
    void clearMaterial();

    // ---- the harmony (message thread)
    pryzm::Key keyInUse() const { return usedKey; }
    const std::vector<pryzm::KeyGuess>& heardKeys() const { return guesses; }
    bool keyIsAuto() const;
    const std::vector<pryzm::Progression>& options() const { return progressions; }
    int optionIndex() const { return juce::jlimit(0, juce::jmax(0, (int) progressions.size() - 1), option); }
    void setOption(int);
    const pryzm::Progression* current() const;
    void newIdeas();                     // a new seed: four new options
    std::vector<pryzm::Chord> alternativesFor(int chordIndex, int max = 10) const;
    void replaceChord(int chordIndex, const pryzm::Chord&);
    bool edited() const { return editedOption(optionIndex()); }
    bool editedOption(int o) const;
    // Sets flavour, density, colour, voicing, rhythm... to suit the material (an undoable "Auto"
    // preset). Runs by itself when material arrives, unless you've picked a preset.
    void autoFit();
    juce::String fitText() const { return fitReason; }
    bool fitActive() const { return presets->name().startsWith("Auto"); }
    pryzm::Settings settings() const;

    // Writes the current progression as a MIDI file in ~/Music/Chained Up Audio/PRYZM and
    // returns it (an invalid File on failure).
    juce::File exportMidi(int optionIndex = -1);      // -1: the chosen option
    juce::String suggestedName(int optionIndex = -1) const;

    // ---- audition / display (any thread)
    void toggleAudition();
    bool auditioning() const { return audition.load(); }
    double playBeat() const { return shownBeat.load(); } // -1 when nothing plays
    double bpmNow() const { return bpm.load(); }
    int serial() const { return changeSerial; }          // bumps whenever what the editor shows changes
    juce::ChangeBroadcaster changed;

private:
    void timerCallback() override;
    void run(juce::AudioBuffer<float>&, bool bypassed);
    void install(std::shared_ptr<const pryzm::Analysis>, const juce::String& name, std::shared_ptr<const pryzm::AudioClip>, double anchor);
    void startGeneration();
    void revoice();
    void rebuildPlayData();
    uint64_t harmonySignature() const;
    uint64_t voicingSignature() const;
    uint64_t playSignature() const;
    void notify() { ++changeSerial; changed.sendChangeMessage(); }
    void storeMaterial(juce::ValueTree&) const;
    void restoreMaterial(const juce::ValueTree&);
    void loadAuditionAudio(const juce::File&);

    juce::AudioParameterBool* bypassParam = nullptr;
    std::unique_ptr<cua::PresetManager> presets;
    std::atomic<double> bpm { 120.0 };

    // material
    std::shared_ptr<const pryzm::Analysis> analysis;
    std::shared_ptr<const pryzm::AudioClip> clip;
    juce::String sourceName, sourcePath, error;
    double sourceStart = 0.0; // seconds into the source file the material starts
    std::atomic<double> anchorBeat { 0.0 };   // host beat (ppq) where the material's beat 0 sits; 0 for files
    std::atomic<double> materialBpm { 120.0 }; // the material's own tempo (auditions run at it)
    bool analysing = false, generating = false;
    std::vector<pryzm::KeyGuess> guesses;
    pryzm::Key usedKey { 9, pryzm::Mode::Minor };
    bool hintedKey = false;
    pryzm::Key hint;

    // harmony
    std::vector<pryzm::Progression> progressions;
    int option = 0;
    uint32_t seed = 1;
    using Edits = std::map<std::pair<int, int>, pryzm::Chord>; // (option, chord index) -> chord picked by hand
    Edits overrides;
    Edits pendingOverrides; // from a saved session, applied after its generation
    juce::String fitReason;
    pryzm::Key resolveKey() const;
    uint64_t generatedSig = 0, pendingSig = 0, voicedSig = 0, playedSig = 0;
    int stableTicks = 0, genId = 0, changeSerial = 0;

    // capture (audio thread writes, message thread reads after it finishes)
    std::vector<float> captureBuf;
    std::atomic<int> captureState { 0 }; // 0 idle, 1 armed, 2 recording, 3 done
    std::atomic<int> capturePos { 0 };
    int captureLen = 0;
    double captureStartPpq = 0.0;
    double captureRate = 48000.0;

    // playback: the audio thread reads `live`; replaced versions wait in the graveyard until no
    // block can still be reading them
    std::unique_ptr<pryzm::PlayData> playing;
    std::vector<std::unique_ptr<pryzm::PlayData>> graveyard;
    std::atomic<const pryzm::PlayData*> live { nullptr };
    std::atomic<bool> inBlock { false };
    pryzm::Player player;
    std::atomic<bool> audition { false };
    bool auditionRunning = false, hostWasPlaying = false;
    double auditionBeat = 0.0, expectedBeat = -1.0;
    std::atomic<double> shownBeat { -1.0 };
    juce::LinearSmoothedValue<float> outGain, chordGain;
    juce::AudioBuffer<float> chordBuf;

    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName("PRYZM").withNumberOfThreads(1) };

    JUCE_DECLARE_WEAK_REFERENCEABLE(PryzmAudioProcessor)
};
