#pragma once
// Parameter structs and the parameter mapping from the design write-up (§3.4, §4).
// Plain C++17, no JUCE.

#include <cmath>

namespace velvet {

enum class Mode { Soft = 0, Hard = 1 };
enum class StereoMode { LR = 0, MS = 1, Mid = 2, Side = 3 };
enum class Quality { LowLatency = 0, Standard = 1, High = 2 };

struct SuppressorParams {
    bool  enabled     = true;
    float depth       = 8.0f;     // dB, 0..20
    float sharpness   = 5.0f;     // 0..10
    float selectivity = 6.0f;     // 0..10
    float attackMs    = 5.0f;     // 1..50
    float releaseMs   = 100.0f;   // 10..500
    Mode  mode        = Mode::Soft;
    float focusLoHz   = 200.0f;
    float focusHiHz   = 18000.0f; // <= 0 / >= 1e9: that edge is off
    float skirtOct    = 0.18f;    // inward fade at each range edge: 0.18 ("24"), 0.42 ("12")
    float mix         = 1.0f;     // 0..1
    bool  delta       = false;
    float outputDb    = 0.0f;     // -12..12
    StereoMode stereo = StereoMode::LR;
    float link        = 1.0f;     // 0..1
    bool  sidechain   = false;
};

// Internal values derived from the user-facing controls. Mirrors mapParams() in
// docs/figures/velvet-ref.js exactly.
struct MappedParams {
    double depth, envOct, maskOct, theta, knee, attack, release, fLo, fHi, skirt;
    static constexpr double envMinHz   = 500.0;  // envelope never narrower than this (full width)
    static constexpr double detTau     = 0.015;  // detection integration time, s
    static constexpr double clipMargin = 6.0;    // dB, robust-envelope clip margin
};

inline MappedParams mapParams(const SuppressorParams& p) {
    MappedParams m {};
    m.depth   = p.depth;
    m.envOct  = std::pow(2.0, -(double) p.sharpness / 3.3);
    m.maskOct = m.envOct / 3.0;
    m.theta   = 2.0 + 0.8 * (double) p.selectivity;
    m.knee    = p.mode == Mode::Hard ? 3.0 : 8.0;
    m.attack  = (double) p.attackMs / 1000.0;
    m.release = (double) p.releaseMs / 1000.0;
    m.fLo     = p.focusLoHz;
    m.fHi     = p.focusHiHz;
    m.skirt   = p.skirtOct;
    return m;
}

// Focus weight (focusWeight() in velvet-ref.js): exactly 0 at and outside [lo, hi], with a
// raised-cosine fade `sk` octaves wide running inward from each edge. lo <= 0 or hi >= 1e9
// switches that edge off.
inline double rangeWeight(double f, double lo, double hi, double sk) {
    if (f <= 0.0) return 0.0;
    if (lo > 0.0 && f <= lo) return 0.0;
    if (hi < 1e9 && f >= hi) return 0.0;
    double w = 1.0;
    if (lo > 0.0) {
        const double d = std::log2(f / lo);
        if (d < sk) w *= 0.5 - 0.5 * std::cos(M_PI * d / sk);
    }
    if (hi < 1e9) {
        const double d = std::log2(hi / f);
        if (d < sk) w *= 0.5 - 0.5 * std::cos(M_PI * d / sk);
    }
    return w;
}

// FFT size for a quality setting. Doubles at 88.2/96 kHz and quadruples at 176.4/192 kHz so
// the time/frequency resolution (and the sound of a preset) is the same at every rate.
inline int fftSizeFor(Quality q, double sampleRate) {
    const int base = q == Quality::LowLatency ? 1024 : q == Quality::High ? 4096 : 2048;
    const int mult = sampleRate > 150000.0 ? 4 : sampleRate > 75000.0 ? 2 : 1;
    return base * mult;
}

} // namespace velvet
