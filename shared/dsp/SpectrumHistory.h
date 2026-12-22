#pragma once

#include "AnalysisTap.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <vector>

namespace cua {

// One producer, one reader. Each hop has its own triple buffer so a paused
// reader can never stall audio or see a frame being overwritten on wraparound.
template <int Channels, int Capacity>
class SpectrumHistory {
public:
    static constexpr int kHop = 512, kSize = Capacity, kMask = kSize - 1;
    static_assert(kSize >= kHop && (kSize & kMask) == 0);

    // Audio thread. Publish the complete hop before announcing its end.
    void push(const std::array<float, Channels>& sample) noexcept {
        auto& slot = pages[index(position)];
        auto& page = slot.back();
        for (int c = 0; c < Channels; ++c)
            page.audio[c][position % kHop] = sample[c];
        if (++position % kHop == 0) {
            page.end = position;
            slot.publish();
            published.store(position, std::memory_order_release);
        }
    }

    // Editor-owned contiguous rings, also used to seed a newly opened editor.
    struct Snapshot {
        std::array<std::vector<float>, Channels> audio;
        long long end = 0;
        Snapshot() { for (auto& channel : audio) channel.resize(kSize); }
    };

    long long read(Snapshot& out) const {
        const auto end = published.load(std::memory_order_acquire);
        for (auto start = std::max(out.end, end - kSize); start < end; start += kHop) {
            auto& slot = pages[index(start)];
            slot.fetch();
            const auto& page = slot.front();
            if (page.end != start + kHop) {
                // Audio lapped the reader during this copy. Retry from fresh
                // history next tick, never show samples from different laps.
                out.end = 0;
                return 0;
            }
            for (int c = 0; c < Channels; ++c)
                std::copy_n(page.audio[c], kHop, out.audio[c].data() + (start & kMask));
        }
        return out.end = end;
    }

private:
    struct Page { float audio[Channels][kHop]; long long end; };
    static size_t index(long long start) { return (size_t) (start & kMask) / kHop; }
    mutable std::vector<velvet::TripleBuffer<Page>> pages { kSize / kHop };
    long long position = 0;
    std::atomic<long long> published { 0 };
};

} // namespace cua
