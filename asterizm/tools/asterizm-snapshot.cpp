// asterizm-snapshot: loads material into ASTERIZM, waits for the progressions, plays a little and
// renders the editor to a PNG, so the UI can be checked without a host.
//   Usage: asterizm-snapshot out.png [--file path] [--empty] [--preset N] [--option N] [--bars N]
//                            [--width N] [--fps S] [--play beat] [--midi]
//   (no --file: a made-up minor vocal hook, 4 bars at 124 bpm)
//   --fps S   then open the editor live on the fastest display (see ChainedUpFrameProbe.h)
//   --midi    also export the MIDI file (to ~/Music/Chained Up Audio/ASTERIZM)

#include "ChainedUpLayoutAudit.h"
#include "../plugin/AsterizmEditor.h"
#include "../plugin/AsterizmProcessor.h"
#include "ChainedUpFrameProbe.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <cstdlib>
#include <thread>

struct FakePlayHead : juce::AudioPlayHead {
    double fs = 48000.0, bpm = 124.0;
    long samples = 0;
    bool playing = false;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setBpm(bpm);
        info.setIsPlaying(playing);
        info.setTimeInSamples((int64_t) samples);
        const double ppq = (double) samples / fs * bpm / 60.0;
        info.setPpqPosition(ppq);
        info.setPpqPositionOfLastBarStart(std::floor(ppq / 4.0) * 4.0);
        return info;
    }
};

// a sung minor hook (A minor), with vibrato and a little breath, as a WAV
juce::File makeHook(double fs, double bpm, int bars) {
    const auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("asterizm vocal hook Am 124bpm.wav");
    const std::vector<std::pair<int, double>> phrase { { 69, 1.5 }, { 72, 0.5 }, { 74, 1 }, { 72, 1 }, { 69, 2 }, { 67, 1 }, { 64, 1 },
                                                       { 65, 1.5 }, { 67, 0.5 }, { 69, 2 }, { -1, 1 }, { 76, 1 }, { 74, 1 }, { 72, 2 } };
    std::vector<float> out;
    double ph = 0.0, t = 0.0;
    juce::Random rng(3);
    while (t < bars * 4.0 - 1e-6)
        for (const auto& n : phrase) {
            if (t >= bars * 4.0 - 1e-6) break;
            const int len = (int) (n.second * 60.0 / bpm * fs);
            const double hz = 440.0 * std::pow(2.0, (n.first - 69) / 12.0);
            for (int i = 0; i < len; ++i) {
                const double tt = i / fs;
                ph += juce::MathConstants<double>::twoPi * hz * (1.0 + 0.004 * std::sin(juce::MathConstants<double>::twoPi * 5.5 * tt) * std::min(1.0, tt * 3.0)) / fs;
                double v = 0.0;
                for (int h = 1; h <= 10; ++h) {
                    const double fh = h * hz;
                    const double form = std::exp(-0.5 * std::pow(std::log2(fh / 800.0) / 0.5, 2)) + 0.5 * std::exp(-0.5 * std::pow(std::log2(fh / 2400.0) / 0.4, 2));
                    v += form * std::sin(h * ph) / h;
                }
                const double env = n.first < 0 ? 0.0 : std::min(1.0, tt * 40.0) * std::min(1.0, (len - i) / fs * 30.0);
                out.push_back((float) (0.5 * v * env + 0.003 * (rng.nextFloat() - 0.5f)));
            }
            t += n.second;
        }
    f.deleteFile();
    juce::AudioBuffer<float> b(1, (int) out.size());
    b.copyFrom(0, 0, out.data(), (int) out.size());
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os(f.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(os, juce::AudioFormatWriterOptions().withSampleRate(fs).withNumChannels(1).withBitsPerSample(24)));
    w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
    return f;
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "asterizm-snapshot.png"));
    bool empty = false, midiOut = false;
    juce::String filePath;
    int width = 0, preset = -1, option = 0, bars = 4;
    double fps = 0.0, playAt = 5.0;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--empty") empty = true;
        else if (a == "--midi") midiOut = true;
        else if (a == "--file" && i + 1 < argc) filePath = argv[++i];
        else if (a == "--preset" && i + 1 < argc) preset = juce::String(argv[++i]).getIntValue();
        else if (a == "--option" && i + 1 < argc) option = juce::String(argv[++i]).getIntValue();
        else if (a == "--bars" && i + 1 < argc) bars = juce::String(argv[++i]).getIntValue();
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
        else if (a == "--play" && i + 1 < argc) playAt = juce::String(argv[++i]).getDoubleValue();
    }

    AsterizmAudioProcessor proc;
    if (preset >= 0) proc.presetManager().loadFactory(preset);
    const double fs = 48000.0;
    const int block = 512;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);
    FakePlayHead head;
    head.fs = fs;
    proc.setPlayHead(&head);
    auto pumpMessages = [](int ms) { juce::MessageManager::getInstance()->runDispatchLoopUntil(ms); };

    if (!empty) {
        const juce::File f = filePath.isNotEmpty() ? juce::File(filePath) : makeHook(fs, head.bpm, bars);
        proc.loadFile(f);
    }
    const auto t0 = juce::Time::getMillisecondCounterHiRes();
    for (int i = 0; i < 400; ++i) {
        pumpMessages(25);
        if (!proc.busy() && proc.current() != nullptr && (empty || proc.hasMaterial())) break;
    }
    const auto t1 = juce::Time::getMillisecondCounterHiRes();
    if (option > 0) proc.setOption(option);

    // play into the progression with Live's transport
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    std::vector<juce::AudioBuffer<float>> recorded;
    head.playing = true;
    float peak = 0.0f;
    for (long n = 0; n < (long) (playAt * 60.0 / head.bpm * fs); n += block) {
        head.samples = n;
        buf.clear();
        proc.processBlock(buf, midi);
        peak = std::max(peak, buf.getMagnitude(0, block));
        if (fps > 0.0 && recorded.size() < 2000) recorded.push_back(buf);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    auto* az = dynamic_cast<AsterizmEditor*>(ed.get());
    if (width > 0) ed->setSize(width, width * 640 / 1000);
    az->refresh();
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "ASTERIZM");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);

    std::printf("analysed + written in %.0f ms; key %s; preview peak %.3f\n", t1 - t0, proc.keyInUse().name().c_str(), peak);
    if (const auto* a = proc.material()) std::printf("material: %d notes, %.1f beats, tuning %.1f c\n", (int) a->notes.size(), a->lengthBeats, a->tuningCents);
    for (const auto& p : proc.options()) {
        std::printf("  %c ", 'A' + p.option);
        for (const auto& c : p.chords) std::printf(" %s", c.symbol.c_str());
        std::printf("   (%s)%s\n", p.summary.c_str(), proc.material() != nullptr && !asterizm::findClash(p, *proc.material()).empty() ? "  CLASH" : "");
    }
    if (midiOut) {
        const auto mid = proc.exportMidi();
        std::printf("midi: %s (%lld bytes)\n", mid.getFullPathName().toRawUTF8(), (long long) mid.getSize());
    }
    std::printf("wrote %s\n", out.getFullPathName().toRawUTF8());
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    proc.editorBeingDeleted(ed.get());
    return 0;
}
