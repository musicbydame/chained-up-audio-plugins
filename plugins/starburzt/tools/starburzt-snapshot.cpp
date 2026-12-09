// starburzt-snapshot: renders the STARBURZT editor to a PNG after running a drum loop through the
// real processor, so the UI can be checked without a host.
//   Usage: starburzt-snapshot out.png [--neutral] [--preset N] [--boost] [--full] [--width N]
//          [--switch chrome|frost|lime] [--fps S] [--list]
//   --neutral   leave every setting at its default (depth 0: nothing happens)
//   --preset N  load factory preset N (otherwise a demo: cut 10 dB inside a 70 Hz - 12 kHz multiband range)
//   --boost     demo in boost mode
//   --full      demo with the multiband range off (full band)
//   --list      print the factory presets with the level change each one makes on the loop
//   --fps S     open the editor in a real window for S seconds and report the frame rate
//               (--silent: play silence instead, as with the transport stopped)
//
// The loop: 124 bpm four-on-the-floor kick, clap on 2 and 4, 16th hats, under a sustained chord,
// so there are transients to work on and steady material that must stay untouched.

#include "ChainedUpFrameProbe.h"
#include "ChainedUpLayoutAudit.h"
#include "../plugin/StarburztEditor.h"
#include "../plugin/StarburztProcessor.h"

#include <cstdlib>
#include <juce_audio_utils/juce_audio_utils.h>

namespace {
struct Loop {
    double fs, t = 0.0, ph[6] {}, kickPh = 0.0, hpState = 0.0;
    juce::Random rng { 11 };
    explicit Loop(double f) : fs(f) {}
    float next() {
        const double beat = 60.0 / 124.0, pos = std::fmod(t, beat * 4.0);
        const double inBeat = std::fmod(pos, beat), in16 = std::fmod(pos, beat / 4.0);
        const int beatIdx = (int) (pos / beat);
        double v = 0.0;
        // kick: pitch drop 120 -> 48 Hz, plus a short click
        const double kf = 48.0 + 72.0 * std::exp(-inBeat / 0.025);
        kickPh += 2.0 * M_PI * kf / fs;
        if (inBeat < 1.0 / fs) kickPh = 0.0;
        v += 0.7 * std::exp(-inBeat / 0.18) * std::sin(kickPh) + 0.25 * std::exp(-inBeat / 0.002) * rng.nextFloat();
        // clap on 2 and 4
        const double n = rng.nextDouble() * 2.0 - 1.0;
        if (beatIdx == 1 || beatIdx == 3) v += 0.45 * std::exp(-inBeat / 0.03) * n;
        // hats: high-passed noise every 16th
        hpState = 0.6 * hpState + 0.4 * n;
        v += 0.18 * std::exp(-in16 / 0.012) * (n - hpState);
        // sustained chord (A minor), steady material
        const double fr[6] = { 220.0, 261.63, 329.63, 440.0, 523.25, 659.26 };
        for (int i = 0; i < 6; ++i) {
            ph[i] += 2.0 * M_PI * fr[i] / fs;
            v += 0.035 * std::sin(ph[i]);
        }
        t += 1.0 / fs;
        return (float) v;
    }
};
} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "starburzt-snapshot.png"));

    bool neutral = false, boost = false, list = false, full = false, silent = false;
    int width = 0, preset = -1;
    double fps = 0.0;
    juce::String switchTo;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--neutral") neutral = true;
        else if (a == "--boost") boost = true;
        else if (a == "--list") list = true;
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--preset" && i + 1 < argc) { preset = juce::String(argv[++i]).getIntValue(); neutral = true; }
        else if (a == "--full") full = true;
        else if (a == "--switch" && i + 1 < argc) switchTo = juce::String(argv[++i]).toLowerCase();
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
        else if (a == "--silent") silent = true;
    }

    const double fs = 48000.0;
    const int block = 512;
    if (list) {
        StarburztProcessor probe;
        for (int i = 0; i < probe.presetManager().numFactory(); ++i) {
            StarburztProcessor proc;
            proc.setRateAndBufferSizeDetails(fs, block);
            proc.prepareToPlay(fs, block);
            proc.presetManager().loadFactory(i);
            Loop loop(fs);
            juce::AudioBuffer<float> buf(2, block);
            juce::MidiBuffer midi;
            double in = 0, outE = 0, peakIn = 0, peakOut = 0;
            for (int b = 0; b < 400; ++b) {
                for (int s = 0; s < block; ++s) { const float v = loop.next(); buf.setSample(0, s, v); buf.setSample(1, s, v); }
                if (b >= 40) { in += buf.getRMSLevel(0, 0, block); peakIn = std::max(peakIn, (double) buf.getMagnitude(0, 0, block)); }
                proc.processBlock(buf, midi);
                if (b >= 40) { outE += buf.getRMSLevel(0, 0, block); peakOut = std::max(peakOut, (double) buf.getMagnitude(0, 0, block)); }
            }
            const auto& fp = proc.presetManager().factoryPreset(i);
            std::printf("%2d %-28s %-12s level %+5.1f dB  peak %+5.1f dB\n", i, fp.name.toRawUTF8(), fp.category.toRawUTF8(),
                        20 * std::log10((outE + 1e-12) / (in + 1e-12)), 20 * std::log10((peakOut + 1e-12) / (peakIn + 1e-12)));
        }
        return 0;
    }

    StarburztProcessor proc;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);
    auto set = [&](const juce::String& id, float v) {
        auto* p = proc.apvts.getParameter(id);
        p->setValueNotifyingHost(p->convertTo0to1(v));
    };
    if (preset >= 0) proc.presetManager().loadFactory(preset);
    if (!neutral) {
        set(SbIDs::mode, boost ? 1.0f : 0.0f);
        set(SbIDs::depth, boost ? 8.0f : 10.0f);
        set(SbIDs::sensitivity, 6.0f);
        set(SbIDs::sharpness, 3.5f);
        set(SbIDs::decay, 2.5f);
        if (!full) {
            set(SbIDs::loCutOn, 1); set(SbIDs::loCut, 70);
            set(SbIDs::hiCutOn, 1); set(SbIDs::hiCut, 12000);
        }
    }

    Loop loop(fs);
    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    std::vector<juce::AudioBuffer<float>> recorded;
    auto pump = [&](int blocks) {
        for (int b = 0; b < blocks; ++b) {
            for (int s = 0; s < block; ++s) { const float v = loop.next(); buf.setSample(0, s, v); buf.setSample(1, s, v); }
            if (fps > 0.0 && recorded.size() < 4000) recorded.push_back(buf);
            proc.processBlock(buf, midi);
        }
    };

    pump(200);
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    if (width > 0) ed->setSize(width, width * StarburztPanel::kHeight / StarburztPanel::kWidth);
    ed->setVisible(true);
    for (int i = 0; i < 95; ++i) { // ~4 s of audio so the full activity lane fills up
        pump(4);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(16);
    }
    if (switchTo.isNotEmpty())
        Cua::setFinish(switchTo == "frost" ? Cua::Finish::Frost : switchTo == "lime" ? Cua::Finish::Lime : Cua::Finish::Chrome);
    std::printf("editor %dx%d, preset \"%s\", latency %d\n", ed->getWidth(), ed->getHeight(), proc.presetManager().name().toRawUTF8(),
                proc.getLatencySamples());
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "STARBURZT");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    if (!os.openedOk() || !juce::PNGImageFormat().writeImageToStream(img, os)) return 1;
    std::printf("wrote %s\n", out.getFullPathName().toRawUTF8());
    if (silent) for (auto& b : recorded) b.clear(); // --silent: the live run replays silence (transport stopped)
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    return 0;
}
