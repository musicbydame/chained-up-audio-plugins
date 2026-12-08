// implozion-snapshot: runs IMPLOZION on a beat with snare hits (live mode) or loads a sample
// (sample mode) and renders the editor to a PNG, so the UI can be checked without a host.
//   Usage: implozion-snapshot out.png [--sample [file]] [--preset N] [--width N] [--height N] [--fps S]
//   --sample [file]  sample mode with that file (or a made-up vocal "hey" if none is given)
//   --empty          as it opens: sample mode, nothing loaded yet
//   --fps S          then open the editor live on the fastest display (see ChainedUpFrameProbe.h)

#include "ChainedUpLayoutAudit.h"
#include <cstdlib>
#include "../plugin/ImplozionEditor.h"
#include "../plugin/ImplozionProcessor.h"
#include "ChainedUpFrameProbe.h"
#include "ChainedUpNullRender.h"
#include "ChainedUpWindow.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <thread>

struct FakePlayHead : juce::AudioPlayHead {
    double fs = 48000.0, bpm = 140.0;
    long samples = 0;
    juce::Optional<PositionInfo> getPosition() const override {
        PositionInfo info;
        info.setBpm(bpm);
        info.setIsPlaying(true);
        info.setTimeInSamples((int64_t) samples);
        info.setPpqPosition((double) samples / fs * bpm / 60.0);
        return info;
    }
};

// a breathy vowel with a pitch glide, 0.6 s
juce::File makeVocal(double fs) {
    const auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("implozion-hey.wav");
    juce::AudioBuffer<float> b(2, (int) (0.6 * fs));
    juce::Random rng(4);
    double ph = 0.0;
    for (int i = 0; i < b.getNumSamples(); ++i) {
        const double t = i / fs, f0 = 220.0 + 60.0 * std::exp(-t * 6.0);
        ph += juce::MathConstants<double>::twoPi * f0 / fs;
        double v = 0.0;
        for (int h = 1; h < 30; ++h) {
            const double fh = h * f0;
            const double form = std::exp(-0.5 * std::pow(std::log2(fh / 700.0) / 0.35, 2)) + 0.7 * std::exp(-0.5 * std::pow(std::log2(fh / 1200.0) / 0.3, 2));
            v += form * std::sin(h * ph) / h;
        }
        v += 0.05 * (rng.nextFloat() - 0.5f);
        const double env = std::min(1.0, t * 80.0) * std::exp(-t * 3.0);
        b.setSample(0, i, (float) (0.5 * v * env));
        b.setSample(1, i, (float) (0.5 * v * env));
    }
    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os(f.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(os, juce::AudioFormatWriterOptions().withSampleRate(fs).withNumChannels(2).withBitsPerSample(24)));
    w->writeFromAudioSampleBuffer(b, 0, b.getNumSamples());
    return f;
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String(argv[2]) == "--null") { // null-render check: fixed audio in, raw output to argv[1]
        ImplozionAudioProcessor np;
        
        return cua::nullRender(np, juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), 1500, 3) ? 0 : 1;
    }
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "implozion-snapshot.png"));
    bool sampleMode = false, empty = false;
    juce::String samplePath;
    int width = 0, height = 0, preset = -1;
    double fps = 0.0;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--empty") sampleMode = empty = true;
        else if (a == "--sample") {
            sampleMode = true;
            if (i + 1 < argc && !juce::String(argv[i + 1]).startsWith("--")) samplePath = argv[++i];
        } else if (a == "--preset" && i + 1 < argc) preset = juce::String(argv[++i]).getIntValue();
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--height" && i + 1 < argc) height = juce::String(argv[++i]).getIntValue();
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
    }

    ImplozionAudioProcessor proc;
    if (preset >= 0) proc.presetManager().loadFactory(preset);
    if (!sampleMode) proc.apvts.getParameter(IzIds::liveListen)->setValueNotifyingHost(1.0f); // the beat run listens live
    const double fs = 48000.0;
    const int block = 512;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);
    FakePlayHead head;
    head.fs = fs;
    proc.setPlayHead(&head);

    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    std::vector<juce::AudioBuffer<float>> recorded;
    const double beat = 60.0 / head.bpm;
    juce::Random rng(2);
    long n = 0;
    auto pump = [&](double seconds, bool hits) {
        const long until = n + (long) (seconds * fs);
        while (n < until) {
            head.samples = n;
            buf.clear();
            if (hits)
                for (int i = 0; i < block; ++i) {
                    const double t = (double) (n + i) / fs, tb = std::fmod(t, 2.0 * beat); // a snare on 2 and 4
                    const double tt = tb - beat;
                    if (tt >= 0.0 && tt < 0.3) {
                        const float v = (float) ((0.6 * (rng.nextFloat() * 2.0f - 1.0f) + 0.4 * std::sin(juce::MathConstants<double>::twoPi * 185.0 * tt)) * std::exp(-tt * 16.0));
                        buf.setSample(0, i, v);
                        buf.setSample(1, i, v);
                    }
                }
            if (fps > 0.0 && recorded.size() < 2000) recorded.push_back(buf);
            proc.processBlock(buf, midi);
            n += block;
            std::this_thread::sleep_for(std::chrono::microseconds(800)); // give the render thread real time
        }
    };

    if (empty) {
        pump(0.2, false);
    } else if (sampleMode) {
        const juce::File f = samplePath.isNotEmpty() ? juce::File(samplePath) : makeVocal(fs);
        proc.loadSample(f);
        for (int i = 0; i < 100 && (!proc.hasSample() || proc.sampleBusy()); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
        proc.previewSample();
        pump(0.2, false);
    } else {
        pump(6.0, true);
        // stop where a riser is playing into the next hit
        for (int k = 0; k < 400 && proc.ui().progress.load() < 0.7f; ++k) pump(block / fs, true);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    auto* iz = dynamic_cast<ImplozionEditor*>(ed.get());
    if (width > 0) ed->setSize(width, height > 0 ? height : cua::heightFor(width, ImplozionPanel::kWidth, ImplozionPanel::kHeight));
    iz->refresh();
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "IMPLOZION");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("editor %dx%d, latency %.2f s, risers %d (dropped %d), sample %s\nwrote %s\n", ed->getWidth(), ed->getHeight(), proc.latencySeconds(),
                proc.ui().risers.load(), proc.ui().dropped.load(), proc.hasSample() ? proc.sampleName().toRawUTF8() : "-",
                out.getFullPathName().toRawUTF8());
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    proc.editorBeingDeleted(ed.get());
    return 0;
}
