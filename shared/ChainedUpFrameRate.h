#pragma once
// The Chained Up Audio editors redraw from the display's vblank, capped at kMaxUiFps to save CPU
// on very fast monitors (a 180 Hz screen draws ~120 frames a second instead of 180; 60 and
// 120 Hz screens are unchanged).
//
//   juce::VBlankAttachment vblank { this, cua::capFps([this](double t) { tick(t); }) };
//
// The decision depends only on the vblank timestamp, so several attachments in one editor pick
// the same frames and the editor still draws at most kMaxUiFps times a second. Easing in the
// callbacks must use elapsed time (it already does), since frames are skipped.

#include <cmath>
#include <functional>
#include <limits>

namespace cua {

inline constexpr double kMaxUiFps = 120.0;

inline std::function<void(double)> capFps(std::function<void(double)> callback) {
    return [fn = std::move(callback), last = std::numeric_limits<long long>::min()](double seconds) mutable {
        // slots of 1/kMaxUiFps s; the half-slot offset keeps 60/120 Hz timestamps (which sit on
        // slot boundaries, give or take jitter) safely inside a slot so no frame is dropped
        const auto slot = (long long) std::floor(seconds * kMaxUiFps + 0.5);
        if (slot == last) return;
        last = slot;
        fn(seconds);
    };
}

} // namespace cua
