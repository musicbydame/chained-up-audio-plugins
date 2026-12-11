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

// Spectrum ballistics by elapsed time, UMBRA's (25 ms rise, 140 ms fall). first: jump straight to the target.
inline void easeSpectrum(float* shown, const float* target, int n, float dt, bool first, float attack = 0.025f, float release = 0.14f) {
    const float a = 1.0f - std::exp(-dt / attack), r = 1.0f - std::exp(-dt / release);
    for (int i = 0; i < n; ++i) shown[i] = first ? target[i] : shown[i] + (target[i] - shown[i]) * (target[i] > shown[i] ? a : r);
}

// Scrolling spectrogram: one row per push (newest at the top), drawn with the finish's heat map.
class SpectroImage {
public:
    SpectroImage(int columns, int rows) : cols(columns), numRows(rows), cells((size_t) (columns * rows)) {}

    // Returns false when the picture can't have changed: a blank row (silence) scrolled into an
    // already blank image, so a stopped host's display can skip the redraw.
    bool push(const float* db, int n, float dbMin = -92.0f, float dbMax = -10.0f) {
        if (cols <= 1 || numRows <= 0 || n <= 0 || db == nullptr || dbMax <= dbMin) return false;
        head = (head + 1) % numRows;
        auto* dst = cells.data() + (size_t) head * (size_t) cols;
        const float invSpan = 1.0f / (dbMax - dbMin);
        const float scale = (float) (n - 1) / (float) (cols - 1);
        bool blank = true;
        for (int i = 0; i < cols; ++i) {
            const int k = juce::jlimit(0, n - 1, (int) ((float) i * scale));
            const float d = std::isfinite(db[k]) ? db[k] : dbMin;
            const float v = juce::jlimit(0.0f, 1.0f, (d - dbMin) * invSpan);
            dst[i] = (juce::uint8) (std::pow(v, 1.55f) * 255.0f);
            blank = blank && dst[i] == 0;
        }
        const bool changed = !blank || blankRows < numRows;
        blankRows = blank ? juce::jmin(blankRows + 1, numRows) : 0;
        dirty = dirty || changed;
        return changed;
    }
    void clear() { std::fill(cells.begin(), cells.end(), (juce::uint8) 0); blankRows = numRows; dirty = true; }

    const juce::Image& image() {
        if (img.isNull()) img = juce::Image(juce::Image::ARGB, cols, numRows, true);
        if (gen != Cua::generation()) { gen = Cua::generation(); spec::buildHeatLut(lut); dirty = true; }
        if (dirty) {
            dirty = false;
            juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
            for (int r = 0; r < numRows; ++r) {
                const auto* src = cells.data() + (size_t) ((head - r + numRows) % numRows) * (size_t) cols;
                auto* line = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(r));
                for (int i = 0; i < cols; ++i) line[i] = lut[src[i]];
            }
        }
        return img;
    }

private:
    int cols, numRows, head = 0, gen = -1, blankRows = 0; // blankRows: newest rows in a row that are blank
    bool dirty = true;
    std::vector<juce::uint8> cells;
    juce::Image img;
    juce::PixelARGB lut[256];
};

} // namespace cua
