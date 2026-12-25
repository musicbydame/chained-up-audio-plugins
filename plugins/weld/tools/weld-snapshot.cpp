// weld-snapshot: runs a layered bass (a sine sub and a chopped, wobbling growl) through the real
// processor and renders the editor to a PNG, so the UI can be checked without a host.
//   Usage: weld-snapshot out.png [--layers] [--preset N] [--width N] [--height N] [--seconds S]
//   --layers    layers mode: the sub on the main input, the growl on the sidechain
//   --preset N  load factory preset N first (default: "One Unit")
//   --check [file] verify state, routing and Auto Phase with an optional V5 test fixture
//   --fps S     then open the editor in a window on the fastest display for S seconds (twice) with
//               the audio looping, and print the frame rate it draws at and its UI CPU

#include "ChainedUpLayoutAudit.h"
#include <cstdlib>
#include "../plugin/WeldEditor.h"
#include "../plugin/WeldProcessor.h"
#include "ChainedUpFrameProbe.h"
#include "ChainedUpNullRender.h"

#include <juce_audio_utils/juce_audio_utils.h>

namespace {

int checkEditor(const juce::File& fixture) {
    using namespace juce;
    const auto set = [](WeldAudioProcessor& p, const char* id, float value) {
        auto* parameter = p.apvts.getParameter(id);
        parameter->setValueNotifyingHost(parameter->convertTo0to1(value));
    };
    const auto raw = [](WeldAudioProcessor& p, const char* id) {
        return p.apvts.getRawParameterValue(id)->load();
    };
    MemoryBlock legacy;
    if (fixture != File()) {
        if (!fixture.loadFileAsData(legacy)) return 1;
    } else {
        WeldAudioProcessor source;
        source.presetManager().loadFactory(2);
        set(source, FzIds::align, 32.5f);
        set(source, FzIds::listen, 2);
        set(source, FzIds::thresh, -19.0f);
        source.getStateInformation(legacy);
    }

    WeldAudioProcessor p;
    p.setStateInformation(legacy.getData(), (int) legacy.getSize());
    const auto restored = [&] {
        return std::abs(raw(p, FzIds::align) - 32.5f) < 0.01f && raw(p, FzIds::listen) > 1.5f;
    };
    int failures = 0;
    const auto check = [&](bool passed, const char* detail) {
        std::printf("%s  %s\n", passed ? "ok" : "FAIL", detail);
        if (!passed) ++failures;
    };
    check(restored() && std::abs(raw(p, FzIds::thresh) + 19.0f) < 0.01f && p.presetManager().edited(),
          "V5 state restores alignment, Listen, threshold and preset editing state");

    std::unique_ptr<AudioProcessorEditor> editor(p.createEditorAndMakeActive());
    auto* fz = dynamic_cast<WeldEditor*>(editor.get());
    const auto find = [](auto&& self, juce::Component& c, const char* tooltipStart) -> juce::Component* {
        if (auto* tip = dynamic_cast<TooltipClient*>(&c); tip != nullptr && tip->getTooltip().startsWith(tooltipStart))
            return &c;
        for (auto* child : c.getChildren())
            if (auto* hit = self(self, *child, tooltipStart)) return hit;
        return nullptr;
    };
    auto* rotate = find(find, *fz, "Rotates the sub");
    auto* phase = dynamic_cast<cua::v6::Button*>(find(find, *fz, "Listen to both layers"));
    if (rotate == nullptr || phase == nullptr) return 1;

    check(!p.layersMode() && !rotate->isEnabled(), "manual Rotate is disabled in Bus mode");
    phase->onClick();
    check(phase->isOn() && restored(), "Auto Phase arms in Bus without changing the saved angle");
    set(p, FzIds::mode, 1.0f);
    fz->refresh();
    check(!rotate->isEnabled() && phase->isOn(), "armed Auto Phase keeps Rotate disabled in Layers");
    phase->onClick();
    check(!phase->isOn() && rotate->isEnabled(), "disarming Auto Phase makes manual Rotate reachable");
    p.presetManager().loadFactory(0);
    check(p.layersMode() && restored(), "preset recall leaves Layers, Listen and alignment alone");

    {
        // projects saved with the longer 4.0.0 list: found by name, and a removed preset keeps its name and sound
        const auto reopen = [&](const char* name, int oldIndex) {
            WeldAudioProcessor source, opened;
            set(source, FzIds::thresh, -14.0f);
            auto tree = source.apvts.copyState();
            tree.setProperty("presetName", name, nullptr);
            tree.setProperty("presetFactory", oldIndex, nullptr);
            MemoryBlock block;
            AudioProcessor::copyXmlToBinary(*tree.createXml(), block);
            opened.setStateInformation(block.getData(), (int) block.getSize());
            const bool kept = opened.presetManager().name() == name && std::abs(raw(opened, FzIds::thresh) + 14.0f) < 0.01f;
            return kept ? opened.presetManager().factoryIndex() : -2;
        };
        check(reopen("Reese Bind", 10) == 6 && reopen("Lock & Align", 19) == 7, "old projects find their preset by name");
        check(reopen("Tech House Rumble", 15) == -1 && reopen("Locked Balance", 5) == -1, "a removed preset keeps its name and sound");
        check(reopen("One Unit", -1) == -1, "a user preset named like a factory one stays a user preset");
    }
    const auto findScope = [](auto&& self, juce::Component& c) -> FzScope* {
        if (auto* scope = dynamic_cast<FzScope*>(&c)) return scope;
        for (auto* child : c.getChildren())
            if (auto* hit = self(self, *child)) return hit;
        return nullptr;
    };
    auto* scope = findScope(findScope, *fz);
    if (scope == nullptr) return 1;
    const auto plot = cua::v6::stagePlot(205, 112);
    const auto mouseAt = [&](double hz, float dx = 0.0f) {
        const juce::Point<float> pos(plot.getX() + (float) (std::log10(hz / 20.0) / 3.0) * plot.getWidth() + dx, plot.getCentreY());
        return MouseEvent(Desktop::getInstance().getMainMouseSource(), pos, ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f,
                          0.0f, 0.0f, scope, scope, Time(), pos, Time(), 1, true);
    };
    const auto drag = [&](double from, double to, float dx = 0.0f) {
        scope->mouseDown(mouseAt(from, dx));
        scope->mouseDrag(mouseAt(to, dx));
        scope->mouseUp(mouseAt(to, dx));
        return raw(p, FzIds::xover);
    };
    {
        // hosts can paint a new editor before its first tick: the crossover line is already in place
        set(p, FzIds::xover, 110.0f);
        FzScope fresh(p);
        fresh.setSize(scope->getWidth(), scope->getHeight());
        const auto first = fresh.createComponentSnapshot(fresh.getLocalBounds(), true, 1.0f);
        const int lineX = roundToInt(mouseAt(110).position.x), y = roundToInt(plot.getCentreY()) + 20;
        check(first.getPixelAt(lineX, y).getBrightness() > first.getPixelAt(lineX - 5, y).getBrightness() + 0.1f,
              "the crossover line is in place on the first paint");
    }
    set(p, FzIds::xover, 110.0f);
    check(std::abs(drag(110, 200, 5.0f) - 200.0f) < 1.0f, "dragging the crossover line moves the crossover without a jump");
    check(std::abs(drag(1000, 100) - 200.0f) < 1.0f, "dragging elsewhere on the graph changes nothing");
    check(std::abs(drag(200, 5000) - 300.0f) < 0.5f, "the crossover drag stops at the parameter's limit");
    scope->mouseDoubleClick(mouseAt(300));
    check(std::abs(raw(p, FzIds::xover) - 110.0f) < 0.5f, "double-clicking the line resets the crossover");
    p.editorBeingDeleted(editor.get());
    return failures == 0 ? 0 : 1;
}

} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 1 && juce::String(argv[1]) == "--check")
        return checkEditor(argc > 2 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]) : juce::File());
    if (argc > 2 && juce::String(argv[2]) == "--null") { // null-render check: fixed audio in, raw output to argv[1]
        WeldAudioProcessor np;
        np.presetManager().loadFactory(2);
        return cua::nullRender(np, juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), 600, 0) ? 0 : 1;
    }
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "weld-snapshot.png"));
    bool layers = false;
    int width = 0, height = 0, preset = 2;
    double seconds = 4.0, fps = 0.0;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--layers") layers = true;
        else if (a == "--preset" && i + 1 < argc) preset = juce::String(argv[++i]).getIntValue();
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--height" && i + 1 < argc) height = juce::String(argv[++i]).getIntValue();
        else if (a == "--seconds" && i + 1 < argc) seconds = juce::String(argv[++i]).getDoubleValue();
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
    }

    WeldAudioProcessor proc;
    proc.presetManager().loadFactory(preset);
    if (layers) {
        auto* m = proc.apvts.getParameter(FzIds::mode);
        m->setValueNotifyingHost(1.0f);
    }
    const double fs = 48000.0;
    const int block = 256;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);

    juce::AudioBuffer<float> buf(proc.getTotalNumInputChannels(), block);
    juce::MidiBuffer midi;
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double beat = 60.0 / 140.0;
    const double notes[] = { 43.65, 43.65, 51.91, 38.89 }; // F1 F1 G#1 D#1, a bar each half
    double ph = 0, lfo = 0;
    long n = 0;
    std::vector<juce::AudioBuffer<float>> recorded;
    const long total = (long) (seconds * fs);
    while (n < total) {
        buf.clear();
        for (int i = 0; i < block; ++i, ++n) {
            const double t = (double) n / fs;
            const double f0 = notes[(int) (t / (2.0 * beat)) % 4];
            ph += twoPi * f0 / fs;
            const double sub = 0.45 * std::sin(ph);
            // growl: saw-ish harmonics through a wobble, chopped on a 16th pattern
            lfo += twoPi * (1.0 / (beat / 2.0)) / fs;
            const double wob = 0.5 + 0.5 * std::sin(lfo);
            double top = 0;
            for (int h = 2; h <= 30; ++h) top += std::sin(ph * h + h * 0.7) / h * (h < 4 + 20 * wob ? 1.0 : 0.15);
            const int step = (int) (t / (beat / 4.0)) % 16;
            const bool on = (0x6DB7 >> step) & 1;
            top *= (on ? 0.22 : 0.0) * (0.4 + 0.6 * wob);
            const double l = top * 1.1, r = top * 0.85;
            if (layers) {
                buf.setSample(0, i, (float) sub);
                buf.setSample(1, i, (float) sub);
                if (buf.getNumChannels() > 3) { buf.setSample(2, i, (float) l); buf.setSample(3, i, (float) r); }
            } else {
                buf.setSample(0, i, (float) (sub + l));
                buf.setSample(1, i, (float) (sub + r));
            }
        }
        if (fps > 0.0) recorded.push_back(buf);
        proc.processBlock(buf, midi);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorAndMakeActive());
    auto* fz = dynamic_cast<WeldEditor*>(ed.get());
    if (width > 0) ed->setSize(width, height > 0 ? height : juce::roundToInt((double) width * WeldPanel::kHeight / WeldPanel::kWidth));
    fz->refresh();
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "Weld");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("editor %dx%d, preset %s\ncohesion in %.2f out %.2f, phase %.2f\nwrote %s\n", ed->getWidth(), ed->getHeight(),
                proc.presetManager().name().toRawUTF8(), proc.meters().cohesionIn.load(), proc.meters().cohesionOut.load(),
                proc.meters().phase.load(), out.getFullPathName().toRawUTF8());
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    proc.editorBeingDeleted(ed.get());
    return 0;
}
