// seizmic-snapshot: headless UI snapshot, layout audit (CUA_AUDIT=1), SMF export verifier,
// and state round-trip verifier for SEIZMIC & SEIZMIC FX.
//
// Usage:
//   seizmic-snapshot out.png [--fx] [--finish chrome|frost|lime|sunset] [--style 0..5] [--seed N]
//                         [--lock-demo] [--delete-demo] [--midi] [--verify-state] [--width N]
//                         [--bars 0..2] [--import in.mid] [--stopped] [--menu]
//                         [--hover x,y]   (a point in the piano roll, in its own pixels)

#include "ChainedUpLayoutAudit.h"
#include "ChainedUpTheme.h"
#include "../plugin/SeizmicEditor.h"
#include "../plugin/SeizmicProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {

struct FakePlayHead : juce::AudioPlayHead {
    double fs = 48000.0;
    double bpm = 126.0;
    int64_t samples = 0;
    bool playing = true;

    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setBpm(bpm);
        info.setIsPlaying(playing);
        info.setTimeInSamples(samples);
        const double ppq = (double) samples / fs * bpm / 60.0;
        info.setPpqPosition(ppq);
        info.setPpqPositionOfLastBarStart(std::floor(ppq / 4.0) * 4.0);
        return info;
    }
};

bool verifySmf(const juce::File& file, int expectedBars, int expectedNotes) {
    if (!file.existsAsFile()) {
        std::fprintf(stderr, "FAIL: SMF file does not exist\n");
        return false;
    }
    juce::FileInputStream in(file);
    if (!in.openedOk()) {
        std::fprintf(stderr, "FAIL: Could not open SMF file\n");
        return false;
    }
    juce::MidiFile mf;
    if (!mf.readFrom(in)) {
        std::fprintf(stderr, "FAIL: Invalid SMF binary\n");
        return false;
    }
    if (mf.getTimeFormat() != 960) {
        std::fprintf(stderr, "FAIL: Expected 960 TPQ, got %d\n", (int) mf.getTimeFormat());
        return false;
    }
    if (mf.getNumTracks() != 1) {
        std::fprintf(stderr, "FAIL: Expected 1 track (Type 0), got %d\n", mf.getNumTracks());
        return false;
    }
    juce::MidiMessageSequence seq(*mf.getTrack(0));
    seq.updateMatchedPairs();
    int noteOns = 0, noteOffs = 0;
    double endTick = 0.0;
    for (int i = 0; i < seq.getNumEvents(); ++i) {
        const auto& m = seq.getEventPointer(i)->message;
        if (m.isNoteOn()) ++noteOns;
        else if (m.isNoteOff()) ++noteOffs;
        else if (m.isEndOfTrackMetaEvent()) endTick = m.getTimeStamp();
    }
    const double expectedTicks = expectedBars * 4.0 * 960.0;
    if (noteOns != expectedNotes || noteOffs != expectedNotes) {
        std::fprintf(stderr, "FAIL: SMF note count mismatch (on=%d off=%d expected=%d)\n", noteOns, noteOffs, expectedNotes);
        return false;
    }
    if (std::abs(endTick - expectedTicks) > 1.0) {
        std::fprintf(stderr, "FAIL: SMF endOfTrack mismatch (got %.1f expected %.1f)\n", endTick, expectedTicks);
        return false;
    }
    std::printf("SMF OK: %s (960 TPQ, %d matched notes, endOfTrack=%.0f ticks)\n",
                file.getFileName().toRawUTF8(), noteOns, endTick);
    return true;
}

bool verifyStateRoundTrip(SeizmicAudioProcessor& proc) {
    // Mutate state: lock note 0, edit note, roll seed, change drag octave, set previewPlaying=true
    proc.setSeed(731942, true);
    if (!proc.pattern().notes.empty())
        proc.toggleLockStep(proc.pattern().notes.front().step);
    proc.setPreviewPlaying(true);

    const uint32_t expectedSeed = proc.currentSeed();
    const int expectedLocks = proc.lockedCount();
    const auto expectedNotes = proc.pattern().notes;

    juce::MemoryBlock blob;
    proc.getStateInformation(blob);

    SeizmicAudioProcessor restored(proc.isFxMode());
    restored.setStateInformation(blob.getData(), (int) blob.getSize());
    restored.forceRegenerate();

    if (restored.currentSeed() != expectedSeed) {
        std::fprintf(stderr, "FAIL: State round-trip seed mismatch (%u vs %u)\n", restored.currentSeed(), expectedSeed);
        return false;
    }
    if (restored.lockedCount() != expectedLocks) {
        std::fprintf(stderr, "FAIL: State round-trip lockedCount mismatch (%d vs %d)\n", restored.lockedCount(), expectedLocks);
        return false;
    }
    if (restored.isPreviewPlaying()) {
        std::fprintf(stderr, "FAIL: previewPlaying leaked into saved session state!\n");
        return false;
    }
    if (restored.pattern().notes.size() != expectedNotes.size()) {
        std::fprintf(stderr, "FAIL: State round-trip note count mismatch\n");
        return false;
    }
    std::printf("STATE ROUND-TRIP OK: seed=%u, locked=%d, notes=%zu, previewPlaying=false\n",
                restored.currentSeed(), restored.lockedCount(), restored.pattern().notes.size());
    return true;
}

// The first component of type T under c, depth first.
template <typename T>
T* findChild(juce::Component& c) {
    for (auto* ch : c.getChildren()) {
        if (auto* t = dynamic_cast<T*>(ch)) return t;
        if (auto* t = findChild<T>(*ch)) return t;
    }
    return nullptr;
}

} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;

    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "seizmic-snapshot.png"));
    bool fxMode = false;
    bool midiOut = false;
    bool verifyState = false;
    bool lockDemo = false;
    int styleIdx = 0;
    int seedVal = 482913;
    int width = 0;
    juce::String finishStr = "chrome";
    bool openMenu = false, stopped = false, deleteDemo = false;
    int barsIdx = -1;
    juce::String importPath, hoverAt;

    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--fx") fxMode = true;
        else if (a == "--midi") midiOut = true;
        else if (a == "--verify-state") verifyState = true;
        else if (a == "--lock-demo") lockDemo = true;
        else if (a == "--delete-demo") deleteDemo = true;
        else if (a == "--menu") openMenu = true;
        else if (a == "--stopped") stopped = true;
        else if (a == "--bars" && i + 1 < argc) barsIdx = juce::String(argv[++i]).getIntValue();
        else if (a == "--import" && i + 1 < argc) importPath = argv[++i];
        else if (a == "--hover" && i + 1 < argc) hoverAt = argv[++i];
        else if (a == "--style" && i + 1 < argc) styleIdx = juce::String(argv[++i]).getIntValue();
        else if (a == "--seed" && i + 1 < argc) seedVal = juce::String(argv[++i]).getIntValue();
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--finish" && i + 1 < argc) finishStr = juce::String(argv[++i]).toLowerCase();
    }

    if (finishStr == "frost") Cua::setFinish(Cua::Finish::Frost, false);
    else if (finishStr == "lime") Cua::setFinish(Cua::Finish::Lime, false);
    else if (finishStr == "sunset") Cua::setFinish(Cua::Finish::Sunset, false);
    else Cua::setFinish(Cua::Finish::Chrome, false);

    SeizmicAudioProcessor proc(fxMode);
    if (auto* p = proc.apvts.getParameter(GzIds::style))
        p->setValueNotifyingHost(p->convertTo0to1((float) juce::jlimit(0, (int) seizmic::Style::Count - 1, styleIdx)));
    if (auto* p = proc.apvts.getParameter(GzIds::bars); p != nullptr && barsIdx >= 0)
        p->setValueNotifyingHost(p->convertTo0to1((float) juce::jlimit(0, 2, barsIdx)));
    proc.setSeed((uint32_t) seedVal, true);
    proc.forceRegenerate();
    if (importPath.isNotEmpty()
        && !proc.importMidiFile(juce::File::getCurrentWorkingDirectory().getChildFile(importPath))) {
        std::fprintf(stderr, "FAIL: import: %s\n", proc.lastError().toRawUTF8());
        return 1;
    }

    if (lockDemo && proc.pattern().notes.size() >= 3) {
        proc.toggleLockStep(proc.pattern().notes[0].step);
        proc.toggleLockStep(proc.pattern().notes[2].step);
        proc.toggleSlideStep(proc.pattern().notes[1].step);
    }

    if (deleteDemo && proc.pattern().notes.size() >= 5)
        proc.suppressStep(proc.pattern().notes[4].step);

    const double fs = 48000.0;
    const int block = 512;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);
    FakePlayHead head;
    head.fs = fs;
    head.playing = !stopped;
    proc.setPlayHead(&head);

    if (!fxMode && !stopped)
        proc.setPreviewPlaying(true);

    // Run ~1.25 beats so playhead cursor is visibly positioned inside bar 1 and synth renders audio
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    float peak = 0.0f;
    int midiEventsOut = 0;
    const int64_t totalSamples = (int64_t) (1.35 * 60.0 / head.bpm * fs);
    for (int64_t n = 0; n < totalSamples; n += block) {
        head.samples = n;
        buf.clear();
        midi.clear();
        proc.processBlock(buf, midi);
        peak = std::max(peak, buf.getMagnitude(0, block));
        midiEventsOut += midi.getNumEvents();
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    auto* gzEd = dynamic_cast<SeizmicEditor*>(ed.get());
    if (width > 0) ed->setSize(width, width * SeizmicPanel::kHeight / SeizmicPanel::kWidth);
    if (gzEd != nullptr) gzEd->refresh();

    if (hoverAt.isNotEmpty()) {
        if (auto* view = findChild<PatternView>(*ed)) {
            const juce::Point<float> pt(hoverAt.upToFirstOccurrenceOf(",", false, false).getFloatValue(),
                                        hoverAt.fromFirstOccurrenceOf(",", false, false).getFloatValue());
            const auto now = juce::Time::getCurrentTime();
            view->mouseMove(juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), pt, {}, 0.0f, 0.0f, 0.0f,
                                             0.0f, 0.0f, view, view, now, pt, now, 0, false));
        }
    }
    if (openMenu) {
        if (auto* picker = findChild<cua::FinishPicker>(*ed)) picker->showMenu();
        juce::Thread::sleep(300); // the menu's slide is timed from when it opened
    }

    if (std::getenv("CUA_AUDIT") != nullptr)
        cua::audit::run(*ed, fxMode ? "SEIZMIC FX" : "SEIZMIC");

    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.getParentDirectory().createDirectory();
    out.deleteFile();
    {
        juce::FileOutputStream os(out);
        juce::PNGImageFormat().writeImageToStream(img, os);
    }

    std::printf("SEIZMIC%s snapshot: style=%s, seed=%u, notes=%zu, peak=%.3f, midiEvents=%d -> %s\n",
                fxMode ? " FX" : "",
                seizmic::styleInfo(proc.pattern().style).name,
                proc.currentSeed(),
                proc.pattern().notes.size(),
                peak,
                midiEventsOut,
                out.getFullPathName().toRawUTF8());

    int exitCode = 0;
    if (midiOut) {
        const auto mid = proc.exportMidi(false);
        if (!verifySmf(mid, proc.pattern().bars, (int) proc.pattern().notes.size()))
            exitCode = 1;
    }
    if (verifyState) {
        if (!verifyStateRoundTrip(proc))
            exitCode = 1;
    }
    return exitCode;
}
