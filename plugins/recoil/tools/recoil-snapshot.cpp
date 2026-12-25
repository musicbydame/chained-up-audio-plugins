// recoil-snapshot: runs a kick and a bass line through the real processor and renders the
// editor to a PNG, caught just after a kick lands, so the UI can be checked without a host.
//   Usage: recoil-snapshot out.png [--no-sidechain] [--width N] [--sync] [--curve N]
//   --sync      trigger from the tempo instead of the sidechain
//   --curve N   0 Follow kick, 1 Pump, 2 Smooth, 3 Tight, 4 Linear, 5 Short, 6 Long, 7 Swell, 8 Gate
//   --view N    0 curve, 1 one bar, 2 two bars, 3 meter, 4 spectrum
//   --height N  window height (with --width; otherwise the default size)
//   --no-split  duck the whole signal (turn "duck below" off)
//   --clash     the bass is the kick's own low end upside down (phase bar)
//   --phase N   phase angle 0..359
//   --hover X Y hold the mouse there (design px)
//   --preview DIR  record the Hub's 8 s preview loop: 240 frames, 1740 x 1110, 30 a second. The bass clashes,
//               AUTO turns it into phase, the curve moves, and it all returns to where it began. Then:
//               ffmpeg -framerate 30 -i DIR/%03d.png -c:v libx264 -crf 20 -pix_fmt yuv420p -movflags +faststart recoil.mp4
//   --check     no image: checks that undo and sessions carry the drawn curve, and Auto phase

#include "ChainedUpLayoutAudit.h"
#include <cstdlib>
#include "../plugin/RecoilEditor.h"
#include "../plugin/RecoilProcessor.h"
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
    auto idx = [](RecoilAudioProcessor& p, const char* id) { return juce::roundToInt(p.apvts.getRawParameterValue(id)->load()); };
    auto set = [](RecoilAudioProcessor& p, const char* id, float v) { auto* prm = p.apvts.getParameter(id); prm->setValueNotifyingHost(prm->convertTo0to1(v)); };
    auto shape = [](const RecoilAudioProcessor& p) { return juce::String(p.shapeForDisplay().toString()); };
    const int custom = (int) recoil::Curve::Custom;
    auto draw = [](RecoilAudioProcessor& p, float t, float v) { // what dragging in the curve view does
        const auto before = p.drawnCurve();
        p.undo.beginNewTransaction();
        auto s = p.shapeForDisplay();
        s.add(t, v);
        p.editCurve(s);
        p.recordCurveEdit(before);
    };

    RecoilAudioProcessor p;
    check(idx(p, TzIds::phaseAuto) == 0 && idx(p, TzIds::phaseFlip) == 0 && idx(p, TzIds::phase) == 0, "a new Recoil starts with the phase controls off");
    check(!p.apvts.state.hasProperty("scopeView2"), "and on the Curve view");
    const auto pump = juce::String(recoil::CurveShape::preset(recoil::Curve::Pump).toString());

    draw(p, 0.4f, 0.8f);
    const auto a = shape(p);
    check(idx(p, TzIds::curve) == custom && a != pump, "drawing switches the curve to Custom");
    draw(p, 0.7f, 0.3f);
    const auto b = shape(p);
    p.undo.undo();
    check(shape(p) == a && idx(p, TzIds::curve) == custom, "undo goes back to the curve before");
    p.undo.redo();
    check(shape(p) == b, "redo brings it back");

    { // the first edit also flips the curve to Custom: one undo takes both back
        RecoilAudioProcessor q;
        const auto tight = shape(q);
        draw(q, 0.5f, 0.2f);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(300); // APVTS records the change on a timer
        q.undo.undo();
        check(idx(q, TzIds::curve) == 3 && shape(q) == tight && q.drawnCurve().isEmpty(), "one undo takes back the first edit and the switch to Custom");
    }
    set(p, TzIds::bypass, 1.0f);
    set(p, TzIds::lookahead, 1.0f);

    // sessions
    draw(p, 0.7f, 0.3f);
    juce::MemoryBlock state;
    p.getStateInformation(state);
    RecoilAudioProcessor r;
    r.setStateInformation(state.getData(), (int) state.getSize());
    check(shape(r) == shape(p), "a session keeps the curve");
    auto old = p.apvts.copyState();
    old.setProperty("presetName", "Mine", nullptr); // from when Recoil had presets
    for (int withCurve = 1; withCurve >= 0; --withCurve) {
        if (!withCurve) old.removeProperty("curvePoints", nullptr);
        juce::AudioProcessor::copyXmlToBinary(*old.createXml(), state);
        r.setStateInformation(state.getData(), (int) state.getSize());
        check(shape(r) == (withCurve ? shape(p) : pump),
              withCurve ? "an old session loads its curve" : "an old session without a curve gets the default shape");
        for (auto* prm : r.getParameters())
            if (auto* x = dynamic_cast<juce::RangedAudioParameter*>(prm))
                if (std::abs(x->getValue() - p.apvts.getParameter(x->getParameterID())->getValue()) > 1e-6f) check(false, x->getParameterID().toRawUTF8());
        check(!r.undo.canUndo(), "nothing to undo after loading");
    }
    { // Auto phase, through the message thread as in a host
        auto play = [](RecoilAudioProcessor& q, double seconds) {
            juce::AudioBuffer<float> buf(4, 512);
            juce::MidiBuffer midi;
            double ph = 0;
            for (int block = 0, n = 0; block < (int) (seconds * 48000 / 512); ++block) {
                for (int i = 0; i < 512; ++i, ++n) {
                    const double t = std::fmod(n / 48000.0, 0.5);
                    ph += juce::MathConstants<double>::twoPi * (48.0 + 112.0 * std::exp(-t * 40.0)) / 48000.0;
                    const float kick = (float) (0.9 * std::sin(ph) * std::exp(-t * 9.0));
                    for (int c = 0; c < 4; ++c) buf.setSample(c, i, c < 2 ? -kick : kick);
                }
                q.processBlock(buf, midi);
                if (block % 20 == 0) juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
            }
        };
        RecoilAudioProcessor q;
        set(q, TzIds::depth, 0.0f);
        q.prepareToPlay(48000.0, 512);
        play(q, 4.0);
        check(idx(q, TzIds::phase) == 0 && idx(q, TzIds::phaseFlip) == 0, "phase stays put with Auto off");
        set(q, TzIds::phaseAuto, 1.0f);
        q.setNonRealtime(true);
        play(q, 4.0);
        check(idx(q, TzIds::phase) == 0 && idx(q, TzIds::phaseFlip) == 0, "an export never moves the phase");
        q.setNonRealtime(false);
        set(q, TzIds::phaseAuto, 0.0f);
        play(q, 0.5);
        set(q, TzIds::phaseAuto, 1.0f);
        play(q, 5.0);
        { // a hand on the bar
            auto pump = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil(250); }; // APVTS records changes on a timer
            auto angle = [&] { return idx(q, TzIds::phase) + 180 * idx(q, TzIds::phaseFlip); };
            pump();
            const int before = angle();
            q.undo.clearUndoHistory();
            TzPhaseBar bar(q);
            bar.setSize(1158, 50);
            bar.tick();
            const auto src = juce::Desktop::getInstance().getMainMouseSource();
            auto at = [&](float x, float downX) {
                return juce::MouseEvent(src, { x, 25.0f }, juce::ModifierKeys::leftButtonModifier, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f,
                                        &bar, &bar, juce::Time::getCurrentTime(), { downX, 25.0f }, juce::Time::getCurrentTime(), 1, x != downX);
            };
            const float cycle = 430.0f / 3.6f; // px per 360 degrees on the waves
            bar.mouseDown(at(200, 200));
            for (int i = 1; i <= 10; ++i) bar.mouseDrag(at(200 + cycle * 0.025f * (float) i, 200));
            bar.mouseUp(at(200 + cycle * 0.25f, 200));
            check(std::abs(angle() - (before + 90) % 360) <= 1, "dragging the bass a quarter cycle turns it 90 degrees");
            check(idx(q, TzIds::phaseAuto) == 0, "a hand on the bar switches Auto off");
            pump();
            q.undo.undo();
            check(angle() == before && idx(q, TzIds::phaseAuto) == 1, "one undo takes the drag and the Auto switch back");
            bar.mouseDown(at(850 + 60, 910)); // the slider's middle
            bar.mouseUp(at(910, 910));
            check(idx(q, TzIds::phase) == 90, "the slider sets the angle");
            pump();
            q.undo.undo();
            pump();
            check(angle() == before && idx(q, TzIds::phaseAuto) == 1, "and undoes");
        }
        { // the editor open, then Auto clicked: no waiting for more kicks
            RecoilAudioProcessor r2;
            set(r2, TzIds::depth, 0.0f);
            r2.watchPhase(true);
            r2.prepareToPlay(48000.0, 512);
            play(r2, 3.0);
            set(r2, TzIds::phaseAuto, 1.0f);
            play(r2, 0.25);
            check(std::abs(idx(r2, TzIds::phase) + 180 * idx(r2, TzIds::phaseFlip) - 180) < 10, "Auto fixes a clash it already heard at once");
        }
        const int found = idx(q, TzIds::phase) + 180 * idx(q, TzIds::phaseFlip);
        check(std::abs(found - 180) < 10, "Auto turns an upside-down bass over");
        juce::MemoryBlock saved;
        q.getStateInformation(saved);
        RecoilAudioProcessor w;
        w.setStateInformation(saved.getData(), (int) saved.getSize());
        w.prepareToPlay(48000.0, 512);
        play(w, 4.0);
        check(idx(w, TzIds::phaseAuto) == 1 && idx(w, TzIds::phase) + 180 * idx(w, TzIds::phaseFlip) == found, "a session keeps the angle Auto found");
    }
    std::printf("%d failed\n", failed);
    return failed;
}

static int recordPreview(const juce::File& dir) {
    constexpr double fs = 48000.0, twoPi = juce::MathConstants<double>::twoPi;
    constexpr int kFps = 30, kFrames = 8 * kFps, kWarmUp = 3 * kFps, block = 64, perFrame = (int) fs / kFps / block;
    RecoilAudioProcessor proc;
    auto set = [&](const char* id, float v) { auto* prm = proc.apvts.getParameter(id); prm->setValueNotifyingHost(prm->convertTo0to1(v)); };
    const auto rest = recoil::CurveShape::preset(recoil::Curve::Tight);
    proc.editCurve(rest);
    set(TzIds::depth, 9.0f);
    FakePlayHead head;
    head.bpm = 120.0;
    proc.setPlayHead(&head);
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorAndMakeActive());
    auto* tz = dynamic_cast<RecoilEditor*>(ed.get());

    juce::AudioBuffer<float> buf(4, block);
    juce::MidiBuffer midi;
    std::vector<juce::Image> shots;
    juce::Image still;
    long n = -(long) kWarmUp * perFrame * block; // the loop starts on a downbeat
    static double clock = 1.0e6;
    uiClock = [] { return clock; };
    for (int f = -kWarmUp; f < kFrames; ++f) {
        const double t = (double) f / kFps;
        if (f == 45) set(TzIds::phaseAuto, 1.0f);
        if (f == 195) { set(TzIds::phaseAuto, 0.0f); set(TzIds::phaseFlip, 0.0f); set(TzIds::phase, 0.0f); }
        if (t >= 3.2 && t <= 6.2) {
            const float s = (float) std::pow(std::sin(juce::MathConstants<double>::pi * (t - 3.2) / 3.0), 2.0);
            auto shape = rest;
            for (int i = 1; i + 1 < shape.count; ++i) shape.move(i, rest.pts[(size_t) i].t + 0.13f * s, rest.pts[(size_t) i].v);
            proc.editCurve(shape);
            set(TzIds::depth, 9.0f + 5.0f * s);
        }
        for (int k = 0; k < perFrame; ++k) {
            head.samples = n;
            for (int i = 0; i < block; ++i, ++n) {
                const double tb = std::fmod((double) n / fs + 8.0, 0.5), ph = twoPi * 48.0 * tb;
                const double kick = 0.9 * std::sin(ph + twoPi * 1.5 * (1.0 - std::exp(-tb * 60.0))) * std::exp(-tb * 9.0);
                double bass = 0.0; // a held note, 140 degrees off the kick's tail
                for (int h = 1; h <= 5; ++h) bass += 0.45 * std::sin(h * (ph + twoPi * (1.5 + 140.0 / 360.0))) / (h * h);
                for (int c = 0; c < 4; ++c) buf.setSample(c, i, (float) (c < 2 ? bass : kick));
            }
            proc.processBlock(buf, midi);
        }
        tz->refresh();
        if (f == 0) still = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
        if (f >= 0) shots.push_back(ed->createComponentSnapshot(ed->getLocalBounds(), true, 1.5f));
        clock += 1000.0 / kFps;
        juce::MessageManager::getInstance()->runDispatchLoopUntil(f >= 45 && f < 50 ? 60 : 1); // Auto's answer comes on a timer
    }
    dir.createDirectory();
    auto write = [&dir](const juce::Image& img, const juce::String& name) {
        const auto file = dir.getChildFile(name);
        file.deleteFile(); // a stream appends
        juce::FileOutputStream os(file);
        juce::PNGImageFormat().writeImageToStream(img, os);
    };
    write(still, "still.png");
    for (size_t i = 0; i < shots.size(); ++i) write(shots[i], juce::String((int) i).paddedLeft('0', 3) + ".png");
    proc.editorBeingDeleted(ed.get());
    return 0;
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String(argv[1]) == "--preview") return recordPreview(juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]));
    if (argc > 1 && juce::String(argv[1]) == "--check") return checkState();
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "recoil-snapshot.png"));
    bool noSc = false, sync = false, scf = false, clash = false;
    int phase = 0;
    juce::Point<int> hoverAt { -1, -1 };
    int width = 0, height = 0, curve = -1, viewIndex = -1;
    double fps = 0.0;
    std::vector<juce::AudioBuffer<float>> recorded;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--no-sidechain") noSc = true;
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--sync") sync = true;
        else if (a == "--clash") clash = true;
        else if (a == "--hover" && i + 2 < argc) { hoverAt.x = juce::String(argv[++i]).getIntValue(); hoverAt.y = juce::String(argv[++i]).getIntValue(); }
        else if (a == "--phase" && i + 1 < argc) phase = juce::String(argv[++i]).getIntValue();
        else if (a == "--curve" && i + 1 < argc) curve = juce::String(argv[++i]).getIntValue();
        else if (a == "--view" && i + 1 < argc) viewIndex = juce::String(argv[++i]).getIntValue();
        else if (a == "--height" && i + 1 < argc) height = juce::String(argv[++i]).getIntValue();
        else if (a == "--no-split") scf = true;
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
    }

    RecoilAudioProcessor proc;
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
    set(TzIds::phaseFlip, phase >= 180 ? 1.0f : 0.0f);
    set(TzIds::phase, (float) (phase % 180));
    if (viewIndex >= 0) proc.apvts.state.setProperty("scopeView2", viewIndex, nullptr);
    const double fs = 48000.0;
    const int block = 128;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.watchPhase(true); // as if the editor had been open all along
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
            if (clash) bass = -0.8 * kick;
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
    auto* tz = dynamic_cast<RecoilEditor*>(ed.get());
    if (width > 0) ed->setSize(width, height > 0 ? height : juce::roundToInt(width * 740.0 / 1160.0));
    tz->refresh();
    if (hoverAt.x >= 0)
        if (auto* c = ed->getChildComponent(0)->getComponentAt(hoverAt)) { // the panel: the editor itself isn't on screen
            const auto at = c->getLocalPoint(ed.get(), hoverAt).toFloat();
            c->mouseMove(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), at, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, c, c,
                                          juce::Time::getCurrentTime(), at, juce::Time::getCurrentTime(), 0, false));
        }
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "Recoil");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("editor %dx%d\nwrote %s\n", ed->getWidth(), ed->getHeight(), out.getFullPathName().toRawUTF8());
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    proc.editorBeingDeleted(ed.get());
    return 0;
}
