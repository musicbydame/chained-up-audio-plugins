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

} // namespace cua
