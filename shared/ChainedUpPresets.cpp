#include "ChainedUpPresets.h"
#include "ChainedUpTheme.h"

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
    if (setExtra != nullptr) setExtra({});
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
    if (getExtra != nullptr) xml.setAttribute("extra", getExtra());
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
    if (setExtra != nullptr) setExtra(xml->getStringAttribute("extra"));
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
    currentFactory.store((int) state.getProperty("presetFactory", 0));
    isEdited.store((bool) state.getProperty("presetEdited", false));
}

// ------------------------------------------------------------------------------------ bar

PresetBar::PresetBar(PresetManager& p, UndoManager* u) : presets(p), undo(u) {
    for (auto* b : { &prev, &next, &name, &saveButton }) addAndMakeVisible(b);
    if (undo != nullptr) { addAndMakeVisible(undoButton); addAndMakeVisible(redoButton); }
    prev.setTooltip("Previous preset");
    next.setTooltip("Next preset");
    name.setTooltip("Browse presets");
    saveButton.setTooltip("Save these settings as your own preset");
    undoButton.setTooltip("Undo");
    redoButton.setTooltip("Redo");
    prev.onClick = [this] { step(-1); };
    next.onClick = [this] { step(1); };
    name.onClick = [this] { showMenu(); };
    saveButton.onClick = [this] { save(); };
    undoButton.onClick = [this] { if (undo) undo->undo(); };
    redoButton.onClick = [this] { if (undo) undo->redo(); };
    // V5 preset slot: arrow steps inside a recessed window, borderless icon buttons beside it
    prev.getProperties().set("step", true);
    prev.getProperties().set("icon", (int) Cua::studio::Icon::Prev);
    next.getProperties().set("step", true);
    next.getProperties().set("icon", (int) Cua::studio::Icon::Next);
    name.getProperties().set("silent", true);
    saveButton.getProperties().set("ghost", true);
    saveButton.getProperties().set("icon", (int) Cua::studio::Icon::Save);
    undoButton.getProperties().set("ghost", true);
    undoButton.getProperties().set("icon", (int) Cua::studio::Icon::Undo);
    redoButton.getProperties().set("ghost", true);
    redoButton.getProperties().set("icon", (int) Cua::studio::Icon::Redo);
    timerCallback();
    startTimerHz(8);
}

void PresetBar::paint(Graphics& g) { Cua::studio::paintInset(g, Rectangle<float>(0, 0, (float) kSlotW, (float) getHeight())); }

void PresetBar::resized() {
    const int h = getHeight(), sy = (h - 24) / 2;
    prev.setBounds(5, sy, 24, 24);
    next.setBounds(kSlotW - 29, sy, 24, 24);
    name.setBounds(29, 0, kSlotW - 58, h);
    int x = kSlotW + 4;
    for (auto* b : { &saveButton, &undoButton, &redoButton }) { b->setBounds(x, (h - 28) / 2, 28, 28); x += 32; }
}

void PresetBar::timerCallback() {
    const String text = presets.name() + (presets.edited() ? " *" : "");
    if (name.getButtonText() != text) name.setButtonText(text);
    if (undo != nullptr) {
        undoButton.setEnabled(undo->canUndo());
        redoButton.setEnabled(undo->canRedo());
    }
}

void PresetBar::showMenu() {
    PopupMenu m;
    String lastCat;
    for (int i = 0; i < presets.numFactory(); ++i) {
        const auto& pr = presets.factoryPreset(i);
        if (pr.category != lastCat) { m.addSectionHeader(pr.category); lastCat = pr.category; }
        m.addItem(i + 1, pr.name, true, presets.factoryIndex() == i);
    }
    const auto user = presets.userPresets();
    m.addSectionHeader("Your presets");
    if (user.isEmpty()) m.addItem(-1, "(none saved yet)", false);
    for (int i = 0; i < user.size(); ++i)
        m.addItem(10000 + i, user[i].getFileNameWithoutExtension(), true,
                  presets.factoryIndex() < 0 && presets.name() == user[i].getFileNameWithoutExtension());
    m.addSeparator();
    m.addItem(20000, "Save as...");
    m.addItem(20001, "Show presets folder");
    // the bar can be deleted while the menu is open (the editor closes): JUCE still calls back, with 0
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(&name), [this, user, safe = Component::SafePointer<PresetBar>(this)](int r) {
        if (safe == nullptr) return;
        if (r >= 1 && r <= presets.numFactory()) presets.loadFactory(r - 1);
        else if (r >= 10000 && r < 10000 + user.size()) presets.loadUser(user[r - 10000]);
        else if (r == 20000) save();
        else if (r == 20001) {
            auto folder = presets.userFolder();
            folder.createDirectory();
            folder.revealToUser();
        }
        timerCallback();
    });
}

void PresetBar::step(int delta) {
    const auto user = presets.userPresets();
    const int nf = presets.numFactory(), total = nf + user.size();
    if (total == 0) return;
    int cur = presets.factoryIndex();
    if (cur < 0) {
        cur = 0;
        for (int i = 0; i < user.size(); ++i)
            if (user[i].getFileNameWithoutExtension() == presets.name()) cur = nf + i;
    }
    const int nxt = ((cur + delta) % total + total) % total;
    if (nxt < nf) presets.loadFactory(nxt);
    else presets.loadUser(user[nxt - nf]);
    timerCallback();
}

void PresetBar::save() {
    if (saveDialog != nullptr) return;
    saveDialog = std::make_unique<AlertWindow>("Save preset", "Name your preset. It will appear under \"Your presets\".", MessageBoxIconType::NoIcon, this);
    auto* dlg = saveDialog.get();
    saveDialog->setLookAndFeel(&getLookAndFeel());
    saveDialog->addTextEditor("name", presets.factoryIndex() > 0 ? presets.name() + " (mine)" : presets.name());
    saveDialog->addButton("Save", 1, KeyPress(KeyPress::returnKey));
    saveDialog->addButton("Cancel", 0, KeyPress(KeyPress::escapeKey));
    // Deleting the bar deletes the dialog, and JUCE still calls back afterwards (with 0), so the
    // callback must not touch `this` unless the bar is still alive.
    saveDialog->enterModalState(true, ModalCallbackFunction::create([this, dlg, safe = Component::SafePointer<PresetBar>(this)](int result) {
        if (safe == nullptr) return;
        if (result == 1 && saveDialog.get() == dlg && !presets.saveUser(saveDialog->getTextEditorContents("name")))
            AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Couldn't save", "Check the name and try again.");
        MessageManager::callAsync([safe, dlg] { if (safe != nullptr && safe->saveDialog.get() == dlg) safe->saveDialog.reset(); });
        timerCallback();
    }));
}

} // namespace cua
