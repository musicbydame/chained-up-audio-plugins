#pragma once

#include "ChainedUpV6.h"
#include <vector>

namespace cua::v6 {

// Keep the data mapping in the editor. The same signal roles use the same
// contrast in cached previews, live scopes and the curve editor.
enum class WaveRole { input, output, active, ghost };

inline void playhead(juce::Graphics& g, float x, float top, float bottom) {
    g.setColour(col::cryoA(0.22f));
    g.fillRect(x - 2.5f, top, 5.0f, bottom - top);
    g.setColour(col::ink1);
    g.fillRect(x - 0.75f, top, 1.5f, bottom - top);
}

inline void timeGridLine(juce::Graphics& g, float x, float top, float bottom, bool major) {
    g.setColour(col::white(major ? 0.058f : 0.026f));
    g.drawVerticalLine(juce::roundToInt(x), top, bottom);
}

// One continuous body avoids seams between bins. Reuse storage across layers
// and frames. The open outlines never draw a vertical seam at the write head.
class WaveTrace {
public:
    void clear() { xs.clear(); top.clear(); bottom.clear(); }

    void add(float x, float hi, float lo) {
        xs.push_back(x);
        top.push_back(hi);
        bottom.push_back(juce::jmax(hi + 0.6f, lo));
    }

    void paint(juce::Graphics& g, juce::Rectangle<float> lane, WaveRole role, float opacity = 1.0f,
               const float* activity = nullptr) {
        const int n = (int) xs.size();
        if (n < 2) return;
        const bool active = role == WaveRole::active, input = role == WaveRole::input;
        const auto colour = active ? col::cryo : input ? col::rgba(154, 166, 186, 1) : col::rgba(214, 222, 234, 1);
        const float alpha = opacity * (active ? 0.36f : role == WaveRole::output ? 0.22f : 0.10f);
        body.clear();
        body.startNewSubPath(xs[0], top[0]);
        for (int k = 1; k < n; ++k) body.lineTo(xs[(size_t) k], top[(size_t) k]);
        for (int k = n; k-- > 0;) body.lineTo(xs[(size_t) k], bottom[(size_t) k]);
        body.closeSubPath();
        juce::ColourGradient fill(colour.withAlpha(alpha), 0, lane.getY(), colour.withAlpha(alpha), 0, lane.getBottom(), false);
        fill.addColour(0.5, colour.withAlpha(alpha * 0.35f));
        g.setGradientFill(fill);
        g.fillPath(body);
        if (role == WaveRole::ghost) return;

        edges.clear();
        for (const auto* side : { top.data(), bottom.data() }) {
            edges.startNewSubPath(xs[0], side[0]);
            for (int k = 1; k < n; ++k) edges.lineTo(xs[(size_t) k], side[k]);
        }
        const auto edge = active ? col::cryoHi : colour;
        g.setColour(edge.withAlpha(opacity * (active ? 0.90f : input ? 0.36f : 0.65f)));
        g.strokePath(edges, juce::PathStrokeType(active ? 1.25f : 1.05f, juce::PathStrokeType::curved));
        if (activity != nullptr)
            for (const auto* side : { top.data(), bottom.data() })
                strokeGlowCurve(g, lane, xs.data(), side, activity, n, 1.15f, opacity >= 1.0f);
    }

private:
    std::vector<float> xs, top, bottom;
    juce::Path body, edges;
};

} // namespace cua::v6
