#pragma once
// Shared state helpers for the Chained Up Audio plug-ins.

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>

namespace cua {

// Call right after AudioProcessorValueTreeState::replaceState(). replaceState skips a parameter
// whose current value already rounds to the saved one (an on/off switch sitting at 0.23 reads as
// "off", so it is left at 0.23), which leaves it off the saved value. This sets each one exactly.
inline void restoreExactParameterValues(juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& state) {
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm)) {
            const auto child = state.getChildWithProperty("id", r->getParameterID());
            if (!child.isValid() || !child.hasProperty("value")) continue;
            const float raw = (float) child.getProperty("value");
            if (!std::isfinite(raw)) continue;
            const float norm = juce::jlimit(0.0f, 1.0f, r->convertTo0to1(raw));
            if (std::isfinite(norm) && std::abs(r->getValue() - norm) > 1e-6f) r->setValueNotifyingHost(norm);
        }
}

} // namespace cua
