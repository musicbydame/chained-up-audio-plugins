// tranzit-snapshot: runs a kick and a bass line through the real processor and renders the
// editor to a PNG, caught just after a kick lands, so the UI can be checked without a host.
//   Usage: tranzit-snapshot out.png [--no-sidechain] [--width N] [--sync] [--curve N]
//   --sync      trigger from the tempo instead of the sidechain
//   --curve N   0 Follow kick, 1 Pump, 2 Smooth, 3 Tight, 4 Linear, 5 Short, 6 Long, 7 Swell, 8 Gate
//   --view N    0 curve, 1 one bar, 2 two bars, 3 meter
//   --height N  window height (with --width; otherwise the default size)
//   --no-split  duck the whole signal (turn "duck below" off)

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

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "tranzit-snapshot.png"));
    bool noSc = false, sync = false, scf = false;
    int width = 0, height = 0, curve = -1, viewIndex = -1;
    double fps = 0.0;
    std::vector<juce::AudioBuffer<float>> recorded;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--no-sidechain") noSc = true;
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
    if (width > 0) ed->setSize(width, height > 0 ? height : width * 640 / 1000);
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
