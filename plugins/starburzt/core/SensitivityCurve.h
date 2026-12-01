#pragma once
// STARBURZT's sensitivity curve: five bands that weight how hard the transient processor works at
// each frequency. It is not an EQ: nothing here filters the audio, the curve only scales the
// detection and the amount. Up = more processing there, down = less, a cut = none at all.
//
//   band 0  lo cut      (high-pass shape, 6..48 dB/oct)
//   band 1..3           bell, low shelf, high shelf or tilt
//   band 4  hi cut      (low-pass shape, 6..48 dB/oct)
//
// Plain C++17, no JUCE: the engine (audio thread) and the editor (curve drawing) share it.

#include <algorithm>
#include <cmath>
#include <complex>

namespace starburzt {

enum class CurveType { Bell = 0, LowShelf, HighShelf, Tilt };
enum class CutSlope { dB6 = 0, dB12, dB24, dB48 };

struct CurveBand {
    bool      on     = true;
    CurveType type   = CurveType::Bell;
    float     freqHz = 1000.0f;
    float     gainDb = 0.0f;    // -12..12 (bells/shelves/tilt)
    float     q      = 1.0f;    // 0.2..6  (bells/shelves/tilt width)
    CutSlope  slope  = CutSlope::dB12; // cuts only
};

struct Curve {
    static constexpr int kBands = 5, kLoCut = 0, kHiCut = 4;
    CurveBand band[kBands];

    Curve() {
        band[0] = { false, CurveType::Bell, 20.0f, 0.0f, 1.0f, CutSlope::dB12 };
        band[1] = { true, CurveType::LowShelf, 150.0f, 0.0f, 0.8f, CutSlope::dB12 };
        band[2] = { true, CurveType::Bell, 1200.0f, 0.0f, 1.0f, CutSlope::dB12 };
        band[3] = { true, CurveType::HighShelf, 7000.0f, 0.0f, 0.8f, CutSlope::dB12 };
        band[4] = { false, CurveType::Bell, 20000.0f, 0.0f, 1.0f, CutSlope::dB12 };
    }

    bool operator==(const Curve& o) const {
        for (int i = 0; i < kBands; ++i) {
            const auto &a = band[i], &b = o.band[i];
            if (a.on != b.on || a.type != b.type || std::abs(a.freqHz - b.freqHz) > 1e-6f
                || std::abs(a.gainDb - b.gainDb) > 1e-6f || std::abs(a.q - b.q) > 1e-6f || a.slope != b.slope)
                return false;
        }
        return true;
    }
    bool operator!=(const Curve& o) const { return !(*this == o); }
};

inline int slopeOrder(CutSlope s) { return s == CutSlope::dB6 ? 1 : s == CutSlope::dB12 ? 2 : s == CutSlope::dB24 ? 4 : 8; }

// Response of one band at f, in dB (analog prototypes: the curve is a weighting, so there is no
// sample-rate warping to match).
inline double bandDb(const CurveBand& b, int index, double f) {
    if (!b.on || f <= 0.0) return 0.0;
    const double fc = std::max(1.0, (double) b.freqHz);
    if (index == Curve::kLoCut || index == Curve::kHiCut) {
        const int n = slopeOrder(b.slope);
        const double r = index == Curve::kLoCut ? fc / f : f / fc;
        return -10.0 * std::log10(1.0 + std::pow(r, 2.0 * n)); // Butterworth magnitude
    }
    const double g = b.gainDb, q = std::max(0.05, (double) b.q);
    if (std::abs(g) < 1e-6) return 0.0;
    if (b.type == CurveType::Tilt) // pivots at fc: -g/2 far below, +g/2 far above
        return 0.5 * g * std::tanh(std::log2(f / fc) * q);
    const double A = std::pow(10.0, g / 40.0);
    const std::complex<double> s(0.0, f / fc);
    std::complex<double> h;
    if (b.type == CurveType::Bell) {
        h = (s * s + s * (A / q) + 1.0) / (s * s + s / (A * q) + 1.0);
    } else {
        const double sa = std::sqrt(A);
        if (b.type == CurveType::LowShelf)
            h = A * (s * s + s * (sa / q) + A) / (A * s * s + s * (sa / q) + 1.0);
        else
            h = A * (A * s * s + s * (sa / q) + 1.0) / (s * s + s * (sa / q) + A);
    }
    return 20.0 * std::log10(std::max(1e-12, std::abs(h)));
}

inline double curveDb(const Curve& c, double f) {
    double sum = 0.0;
    for (int i = 0; i < Curve::kBands; ++i) sum += bandDb(c.band[i], i, f);
    return sum;
}

// How a band "listens" (band listen: the delta signal in that band's range), 0..1 at f.
inline double listenWeight(const Curve& c, int index, double f) {
    if (index < 0 || index >= Curve::kBands || f <= 0.0) return 0.0;
    const auto& b = c.band[index];
    const double fc = std::max(1.0, (double) b.freqHz);
    const double o = std::log2(f / fc);
    if (index == Curve::kLoCut) return 1.0 / (1.0 + std::pow(2.0, 2.0 * 4.0 * o));   // what the lo cut takes away
    if (index == Curve::kHiCut) return 1.0 / (1.0 + std::pow(2.0, -2.0 * 4.0 * o));
    if (b.type == CurveType::LowShelf) return 1.0 / (1.0 + std::pow(2.0, 2.0 * 3.0 * o));
    if (b.type == CurveType::HighShelf) return 1.0 / (1.0 + std::pow(2.0, -2.0 * 3.0 * o));
    if (b.type == CurveType::Tilt) return 1.0;
    const double halfWidthOct = std::clamp(1.0 / std::max(0.05, (double) b.q), 0.15, 4.0); // ~bandwidth in octaves
    return std::exp(-0.5 * (o / (0.6 * halfWidthOct)) * (o / (0.6 * halfWidthOct)));
}

} // namespace starburzt
