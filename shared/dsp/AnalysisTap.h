#pragma once
// Lock-free triple buffer: the audio thread publishes a frame of display data once per hop,
// the UI reads whatever is newest. Neither side ever blocks; dropped frames are fine.

#include <array>
#include <atomic>
#include <cmath>

namespace velvet {

template <typename T>
class TripleBuffer {
public:
    // Writer side (audio thread): fill back(), then publish().
    T& back() { return buf_[(size_t) back_]; }
    void publish() { back_ = state_.exchange(back_ | kDirty) & kIndexMask; }

    // Reader side (UI thread): returns true if a new frame was swapped in.
    bool fetch() {
        if ((state_.load(std::memory_order_acquire) & kDirty) == 0) return false;
        front_ = state_.exchange(front_) & kIndexMask;
        return true;
    }
    const T& front() const { return buf_[(size_t) front_]; }

private:
    static constexpr int kDirty = 4, kIndexMask = 3;
    std::array<T, 3> buf_ {};
    std::atomic<int> state_ { 1 }; // middle buffer index (+ dirty flag)
    int back_ = 0, front_ = 2;
};

// What the editor draws: 256 log-spaced points from 20 Hz to 20 kHz.
struct AnalysisFrame {
    static constexpr int kPoints = 256;
    static constexpr float kMinHz = 20.0f, kMaxHz = 20000.0f;
    float inputDb[kPoints];    // main input spectrum, dBFS-ish (full-scale sine ~ 0 dB)
    float outputDb[kPoints];   // spectrum after the resonance mask
    float gainDb[kPoints];     // applied resonance gain (<= 0), deepest across channels
    int   seq = 0;

    static float pointHz(int i) {
        return kMinHz * std::pow(kMaxHz / kMinHz, (float) i / (float) (kPoints - 1));
    }
};

} // namespace velvet
