#pragma once

#include "ChainedUpSpectrum.h"
#include "ChainedUpTheme.h"

#include <juce_dsp/juce_dsp.h>
#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

// Editor-side spectrum analysis of complete hops copied into editor-owned history.
// Everything here runs on the message thread and never touches the sound.
namespace cua {

// Log-spaced spectrum of a ring window: kPoints from 20 Hz to 20 kHz, in dBFS (a full-scale sine reads 0 dB).
class RingSpectrum {
public:
    static constexpr int kPoints = 320, kOrder = 12, kFft = 1 << kOrder, kHop = 512;
    static constexpr float kMinHz = 20.0f, kMaxHz = 20000.0f;
    static float pointHz(int i) { return kMinHz * std::pow(kMaxHz / kMinHz, (float) i / (float) (kPoints - 1)); }

    RingSpectrum() {
        double sum = 0.0;
        for (int i = 0; i < kFft; ++i) {
            window[(size_t) i] = 0.5f - 0.5f * std::cos(juce::MathConstants<float>::twoPi * (float) i / (float) kFft);
            sum += window[(size_t) i];
        }
        norm = (float) (2.0 / sum);
    }

    // Spectrum of the kFft samples ending at endPos (exclusive) into db[kPoints].
    // Any power-of-two ring: data[pos & mask].
    void analyse(const float* ring, int mask, long long endPos, double fs, float* db) {
        if (std::abs(fs - mappedFs) > 1e-6) map(fs);
        const long long start = endPos - kFft;
        for (int i = 0; i < kFft; ++i) work[(size_t) i] = ring[(size_t) ((start + i) & mask)] * window[(size_t) i];
        // A silent hop still advances the spectrogram and ballistics.
        if (std::all_of(work.begin(), work.begin() + kFft, [](float x) { return x == 0.0f; })) {
            std::fill_n(db, kPoints, -140.0f);
            return;
        }
        std::fill(work.begin() + kFft, work.end(), 0.0f);
        fft.performFrequencyOnlyForwardTransform(work.data(), true);
        for (int i = 0; i < kPoints; ++i) {
            const auto& m = bins[(size_t) i];
            float mag;
            if (m.interp) mag = work[(size_t) m.k0] * (1.0f - m.frac) + work[(size_t) m.k1] * m.frac;
            else {
                mag = 0.0f;
                for (int k = m.k0; k <= m.k1; ++k) mag = juce::jmax(mag, work[(size_t) k]);
            }
            db[i] = 20.0f * std::log10(mag * norm + 1e-7f);
        }
    }

private:
    void map(double fs) {
        mappedFs = fs;
        const double binHz = fs / kFft, ratio = std::pow((double) kMaxHz / kMinHz, 0.5 / (kPoints - 1));
        for (int i = 0; i < kPoints; ++i) {
            // each point covers the band halfway to its neighbours; with under two bins there,
            // interpolate between the two nearest bins instead (the low end)
            const double f = pointHz(i), lo = f / ratio / binHz, hi = f * ratio / binHz;
            auto& m = bins[(size_t) i];
            if (hi - lo < 2.0) {
                const double b = f / binHz;
                m.interp = true;
                m.k0 = juce::jlimit(0, kFft / 2 - 1, (int) b);
                m.k1 = juce::jmin(kFft / 2, m.k0 + 1);
                m.frac = juce::jlimit(0.0f, 1.0f, (float) (b - (double) m.k0));
            } else {
                m.interp = false;
                m.k0 = juce::jlimit(0, kFft / 2, (int) std::ceil(lo));
                m.k1 = juce::jlimit(m.k0, kFft / 2, (int) std::floor(hi));
            }
        }
    }

    struct Bin { bool interp = false; int k0 = 0, k1 = 0; float frac = 0.0f; };
    juce::dsp::FFT fft { kOrder };
    std::vector<float> window = std::vector<float>(kFft), work = std::vector<float>(kFft * 2);
    std::array<Bin, kPoints> bins {};
    double mappedFs = 0.0;
    float norm = 1.0f;
};

} // namespace cua
