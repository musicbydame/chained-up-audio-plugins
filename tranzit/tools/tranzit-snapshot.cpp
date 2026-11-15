// tranzit-snapshot: runs a kick and a bass line through the real processor and renders the
// editor to a PNG, caught just after a kick lands, so the UI can be checked without a host.
//   Usage: tranzit-snapshot out.png [--no-sidechain] [--width N]

#include "../plugin/TranzitEditor.h"
#include "../plugin/TranzitProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "tranzit-snapshot.png"));
    bool noSc = false;
    int width = 0;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--no-sidechain") noSc = true;
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
    }

    TranzitAudioProcessor proc;
    if (noSc) {
        auto layout = proc.getBusesLayout();
        layout.inputBuses.getReference(1) = juce::AudioChannelSet::disabled();
        proc.setBusesLayout(layout);
    }
    const double fs = 48000.0;
    const int block = 128;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);

    juce::AudioBuffer<float> buf(proc.getTotalNumInputChannels(), block);
    juce::MidiBuffer midi;
    const double twoPi = juce::MathConstants<double>::twoPi;
    const double beat = 60.0 / 124.0; // 124 BPM, four on the floor
    double kickPh = 0, bassPh = 0;
    long n = 0;

    // Run 2.5 beats' worth, then stop 25 ms after the kick on beat 3.
    const long stopAt = (long) ((2.0 * beat + 0.025) * fs);
    while (n < stopAt) {
        buf.clear();
        for (int i = 0; i < block; ++i, ++n) {
            const double t = (double) n / fs, tb = std::fmod(t, beat);
            // kick: pitch sweep 160 -> 48 Hz, exponential decay
            const double f = 48.0 + 112.0 * std::exp(-tb * 40.0);
            kickPh += twoPi * f / fs;
            const double kick = 0.9 * std::sin(kickPh) * std::exp(-tb * 9.0);
            // bass: rolling off-beat notes at 55 Hz with harmonics
            const double f0 = 55.0;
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
        proc.processBlock(buf, midi);
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    auto* tz = dynamic_cast<TranzitEditor*>(ed.get());
    if (width > 0) ed->setSize(width, width * 600 / 1000);
    tz->refresh();
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("editor %dx%d\nwrote %s\n", ed->getWidth(), ed->getHeight(), out.getFullPathName().toRawUTF8());
    proc.editorBeingDeleted(ed.get());
    return 0;
}
