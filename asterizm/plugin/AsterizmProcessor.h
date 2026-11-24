#pragma once

#include "Analyzer.h"
#include "ChainedUpPresets.h"
#include "Generator.h"
#include "Player.h"

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_processors/juce_audio_processors.h>

#include <map>

namespace AzIds {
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
} // namespace AzIds

// ASTERIZM: listens to a vocal, lead or sample and writes chord progressions under it (see
// asterizm/core/Generator.h). Sits on the vocal's track: the audio passes through, the chords
// can be previewed in time with Live, and the chosen progression drags out as a MIDI clip.
class AsterizmAudioProcessor : public juce::AudioProcessor, private juce::Timer {
public:
    static constexpr int kOptions = 4;
    static constexpr double kMaxSeconds = 180.0;
    static constexpr double kMaxAuditionSeconds = 120.0;

    AsterizmAudioProcessor();
    ~AsterizmAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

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
    const asterizm::Analysis* material() const { return analysis.get(); }
    juce::String materialName() const { return sourceName; }
    juce::String lastError() const { return error; }
    void clearMaterial();

    // ---- the harmony (message thread)
    asterizm::Key keyInUse() const { return usedKey; }
    const std::vector<asterizm::KeyGuess>& heardKeys() const { return guesses; }
    bool keyIsAuto() const;
    const std::vector<asterizm::Progression>& options() const { return progressions; }
    int optionIndex() const { return juce::jlimit(0, juce::jmax(0, (int) progressions.size() - 1), option); }
    void setOption(int);
    const asterizm::Progression* current() const;
    void newIdeas();                     // a new seed: four new options
    std::vector<asterizm::Chord> alternativesFor(int chordIndex, int max = 10) const;
    void replaceChord(int chordIndex, const asterizm::Chord&);
    bool edited() const { return !overrides.empty(); }
    asterizm::Settings settings() const;

    // Writes the current progression as a MIDI file in ~/Music/Chained Up Audio/ASTERIZM and
    // returns it (an invalid File on failure).
    juce::File exportMidi();
    juce::String suggestedName() const;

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
    void install(std::shared_ptr<const asterizm::Analysis>, const juce::String& name, std::shared_ptr<const asterizm::AudioClip>, double anchor);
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
    std::shared_ptr<const asterizm::Analysis> analysis;
    std::shared_ptr<const asterizm::AudioClip> clip;
    juce::String sourceName, sourcePath, error;
    std::atomic<double> anchorBeat { 0.0 };   // host beat (ppq) where the material's beat 0 sits; 0 for files
    std::atomic<double> materialBpm { 120.0 }; // the material's own tempo (auditions run at it)
    bool analysing = false, generating = false;
    std::vector<asterizm::KeyGuess> guesses;
    asterizm::Key usedKey { 9, asterizm::Mode::Minor };
    bool hintedKey = false;
    asterizm::Key hint;

    // harmony
    std::vector<asterizm::Progression> progressions;
    int option = 0;
    uint32_t seed = 1;
    std::map<int, asterizm::Chord> overrides;        // per chord index of the chosen option
    std::map<int, asterizm::Chord> pendingOverrides; // from a saved session, applied after its generation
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
    std::unique_ptr<asterizm::PlayData> playing;
    std::vector<std::unique_ptr<asterizm::PlayData>> graveyard;
    std::atomic<const asterizm::PlayData*> live { nullptr };
    std::atomic<bool> inBlock { false };
    asterizm::Player player;
    std::atomic<bool> audition { false };
    bool auditionRunning = false, hostWasPlaying = false;
    double auditionBeat = 0.0, expectedBeat = -1.0;
    std::atomic<double> shownBeat { -1.0 };
    juce::LinearSmoothedValue<float> outGain, chordGain;
    juce::AudioBuffer<float> chordBuf;

    juce::ThreadPool pool { juce::ThreadPoolOptions().withThreadName("ASTERIZM").withNumberOfThreads(1) };

    JUCE_DECLARE_WEAK_REFERENCEABLE(AsterizmAudioProcessor)
};
