#pragma once
// Presets for the Chained Up Audio plug-ins: factory presets compiled in, your own saved as files,
// a "*" once you change something, and a browser bar ( < name > save ) in the shared theme.
//
// A factory preset lists only what differs from the defaults: loading it sets every other
// parameter back to its default first. Parameters in `excluded` (bypass, routing, quality...)
// are never touched by presets.

#include <juce_audio_processors/juce_audio_processors.h>

#include <vector>

namespace cua {

struct FactoryPreset {
    juce::String name, category;
    std::vector<std::pair<juce::String, float>> values; // parameter id -> value in its own units (choices by index)
};

class PresetManager : private juce::AudioProcessorValueTreeState::Listener {
public:
    // userFolderName: e.g. "UMBRA" -> ~/Library/Audio/Presets/Chained Up Audio/UMBRA (macOS),
    // Documents/Chained Up Audio/UMBRA Presets (elsewhere). fileExtension without the dot.
    PresetManager(juce::AudioProcessorValueTreeState&, std::vector<FactoryPreset> factory, const juce::String& userFolderName,
                  const juce::String& fileExtension, juce::StringArray excluded);
    ~PresetManager() override;

    int numFactory() const { return (int) factory.size(); }
    const FactoryPreset& factoryPreset(int i) const { return factory[(size_t) i]; }
    void loadFactory(int index);
    // Loads values the plug-in worked out itself (e.g. fitted to its input) as a named preset:
    // listed values set, everything else (not excluded) back to default. Not a factory or user preset.
    void loadValues(const juce::String& name, const std::vector<std::pair<juce::String, float>>& values);
    bool loadUser(const juce::File&);
    bool saveUser(const juce::String& name);
    juce::File userFolder() const;
    juce::Array<juce::File> userPresets() const;

    juce::String name() const { const juce::SpinLock::ScopedLockType l(nameLock); return currentName; }
    int factoryIndex() const { return currentFactory.load(); } // -1 for a user preset
    bool edited() const { return isEdited.load(); }
    bool excludes(const juce::String& id) const { return isExcluded(id); }
    // Sets the listed values (excluded ones skipped, unlisted ones kept) without changing the preset
    // name or its "*": A/B compare.
    void restoreSnapshot(const std::vector<std::pair<juce::String, float>>& values);

    // Serialize preset metadata into the host snapshot and restore it from the supplied tree.
    void storeInto(juce::ValueTree& state) const;
    void restoreFromState(const juce::ValueTree& state);

private:
    void parameterChanged(const juce::String&, float) override;
    void apply(const std::function<float(juce::RangedAudioParameter&)>& valueFor);
    void setCurrent(const juce::String& name, int factoryIndex);
    bool isExcluded(const juce::String& id) const { return excluded.contains(id); }

    juce::AudioProcessorValueTreeState& apvts;
    std::vector<FactoryPreset> factory;
    juce::String folderName, extension;
    juce::StringArray excluded;
    juce::String currentName { "Init" }; // guarded by nameLock (read by getStateInformation on any thread)
    mutable juce::SpinLock nameLock;
    std::atomic<int> currentFactory { 0 };
    std::atomic<bool> isEdited { false };
    std::atomic<bool> applying { false }; // read on the audio thread when host automation arrives
};

// < preset name > save   (undo / redo too when given an UndoManager)
class PresetBar : public juce::Component, private juce::Timer {
public:
    explicit PresetBar(PresetManager&, juce::UndoManager* undo = nullptr);
    ~PresetBar() override { stopTimer(); saveDialog.reset(); }
    void paint(juce::Graphics&) override;
    void resized() override;
    static constexpr int kSlotW = 212; // the recessed preset window; icon buttons follow it
    int preferredWidth() const { return undo != nullptr ? kSlotW + 4 + 3 * 32 - 4 : kSlotW + 4 + 28; }

private:
    void timerCallback() override;
    void showMenu();
    void step(int delta);
    void save();

    PresetManager& presets;
    juce::UndoManager* undo;
    juce::TextButton prev, next, name, saveButton, undoButton, redoButton;
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

} // namespace cua
