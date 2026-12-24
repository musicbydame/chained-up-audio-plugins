#include "ChainedUpRangeBars.h"
#include "ChainedUpShapingSpectrum.h"
#include "../plugin/BiteProcessor.h"
#include "TestHarness.h"

TEST(bite_cuts_start_off_and_recall_independently) {
    juce::ScopedJuceInitialiser_GUI gui;
    BiteProcessor proc;
    auto& state = proc.apvts;
    auto low = state.getParameter(SbIDs::loCutOn);
    auto high = state.getParameter(SbIDs::hiCutOn);
    CHECK(low->getDefaultValue() == 0 && high->getDefaultValue() == 0);
    CHECK(proc.readParams().loCutHz == 0 && proc.readParams().hiCutHz == 0);

    low->setValueNotifyingHost(1);
    CHECK(std::abs(proc.readParams().loCutHz - 100) < 0.01f && proc.readParams().hiCutHz == 0);
    high->setValueNotifyingHost(1);
    CHECK(std::abs(proc.readParams().hiCutHz - 8000) < 0.1f);
    low->setValueNotifyingHost(0);
    juce::MemoryBlock saved;
    proc.getStateInformation(saved);
    proc.presetManager().loadFactory(0); // Init
    CHECK(proc.readParams().loCutHz == 0 && proc.readParams().hiCutHz == 0);
    proc.setStateInformation(saved.getData(), (int) saved.getSize());
    CHECK(proc.readParams().loCutHz == 0 && std::abs(proc.readParams().hiCutHz - 8000) < 0.1f);
}

TEST(bite_spectrum_follows_cut_handles_and_bypass) {
    juce::ScopedJuceInitialiser_GUI gui;
    BiteProcessor proc;
    cua::spec::RangeBars range(proc.apvts, { SbIDs::loCutOn, SbIDs::loCut, SbIDs::hiCutOn, SbIDs::hiCut }, proc.undo);
    cua::spec::ShapingSpectrum view(cua::v6::stagePlot(44, 258), 20);
    float input[view.P], gain[view.P];
    std::fill_n(input, view.P, -36.f);
    std::fill_n(gain, view.P, -6.f);
    view.update(input, gain, true, range.lowHz(), range.highHz());
    CHECK(view.handleNear(view.xForFreq(100)) == -1);
    CHECK(view.gainAt(view.xLo) < -5 && view.gainAt(view.xHi) < -5);

    proc.apvts.getParameter(SbIDs::loCutOn)->setValueNotifyingHost(1);
    proc.apvts.getParameter(SbIDs::hiCutOn)->setValueNotifyingHost(1);
    for (int i : { 0, 1 }) {
        view.update(input, gain, true, range.lowHz(), range.highHz());
        range.begin(view.handleNear(i == 0 ? view.xLo : view.xHi));
        range.move(i == 0 ? 1000 : 4000);
        range.end();
    }
    CHECK(std::abs(proc.readParams().loCutHz - 1000) < 0.1f);
    CHECK(std::abs(proc.readParams().hiCutHz - 4000) < 0.1f);

    // Even if the previous full-band frame is still visible, the new edges take effect.
    for (float db : { -6.f, 6.f }) {
        std::fill_n(gain, view.P, db);
        view.update(input, gain, true, range.lowHz(), range.highHz());
        CHECK(view.gainAt(view.xLo) == 0 && view.gainAt(view.xHi) == 0);
        CHECK(std::abs(view.gainAt(view.xForFreq(2000)) - db) < 0.01f);
        for (int i = 0; i < view.P; ++i) {
            const float hz = bite::Frame::pointHz(i);
            if (hz < 1000 || hz > 4000) {
                CHECK(view.yIn[i] == view.yOut[i] && view.activity[i] == 0);
                CHECK(view.yGain[i] == view.plot.getY());
            } else {
                CHECK((view.yIn[i] - view.yOut[i]) * db > 0 && view.activity[i] > 0);
            }
        }
    }
    view.update(input, gain, false, range.lowHz(), range.highHz());
    CHECK(view.handleNear(view.xForFreq(1000)) == -1);
    CHECK(view.gainAt(view.xForFreq(2000)) == 0);
}

TEST(disabled_cut_does_not_limit_the_other_handle) {
    juce::ScopedJuceInitialiser_GUI gui;
    BiteProcessor proc;
    cua::spec::RangeBars range(proc.apvts, { SbIDs::loCutOn, SbIDs::loCut, SbIDs::hiCutOn, SbIDs::hiCut }, proc.undo);
    proc.apvts.getParameter(SbIDs::hiCutOn)->setValueNotifyingHost(1);
    range.begin(1);
    range.move(60);
    range.end();
    CHECK(std::abs(proc.readParams().hiCutHz - 60) < 0.01f);
    CHECK(proc.readParams().loCutHz == 0);
}
