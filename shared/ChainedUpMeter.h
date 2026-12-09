#pragma once

#include "ChainedUpTheme.h"

#include <juce_audio_basics/juce_audio_basics.h>

#include <atomic>

namespace cua {

// Output peak for the footer LED meter. The processor calls push() at the end of processBlock
// (audio thread, lock-free); the editor's OutputLeds reads it and lets it fall back.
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

// The two rows of 12 LEDs at the footer's right edge (-48 to 0 dBFS in 4 dB steps).
// Steps at 30 fps on the display's refresh (not a free-running timer), so its repaint lands in
// the same window update as every other animated view instead of forcing one of its own.
class OutputLeds : public juce::Component {
public:
    explicit OutputLeds(OutputLevel& l) : level(l) {
        setInterceptsMouseClicks(false, false);
        vblank.setFps(30.0);
    }
    static constexpr int kWidth = 71, kHeight = 11;

    void paint(juce::Graphics& g) override { Cua::studio::paintLedMeter(g, 0.0f, 0.0f, lit[0], lit[1]); }

private:
    void step() {
        bool changed = false;
        for (int c = 0; c < 2; ++c) {
            const float db = juce::Decibels::gainToDecibels(level.take(c), -100.0f);
            shown[c] = juce::jmax(db, shown[c] - 1.6f); // ~48 dB/s fall
            const int n = juce::jlimit(0, 12, (int) std::ceil((shown[c] + 48.0f) / 4.0f));
            changed |= n != lit[c];
            lit[c] = n;
        }
        if (changed) repaint();
    }

    OutputLevel& level;
    float shown[2] { -100.0f, -100.0f };
    int lit[2] {};
    VBlank60 vblank { this, [this] { step(); } };
};

} // namespace cua
