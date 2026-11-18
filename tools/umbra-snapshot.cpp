// umbra-snapshot: renders the plug-in editor to a PNG after running audio through the real
// processor, so the UI can be checked without a host.
//   Usage: umbra-snapshot out.png [--neutral] [--width N]
//   --neutral   leave every setting at its default (nothing engaged)
//   --preset N  load factory preset N instead of the demo settings
//   --switch F  after opening, switch the finish live to chrome/frost/lime (tests re-skinning)
//   --width N   open the editor at N px wide (keeps the default height unless --height)
//   --height N  open the editor at N px tall
//   --bench     time 240 repaints of the spectrum display at 2x (retina) and report ms/frame
//   --live S    open the editor in a real window for S seconds while audio runs, printing the
//               process memory footprint each second (to check for growth / leaks)
//
// The audio is a vocal-like harmonic tone, a narrow resonance at 3.2 kHz, a 6 kHz whistle and
// a little noise. That's the same idea as the write-up's test clip, so the display has
// something to cut.

#include "ChainedUpLayoutAudit.h"
#include <cstdlib>
#include "../plugin/PluginEditor.h"
#include "ChainedUpFrameProbe.h"
#include "../plugin/PluginProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>

#if JUCE_MAC
  #include <mach/mach.h>
#endif

// Physical memory footprint of this process in MB (what Activity Monitor shows), or -1.
static double footprintMb() {
#if JUCE_MAC
    task_vm_info_data_t info {};
    mach_msg_type_number_t count = TASK_VM_INFO_COUNT;
    if (task_info(mach_task_self(), TASK_VM_INFO, (task_info_t) &info, &count) == KERN_SUCCESS)
        return (double) info.phys_footprint / (1024.0 * 1024.0);
#endif
    return -1.0;
}

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "umbra-snapshot.png"));

    bool neutral = false, bench = false, openMenu = false;
    int width = 0, height = 0, live = 0, preset = -1;
    double fps = 0.0;
    juce::String switchTo;
    std::vector<juce::AudioBuffer<float>> recorded;
    for (int i = 2; i < argc; ++i) {
        const juce::String a(argv[i]);
        if (a == "--neutral") neutral = true;
        else if (a == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
        else if (a == "--height" && i + 1 < argc) height = juce::String(argv[++i]).getIntValue();
        else if (a == "--bench") bench = true;
        else if (a == "--menu") openMenu = true; // open the finish side menu before the capture
        else if (a == "--switch" && i + 1 < argc) switchTo = juce::String(argv[++i]).toLowerCase();
        else if (a == "--preset" && i + 1 < argc) { preset = juce::String(argv[++i]).getIntValue(); neutral = true; }
        else if (a == "--live" && i + 1 < argc) live = juce::String(argv[++i]).getIntValue();
        else if (a == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
    }

    UmbraAudioProcessor proc;
    const double fs = 48000.0;
    const int block = 512;
    proc.setRateAndBufferSizeDetails(fs, block);
    proc.prepareToPlay(fs, block);

    auto set = [&](const juce::String& id, float v) {
        auto* p = proc.apvts.getParameter(id);
        p->setValueNotifyingHost(p->convertTo0to1(v));
    };
    if (preset >= 0) proc.presetManager().loadFactory(preset);
    if (!neutral) {
        set(ParamIDs::resOn, 1);
        set(ParamIDs::band(0, "on"), 1); set(ParamIDs::band(0, "freq"), 60); set(ParamIDs::band(0, "type"), 3);
        set(ParamIDs::band(1, "on"), 1); set(ParamIDs::band(1, "freq"), 220); set(ParamIDs::band(1, "gain"), 3.5f); set(ParamIDs::band(1, "q"), 0.8f);
        set(ParamIDs::band(3, "on"), 1); set(ParamIDs::band(3, "freq"), 1500); set(ParamIDs::band(3, "gain"), -2.0f); set(ParamIDs::band(3, "q"), 1.4f);
        set(ParamIDs::band(3, "dyn"), 1); set(ParamIDs::band(3, "thr"), -40); set(ParamIDs::band(3, "range"), -6);
        set(ParamIDs::band(6, "on"), 1); set(ParamIDs::band(6, "type"), 2); set(ParamIDs::band(6, "freq"), 9000); set(ParamIDs::band(6, "gain"), 3);
    }

    juce::AudioBuffer<float> buf(proc.getTotalNumInputChannels(), block);
    juce::MidiBuffer midi;
    juce::Random rng(7);
    double ph[80] = {}, wph = 0, t = 0;
    // simple resonant peak at 3.2 kHz (RBJ peaking, +16 dB, Q 18), same as the write-up's clip
    const double A = std::pow(10, 16.0 / 40), w0 = 2 * juce::MathConstants<double>::pi * 3200 / fs, al = std::sin(w0) / 36;
    const double a0 = 1 + al / A, b0 = (1 + al * A) / a0, b1 = -2 * std::cos(w0) / a0, b2 = (1 - al * A) / a0, a2 = (1 - al / A) / a0;
    double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
    double sumIn = 0, sumOut = 0; // level check for presets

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
            for (int i = 0; i < block; ++i) sumIn += (double) buf.getSample(0, i) * buf.getSample(0, i);
            if (fps > 0.0 && recorded.size() < 4000) recorded.push_back(buf);
            proc.processBlock(buf, midi);
            for (int i = 0; i < block; ++i) sumOut += (double) buf.getSample(0, i) * buf.getSample(0, i);
        }
    };

    pump(150);
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    if (width > 0 || height > 0) ed->setSize(width > 0 ? width : ed->getWidth(), height > 0 ? height : ed->getHeight());
    ed->setVisible(true);
    for (int i = 0; i < 12; ++i) {           // let the display timers pick up and smooth a few frames
        pump(8);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(40);
    }
    if (openMenu) {
        std::function<cua::FinishPicker*(juce::Component&)> find = [&](juce::Component& c) -> cua::FinishPicker* {
            if (auto* fp = dynamic_cast<cua::FinishPicker*>(&c)) return fp;
            for (auto* ch : c.getChildren()) if (auto* fp = find(*ch)) return fp;
            return nullptr;
        };
        if (auto* fp = find(*ed)) fp->showMenu();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(300); // let the panel finish sliding in
    }
    if (live > 0) {
        std::printf("live: before window %.1f MB\n", footprintMb());
        ed->addToDesktop(juce::ComponentPeer::windowHasTitleBar | juce::ComponentPeer::windowIsResizable);
        ed->setTopLeftPosition(40, 40);
        for (int s = 1; s <= live; ++s) {
            for (int i = 0; i < 25; ++i) { // ~real time: 25 x 2 blocks of 512 at 48 kHz per second
                pump(2);
                juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
            }
            if (s == live / 2) ed->setSize(ed->getWidth() * 3 / 2, ed->getHeight() * 3 / 2); // exercise a resize
            std::printf("live: t=%2ds %dx%d footprint %.1f MB\n", s, ed->getWidth(), ed->getHeight(), footprintMb());
        }
        ed->removeFromDesktop();
    }
    if (bench) {
        std::function<juce::Component*(juce::Component&)> find = [&](juce::Component& c) -> juce::Component* {
            if (c.getComponentID() == "display") return &c;
            for (auto* ch : c.getChildren()) if (auto* f = find(*ch)) return f;
            return nullptr;
        };
        ed->setSize(1180, 900); // design size: the display's cached layers match the 2x paint below
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            std::printf("primary display %.0fx%.0f scale %.1f\n", (double) d->userBounds.getWidth(), (double) d->userBounds.getHeight(), d->scale);
        if (auto* disp = find(*ed)) {
            juce::Image frame(juce::Image::ARGB, disp->getWidth() * 2, disp->getHeight() * 2, true, juce::NativeImageType());
            const int frames = 240;
            const double t0 = juce::Time::getMillisecondCounterHiRes();
            for (int i = 0; i < frames; ++i) {
                juce::Graphics g(frame);
                g.addTransform(juce::AffineTransform::scale(2.0f));
                disp->paintEntireComponent(g, false);
            }
            const double ms = (juce::Time::getMillisecondCounterHiRes() - t0) / frames;
            std::printf("display %dx%d @2x: %.2f ms/frame (120 Hz budget 8.33 ms)\n", disp->getWidth(), disp->getHeight(), ms);
        }
    }
    std::printf("editor %dx%d, preset \"%s\", level change %+.1f dB\n", ed->getWidth(), ed->getHeight(),
                proc.presetManager().name().toRawUTF8(), 10.0 * std::log10((sumOut + 1e-20) / (sumIn + 1e-20)));
    if (switchTo.isNotEmpty()) // live finish switch on the open editor (as clicking a swatch does)
        Cua::setFinish(switchTo == "frost" ? Cua::Finish::Frost : switchTo == "lime" ? Cua::Finish::Lime : Cua::Finish::Chrome, false);
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "UMBRA");
    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    if (!os.openedOk() || !juce::PNGImageFormat().writeImageToStream(img, os)) return 1;
    std::printf("wrote %s\n", out.getFullPathName().toRawUTF8());
    if (fps > 0.0) cua::runLive(proc, *ed, recorded, fps, fs);
    return 0;
}
