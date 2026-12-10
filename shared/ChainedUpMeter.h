#pragma once

#include "ChainedUpTheme.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>

namespace cua {

// Output peak for the footer LED meter. The processor calls push() at the end of processBlock
// (audio thread, lock-free); the editor's LED meter reads it and lets it fall back.
struct OutputLevel {
    std::atomic<float> peak[2] { 0.0f, 0.0f };

    void push(const juce::AudioBuffer<float>& b) noexcept {
        const int n = b.getNumSamples(), chans = b.getNumChannels();
        if (n == 0 || chans == 0) return;
        for (int c = 0; c < 2; ++c) {
            const float m = b.getMagnitude(juce::jmin(c, chans - 1), 0, n);
            if (m > peak[c].load(std::memory_order_relaxed)) peak[c].store(m, std::memory_order_relaxed);
        }
    }
    float take(int c) noexcept { return peak[c].exchange(0.0f, std::memory_order_relaxed); }

    // Put one at the top of processBlock: measures the buffer however the block returns.
    struct Scope {
        OutputLevel& level;
        const juce::AudioBuffer<float>& buffer;
        ~Scope() { level.push(buffer); }
    };
};

} // namespace cua
