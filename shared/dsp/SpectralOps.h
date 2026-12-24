#pragma once
// The per-bin building blocks of the detector and mask shaper (§3.3 – §3.6).
// Each function is a direct port of its namesake in docs/figures/velvet-ref.js.
// All buffers are caller-owned; nothing here allocates.

#include <algorithm>
#include <cmath>

namespace velvet {

struct BinWindow { int lo, hi; };

// Window [lo, hi] for every bin k in 1..K: widthOct octaves wide (geometric), but never
// narrower than +-minHalf bins. lo and hi are both non-decreasing in k, which the sliding
// min filter below relies on.
inline void computeWindows(BinWindow* w, int K, double widthOct, int minHalf) {
    const double r = std::pow(2.0, widthOct / 2.0);
    for (int k = 1; k <= K; ++k) {
        int lo = (int) std::floor(k / r), hi = (int) std::ceil(k * r);
        if (k - lo < minHalf) lo = k - minHalf;
        if (hi - k < minHalf) hi = k + minHalf;
        w[k] = { std::max(1, lo), std::min(K, hi) };
    }
    w[0] = w[1];
}

// Log-frequency boxcar over bins 1..K using prefix sums (prefix needs K+2 entries).
inline void logBox(const double* src, double* out, int K, const BinWindow* w, double* prefix) {
    prefix[0] = 0.0;
    for (int k = 0; k <= K; ++k) prefix[k + 1] = prefix[k] + src[k];
    for (int k = 1; k <= K; ++k) {
        const int lo = w[k].lo, hi = w[k].hi;
        out[k] = (prefix[hi + 1] - prefix[lo]) / (double) (hi - lo + 1);
    }
    out[0] = out[1];
}

// Log-frequency min filter (erosion), clamped to <= 0. O(K) with a monotone deque, which is
// valid because the windows only ever slide right. deque needs K+1 entries.
inline void logMin(const double* src, double* out, int K, const BinWindow* w, int* deque) {
    int head = 0, tail = 0, next = 1;
    for (int k = 1; k <= K; ++k) {
        const int lo = w[k].lo, hi = w[k].hi;
        for (; next <= hi; ++next) {
            while (tail > head && src[deque[tail - 1]] >= src[next]) --tail;
            deque[tail++] = next;
        }
        while (deque[head] < lo) ++head;
        out[k] = std::min(0.0, src[deque[head]]);
    }
    out[0] = out[1];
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

inline double powToDb(double p) { return 10.0 * std::log10(p + 1e-20); }

// Saturating gain curve: never cuts more than depth.
inline double gainCurve(double excessDb, double depth, double knee) {
    return excessDb > 0.0 ? -depth * (1.0 - std::exp(-excessDb / knee)) : 0.0;
}

} // namespace velvet
