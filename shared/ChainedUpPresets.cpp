#include "ChainedUpPresets.h"

#include <map>

namespace cua {

using namespace juce;

// ------------------------------------------------------------------------------------ manager

PresetManager::PresetManager(AudioProcessorValueTreeState& state, std::vector<FactoryPreset> f, const String& folder,
                             const String& ext, StringArray ex)
    : apvts(state), factory(std::move(f)), folderName(folder), extension(ext), excluded(std::move(ex)) {
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*>(prm)) apvts.addParameterListener(r->getParameterID(), this);
    if (!factory.empty()) currentName = factory.front().name; // (nothing else can see it yet)
}

PresetManager::~PresetManager() {
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*>(prm)) apvts.removeParameterListener(r->getParameterID(), this);
}

void PresetManager::parameterChanged(const String& id, float) {
    if (!applying && !isExcluded(id)) isEdited.store(true);
}

void PresetManager::setCurrent(const String& n, int index) {
    {
        const SpinLock::ScopedLockType l(nameLock);
        currentName = n;
    }
    currentFactory.store(index);
    isEdited.store(false);
}

void PresetManager::apply(const std::function<float(RangedAudioParameter&)>& valueFor) {
    if (apvts.undoManager != nullptr) apvts.undoManager->beginNewTransaction("Load preset");
    applying = true;
    for (auto* prm : apvts.processor.getParameters()) {
        auto* r = dynamic_cast<RangedAudioParameter*>(prm);
        if (r == nullptr || isExcluded(r->getParameterID())) continue;
        const float norm = r->convertTo0to1(valueFor(*r));
        if (std::abs(norm - r->getValue()) > 1e-6f) {
            r->beginChangeGesture();
            r->setValueNotifyingHost(norm);
            r->endChangeGesture();
        }
    }
    applying = false;
}

void PresetManager::loadFactory(int index) {
    if (!isPositiveAndBelow(index, numFactory())) return;
    const auto& pr = factory[(size_t) index];
    apply([&pr](RangedAudioParameter& r) {
        for (const auto& [id, v] : pr.values)
            if (r.getParameterID() == id) return v;
        return r.convertFrom0to1(r.getDefaultValue());
    });
    setCurrent(pr.name, index);
}

void PresetManager::restoreSnapshot(const std::vector<std::pair<String, float>>& values) {
    apply([&values](RangedAudioParameter& r) {
        for (const auto& [id, v] : values)
            if (r.getParameterID() == id) return v;
        return r.convertFrom0to1(r.getValue());
    });
}

void PresetManager::loadValues(const String& presetName, const std::vector<std::pair<String, float>>& values) {
    apply([&values](RangedAudioParameter& r) {
        for (const auto& [id, v] : values)
            if (r.getParameterID() == id) return v;
        return r.convertFrom0to1(r.getDefaultValue());
    });
    setCurrent(presetName, -1);
}

File PresetManager::userFolder() const {
#if JUCE_MAC
    return File::getSpecialLocation(File::userHomeDirectory).getChildFile("Library/Audio/Presets/Chained Up Audio/" + folderName);
#else
    return File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("Chained Up Audio/" + folderName + " Presets");
#endif
}

Array<File> PresetManager::userPresets() const {
    auto files = userFolder().findChildFiles(File::findFiles, false, "*." + extension);
    files.sort();
    return files;
}

bool PresetManager::saveUser(const String& rawName) {
    const auto shown = rawName.trim();
    const auto fileName = File::createLegalFileName(shown);
    if (fileName.isEmpty()) return false;
    XmlElement xml("ChainedUpPreset");
    xml.setAttribute("name", shown);
    xml.setAttribute("plugin", folderName);
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*>(prm); r != nullptr && !isExcluded(r->getParameterID())) {
            auto* e = xml.createNewChildElement("param");
            e->setAttribute("id", r->getParameterID());
            e->setAttribute("value", (double) r->convertFrom0to1(r->getValue()));
        }
    const auto folder = userFolder();
    if (!folder.createDirectory()) return false;
    if (!xml.writeTo(folder.getChildFile(fileName + "." + extension))) return false;
    setCurrent(shown, -1);
    return true;
}

bool PresetManager::loadUser(const File& file) {
    auto xml = XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName("ChainedUpPreset")) return false;
    std::map<String, float> values;
    for (auto* e : xml->getChildWithTagNameIterator("param")) values[e->getStringAttribute("id")] = (float) e->getDoubleAttribute("value");
    apply([&values](RangedAudioParameter& r) {
        const auto it = values.find(r.getParameterID());
        return it != values.end() ? it->second : r.convertFrom0to1(r.getDefaultValue());
    });
    setCurrent(xml->getStringAttribute("name", file.getFileNameWithoutExtension()), -1);
    return true;
}

void PresetManager::storeInto(ValueTree& state) const {
    state.setProperty("presetName", name(), nullptr);
    state.setProperty("presetFactory", currentFactory.load(), nullptr);
    state.setProperty("presetEdited", isEdited.load(), nullptr);
}

void PresetManager::restoreFromState(const ValueTree& state) {
    const auto n = state.getProperty("presetName", factory.empty() ? String("Init") : factory.front().name).toString();
    {
        const SpinLock::ScopedLockType l(nameLock);
        currentName = n;
    }
    // By name: the saved number may belong to an older list. A preset that is gone keeps its name, not a slot.
    int index = -1;
    if ((int) state.getProperty("presetFactory", 0) >= 0)
        for (int i = 0; i < numFactory() && index < 0; ++i)
            if (factoryName(i) == n) index = i;
    currentFactory.store(index);
    isEdited.store((bool) state.getProperty("presetEdited", false));
}

} // namespace cua
