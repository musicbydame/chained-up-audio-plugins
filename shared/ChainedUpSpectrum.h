#pragma once

#include "ChainedUpTheme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <cstdlib>
#include <cstring>
#include <vector>

// Display-only helpers for the spectrum views (UMBRA, QUAZAR, TRANZIT), so every analyzer is
// drawn the same refined way: soft glow under a crisp trace, fills that fade down from the curve,
// peak hold that hangs before it falls, fine frequency ticks, and a six-stop spectrogram map.
// None of this touches audio: it only changes how already-measured data is painted.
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

// Waveform / level columns as one filled outline: the top edge left to right, the bottom edge
// back. Thin translucent rectangles side by side blend twice where they overlap and leave seams
// where they don't (combs, moire, hairlines); one anti-aliased outline has neither.
// add() the columns' centres left to right; gap() ends a run where there is no data.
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
    void restart(float halfColumnWidth) { clear(); hw = halfColumnWidth; } // keeps its storage

private:
    float hw, minThick;
    std::vector<juce::Point<float>> top, bot;
    juce::Path path;
};

// PROTOTYPE "acoustic atmosphere" look (from the brand board): fine square grid, neon traces with
// a layered bloom and a hot core, and fills pulled right back so the lines carry the picture.
// On by default; CUA_SPECTRUM=classic shows the previous look for comparison.
inline bool atmosphere() {
    static const bool on = [] {
        const char* v = std::getenv("CUA_SPECTRUM");
        return v == nullptr || std::strcmp(v, "classic") != 0;
    }();
    return on;
}

// Neon line: three widening bloom passes, the line, then a pale hot core.
inline void neon(juce::Graphics& g, const juce::Path& line, juce::Colour c, float width) {
    using juce::PathStrokeType;
    const float a = c.getFloatAlpha();
    const struct { float w, alpha; } bloom[] = { { 9.0f, 0.045f }, { 5.0f, 0.09f }, { 2.6f, 0.2f } };
    for (const auto& b : bloom) {
        g.setColour(c.withAlpha(a * b.alpha));
        g.strokePath(line, PathStrokeType(width * b.w, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour(c);
    g.strokePath(line, PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(c.interpolatedWith(juce::Colours::white, 0.55f).withAlpha(a * 0.75f));
    g.strokePath(line, PathStrokeType(juce::jmax(0.6f, width * 0.42f), PathStrokeType::curved, PathStrokeType::rounded));
}

// Fine square grid over a plot (atmosphere look only), every fourth line a touch brighter.
inline void atmosGrid(juce::Graphics& g, juce::Rectangle<float> r) {
    if (!atmosphere()) return;
    const float cell = juce::jlimit(14.0f, 28.0f, r.getHeight() / 10.0f);
    juce::RectangleList<float> minor, major;
    int k = 0;
    for (float x = r.getX() + cell; x < r.getRight() - 0.5f; x += cell, ++k)
        (k % 4 == 3 ? major : minor).addWithoutMerging({ x, r.getY(), 1.0f, r.getHeight() });
    k = 0;
    for (float y = r.getBottom() - cell; y > r.getY() + 0.5f; y -= cell, ++k)
        (k % 4 == 3 ? major : minor).addWithoutMerging({ r.getX(), y, r.getWidth(), 1.0f });
    g.setColour(Cua::ink.withAlpha(0.035f));
    g.fillRectList(minor);
    g.setColour(Cua::ink.withAlpha(0.07f));
    g.fillRectList(major);
}

// How much of a fill's colour to keep: the atmosphere look keeps about a third.
inline float fillAlpha(float a) { return atmosphere() ? a * 0.35f : a; }

// A trace: a wide, faint glow underneath and the crisp line on top (neon in the atmosphere look).
inline void trace(juce::Graphics& g, const juce::Path& line, juce::Colour c, float width, float glow = 0.14f) {
    using juce::PathStrokeType;
    if (atmosphere()) { neon(g, line, c, width); return; }
    g.setColour(c.withMultipliedAlpha(glow));
    g.strokePath(line, PathStrokeType(width * 3.2f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour(c);
    g.strokePath(line, PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded));
}

// Darkens a filled area towards its base, so a fill fades down from its curve instead of sitting
// flat. Draw it right after the fill, with the same path.
inline void fadeDown(juce::Graphics& g, const juce::Path& area, float top, float bottom, float amount = 0.55f) {
    if (atmosphere()) amount = juce::jmax(amount, 0.8f);
    g.setGradientFill(juce::ColourGradient(Cua::well.withAlpha(0.0f), 0.0f, top, Cua::well.withAlpha(amount), 0.0f, bottom, false));
    g.fillPath(area);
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
            const float len = m == 1 ? 6.0f : m == 5 ? 4.0f : 2.5f;
            g.setColour(Cua::ink.withAlpha(m == 1 ? 0.34f : m == 5 ? 0.22f : 0.14f));
            g.fillRect(juce::Rectangle<float>((float) xOf(f), bottom - len, 1.0f, len));
        }
}

// Spectrogram colour map for the current finish: well -> deep accent -> accent -> bone, with
// the opacity opening up with level. Fills 256 premultiplied entries.
inline void buildHeatLut(juce::PixelARGB* lut) {
    using juce::Colour;
    struct Stop { float u; Colour c; float a; };
    const Stop st[] = { { 0.00f, Cua::well, 0.00f },
                        { 0.14f, Cua::well.interpolatedWith(Cua::purpleLo, 0.45f), 0.07f },
                        { 0.34f, Cua::purpleLo, 0.27f },
                        { 0.58f, Cua::purpleLo.interpolatedWith(Cua::purple, 0.7f), 0.55f },
                        { 0.80f, Cua::purple, 0.78f },
                        { 1.00f, Cua::purple.interpolatedWith(Cua::ink, 0.82f), 0.98f } };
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
