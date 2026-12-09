// vaultz-snapshot: populates a representative multi-author Splice + iCloud Drive demo vault,
// runs layout audit if CUA_AUDIT=1, and writes a 2x PNG snapshot (or --null for audio regression).
//   Usage: vaultz-snapshot out.png [--empty] [--null] [--width N]

#include "ChainedUpFrameProbe.h"
#include "ChainedUpLayoutAudit.h"
#include "ChainedUpNullRender.h"
#include "../plugin/VaultzEditor.h"
#include "../plugin/VaultzProcessor.h"

#include <juce_audio_utils/juce_audio_utils.h>
#include <cstdlib>

int main(int argc, char** argv) {
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc > 2 && juce::String(argv[2]) == "--null") {
        VaultzAudioProcessor np;
        return cua::nullRender(np, juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]), 600, 0) ? 0 : 1;
    }

    const juce::File out(juce::File::getCurrentWorkingDirectory().getChildFile(argc > 1 ? argv[1] : "vaultz-snapshot.png"));
    bool empty = false;
    double fps = 0.0;
    int width = 0;
    for (int i = 2; i < argc; ++i) {
        if (juce::String(argv[i]) == "--empty") empty = true;
        else if (juce::String(argv[i]) == "--fps" && i + 1 < argc) fps = juce::String(argv[++i]).getDoubleValue();
        else if (juce::String(argv[i]) == "--width" && i + 1 < argc) width = juce::String(argv[++i]).getIntValue();
    }

    VaultzAudioProcessor proc;
    proc.setRateAndBufferSizeDetails(48000.0, 512);
    proc.prepareToPlay(48000.0, 512);

    if (!empty) {
        proc.loadDemoLibraryForSnapshot();
    }

    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditorIfNeeded());
    ed->setSize(VaultzPanel::kWidth, VaultzPanel::kHeight);
    if (width > 0) ed->setSize(width, width * VaultzPanel::kHeight / VaultzPanel::kWidth);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    if (std::getenv("CUA_AUDIT") != nullptr) cua::audit::run(*ed, "VAULTZ");

    const auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.0f);
    out.deleteFile();
    juce::FileOutputStream os(out);
    juce::PNGImageFormat().writeImageToStream(img, os);
    std::printf("VAULTZ editor %dx%d, finish=%s\nwrote %s\n",
                ed->getWidth(), ed->getHeight(),
                Cua::finishName(Cua::finish()).toRawUTF8(),
                out.getFullPathName().toRawUTF8());
    if (fps > 0.0) {
        std::vector<juce::AudioBuffer<float>> recorded(4);
        for (auto& b : recorded) { b.setSize(2, 512); b.clear(); }
        cua::runLive(proc, *ed, recorded, fps, 48000.0);
    }
    proc.editorBeingDeleted(ed.get());
    return 0;
}
