#pragma once

#include "ChainedUpSpectrum.h"
#include "dsp/AnalysisTap.h"

namespace cua::spec {

// The live spectrum shared by Velvet and Bite. Each editor supplies its own time-smoothed
// levels, gain and plot height. The same range bounds drive the traces, hover and clipping.
struct ShapingSpectrum {
    static constexpr int P = velvet::AnalysisFrame::kPoints;
    juce::Rectangle<float> plot;
    float changeRange;
    float x[P], inputDb[P] {}, gainDb[P] {}, yIn[P], yOut[P], yGain[P], activity[P] {};
    float lo = 0, hi = 0, xLo, xHi;
    bool processing = false;
    v6::PocketGlow pocket;

    ShapingSpectrum(juce::Rectangle<float> bounds, float maxChange)
        : plot(bounds), changeRange(maxChange), xLo(plot.getX()), xHi(plot.getRight()) {
        for (int i = 0; i < P; ++i) {
            x[i] = plot.getX() + plot.getWidth() * (float) i / (P - 1);
            yIn[i] = yOut[i] = plot.getBottom();
            yGain[i] = plot.getY();
        }
    }

    float xForFreq(double f) const {
        return plot.getX() + (float) (std::log(f / 20.0) / std::log(1000.0)) * plot.getWidth();
    }
    double freqForX(float px) const {
        return 20.0 * std::pow(1000.0, (double) juce::jlimit(0.f, 1.f, (px - plot.getX()) / plot.getWidth()));
    }
    float yForSpec(float db) const {
        return plot.getBottom() - juce::jlimit(0.f, 1.f, (db + 78.f) / 72.f) * plot.getHeight();
    }
    float yForGain(float db) const {
        return plot.getY() + juce::jmin(1.f, std::abs(db) / changeRange) * plot.getHeight() * 0.5f;
    }
    bool inRange(float px) const { return (lo <= 0 || px > xLo) && (hi <= 0 || px < xHi); }
    int handleNear(float px) const {
        if (lo > 0 && std::abs(px - xLo) < 8) return 0;
        if (hi > 0 && std::abs(px - xHi) < 8) return 1;
        return -1;
    }
    float sampleAt(const float* values, float px) const {
        const float pos = juce::jlimit(0.f, 1.f, (px - plot.getX()) / plot.getWidth()) * (P - 1);
        const int i = juce::jmin(P - 2, (int) pos);
        return values[i] + (values[i + 1] - values[i]) * (pos - (float) i);
    }
    float gainAt(float px) const { return inRange(px) ? sampleAt(gainDb, px) : 0.f; }

    // Zero Hz switches an edge off. Apply the bounds after smoothing so neither an old
    // frame nor neighbouring bins can put a highlight outside a newly selected range.
    void update(const float* input, const float* gain, bool enabled, float lowHz, float highHz, float outputBoost = 0) {
        processing = enabled;
        lo = enabled ? lowHz : 0;
        hi = enabled ? highHz : 0;
        xLo = lo > 0 ? xForFreq(lo) : plot.getX();
        xHi = hi > 0 ? xForFreq(hi) : plot.getRight();
        smoothDisplay(inputDb, input, P);
        smoothERB(gainDb, gain, P, 1.25f);
        for (int i = 0; i < P; ++i) {
            const bool active = enabled && inRange(x[i]);
            if (!active) gainDb[i] = 0;
            const float in = inputDb[i], g = gainDb[i];
            // Exaggerate the line only. Hover, meters and the upper curve use actual dB.
            const float lift = 2.35f * g + (active ? outputBoost : 0.f);
            yIn[i] = yForSpec(in);
            yOut[i] = yForSpec(in + lift);
            yGain[i] = yForGain(g);
            activity[i] = juce::jmin(1.f, std::abs(g) / 4.5f);
            if (outputBoost > 0 && lift > 0.15f) {
                const float t = juce::jlimit(0.f, 1.f, (in + 68.f) / 36.f);
                activity[i] = juce::jmax(activity[i], juce::jmin(1.f, lift / 5.f) * t * t * (3 - 2 * t));
            }
        }
    }

    void paint(juce::Graphics& g) {
        using namespace juce;
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(plot.toNearestInt());
        g.setColour(v6::col::rgba(1, 2, 4, 0.58f));
        if (xLo > plot.getX()) g.fillRect(plot.getX(), plot.getY(), xLo - plot.getX(), plot.getHeight());
        if (xHi < plot.getRight()) g.fillRect(xHi, plot.getY(), plot.getRight() - xHi, plot.getHeight());

        v6::litSpectrum(g, plot, pocket, x, yIn, yOut, gainDb, activity, P, xLo, xHi, processing);
        Path curve;
        v6::smoothLines(curve, x, yGain, P);
        g.setColour(v6::col::rgba(148, 160, 180, processing ? 0.28f : 0.16f));
        g.strokePath(curve, PathStrokeType(1.1f));
        if (!processing || xHi <= xLo) return;

        g.reduceClipRegion(Rectangle<float>(xLo, plot.getY(), xHi - xLo, plot.getHeight()).toNearestIntEdges());
        curve.lineTo(plot.getRight(), plot.getY());
        curve.lineTo(plot.getX(), plot.getY());
        curve.closeSubPath();
        ColourGradient cg(v6::col::cryoA(0.03f), 0, plot.getY(), v6::col::rgba(155, 228, 255, 0.38f), 0, yForGain(14), false);
        cg.addColour(0.55, v6::col::cryoA(0.16f));
        g.setGradientFill(cg);
        g.fillPath(curve);
        v6::strokeGlowCurve(g, plot, x, yGain, activity, P, 1.15f);
    }

    // Outside the plot clip so handles at 20 Hz and 20 kHz stay whole.
    void paintHandles(juce::Graphics& g, int dragging, int hovered) const {
        using namespace juce;
        for (int i = 0; i < 2; ++i) {
            if ((i == 0 ? lo : hi) <= 0) continue;
            const float px = i == 0 ? xLo : xHi;
            const bool hot = dragging == i || hovered == i;
            g.setColour(v6::col::cryoA(hot ? 0.9f : 0.55f));
            g.fillRect(std::round(px), plot.getY(), 1.2f, plot.getHeight());
            const float rad = hot ? 6.5f : 5.5f;
            const auto c = Rectangle<float>(2 * rad, 2 * rad).withCentre({ px + 0.6f, plot.getBottom() - 14 });
            g.setColour(v6::col::well);
            g.fillEllipse(c);
            g.setColour(hot ? v6::col::cryoHi : v6::col::cryo);
            g.drawEllipse(c, 1.8f);
        }
    }
};

} // namespace cua::spec
