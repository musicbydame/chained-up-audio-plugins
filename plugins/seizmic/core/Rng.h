#pragma once
// Deterministic SplitMix64 PRNG with domain-separated sub-streams.
// Pure C++17, zero JUCE dependencies.
//
// Separating RNG streams by concern guarantees that moving LENGTH, SLIDE, or SWING
// never perturbs the rhythmic slot ranking or pitch choices drawn from the same seed.

#include <cstddef>
#include <cstdint>
#include <vector>

namespace seizmic {

enum class RngStream : uint32_t {
    RhythmRank  = 0x101u,
    PitchPool   = 0x202u,
    NotePitch   = 0x303u,
    OctaveReach = 0x404u,
    GateLength  = 0x505u,
    SlideMask   = 0x606u,
    Velocity    = 0x707u,
    StyleExtra  = 0x808u,
    Vary        = 0x909u,
    PhraseVar   = 0xA0Au
};

class Rng {
public:
    explicit Rng(uint64_t seed) : state(seed ? seed : 0x9e3779b97f4a7c15ull) {}

    static Rng forStream(uint32_t seed, RngStream stream, uint32_t salt = 0) {
        uint64_t x = (uint64_t) seed * 0x9e3779b97f4a7c15ull;
        x ^= (uint64_t) static_cast<uint32_t>(stream) * 0xbf58476d1ce4e5b9ull;
        x ^= (uint64_t) salt * 0x94d049bb133111ebull;
        return Rng(mix64(x));
    }

    uint64_t nextU64() {
        state += 0x9e3779b97f4a7c15ull;
        return mix64(state);
    }

    // Uniform double in [0.0, 1.0)
    double nextDouble() {
        return (double) (nextU64() >> 11) * (1.0 / 9007199254740992.0);
    }

    // Uniform float in [0.0f, 1.0f)
    float nextFloat() {
        return (float) nextDouble();
    }

    // Uniform double in (1e-9, 1.0 - 1e-9) for safe logarithms
    double nextOpen01() {
        const double u = nextDouble();
        return u < 1e-9 ? 1e-9 : (u > 1.0 - 1e-9 ? 1.0 - 1e-9 : u);
    }

    // Inclusive integer in [lo, hi]
    int nextInt(int lo, int hi) {
        if (hi <= lo) return lo;
        const uint64_t span = (uint64_t) (hi - lo) + 1ull;
        return lo + (int) (nextU64() % span);
    }

    bool chance(double p) {
        if (p <= 0.0) return false;
        if (p >= 1.0) return true;
        return nextDouble() < p;
    }

    // Weighted index selection; returns 0 if all weights <= 0.
    int weightedPick(const double* weights, int count) {
        if (count <= 0) return 0;
        double sum = 0.0;
        for (int i = 0; i < count; ++i)
            if (weights[i] > 0.0) sum += weights[i];
        if (sum <= 0.0) return 0;
        double r = nextDouble() * sum;
        for (int i = 0; i < count; ++i) {
            if (weights[i] <= 0.0) continue;
            r -= weights[i];
            if (r <= 0.0) return i;
        }
        return count - 1;
    }

    int weightedPick(const std::vector<double>& weights) {
        return weightedPick(weights.data(), (int) weights.size());
    }

private:
    static uint64_t mix64(uint64_t z) {
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }

    uint64_t state;
};

} // namespace seizmic
