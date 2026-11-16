#pragma once
// Shared state helpers for the Chained Up Audio plug-ins.

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>

namespace cua {

// Call right after AudioProcessorValueTreeState::replaceState(). replaceState skips a parameter
// whose current value already rounds to the saved one (an on/off switch sitting at 0.23 reads as
// "off", so it is left at 0.23), which leaves it off the saved value. This sets each one exactly.
inline void restoreExactParameterValues(juce::AudioProcessorValueTreeState& apvts) {
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm)) {
            const auto child = apvts.state.getChildWithProperty("id", r->getParameterID());
            if (!child.isValid() || !child.hasProperty("value")) continue;
            const float norm = r->convertTo0to1((float) child.getProperty("value"));
            if (std::abs(r->getValue() - norm) > 1e-6f) r->setValueNotifyingHost(norm);
        }
}

} // namespace cua
