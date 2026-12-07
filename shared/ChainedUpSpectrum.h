#pragma once

#include "ChainedUpTheme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

// Display-only helpers for the spectrum & waveform views across all Chained Up Audio plugins:
// perceptual ERB smoothing, Catmull-Rom splines, theme-reactive velvet curtains (STARBURZT style),
// downward live-spectrum suppression shading, crisp optical traces (zero arcade neon bloom),
// and anti-aliased continuous waveform envelopes. None of this touches audio.
namespace cua::spec {

// Smooth curve (Catmull-Rom) through every point, so 256-point analyses read as one fine line
// instead of a chain of straight segments. It still passes exactly through each measured point.
inline void addSmooth(juce::Path& p, const juce::Point<float>* pts, int n, bool startNew = true) {
    if (n <= 0) return;
    if (startNew) p.startNewSubPath(pts[0]);
    else p.lineTo(pts[0]);
    constexpr float k = 1.0f / 6.0f;
    for (int i = 0; i < n - 1; ++i) {
        const auto p0 = pts[juce::jmax(0, i - 1)], p1 = pts[i], p2 = pts[i + 1], p3 = pts[juce::jmin(n - 1, i + 2)];
        p.cubicTo(p1 + (p2 - p0) * k, p2 - (p3 - p1) * k, p2);
    }
}

// Frequency-adaptive perceptual ERB Gaussian smoothing across log-spaced spectrum bins.
// Removes raw FFT comb-tooth jitter while preserving narrow resonant/harmonic peaks.
inline void smoothERB(float* dst, const float* src, int n, float baseRadius = 1.35f) {
    if (n <= 0) return;
    for (int i = 0; i < n; ++i) {
        const float u = n > 1 ? (float) i / (float) (n - 1) : 0.0f;
        const float rad = baseRadius * (0.72f + 0.78f * u);
        const int r = (int) std::ceil(rad * 2.2f);
        float sum = 0.0f, wSum = 0.0f;
        for (int k = -r; k <= r; ++k) {
            const int j = juce::jlimit(0, n - 1, i + k);
            const float t = (float) k / rad;
            const float w = std::exp(-0.5f * t * t);
            sum += src[j] * w;
            wSum += w;
        }
        dst[i] = wSum > 0.0f ? (sum / wSum) : src[i];
    }
}

// Waveform / level columns as one filled outline: the top edge left to right, the bottom edge
// back. Thin translucent rectangles side by side blend twice where they overlap and leave seams
// where they don't (combs, moire, hairlines); one anti-aliased outline has neither.
class Envelope {
public:
    explicit Envelope(float halfColumnWidth = 0.5f, float minThickness = 1.0f) : hw(halfColumnWidth), minThick(minThickness) {}
    void add(float x, float yTop, float yBot) {
        top.push_back({ x, yTop });
        bot.push_back({ x, juce::jmax(yBot, yTop + minThick) });
    }
    void gap() {
        if (top.empty()) return;
        path.startNewSubPath(top.front().x - hw, top.front().y);
        for (const auto& p : top) path.lineTo(p);
        path.lineTo(top.back().x + hw, top.back().y);
        path.lineTo(bot.back().x + hw, bot.back().y);
        for (auto it = bot.rbegin(); it != bot.rend(); ++it) path.lineTo(*it);
        path.lineTo(bot.front().x - hw, bot.front().y);
        path.closeSubPath();
        top.clear();
        bot.clear();
    }
    const juce::Path& done() { gap(); return path; }
    void clear() { path.clear(); top.clear(); bot.clear(); }
    void restart(float halfColumnWidth) { clear(); hw = halfColumnWidth; }

private:
    float hw, minThick;
    std::vector<juce::Point<float>> top, bot;
    juce::Path path;
};

// Acoustic OLED atmosphere mode (on by default; CUA_SPECTRUM=classic for legacy comparison).
inline bool atmosphere() {
    static const bool on = [] {
        const char* v = std::getenv("CUA_SPECTRUM");
        return v == nullptr || std::strcmp(v, "classic") != 0;
    }();
    return on;
}

// Mastering-grade precision optical trace: subtle soft sheen + razor-crisp anti-aliased core.
// Zero arcade multi-pass neon bloom.
inline void neon(juce::Graphics& g, const juce::Path& line, juce::Colour c, float width) {
    using juce::PathStrokeType;
    const float a = c.getFloatAlpha();
    g.setColour(c.withAlpha(a * 0.14f));
    g.strokePath(line, PathStrokeType(width * 2.4f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(c);
    g.strokePath(line, PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded));
}

// Whisper-quiet calibrated micro-grid over a plot.
inline void atmosGrid(juce::Graphics& g, juce::Rectangle<float> r) {
    if (!atmosphere()) return;
    const float cell = juce::jlimit(16.0f, 28.0f, r.getHeight() / 10.0f);
    juce::RectangleList<float> minor, major;
    int k = 0;
    for (float x = r.getX() + cell; x < r.getRight() - 0.5f; x += cell, ++k)
        (k % 4 == 3 ? major : minor).addWithoutMerging({ x, r.getY(), 1.0f, r.getHeight() });
    k = 0;
    for (float y = r.getBottom() - cell; y > r.getY() + 0.5f; y -= cell, ++k)
        (k % 4 == 3 ? major : minor).addWithoutMerging({ r.getX(), y, r.getWidth(), 1.0f });
    g.setColour(Cua::ink.withAlpha(0.022f));
    g.fillRectList(minor);
    g.setColour(Cua::ink.withAlpha(0.048f));
    g.fillRectList(major);
}

// Rich velvet fill opacity for STARBURZT-style theme-reactive bodies.
inline float fillAlpha(float a) { return atmosphere() ? a * 1.15f : a; }

// Precision optical trace.
inline void trace(juce::Graphics& g, const juce::Path& line, juce::Colour c, float width, float glow = 0.12f) {
    using juce::PathStrokeType;
    if (atmosphere()) { neon(g, line, c, width); return; }
    g.setColour(c.withMultipliedAlpha(glow));
    g.strokePath(line, PathStrokeType(width * 2.4f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(c);
    g.strokePath(line, PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded));
}

// Smooth velvet fade down toward the display well floor.
inline void fadeDown(juce::Graphics& g, const juce::Path& area, float top, float bottom, float amount = 0.65f) {
    if (atmosphere()) amount = juce::jmax(amount, 0.82f);
    g.setGradientFill(juce::ColourGradient(Cua::well.withAlpha(0.0f), 0.0f, top, Cua::well.withAlpha(amount), 0.0f, bottom, false));
    g.fillPath(area);
}

// STARBURZT-style velvet theme-reactive top-down attenuation curtain (lo -> mid -> hi + crisp edge).
inline void paintThemeCurtain(juce::Graphics& g, juce::Rectangle<float> r, const juce::Point<float>* pts, int n,
                              float zeroY, float maxDropPx, juce::Colour lo, juce::Colour mid, juce::Colour hi) {
    if (n < 2) return;
    juce::Path area, edge;
    area.startNewSubPath(r.getX(), zeroY);
    addSmooth(area, pts, n, false);
    area.lineTo(r.getRight(), zeroY);
    area.closeSubPath();

    juce::ColourGradient grad(lo.withAlpha(0.14f), 0.0f, zeroY, hi.withAlpha(0.88f), 0.0f, zeroY + maxDropPx, false);
    grad.addColour(0.42, mid.withAlpha(0.44f));
    grad.addColour(0.82, mid.withAlpha(0.70f));
    g.setGradientFill(grad);
    g.fillPath(area);

    addSmooth(edge, pts, n, true);
    trace(g, edge, hi.withAlpha(0.94f), 1.35f);
}

// Downward live-spectrum suppression shading (exact 1:1 twin of paintThemeCurtain applied onto the
// original frequency spectrum): calm silver original spectrum + seamless 1px local vertical
// gradients dipping downward from inputPts to outputPts + one unbroken theme-accent output curve.
inline void paintDownwardSpectrumSuppression(juce::Graphics& g, juce::Rectangle<float> r,
                                             const juce::Point<float>* inputPts, const juce::Point<float>* outputPts, int n,
                                             juce::Colour lo, juce::Colour mid, juce::Colour hi) {
    if (n < 2) return;

    // 1. Calm studio-silver live original spectrum
    juce::Path inArea, inLine;
    inArea.startNewSubPath(inputPts[0].x, r.getBottom());
    addSmooth(inArea, inputPts, n, false);
    inArea.lineTo(r.getRight(), r.getBottom());
    inArea.closeSubPath();
    juce::ColourGradient silverG(Cua::ink.withAlpha(0.12f), 0.0f, r.getY() + r.getHeight() * 0.22f,
                                 juce::Colours::transparentBlack, 0.0f, r.getBottom(), false);
    silverG.addColour(0.65, Cua::ink.withAlpha(0.035f));
    g.setGradientFill(silverG);
    g.fillPath(inArea);

    addSmooth(inLine, inputPts, n, true);
    g.setColour(Cua::ink.withAlpha(0.32f));
    g.strokePath(inLine, juce::PathStrokeType(1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // 2. Seamless 1px local-depth downward gradients clipped between inputPts and outputPts
    {
        juce::Graphics::ScopedSaveState ss(g);
        juce::Path pocket;
        addSmooth(pocket, inputPts, n, true);
        for (int i = n - 1; i >= 0; --i) pocket.lineTo(outputPts[i]);
        pocket.closeSubPath();
        g.reduceClipRegion(pocket);

        const int xStart = (int) std::floor(r.getX());
        const int xEnd = (int) std::ceil(r.getRight());
        int cursor = 0;
        for (int px = xStart; px < xEnd; ++px) {
            const float fx = (float) px + 0.5f;
            while (cursor < n - 2 && inputPts[cursor + 1].x < fx) ++cursor;
            const float x0 = inputPts[cursor].x, x1 = inputPts[cursor + 1].x;
            const float t = (x1 > x0 + 1e-4f) ? juce::jlimit(0.0f, 1.0f, (fx - x0) / (x1 - x0)) : 0.0f;
            const float yTop = inputPts[cursor].y + (inputPts[cursor + 1].y - inputPts[cursor].y) * t;
            const float yBot = outputPts[cursor].y + (outputPts[cursor + 1].y - outputPts[cursor].y) * t;
            const float drop = yBot - yTop;
            if (drop < 0.8f) continue;

            const float strength = juce::jmin(1.0f, drop / 42.0f);
            juce::ColourGradient colG(lo.withAlpha(0.18f * strength), 0.0f, yTop,
                                      hi.withAlpha(0.94f * strength), 0.0f, yBot, false);
            colG.addColour(0.45, mid.withAlpha(0.48f * strength));
            colG.addColour(0.82, mid.withAlpha(0.74f * strength));
            g.setGradientFill(colG);
            g.fillRect((float) px, yTop - 1.0f, 1.0f, drop + 2.0f);
        }
    }

    // 3. One unbroken continuous theme-accent contour along outputPts
    juce::Path outLine;
    addSmooth(outLine, outputPts, n, true);
    trace(g, outLine, hi.withAlpha(0.92f), 1.3f);
}

// Peak hold per point: follows rises at once, holds a moment, then falls at a steady rate.
// Driven by elapsed time, so it behaves the same at 60, 120 or 180 Hz.
struct PeakHold {
    std::vector<float> v, hold;
    void reset() { v.clear(); hold.clear(); }
    void update(const float* db, int n, float dt, float holdSeconds = 0.7f, float fallDbPerSecond = 18.0f) {
        if ((int) v.size() != n) {
            v.assign(db, db + n);
            hold.assign((size_t) n, holdSeconds);
            return;
        }
        for (int i = 0; i < n; ++i) {
            if (db[i] >= v[(size_t) i]) { v[(size_t) i] = db[i]; hold[(size_t) i] = holdSeconds; }
            else if (hold[(size_t) i] > 0.0f) hold[(size_t) i] -= dt;
            else v[(size_t) i] = juce::jmax(db[i], v[(size_t) i] - fallDbPerSecond * dt);
        }
    }
};

// Fine ticks along the frequency axis: tall at 10/100/1k/10k, medium at the 5s, short between.
template <typename XOf>
inline void freqTicks(juce::Graphics& g, XOf xOf, float bottom, float loHz = 20.0f, float hiHz = 20000.0f) {
    for (float d : { 10.0f, 100.0f, 1000.0f, 10000.0f })
        for (int m = 1; m < 10; ++m) {
            const float f = d * (float) m;
            if (f < loHz || f > hiHz) continue;
            const float len = m == 1 ? 5.5f : m == 5 ? 3.5f : 2.0f;
            g.setColour(Cua::ink.withAlpha(m == 1 ? 0.26f : m == 5 ? 0.16f : 0.09f));
            g.fillRect(juce::Rectangle<float>((float) xOf(f), bottom - len, 1.0f, len));
        }
}

// Spectrogram colour map for the current finish: well -> deep accent -> accent -> luminous hi.
inline void buildHeatLut(juce::PixelARGB* lut) {
    using juce::Colour;
    struct Stop { float u; Colour c; float a; };
    const Stop st[] = { { 0.00f, Cua::well, 0.00f },
                        { 0.14f, Cua::well.interpolatedWith(Cua::purpleLo, 0.45f), 0.07f },
                        { 0.34f, Cua::purpleLo, 0.27f },
                        { 0.58f, Cua::purpleLo.interpolatedWith(Cua::purple, 0.7f), 0.55f },
                        { 0.80f, Cua::purple, 0.78f },
                        { 1.00f, Cua::purpleHi, 0.96f } };
    for (int i = 0; i < 256; ++i) {
        const float u = (float) i / 255.0f;
        int k = 0;
        while (k < 4 && u > st[k + 1].u) ++k;
        const float e = (u - st[k].u) / (st[k + 1].u - st[k].u);
        lut[i] = st[k].c.interpolatedWith(st[k + 1].c, e).withAlpha(st[k].a + (st[k + 1].a - st[k].a) * e).getPixelARGB();
        lut[i].premultiply();
    }
}

} // namespace cua::spec
