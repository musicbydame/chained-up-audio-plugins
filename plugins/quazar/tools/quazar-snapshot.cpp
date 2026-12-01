// quazar-snapshot: plays a synthetic bass line through the real processor and renders the editor
// to a PNG, caught mid-note, so the UI can be checked without a host.
//   Usage: quazar-snapshot out.png [--preset N] [--width N --height N] [--list]
//   --preset N  load factory preset N first (see --list)
//   --fit       run listen & fit on the bass line, and show its result

#include "ChainedUpLayoutAudit.h"
#include <cstdlib>
#include "../plugin/QuazarEditor.h"
#include "../plugin/QuazarProcessor.h"
#include "ChainedUpFrameProbe.h"

#include <juce_audio_utils/juce_audio_utils.h>

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "quazar-snapshot.png"));
    int preset = -1, width = 0, height = 0;
    bool fit = false;
    double fps = 0.0;
    std::vector<juce::AudioBuffer<float>> recorded;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--preset" && i + 1 < argc) preset = juce::String(argv[++i]).getIntValue();
        else if (a == "--fit") fit = true;
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--height" && i + 1 < argc) height = juce::String(argv[++i]).getIntValue();
        else if (a == "--list") {
            for (int k = 0; k < qzpresets::kCount; ++k) std::printf("%2d  %-14s %s\n", k, qzpresets::kFactory[k].category, qzpresets::kFactory[k].name);
            return 0;
        }
    }

    QuazarAudioProcessor proc;
    const double fs = 48000.0;
    const int block = 256;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);
    if (preset >= 0) proc.loadFactoryPreset(preset);

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    auto* qz = dynamic_cast<QuazarEditor*>(ed.get());
    if (width > 0) ed->setSize(width, height > 0 ? height : width * 640 / 1000);

    if (fit) proc.startFit();

    // a bass line: E1 G1 A1 D2, eighth notes at 124 BPM, band-limited saw through a soft filter
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    const double notes[] = { 41.20, 49.00, 55.00, 73.42 };
    const double eighth = 60.0 / 124.0 / 2.0, twoPi = juce::MathConstants<double>::twoPi;
    double ph = 0.0, lp = 0.0;
    long n = 0;
    float peakIn = 0.0f, peakOut = 0.0f;
    const long stop = (long) ((14.0 * eighth + eighth * 0.6) * fs); // mid-way through a note
    while (n < stop) {
        for (int i = 0; i < block; ++i, ++n) {
            const double t = (double) n / fs, te = std::fmod(t, eighth);
            const double f = notes[(int) (t / eighth) % 4];
            ph += f / fs;
            ph -= std::floor(ph);
            double s = 0;
            for (int h = 1; h <= 40; ++h) s += std::sin(twoPi * ph * h) / h;
            lp += (s - lp) * 0.08; // a gentle low pass, like an amp
            const double env = std::min(1.0, te * 400.0) * (0.55 + 0.45 * std::exp(-te * 6.0)) * (te < eighth * 0.9 ? 1.0 : 0.2);
            buf.setSample(0, i, (float) (0.32 * lp * env));
            buf.setSample(1, i, (float) (0.32 * lp * env));
        }
        if (n > (long) fs) peakIn = std::max(peakIn, buf.getMagnitude(0, block));
        if (fps > 0.0 && recorded.size() < 4000) recorded.push_back(buf);
        proc.processBlock(buf, midi);
        if (n > (long) fs) peakOut = std::max(peakOut, buf.getMagnitude(0, block));
        qz->settle();
    }
    if (fit) {
        proc.stopFit();
        for (auto& s : proc.lastFit().did) std::printf("fit: %s\n", s.c_str());
        qz->settle();
    }
    const auto& st = proc.trackState();
    std::printf("tracked %.2f Hz (%s), level %.3f, auto gain %.1f dB, latency %d, peak in %.1f dB out %.1f dB\n", st.hz,
                st.voiced ? "voiced" : "unvoiced", st.level, st.autoGainDb, proc.getLatencySamples(),
                juce::Decibels::gainToDecibels(peakIn), juce::Decibels::gainToDecibels(peakOut));

    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "QUAZAR");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("editor %dx%d, preset \"%s\"\nwrote %s\n", ed->getWidth(), ed->getHeight(), proc.presetName().toRawUTF8(), out.getFullPathName().toRawUTF8());
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    proc.editorBeingDeleted(ed.get());
    return 0;
}
