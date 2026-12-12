// chronoz-snapshot: loads a vocal (or synthesizes a realistic 4-bar acapella phrase),
// auto-warps it to 128 BPM, runs layout audit if CUA_AUDIT=1, and writes a 2x PNG snapshot.
//   Usage: chronoz-snapshot out.png [--empty] [--vocal file.wav] [--bpm 128] [--width N]

#include "ChainedUpFrameProbe.h"
#include "ChainedUpLayoutAudit.h"
#include "ChainedUpNullRender.h"
#include "../plugin/ChronozEditor.h"
#include "../plugin/ChronozProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

#include <cmath>
#include <cstdlib>

namespace {

juce::File makeDemoAcapella(double fs) {
    const auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("cadence-demo-vocal-118bpm.wav");
    const double srcBpm = 118.0;
    const double T = 60.0 / srcBpm;
    const double dur = 0.25 + 16.5 * T;
    const int n = (int) std::llround(dur * fs);
    juce::AudioBuffer<float> b(2, n);
    b.clear();

    juce::Random rng(7);
    const double offsets[] = { 0.0, 0.5, 1.0, 2.0, 2.5, 3.0, 3.5 };
    for (int bar = 0; bar < 4; ++bar) {
        for (double off : offsets) {
            const double beat = bar * 4.0 + off;
            const double drift = 0.028 * std::sin(beat * 0.7);
            const double t0 = 0.25 + beat * T + drift;
            const double f0 = 220.0 * std::pow(2.0, ((int) (beat * 2) % 5) / 12.0);
            const int iStart = juce::jlimit(0, n - 1, (int) std::llround(t0 * fs));
            const int iEnd = juce::jlimit(0, n, (int) std::llround((t0 + 0.22) * fs));
            double ph = 0.0;
            for (int i = iStart; i < iEnd; ++i) {
                const double t = (double) (i - iStart) / fs;
                ph += juce::MathConstants<double>::twoPi * f0 / fs;
                double v = 0.0;
                for (int h = 1; h <= 14; ++h) {
                    const double fh = h * f0;
                    const double form = std::exp(-0.5 * std::pow(std::log2(fh / 700.0) / 0.32, 2.0))
                                      + 0.7 * std::exp(-0.5 * std::pow(std::log2(fh / 1350.0) / 0.28, 2.0));
                    v += form * std::sin(h * ph) / (double) h;
                }
                v += 0.03 * (rng.nextFloat() - 0.5f);
                const double env = std::min(1.0, t / 0.012) * std::exp(-t * 9.0);
                const float s = (float) (0.55 * v * env);
                b.addSample(0, i, s);
                b.addSample(1, i, s * 0.95f);
            }
        }
    }

    f.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os(f.createOutputStream());
    std::unique_ptr<juce::AudioFormatWriter> w(wav.createWriterFor(
        os, juce::AudioFormatWriterOptions().withSampleRate(fs).withNumChannels(2).withBitsPerSample(24)));
    w->writeFromAudioSampleBuffer(b, 0, n);
    return f;
}

} // namespace

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String(argv[2]) == "--null") {
        ChronozAudioProcessor np;
        return cua::nullRender(np, juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), 1500, 3) ? 0 : 1;
    }

    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "chronoz-snapshot.png"));
    bool empty = false;
    juce::String vocalPath, exportPath;
    double targetBpm = 0.0, fps = 0.0;
    int width = 0;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--empty") empty = true;
        else if (a == "--vocal" && i + 1 < argc) vocalPath = argv[++i];
        else if (a == "--bpm" && i + 1 < argc) targetBpm = juce::String(argv[++i]).getDoubleValue();
        else if (a == "--export" && i + 1 < argc) exportPath = argv[++i];
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
    }

    ChronozAudioProcessor proc;
    if (targetBpm >= 60.0 && targetBpm <= 200.0) {
        if (auto* sp = proc.apvts.getParameter(CzIds::dawSync)) sp->setValueNotifyingHost(0.0f);
        if (auto* bp = proc.apvts.getParameter(CzIds::targetBpm)) bp->setValueNotifyingHost(bp->convertTo0to1((float) targetBpm));
    }
    const double fs = 48000.0;
    proc.setRateAndBufferSizeDetails(fs, 512);
    proc.prepareToPlay(fs, 512);

    if (!empty) {
        const juce::File f = vocalPath.isNotEmpty() ? juce::File(vocalPath) : makeDemoAcapella(fs);
        proc.loadVocalFile(f);
        for (int i = 0; i < 600 && (proc.isBusy() || proc.displayData().serial == 0); ++i)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
        if (exportPath.isNotEmpty()) {
            const juce::File dest = juce::File::getCurrentWorkingDirectory().getChildFile(exportPath);
            if (proc.saveWarpedWavTo(dest))
                std::printf("exported warped WAV: %s\n", dest.getFullPathName().toRawUTF8());
        }
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    ed->setSize(ChronozPanel::kWidth, ChronozPanel::kHeight);
    if (width > 0) ed->setSize(width, width * ChronozPanel::kHeight / ChronozPanel::kWidth);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "CHRONOZ");

    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("CHRONOZ editor %dx%d, vocal=%s, srcBpm=%.1f, tgtBpm=%.1f, pins=%zu, err=%.2fms\nwrote %s\n",
                ed->getWidth(), ed->getHeight(),
                proc.hasVocal() ? proc.vocalName().toRawUTF8() : "-",
                proc.displayData().effectiveSourceBpm,
                proc.displayData().targetBpm,
                proc.displayData().markers.size(),
                proc.displayData().postErrMs,
                out.getFullPathName().toRawUTF8());
    if (fps > 0.0) {
        std::vector<juce::AudioBuffer<float>> recorded(4);
        for (auto& b : recorded) { b.setSize(2, 512); b.clear(); }
        cua::runLive(proc, *ed, recorded, fps, fs);
    }
    proc.editorBeingDeleted(ed.get());
    return 0;
}
