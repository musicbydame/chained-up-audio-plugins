// tranzit-snapshot: runs a kick and a bass line through the real processor and renders the
// editor to a PNG, caught just after a kick lands, so the UI can be checked without a host.
//   Usage: tranzit-snapshot out.png [--no-sidechain] [--width N] [--sync] [--curve N]
//   --hub       leave the playhead to the animated Hub preview
//   --sync      trigger from the tempo instead of the sidechain
//   --curve N   0 Follow kick, 1 Pump, 2 Smooth, 3 Tight, 4 Linear, 5 Short, 6 Long, 7 Swell, 8 Gate
//   --view N    0 curve, 1 one bar, 2 two bars, 3 meter, 4 spectrum
//   --height N  window height (with --width; otherwise the default size)
//   --no-split  duck the whole signal (turn "duck below" off)
//   --check     no image: checks that A/B, undo, saved presets and sessions carry the drawn curve

#include "ChainedUpLayoutAudit.h"
#include <cstdlib>
#include "../plugin/TranzitEditor.h"
#include "../plugin/TranzitProcessor.h"
#include "ChainedUpFrameProbe.h"

#include <juce_audio_utils/juce_audio_utils.h>

// A host transport playing at 124 BPM from the start.
struct FakePlayHead : juce::AudioPlayHead {
    double fs = 48000.0, bpm = 124.0;
    long samples = 0;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setBpm(bpm);
        info.setIsPlaying(true);
        info.setPpqPosition((double) samples / fs * bpm / 60.0);
        return info;
    }
};

static int checkState() {
    int failed = 0;
    auto check = [&](bool ok, const char* what) { std::printf("%s  %s\n", ok ? "ok  " : "FAIL", what); failed += ok ? 0 : 1; };
    auto idx = [](TranzitAudioProcessor& p, const char* id) { return juce::roundToInt(p.apvts.getRawParameterValue(id)->load()); };
    auto set = [](TranzitAudioProcessor& p, const char* id, float v) { auto* prm = p.apvts.getParameter(id); prm->setValueNotifyingHost(prm->convertTo0to1(v)); };
    auto shape = [](const TranzitAudioProcessor& p) { return juce::String(p.shapeForDisplay().toString()); };
    const int custom = (int) tranzit::Curve::Custom;
    auto draw = [](TranzitAudioProcessor& p, float t, float v) { // what dragging in the curve view does
        const auto before = p.drawnCurve();
        p.undo.beginNewTransaction();
        auto s = p.shapeForDisplay();
        s.add(t, v);
        p.editCurve(s);
        p.recordCurveEdit(before);
    };

    TranzitAudioProcessor p;
    const auto pump = juce::String(tranzit::CurveShape::preset(tranzit::Curve::Pump).toString());
    check(p.presetManager().name() == "Init" && !p.presetManager().edited(), "a new instance shows Init, unmodified");

    draw(p, 0.4f, 0.8f);
    const auto a = shape(p);
    check(idx(p, TzIds::curve) == custom && a != pump, "drawing switches the curve to Custom");
    p.presetManager().saveUser("cua-check-tmp"); // removed below
    check(!p.presetManager().edited(), "saving clears the *");
    draw(p, 0.7f, 0.3f);
    const auto b = shape(p);
    check(p.presetManager().edited(), "redrawing a Custom curve sets the *");
    p.undo.undo();
    check(shape(p) == a && idx(p, TzIds::curve) == custom, "undo goes back to the curve before");
    p.undo.redo();
    check(shape(p) == b, "redo brings it back");

    { // the first edit also flips the curve to Custom: one undo takes both back
        TranzitAudioProcessor q;
        const auto tight = shape(q);
        draw(q, 0.5f, 0.2f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(300); // APVTS records the change on a timer
        q.undo.undo();
        check(idx(q, TzIds::curve) == 3 && shape(q) == tight && q.drawnCurve().isEmpty(), "one undo takes back the first edit and the switch to Custom");
    }
    { // A/B
        TranzitAudioProcessor q;
        cua::v6::ABSlots ab(q.apvts, q.presetManager());
        draw(q, 0.4f, 0.8f);
        const auto qa = shape(q);
        ab.select(1);
        check(shape(q) == qa, "B starts as a copy of A");
        draw(q, 0.6f, 0.1f);
        set(q, TzIds::depth, 5.0f);
        const auto qb = shape(q);
        ab.select(0);
        check(shape(q) == qa && std::abs(q.apvts.getRawParameterValue(TzIds::depth)->load() - 12.0f) < 0.01f, "A brings back its curve and depth");
        ab.select(1);
        check(shape(q) == qb && std::abs(q.apvts.getRawParameterValue(TzIds::depth)->load() - 5.0f) < 0.01f, "B brings back its curve and depth");
    }
    { // a curve setting other than Custom stays put
        TranzitAudioProcessor q;
        q.setDrawnCurve(a);
        check(idx(q, TzIds::curve) == 3, "carrying a drawn curve doesn't switch the curve parameter");
        set(q, TzIds::curve, (float) custom);
        check(shape(q) == a, "and the curve is there when Custom is picked");
    }
    // presets
    set(p, TzIds::bypass, 1.0f);
    set(p, TzIds::lookahead, 1.0f);
    p.presetManager().loadFactory(0);
    check(idx(p, TzIds::curve) == 3 && p.drawnCurve().isEmpty() && !p.presetManager().edited(), "Init resets the curve");
    check(idx(p, TzIds::bypass) == 1 && idx(p, TzIds::lookahead) == 1, "presets leave bypass and lookahead alone");
    const auto file = p.presetManager().userFolder().getChildFile("cua-check-tmp.tranzitpreset");
    check(p.presetManager().loadUser(file) && shape(p) == a && idx(p, TzIds::curve) == custom, "a saved preset brings back the curve");
    file.deleteFile();
    for (auto d : { file.getParentDirectory(), file.getParentDirectory().getParentDirectory() })
        if (d.getNumberOfChildFiles(juce::File::findFilesAndDirectories) == 0) d.deleteFile(); // made by the test

    // sessions
    draw(p, 0.7f, 0.3f);
    juce::MemoryBlock state;
    p.getStateInformation(state);
    TranzitAudioProcessor r;
    r.setStateInformation(state.getData(), (int) state.getSize());
    check(shape(r) == shape(p) && r.presetManager().name() == "cua-check-tmp" && r.presetManager().edited(), "a session keeps the curve, preset name and *");
    auto old = p.apvts.copyState(); // what V5 wrote: no preset properties
    for (int withCurve = 1; withCurve >= 0; --withCurve) {
        if (!withCurve) old.removeProperty("curvePoints", nullptr);
        juce::AudioProcessor::copyXmlToBinary(*old.createXml(), state);
        r.setStateInformation(state.getData(), (int) state.getSize());
        check(shape(r) == (withCurve ? shape(p) : pump) && r.presetManager().name() == "Init" && !r.presetManager().edited(),
              withCurve ? "a V5 session loads its curve, shows Init" : "a V5 session without a curve gets the default shape");
        for (auto* prm : r.getParameters())
            if (auto* x = dynamic_cast<juce::RangedAudioParameter*>(prm))
                if (std::abs(x->getValue() - p.apvts.getParameter(x->getParameterID())->getValue()) > 1e-6f) check(false, x->getParameterID().toRawUTF8());
        check(!r.undo.canUndo(), "nothing to undo after loading");
    }
    std::printf("%d failed\n", failed);
    return failed;
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 1 && juce::String(argv[1]) == "--check") return checkState();
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "tranzit-snapshot.png"));
    bool hub = false, noSc = false, sync = false, scf = false;
    int width = 0, height = 0, curve = -1, viewIndex = -1;
    double fps = 0.0;
    std::vector<juce::AudioBuffer<float>> recorded;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--hub") hub = true;
        else if (a == "--no-sidechain") noSc = true;
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--sync") sync = true;
        else if (a == "--curve" && i + 1 < argc) curve = juce::String(argv[++i]).getIntValue();
        else if (a == "--view" && i + 1 < argc) viewIndex = juce::String(argv[++i]).getIntValue();
        else if (a == "--height" && i + 1 < argc) height = juce::String(argv[++i]).getIntValue();
        else if (a == "--no-split") scf = true;
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
    }

    TranzitAudioProcessor proc;
    if (noSc) {
        auto layout = proc.getBusesLayout();
        layout.inputBuses.getReference(1) = juce::AudioChannelSet::disabled();
        proc.setBusesLayout(layout);
    }
    auto set = [&](const char* id, float v) {
        auto* prm = proc.apvts.getParameter(id);
        prm->setValueNotifyingHost(prm->convertTo0to1(v));
    };
    if (sync) set(TzIds::trigger, 1);
    if (curve >= 0) set(TzIds::curve, (float) curve);
    if (scf) set(TzIds::split, 0);
    if (viewIndex >= 0) proc.apvts.state.setProperty("scopeView2", viewIndex, nullptr);
    const double fs = 48000.0;
    const int block = 128;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);

    FakePlayHead head;
    head.fs = fs;
    proc.setPlayHead(&head);
    juce::AudioBuffer<float> buf(proc.getTotalNumInputChannels(), block);
    juce::MidiBuffer midi;
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double beat = 60.0 / 124.0; // 124 BPM, four on the floor
    double kickPh = 0, bassPh = 0;
    long n = 0;

    // Run a bar and a half, then stop just after the kick on beat 3 of the second bar, so the
    // view shows a full bar with the write head past the newest kick.
    const long stopAt = (long) ((6.0 * beat + 0.12) * fs);
    while (n < stopAt) {
        head.samples = n;
        buf.clear();
        for (int i = 0; i < block; ++i, ++n) {
            const double t = (double) n / fs, tb = std::fmod(t, beat);
            // kick: pitch sweep 160 -> 48 Hz, exponential decay
            const double f = 48.0 + 112.0 * std::exp(-tb * 40.0);
            kickPh += twoPi * f / fs;
            const double kick = 0.9 * std::sin(kickPh) * std::exp(-tb * 9.0);
            // bass: a note every half beat, cycling E1 A1 E2 A2, with harmonics
            const double notes[] = { 41.2, 55.0, 82.4, 110.0 };
            const double f0 = notes[(int) (t / beat * 2.0) % 4];
            bassPh += twoPi * f0 / fs;
            double bass = 0;
            for (int h = 1; h <= 6; ++h) bass += std::sin(bassPh * h) / (h * h * 0.8 + 0.2);
            bass *= 0.32 * (0.6 + 0.4 * std::sin(twoPi * t / beat));
            buf.setSample(0, i, (float) bass);
            buf.setSample(1, i, (float) bass);
            if (buf.getNumChannels() > 3) {
                buf.setSample(2, i, (float) kick);
                buf.setSample(3, i, (float) kick);
            }
        }
        if (fps > 0.0) recorded.push_back(buf);
        proc.processBlock(buf, midi);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    auto* tz = dynamic_cast<TranzitEditor*>(ed.get());
    if (width > 0) ed->setSize(width, height > 0 ? height : juce::roundToInt(width * 740.0 / 1160.0));
    if (hub) ed->getProperties().set("hubPreview", true);
    tz->refresh();
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "TRANZIT");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("editor %dx%d\nwrote %s\n", ed->getWidth(), ed->getHeight(), out.getFullPathName().toRawUTF8());
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    proc.editorBeingDeleted(ed.get());
    return 0;
}
