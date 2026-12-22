#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <vector>

namespace cua {

// Whole files only, off the audio thread. Flush the filter with zeroes before
// removing its delay, otherwise a short hit at the end of a clip disappears.
inline std::vector<float> resampleClip(const float* input, int count, double ratio) {
    if (count <= 0) return {};
    if (std::abs(ratio - 1.0) < 1e-9) return { input, input + count };
    juce::WindowedSincInterpolator filter;
    const int delay = juce::roundToInt(filter.getBaseLatency() / ratio);
    const int length = juce::jmax(1, (int) std::floor(count / ratio));
    std::vector<float> output((size_t) (length + delay));
    filter.process(ratio, input, output.data(), length + delay, count, 0);
    output.erase(output.begin(), output.begin() + delay);
    return output;
}

} // namespace cua
