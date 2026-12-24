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
