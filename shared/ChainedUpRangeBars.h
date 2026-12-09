#pragma once

#include "ChainedUpTheme.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <functional>

// Low-cut / high-cut range bars over a log-frequency plot: UMBRA's focus range and STARBURZT's
// multiband range. Each edge has an on/off parameter and a frequency parameter; an edge that is
// off is not drawn and cannot be grabbed. Outside the range the plot is dimmed with the same
// half-octave fade the DSP applies (shared/dsp/SpectralOps.h focusWeight), so nothing cuts hard.
namespace cua::spec {

class RangeBars {
public:
    RangeBars(juce::AudioProcessorValueTreeState& s, const juce::String& loOnId, const juce::String& loId,
              const juce::String& hiOnId, const juce::String& hiId)
        : loOn_(s.getParameter(loOnId)), lo_(s.getParameter(loId)), hiOn_(s.getParameter(hiOnId)), hi_(s.getParameter(hiId)) {
        jassert(loOn_ != nullptr && lo_ != nullptr && hiOn_ != nullptr && hi_ != nullptr);
    }

    std::function<float(double)> xOf;  // frequency -> x in the plot
    std::function<double(float)> fOf;   // x -> frequency

    bool edgeOn(int e) const { return value(e == 0 ? loOn_ : hiOn_) > 0.5f; }
    float edgeHz(int e) const { return value(e == 0 ? lo_ : hi_); }
    int dragging() const { return drag_; }
    int hovered() const { return hover_; }

    // Dim what lies outside the range, fading in over the half octave past each edge.
    void paintShade(juce::Graphics& g, juce::Rectangle<float> r, bool enabled = true) const {
        if (!enabled) return;
        const auto dim = Cua::well.withAlpha(0.62f);
        for (int e = 0; e < 2; ++e) {
            if (!edgeOn(e)) continue;
            const double f = edgeHz(e);
            const float x0 = xOf(f), x1 = xOf(e == 0 ? f / std::sqrt(2.0) : f * std::sqrt(2.0)); // bar -> fully faded
            g.setGradientFill(juce::ColourGradient(dim.withAlpha(0.0f), x0, 0.0f, dim, x1, 0.0f, false));
            const float a = juce::jmin(x0, x1), b = juce::jmax(x0, x1);
            g.fillRect(juce::Rectangle<float>(a, r.getY(), b - a, r.getHeight()));
            g.setColour(dim);
            if (e == 0) g.fillRect(juce::Rectangle<float>(r.getX(), r.getY(), juce::jmax(0.0f, a - r.getX()), r.getHeight()));
            else g.fillRect(juce::Rectangle<float>(b, r.getY(), juce::jmax(0.0f, r.getRight() - b), r.getHeight()));
        }
    }

    // The bars themselves, with a grab handle near the bottom. Draw outside the plot clip so the
    // handle at 20 Hz / 20 kHz is not cut in half.
    void paintBars(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour accent, bool enabled = true) const {
        if (!enabled) return;
        for (int e = 0; e < 2; ++e) {
            if (!edgeOn(e)) continue;
            const float x = xOf(edgeHz(e));
            const bool hot = drag_ == e || hover_ == e;
            g.setGradientFill(juce::ColourGradient(accent.withAlpha(0.0f), 0.0f, r.getY(), accent.withAlpha(hot ? 0.9f : 0.6f), 0.0f,
                                                   r.getY() + r.getHeight() * 0.35f, false));
            g.fillRect(juce::Rectangle<float>(x - 0.75f, r.getY(), 1.5f, r.getHeight()));
            const float hy = r.getBottom() - 16.0f, hr = hot ? 7.0f : 6.0f;
            g.setColour(Cua::well);
            g.fillEllipse(x - hr, hy - hr, hr * 2, hr * 2);
            g.setColour(accent);
            g.drawEllipse(x - hr, hy - hr, hr * 2, hr * 2, 2.0f);
        }
    }

    int hit(juce::Point<float> pt, juce::Rectangle<float> r, bool enabled = true) const {
        if (!enabled || pt.y < r.getY() || pt.y > r.getBottom()) return -1;
        int best = -1;
        float bestD = 7.0f;
        for (int e = 0; e < 2; ++e) {
            if (!edgeOn(e)) continue;
            const float d = std::abs(pt.x - xOf(edgeHz(e)));
            if (d < bestD) { bestD = d; best = e; }
        }
        return best;
    }

    // true if the point grabbed a bar (the caller should then not treat the click as its own)
    bool mouseMove(juce::Point<float> pt, juce::Rectangle<float> r, bool enabled = true) {
        hover_ = hit(pt, r, enabled);
        return hover_ >= 0;
    }
    bool mouseDown(juce::Point<float> pt, juce::Rectangle<float> r, bool enabled = true) {
        drag_ = hit(pt, r, enabled);
        if (drag_ < 0) return false;
        param(drag_)->beginChangeGesture();
        return true;
    }
    bool mouseDrag(float x) {
        if (drag_ < 0) return false;
        double f = fOf(x);
        // keep the range at least half an octave wide either side of the fades
        if (drag_ == 0 && edgeOn(1)) f = juce::jmin(f, (double) edgeHz(1) / 1.5);
        if (drag_ == 1 && edgeOn(0)) f = juce::jmax(f, (double) edgeHz(0) * 1.5);
        auto* p = param(drag_);
        p->setValueNotifyingHost(p->convertTo0to1((float) f));
        return true;
    }
    void mouseUp() {
        if (drag_ >= 0) param(drag_)->endChangeGesture();
        drag_ = -1;
    }
    void mouseExit() { hover_ = -1; }

private:
    static float value(const juce::RangedAudioParameter* p) { return p->convertFrom0to1(p->getValue()); }
    juce::RangedAudioParameter* param(int e) const { return e == 0 ? lo_ : hi_; }

    juce::RangedAudioParameter *loOn_, *lo_, *hiOn_, *hi_;
    int drag_ = -1, hover_ = -1;
};

} // namespace cua::spec
