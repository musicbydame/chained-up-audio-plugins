#pragma once

#include "ChainedUpV6.h"

namespace cua::spec {

// The two spectrum handles use the same gestures and minimum spacing as the deck graph.
class RangeBars {
public:
    RangeBars(juce::AudioProcessorValueTreeState& s, const v6::RangeIds& ids, juce::UndoManager& undo)
        : lowOn(s.getRawParameterValue(ids.loOn)), highOn(s.getRawParameterValue(ids.hiOn)) {
        edges[0].bind(s, ids.lo, nullptr, &undo);
        edges[1].bind(s, ids.hi, nullptr, &undo);
    }

    float lowHz() const { return lowOn->load() > 0.5f ? edges[0].value() : 0.f; }
    float highHz() const { return highOn->load() > 0.5f ? edges[1].value() : 0.f; }
    int dragging() const { return drag; }

    void begin(int handle) {
        drag = handle;
        if (drag >= 0) edges[drag].begin();
    }
    void move(double hz) {
        if (drag < 0) return;
        auto& edge = edges[drag];
        edge.setNorm(edge.param->convertTo0to1(limited(drag, (float) hz)));
    }
    void end() {
        if (drag >= 0) edges[drag].end();
        drag = -1;
    }
    void reset(int handle) {
        if (handle < 0) return;
        auto& edge = edges[handle];
        edge.setValue(limited(handle, edge.param->convertFrom0to1(edge.param->getDefaultValue())));
    }

private:
    float limited(int handle, float hz) const {
        return v6::limitRangeEdge(handle == 1, hz, handle == 0 ? highHz() : lowHz());
    }
    std::atomic<float> *lowOn, *highOn;
    v6::Binding edges[2];
    int drag = -1;
};

} // namespace cua::spec
