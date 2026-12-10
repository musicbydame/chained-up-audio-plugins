// vaultz-snapshot: populates a representative multi-author Splice + iCloud Drive demo vault,
// runs layout audit if CUA_AUDIT=1, and writes a 2x PNG snapshot (or --null for audio regression).
//   Usage: vaultz-snapshot out.png [--empty] [--null] [--width N] [--fps S] [--play] [--click BUTTON]
//          vaultz-snapshot --state-check
//   --click BUTTON  press the button with this text first (e.g. "Re-Tag" to show its dialog)
//   --play          audition the demo sample while --fps runs
//   --state-check   sessions from before presets load unchanged; Init, save/restore, typed values and undo hold

#include "ChainedUpFrameProbe.h"
#include "ChainedUpLayoutAudit.h"
#include "ChainedUpNullRender.h"
#include "../plugin/VaultzEditor.h"
#include "../plugin/VaultzProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>

namespace {
juce::TextButton* findButton(juce::Component& c, const juce::String& text) {
    for (auto* ch : c.getChildren()) {
        if (auto* b = dynamic_cast<juce::TextButton*>(ch); b != nullptr && b->getButtonText() == text) return b;
        if (auto* b = findButton(*ch, text)) return b;
    }
    return nullptr;
}

int stateCheck() {
    int failed = 0;
    const auto check = [&](bool ok, const char* what) {
        std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what);
        if (!ok) ++failed;
    };
    const std::pair<const char*, float> values[] = { { VzIds::dawSync, 0 }, { VzIds::targetBpm, 126.3f }, { VzIds::loopMode, 2 }, { VzIds::autoPlay, 0 },
                                                     { VzIds::pitch, -3.7f }, { VzIds::auditionGain, -11.2f }, { VzIds::output, 2.4f }, { VzIds::bypass, 1 } };
    const auto raw = [](VaultzAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); };
    const auto holds = [&](VaultzAudioProcessor& p) {
        for (auto [id, v] : values) if (std::abs(raw(p, id) - v) > 1e-4f) return false;
        return true;
    };

    // what 2.0.7 wrote: parameters and the browser's filters, no preset properties
    juce::XmlElement old("VAULTZ");
    old.setAttribute("selAuthor", "Toolroom");
    old.setAttribute("bpmRange", 3);
    old.setAttribute("uiWidth", 1300);
    for (auto [id, v] : values) {
        auto* e = old.createNewChildElement("PARAM");
        e->setAttribute("id", id);
        e->setAttribute("value", v);
    }
    juce::MemoryBlock mb;
    juce::AudioProcessor::copyXmlToBinary(old, mb);

    VaultzAudioProcessor a, b;
    auto& presets = a.presetManager();
    a.setStateInformation(mb.getData(), (int) mb.getSize());
    check(holds(a), "old session: every parameter as saved");
    check(a.currentFilterState().selectedAuthor == "Toolroom" && a.currentFilterState().bpmRangeIdx == 3, "old session: browser filters as saved");
    check((int) a.apvts.state.getProperty("uiWidth") == 1300, "old session: window size as saved");
    check(presets.name() == "Init" && !presets.edited() && !a.undo.canUndo(), "old session: shows Init, nothing to undo");

    presets.loadFactory(0);
    bool defaults = true;
    for (auto* p : a.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(p); !presets.excludes(r->getParameterID()))
            defaults = defaults && std::abs(r->getValue() - r->getDefaultValue()) < 1e-6f;
    check(defaults && raw(a, VzIds::bypass) > 0.5f, "Init: all defaults, bypass and auto play left alone");

    a.setStateInformation(mb.getData(), (int) mb.getSize());
    juce::MemoryBlock saved;
    a.getStateInformation(saved);
    b.setStateInformation(saved.getData(), (int) saved.getSize());
    check(holds(b) && b.presetManager().name() == "Init", "new session: round trip");

    // typing a value over a control is one undo step, and never lands outside the range
    VaultzAudioProcessor c;
    juce::Component owner;
    cua::v6::Binding bpm;
    bpm.bind(c.apvts, VzIds::targetBpm, nullptr, &c.undo);
    cua::v6::ValueEntry entry(owner, bpm, juce::Font { juce::FontOptions() }, juce::Justification::centred);
    const auto type = [&](const char* text) {
        entry.setText(text, juce::sendNotificationSync);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(700); // the APVTS copies values to its tree on a timer
        return raw(c, VzIds::targetBpm);
    };
    check(std::abs(type("126.4 BPM") - 126.4f) < 1e-3f, "typed BPM: set to a tenth");
    c.undo.undo();
    check(std::abs(raw(c, VzIds::targetBpm) - 128.0f) < 1e-3f, "typed BPM: undo goes back");
    check(std::abs(type("999") - 200.0f) < 1e-3f && std::abs(type("nope") - 200.0f) < 1e-3f, "typed BPM: clamped, text without a number ignored");
    return failed;
}
} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 1 && juce::String(argv[1]) == "--state-check") return stateCheck();
    if (argc > 2 && juce::String(argv[2]) == "--null") {
        VaultzAudioProcessor np;
        return cua::nullRender(np, juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), 600, 0) ? 0 : 1;
    }

    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "vaultz-snapshot.png"));
    bool empty = false, play = false;
    juce::String click;
    double fps = 0.0;
    int width = 0;
    for (int i = 2; i < argc; ++i) {
        if (juce::String(argv[i]) == "--empty") empty = true;
        else if (juce::String(argv[i]) == "--play") play = true;
        else if (juce::String(argv[i]) == "--click" && i + 1 < argc) click = argv[++i];
        else if (juce::String(argv[i]) == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
        else if (juce::String(argv[i]) == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
    }

    VaultzAudioProcessor proc;
    proc.setRateAndBufferSizeDetails(48000.0, 512);
    proc.prepareToPlay(48000.0, 512);

    if (!empty) {
        proc.loadDemoLibraryForSnapshot();
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    ed->setSize(VaultzPanel::kWidth, VaultzPanel::kHeight);
    if (width > 0) ed->setSize(width, width * VaultzPanel::kHeight / VaultzPanel::kWidth);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    if (click.isNotEmpty())
        if (auto* b = findButton(*ed, click)) { b->triggerClick(); juce::MessageManager::getInstance()->runDispatchLoopUntil(200); }
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "VAULTZ");

    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("VAULTZ editor %dx%d, finish=%s\nwrote %s\n",
                ed->getWidth(), ed->getHeight(),
                Cua::finishName(Cua::finish()).toRawUTF8(),
                out.getFullPathName().toRawUTF8());
    if (fps > 0.0) {
        if (play) proc.togglePlay();
        std::vector<juce::AudioBuffer<float>> recorded(4);
        for (auto& b : recorded) { b.setSize(2, 512); b.clear(); }
        cua::runLive(proc, *ed, recorded, fps, 48000.0);
    }
    proc.editorBeingDeleted(ed.get());
    return 0;
}
