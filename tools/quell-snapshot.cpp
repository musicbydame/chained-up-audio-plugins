// quell-snapshot: renders the plug-in editor to a PNG after running audio through the real
// processor, so the UI can be checked without a host.  Usage: quell-snapshot out.png
//
// The audio is a vocal-like harmonic tone, a narrow resonance at 3.2 kHz, a 6 kHz whistle and
// a little noise. That's the same idea as the write-up's test clip, so the display has
// something to cut.

#include "../plugin/PluginEditor.h"
#include "../plugin/PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "quell-snapshot.png"));

    QuellAudioProcessor proc;
    const double fs = 48000.0;
    const int block = 512;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);

    auto set = [&](const juce::String& id, float v) {
        auto* p = proc.apvts.getParameter(id);
        p->setValueNotifyingHost(p->convertTo0to1(v));
    };
    set(ParamIDs::resOn, 1);
    set(ParamIDs::band(0, "on"), 1); set(ParamIDs::band(0, "freq"), 60); set(ParamIDs::band(0, "type"), 3);
    set(ParamIDs::band(1, "on"), 1); set(ParamIDs::band(1, "freq"), 220); set(ParamIDs::band(1, "gain"), 3.5f); set(ParamIDs::band(1, "q"), 0.8f);
    set(ParamIDs::band(3, "on"), 1); set(ParamIDs::band(3, "freq"), 1500); set(ParamIDs::band(3, "gain"), -2.0f); set(ParamIDs::band(3, "q"), 1.4f);
    set(ParamIDs::band(3, "dyn"), 1); set(ParamIDs::band(3, "thr"), -40); set(ParamIDs::band(3, "range"), -6);
    set(ParamIDs::band(6, "on"), 1); set(ParamIDs::band(6, "type"), 2); set(ParamIDs::band(6, "freq"), 9000); set(ParamIDs::band(6, "gain"), 3);

    juce::AudioBuffer<float> buf(proc.getTotalNumInputChannels(), block);
    juce::MidiBuffer midi;
    juce::Random rng(7);
    double ph[80] = {}, wph = 0, t = 0;
    // simple resonant peak at 3.2 kHz (RBJ peaking, +16 dB, Q 18), same as the write-up's clip
    const double A = std::pow(10, 16.0 / 40), w0 = 2 * juce::MathConstants<double>::pi * 3200 / fs, al = std::sin(w0) / 36;
    const double a0 = 1 + al / A, b0 = (1 + al * A) / a0, b1 = -2 * std::cos(w0) / a0, b2 = (1 - al * A) / a0, a2 = (1 - al / A) / a0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;

    auto pump = [&](int blocks) {
        for (int b = 0; b < blocks; ++b) {
            buf.clear();
            for (int i = 0; i < block; ++i, t += 1.0 / fs) {
                const double f0 = 170 * (1 + 0.012 * std::sin(2 * juce::MathConstants<double>::pi * 5.2 * t));
                double s = 0;
                for (int h = 1; h < 70; ++h) {
                    ph[h] += 2 * juce::MathConstants<double>::pi * h * f0 / fs;
                    const double fh = h * f0;
                    const double form = 1 + 2.2 * std::exp(-0.5 * std::pow(std::log2(fh / 550) / 0.3, 2))
                                          + 1.6 * std::exp(-0.5 * std::pow(std::log2(fh / 1500) / 0.3, 2))
                                          + 1.2 * std::exp(-0.5 * std::pow(std::log2(fh / 2600) / 0.3, 2));
                    s += 0.05 * std::pow(h, -0.9) * form * std::sin(ph[h]);
                }
                s += 0.002 * (rng.nextDouble() * 2 - 1);
                const double y = b0 * s + b1 * x1 + b2 * x2 - b1 * y1 - a2 * y2;
                x2 = x1; x1 = s; y2 = y1; y1 = y;
                wph += 2 * juce::MathConstants<double>::pi * 6000 / fs;
                const float v = (float) (y + 0.012 * std::sin(wph));
                buf.setSample(0, i, v);
                buf.setSample(1, i, v);
            }
            proc.processBlock(buf, midi);
        }
    };

    pump(150);
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    ed->setVisible(true);
    for (int i = 0; i < 12; ++i) {           // let the display timers pick up and smooth a few frames
        pump(8);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(40);
    }
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    if (!os.openedOk() || !juce::PNGImageFormat().writeImageToStream(img, os)) return 1;
    std::printf("wrote %s\n", out.getFullPathName().toRawUTF8());
    return 0;
}
