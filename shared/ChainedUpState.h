#pragma once
// Shared state helpers for the Chained Up Audio plug-ins.

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace cua {

// apvts.getRawParameterValue(id) without APVTS's string-keyed map search, which costs a handful
// of string compares per lookup and adds up per callback at small buffers. Keyed by the id's
// address, so pass the plug-ins' `inline constexpr const char*` ids. Lock-free and allocation-free:
// safe from the audio and message threads at once.
class RawParams {
public:
    explicit RawParams(juce::AudioProcessorValueTreeState& s) : apvts(s) {}

    std::atomic<float>* operator()(const char* id) {
        auto i = (size_t) (reinterpret_cast<std::uintptr_t>(id) >> 3) % kSlots;
        for (size_t n = 0; n < kSlots; ++n, i = (i + 1) % kSlots) {
            auto& s = slots[i];
            const char* key = s.id.load(std::memory_order_acquire);
            if (key == id) {
                if (auto* p = s.value.load(std::memory_order_acquire)) return p;
                break; // another thread is filling this slot right now
            }
            if (key != nullptr) continue;
            auto* p = apvts.getRawParameterValue(id);
            if (s.id.compare_exchange_strong(key, id, std::memory_order_acq_rel)) {
                s.value.store(p, std::memory_order_release);
                return p;
            }
            if (key == id) return p; // lost the race to the same id
        }
        return apvts.getRawParameterValue(id); // table full, or a slot mid-fill
    }

private:
    static constexpr size_t kSlots = 128; // more than any plug-in's parameter count
    struct Slot {
        std::atomic<const char*> id { nullptr };
        std::atomic<std::atomic<float>*> value { nullptr };
    };
    juce::AudioProcessorValueTreeState& apvts;
    std::array<Slot, kSlots> slots;
};

// setLatencySamples can lock and call host listeners. Report synchronously during
// preparation, then let a message-thread timer consume changes from processBlock.
class LatencyReporter final : private juce::Timer {
public:
    explicit LatencyReporter(juce::AudioProcessor& p) : processor(p) {}
    ~LatencyReporter() override { stopTimer(); }

    void prepare(int samples) {
        const juce::ScopedLock lock(reportLock);
        pending.store(-1);
        lastRequested = samples;
        processor.setLatencySamples(samples);
        startTimerHz(60);
    }

    void release() { stopTimer(); }

    void request(int samples) noexcept {
        if (samples == lastRequested) return;
        lastRequested = samples;
        pending.store(samples);
    }

private:
    void timerCallback() override {
        if (pending.load() < 0) return;
        const juce::ScopedLock lock(reportLock);
        const int samples = pending.exchange(-1);
        if (samples >= 0) processor.setLatencySamples(samples);
    }

    juce::AudioProcessor& processor;
    int lastRequested = -1; // only prepareToPlay and processBlock
    std::atomic<int> pending { -1 };
    juce::CriticalSection reportLock; // only prepareToPlay and the message thread
};

// Accepts a session saved under any root tag and gives it the current one: sessions from before a
// plug-in was renamed carry its earlier name there.
inline bool adoptSession(juce::XmlElement& xml, const juce::AudioProcessorValueTreeState& apvts) {
    if (!xml.hasTagName(apvts.state.getType()) && xml.getChildByName("PARAM") == nullptr) return false;
    xml.setTagName(apvts.state.getType());
    return true;
}

// Call right after AudioProcessorValueTreeState::replaceState(). replaceState skips a parameter
// whose current value already rounds to the saved one (an on/off switch sitting at 0.23 reads as
// "off", so it is left at 0.23), which leaves it off the saved value. This sets each one exactly.
inline void restoreExactParameterValues(juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& state) {
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm)) {
            const auto child = state.getChildWithProperty("id", r->getParameterID());
            if (!child.isValid() || !child.hasProperty("value")) continue;
            const float raw = (float) child.getProperty("value");
            if (!std::isfinite(raw)) continue;
            const float norm = juce::jlimit(0.0f, 1.0f, r->convertTo0to1(raw));
            if (std::isfinite(norm) && std::abs(r->getValue() - norm) > 1e-6f) r->setValueNotifyingHost(norm);
        }
}

inline bool badSample(float x) noexcept { return !(std::abs(x) <= 1000.0f); } // true for NaN too

// Zeroes NaN, infinity and absurd samples (over +60 dBFS) from a broken plug-in upstream. One such
// sample would otherwise stay in the filters' and meters' memory for good and leave the plug-in
// silent until it is reloaded. Call before any DSP reads the block. Writes in place, so pass only
// writable channels (the main bus); clean an input-only sidechain with CleanSidechain instead.
inline void dropNonFinite(juce::AudioBuffer<float>& b) noexcept {
    const int n = b.getNumSamples();
    for (int c = 0; c < b.getNumChannels(); ++c) {
        float* x = b.getWritePointer(c);
        bool bad = false;
        for (int i = 0; i < n; ++i) bad |= badSample(x[i]);
        if (bad)
            for (int i = 0; i < n; ++i)
                if (badSample(x[i])) x[i] = 0.0f;
    }
}

// dropNonFinite for read-only sidechain channels: the host may own that memory, so a channel with a
// bad sample is copied, cleaned, into preallocated scratch and its pointer swapped to the copy.
class CleanSidechain {
public:
    void prepare(int maxBlock) { scratch.setSize(2, juce::jmax(1, maxBlock), false, false, true); }

    // The host can send more samples than it announced. Bound both sidechain copies
    // and the processor's per-chunk scratch to the capacity allocated in prepare().
    template <class Process>
    void forEachChunk(const float* const* ch, int numCh, int n, Process&& process) {
        const int capacity = scratch.getNumSamples();
        jassert(capacity > 0 && numCh >= 0 && numCh <= 2);
        if (capacity <= 0) return;
        for (int start = 0; start < n;) {
            const int len = juce::jmin(capacity, n - start);
            const float* clean[2] {};
            for (int c = 0; c < numCh; ++c) {
                const float* x = ch[c] + start;
                clean[c] = x;
                bool bad = false;
                for (int i = 0; i < len; ++i) bad |= badSample(x[i]);
                if (!bad) continue;
                float* d = scratch.getWritePointer(c);
                for (int i = 0; i < len; ++i) d[i] = badSample(x[i]) ? 0.0f : x[i];
                clean[c] = d;
            }
            process(start, len, numCh > 0 ? clean : nullptr);
            start += len;
        }
    }
private:
    juce::AudioBuffer<float> scratch;
};

} // namespace cua
