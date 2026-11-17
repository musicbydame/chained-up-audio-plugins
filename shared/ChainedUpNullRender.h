#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <functional>
#include <thread>

// Null-render check for the snapshot tools: feeds a fixed, repeatable test signal (kick, bass,
// hats; the kick alone on any sidechain channels; a MIDI note every two seconds) through a
// processor and writes every output sample as raw 32-bit floats. Render before and after a
// change and compare the files byte for byte: identical files prove the sound did not change.
namespace cua {

// beforeBlock (optional) runs before each block with the sample position, e.g. to move a fake play head.
inline bool nullRender(juce::AudioProcessor& p, const juce::File& out, int blocks = 600, int paceMs = 0,
                       std::function<void(long long)> beforeBlock = {}) {
    constexpr double fs = 48000.0, twoPi = 6.283185307179586;
    constexpr int bs = 512;
    p.enableAllBuses();
    p.setRateAndBufferSizeDetails(fs, bs);
    p.prepareToPlay(fs, bs);
    const int nIn = p.getTotalNumInputChannels(), nOut = p.getTotalNumOutputChannels();
    juce::AudioBuffer<float> buf(juce::jmax(nIn, nOut, 1), bs);
    juce::MidiBuffer midi;
    out.deleteFile();
    juce::FileOutputStream os(out);
    if (!os.openedOk()) return false;
    juce::uint32 seed = 12345u;
    long long n = 0;
    for (int b = 0; b < blocks; ++b) {
        buf.clear();
        if (beforeBlock) beforeBlock(n);
        for (int i = 0; i < bs; ++i, ++n) {
            const double t = (double) n / fs, beat = std::fmod(t, 0.5), off = std::fmod(t + 0.25, 0.5);
            const double kick = 0.8 * std::exp(-beat * 12.0) * std::sin(twoPi * 55.0 * beat * (1.0 + 2.0 * std::exp(-beat * 40.0)));
            const double bass = 0.22 * (std::sin(twoPi * 55.0 * t) + 0.5 * std::sin(twoPi * 110.0 * t) + 0.3 * std::sin(twoPi * 165.0 * t))
                                * (0.6 + 0.4 * std::sin(twoPi * 0.5 * t));
            seed = seed * 1664525u + 1013904223u;
            const double noise = (double) (seed >> 8) / 8388608.0 - 1.0;
            const double hat = 0.15 * noise * std::exp(-off * 60.0);
            for (int c = 0; c < buf.getNumChannels(); ++c) {
                const double v = c < 2 ? kick + bass + hat * (c == 0 ? 1.0 : 0.8) : kick;
                buf.setSample(c, i, (float) v);
            }
        }
        if (n % 96000 < bs) {
            midi.addEvent(juce::MidiMessage::noteOn(1, 33, (juce::uint8) 100), 0);
            midi.addEvent(juce::MidiMessage::noteOff(1, 33), bs - 1);
        }
        p.processBlock(buf, midi);
        midi.clear();
        for (int i = 0; i < bs; ++i)
            for (int c = 0; c < nOut; ++c) os.writeFloat(buf.getSample(c, i));
        if (paceMs > 0) std::this_thread::sleep_for(std::chrono::milliseconds(paceMs));
    }
    p.releaseResources();
    return true;
}

} // namespace cua
