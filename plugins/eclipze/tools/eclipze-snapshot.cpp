// eclipze-snapshot: plays a synthetic unmastered mix through the real processor next to a
// synthetic "mastered" reference, then renders the editor to a PNG, so the UI can be checked
// without a host.
//   Usage: eclipze-snapshot out.png [--ref] [--demaster] [--empty] [--width N --height N]
//   --ref       listen to the reference (the A/B switch on REF)
//   --demaster  turn de-master on
//   --empty     no reference loaded (the drop zone)

#include "ChainedUpLayoutAudit.h"
#include <cstdlib>
#include "../plugin/EclipzeEditor.h"
#include "../plugin/EclipzeProcessor.h"
#include "ChainedUpFrameProbe.h"
#include "ChainedUpNullRender.h"

#include <juce_audio_utils/juce_audio_utils.h>

struct FakePlayHead : juce::AudioPlayHead {
    double fs = 48000.0;
    long samples = 0;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setBpm(124.0);
        info.setIsPlaying(true);
        info.setTimeInSamples(samples);
        info.setTimeInSeconds((double) samples / fs);
        info.setPpqPosition((double) samples / fs * 124.0 / 60.0);
        return info;
    }
};

namespace {
constexpr double kTwoPi = 6.283185307179586;

// A little four-on-the-floor track: kick, hat, bass, a pad that comes in for the second half
// of every 16 bars. `mastered` pushes it into a clipper the way a loud master would.
void synth(double fs, double seconds, bool mastered, std::vector<float>& l, std::vector<float>& r) {
    const long n = (long) (fs * seconds);
    l.assign((size_t) n, 0.0f);
    r.assign((size_t) n, 0.0f);
    const double beat = 60.0 / 124.0;
    juce::Random rng(11);
    double kickPh = 0, bassPh = 0, padPh = 0;
    for (long i = 0; i < n; ++i) {
        const double t = (double) i / fs, tb = std::fmod(t, beat), bar = t / (beat * 4.0);
        const double f = 48.0 + 112.0 * std::exp(-tb * 40.0);
        kickPh += kTwoPi * f / fs;
        const double kick = 0.8 * std::sin(kickPh) * std::exp(-tb * 8.0);
        const double hatT = std::fmod(t + beat * 0.5, beat);
        const double hat = 0.12 * (rng.nextFloat() * 2.0 - 1.0) * std::exp(-hatT * 60.0);
        const double notes[] = { 41.2, 41.2, 49.0, 55.0 };
        bassPh += kTwoPi * notes[(int) bar % 4] / fs;
        const double duck = 1.0 - 0.7 * std::exp(-tb * 10.0);
        const double bass = 0.3 * (std::sin(bassPh) + 0.3 * std::sin(2 * bassPh)) * duck;
        const bool padOn = std::fmod(bar, 16.0) >= 8.0;
        padPh += kTwoPi * 220.0 / fs;
        const double pad = padOn ? 0.1 * (std::sin(padPh) + 0.5 * std::sin(1.5 * padPh) + 0.3 * std::sin(2.01 * padPh)) : 0.0;
        double L = kick + bass + hat * 0.7 + pad * 1.1, R = kick + bass + hat * 1.3 + pad * 0.9;
        if (mastered) { L = std::tanh(3.2 * L) * 0.95; R = std::tanh(3.2 * R) * 0.95; }
        else { L *= 0.45; R *= 0.45; }
        l[(size_t) i] = (float) L;
        r[(size_t) i] = (float) R;
    }
}
} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String(argv[2]) == "--null-ref") { // the same check with a reference playing, de-master on, listening to it
        EclipzeAudioProcessor np;
        np.setRateAndBufferSizeDetails(48000.0, 512);
        np.prepareToPlay(48000.0, 512);
        eclipze::RefAudio a;
        a.sampleRate = 44100.0;
        synth(a.sampleRate, 30.0, true, a.ch[0], a.ch[1]);
        np.installReference(0, RefTrack::make(std::move(a), "Null reference", {}));
        np.cueReference(0, 0.0);
        for (const char* id : { EzIds::ab, EzIds::demaster }) {
            auto* prm = np.apvts.getParameter(id);
            prm->setValueNotifyingHost(prm->convertTo0to1(1.0f));
        }
        FakePlayHead head;
        np.setPlayHead(&head);
        return cua::nullRender(np, juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), 600, 0,
                               [&](long long pos) { head.samples = (long) pos; }) ? 0 : 1;
    }
    if (argc > 2 && juce::String(argv[2]) == "--null") { // null-render check: fixed audio in, raw output to argv[1]
        EclipzeAudioProcessor np;
        
        return cua::nullRender(np, juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), 600, 0) ? 0 : 1;
    }
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "eclipze-snapshot.png"));
    bool listenRef = false, deMaster = false, empty = false;
    int width = 0, height = 0;
    double fps = 0.0;
    std::vector<juce::AudioBuffer<float>> recorded;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--ref") listenRef = true;
        else if (a == "--demaster") deMaster = true;
        else if (a == "--empty") empty = true;
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--height" && i + 1 < argc) height = juce::String(argv[++i]).getIntValue();
    }

    EclipzeAudioProcessor proc;
    auto set = [&](const char* id, float v) {
        auto* prm = proc.apvts.getParameter(id);
        prm->setValueNotifyingHost(prm->convertTo0to1(v));
    };
    const double fs = 48000.0;
    const int block = 512;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);

    if (!empty) {
        eclipze::RefAudio a;
        a.sampleRate = 44100.0;
        synth(a.sampleRate, 150.0, true, a.ch[0], a.ch[1]);
        proc.installReference(0, RefTrack::make(std::move(a), "Club Master (reference)", {}));
        eclipze::RefAudio b;
        b.sampleRate = 44100.0;
        synth(b.sampleRate, 30.0, true, b.ch[0], b.ch[1]);
        proc.installReference(2, RefTrack::make(std::move(b), "Second Reference", {}));
        proc.cueReference(0, 0.0);
    }
    if (listenRef) set(EzIds::ab, 1);
    if (deMaster) set(EzIds::demaster, 1);

    std::vector<float> mixL, mixR;
    synth(fs, 40.0, false, mixL, mixR);

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    auto* ez = dynamic_cast<EclipzeEditor*>(ed.get());
    if (width > 0) ed->setSize(width, height > 0 ? height : width * 640 / 1000);

    FakePlayHead head;
    head.fs = fs;
    proc.setPlayHead(&head);
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    long n = 0, nextHist = 0;
    const long total = (long) (34.0 * fs);
    while (n < total) {
        head.samples = n;
        for (int i = 0; i < block; ++i) {
            buf.setSample(0, i, mixL[(size_t) (n + i)]);
            buf.setSample(1, i, mixR[(size_t) (n + i)]);
        }
        if (fps > 0.0 && n > total - (long) (6.0 * fs)) recorded.push_back(buf);
        proc.processBlock(buf, midi);
        n += block;
        if (n >= nextHist) { ez->pushHistory(); nextHist += (long) (0.1 * fs); }
    }
    std::printf("mix %.1f LUFS, ref %.1f LUFS, gains mix %.1f / ref %.1f dB, de-master %.1f dB\n", proc.readout.mixLufs.load(),
                proc.readout.refLufs.load(), proc.readout.mixGainDb.load(), proc.readout.refGainDb.load(), proc.readout.boostDb.load());

    ez->refresh();
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "ECLIPZE");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("editor %dx%d\nwrote %s\n", ed->getWidth(), ed->getHeight(), out.getFullPathName().toRawUTF8());
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    proc.editorBeingDeleted(ed.get());
    return 0;
}
