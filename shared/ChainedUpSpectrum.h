#pragma once

#include "ChainedUpTheme.h"
#include "ChainedUpV6.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

// Display-only helpers for the spectrum & waveform views across all Chained Up Audio plugins:
// perceptual ERB smoothing, Catmull-Rom splines, theme-reactive velvet curtains (STARBURZT style),
// downward live-spectrum suppression shading, crisp optical traces (zero arcade neon bloom),
// and anti-aliased continuous waveform envelopes. None of this touches audio.
namespace cua::spec {

// One pair of elapsed-time coefficients per frame, independent of monitor refresh.
struct SpectrumEase {
    explicit SpectrumEase(float dt, bool first)
        : rise(first ? 1.0f : 1.0f - std::exp(-dt / 0.025f)),
          fall(first ? 1.0f : 1.0f - std::exp(-dt / 0.14f)) {}

    void apply(float* shown, const float* target, int n) const {
        for (int i = 0; i < n; ++i)
            shown[i] += (target[i] - shown[i]) * (target[i] > shown[i] ? rise : fall);
    }
    const float rise, fall;
};

// Smooth curve (Catmull-Rom) through every point, so 256-point analyses read as one fine line
// instead of a chain of straight segments. It still passes exactly through each measured point.
// Subdivide bends more finely than straight runs. For a cubic the largest second derivative
// is at an endpoint, and the linear interpolation error falls quadratically with the step count.
inline void addSmooth(juce::Path& p, const juce::Point<float>* pts, int n, bool startNew = true) {
    if (n <= 0) return;
    if (startNew) p.startNewSubPath(pts[0]);
    else p.lineTo(pts[0]);
    p.preallocateSpace(n * 9 + 8);
    for (int i = 0; i < n - 1; ++i) {
        const auto p0 = pts[juce::jmax(0, i - 1)], p1 = pts[i], p2 = pts[i + 1], p3 = pts[juce::jmin(n - 1, i + 2)];
        // same Bezier as before (control points p1 + (p2 - p0) / 6, p2 - (p3 - p1) / 6), sampled
        const auto c1 = p1 + (p2 - p0) * (1.0f / 6.0f), c2 = p2 - (p3 - p1) * (1.0f / 6.0f);
        const auto a = p1 - c1 * 2.0f + c2, b = c1 - c2 * 2.0f + p2;
        const float bend = juce::jmax(std::abs(a.x), std::abs(a.y), std::abs(b.x), std::abs(b.y));
        // Per-axis chord error <= 0.75 * bend / steps². Target 1/8 logical pixel.
        const int steps = juce::jlimit(1, 16, (int) std::ceil(std::sqrt(6.0f * bend)));
        jassert(steps == 16 || 0.75f * bend <= 0.125f * steps * steps + 1.0e-5f);
        for (int s = 1; s < steps; ++s) {
            const float t = (float) s / (float) steps, u = 1.0f - t;
            p.lineTo(p1 * (u * u * u) + c1 * (3.0f * u * u * t) + c2 * (3.0f * u * t * t) + p2 * (t * t * t));
        }
        p.lineTo(p2);
    }
}

// Frequency-adaptive perceptual ERB Gaussian smoothing across log-spaced spectrum bins.
// Removes raw FFT comb-tooth jitter while preserving narrow resonant/harmonic peaks.
inline void smoothERB(float* dst, const float* src, int n, float baseRadius = 1.35f) {
    if (n <= 0) return;
    // The weights depend only on (n, baseRadius): computed once per pair (UI thread only), not
    // thousands of exp() per frame. Same arithmetic as before, so the output is bit-identical.
    struct Kernel { int n = 0; float radius = 0; std::vector<int> r; std::vector<float> w, wSum; };
    thread_local std::array<Kernel, 8> cache;
    thread_local int next = 0;
    Kernel* kern = nullptr;
    for (auto& c : cache) if (c.n == n && c.radius == baseRadius) { kern = &c; break; }
    if (kern == nullptr) {
        kern = &cache[(size_t) next];
        next = (next + 1) % (int) cache.size();
        kern->n = n; kern->radius = baseRadius;
        kern->r.assign((size_t) n, 0); kern->wSum.assign((size_t) n, 0.0f); kern->w.clear();
        for (int i = 0; i < n; ++i) {
            const float u = n > 1 ? (float) i / (float) (n - 1) : 0.0f;
            const float rad = baseRadius * (0.72f + 0.78f * u);
            const int r = (int) std::ceil(rad * 2.2f);
            kern->r[(size_t) i] = r;
            float wSum = 0.0f;
            for (int k = -r; k <= r; ++k) {
                const float t = (float) k / rad;
                const float w = std::exp(-0.5f * t * t);
                kern->w.push_back(w);
                wSum += w;
            }
            kern->wSum[(size_t) i] = wSum;
        }
    }
    const float* w = kern->w.data();
    for (int i = 0; i < n; ++i) {
        const int r = kern->r[(size_t) i];
        float sum = 0.0f;
        for (int k = -r; k <= r; ++k) sum += src[juce::jlimit(0, n - 1, i + k)] * *w++;
        const float wSum = kern->wSum[(size_t) i];
        dst[i] = wSum > 0.0f ? (sum / wSum) : src[i];
    }
}

// UMBRA's display smoothing (1.45 points at its 256-point analysis) at any log-spaced point count,
// so every spectrum view reads the same width per octave. Display only: readouts use the raw values.
inline void smoothDisplay(float* dst, const float* src, int n) { smoothERB(dst, src, n, 1.45f * (float) n / 256.0f); }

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

// One antialiased stroke keeps adjacent peaks distinct.
inline void neon(juce::Graphics& g, const juce::Path& line, juce::Colour c, float width) {
    using juce::PathStrokeType;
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

// Per-display images the spectrum helpers reuse every frame (one per display, not shared).
// Vertical gradients depend only on size, colours and pixel density, so they are rendered once
// and blitted through each frame's outline instead of being shaded again over the whole area.
struct ChangeCache {
    juce::Image glow;   // the change glow, rewritten each frame
    struct Gradient {
        juce::Image img;
        juce::Rectangle<float> area;
        float scale = 0.0f, y0 = 0.0f, y1 = 0.0f;
        juce::uint32 key[3] {};
    } silver, curtain;
};

// Fill `outline` with a vertical gradient over `area`, through a cached image (see ChangeCache).
template <typename MakeGradient>
inline void fillCachedGradient(juce::Graphics& g, ChangeCache::Gradient& c, const juce::Path& outline, juce::Rectangle<float> area,
                               float y0, float y1, std::initializer_list<juce::Colour> colours, MakeGradient&& make) {
    const float sc = juce::jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    juce::uint32 key[3] {};
    int k = 0;
    for (auto col : colours) if (k < 3) key[k++] = col.getARGB();
    if (c.img.isNull() || c.area != area || c.scale != sc || c.y0 != y0 || c.y1 != y1
        || !std::equal(key, key + 3, c.key)) {
        c.img = juce::Image(juce::Image::ARGB, juce::jmax(1, juce::roundToInt(area.getWidth() * sc)),
                            juce::jmax(1, juce::roundToInt(area.getHeight() * sc)), true);
        juce::Graphics ig(c.img);
        ig.addTransform(juce::AffineTransform::translation(-area.getX(), -area.getY()).scaled(sc));
        ig.setGradientFill(make());
        ig.fillRect(area);
        c.area = area; c.scale = sc; c.y0 = y0; c.y1 = y1;
        std::copy(key, key + 3, c.key);
    }
    juce::Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(outline);
    g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
    g.drawImageTransformed(c.img, juce::AffineTransform::scale(1.0f / sc).translated(area.getX(), area.getY()));
}

// STARBURZT-style velvet theme-reactive top-down attenuation curtain (lo -> mid -> hi + crisp edge).
inline void paintThemeCurtain(juce::Graphics& g, ChangeCache& cache, juce::Rectangle<float> r, const juce::Point<float>* pts, int n,
                              float zeroY, float maxDropPx, juce::Colour lo, juce::Colour mid, juce::Colour hi) {
    if (n < 2) return;
    juce::Path area, edge;
    area.startNewSubPath(r.getX(), zeroY);
    addSmooth(area, pts, n, false);
    area.lineTo(r.getRight(), zeroY);
    area.closeSubPath();

    fillCachedGradient(g, cache.curtain, area, r.withTop(zeroY), zeroY, maxDropPx, { lo, mid, hi }, [&] {
        juce::ColourGradient grad(lo.withAlpha(0.14f), 0.0f, zeroY, hi.withAlpha(0.88f), 0.0f, zeroY + maxDropPx, false);
        grad.addColour(0.42, mid.withAlpha(0.44f));
        grad.addColour(0.82, mid.withAlpha(0.70f));
        return grad;
    });

    addSmooth(edge, pts, n, true);
    trace(g, edge, hi.withAlpha(0.94f), 1.35f);
}

// Live-spectrum change shading (twin of paintThemeCurtain applied onto the original spectrum):
// calm silver original spectrum + seamless 1px gradients hanging off outputPts by the size of the
// change, in its direction (downward notch for a cut, upward flare for a boost), a glow bloom past
// the notch tip, and one unbroken theme-accent output curve.
inline void paintSpectrumChange(juce::Graphics& g, ChangeCache& cache, juce::Rectangle<float> r,
                                const juce::Point<float>* inputPts, const juce::Point<float>* outputPts, int n,
                                juce::Colour /*lo*/, juce::Colour mid, juce::Colour hi, float emphasis = 1.0f,
                                const juce::Point<float>* ceilingPts = nullptr, bool clipToCut = false) {
    if (n < 2) return;

    // 1. Calm studio-silver fill under the output only: no input peaks poke above a cut
    juce::Path outArea;
    outArea.startNewSubPath(outputPts[0].x, r.getBottom());
    addSmooth(outArea, outputPts, n, false);
    outArea.lineTo(r.getRight(), r.getBottom());
    outArea.closeSubPath();
    // the gradient only depends on y: rendered once, blitted through the outline every frame
    fillCachedGradient(g, cache.silver, outArea, r, r.getY(), r.getBottom(), {}, [&] {
        juce::ColourGradient silverG(Cua::ink.withAlpha(0.12f), 0.0f, r.getY() + r.getHeight() * 0.22f,
                                     juce::Colours::transparentBlack, 0.0f, r.getBottom(), false);
        silverG.addColour(0.65, Cua::ink.withAlpha(0.035f));
        return silverG;
    });

    // the finish accent pushed toward full colour: the glow should read blue (Frost), not white
    const auto vivid = mid.withMultipliedSaturation(1.4f).withMultipliedBrightness(1.3f);

    // 2. Per-column notch hanging off the output, fading into a bloom past its tip. ceilingPts (same
    //    x as the spectrum points) is a line an upward flare must fade out below, e.g. a curtain
    //    hanging from the top, so the two never run into each other.
    const int xStart = (int) std::floor(r.getX());
    const int w = juce::jmax(0, (int) std::ceil(r.getRight()) - xStart);
    thread_local std::vector<float> yOut, chg, tmp, ceil;
    yOut.resize((size_t) w); chg.resize((size_t) w); tmp.resize((size_t) w); ceil.resize((size_t) w);
    int cursor = 0;
    for (int i = 0; i < w; ++i) {
        const float fx = (float) (xStart + i) + 0.5f;
        while (cursor < n - 2 && inputPts[cursor + 1].x < fx) ++cursor;
        const float x0 = inputPts[cursor].x, x1 = inputPts[cursor + 1].x;
        const float t = (x1 > x0 + 1e-4f) ? juce::jlimit(0.0f, 1.0f, (fx - x0) / (x1 - x0)) : 0.0f;
        const float yIn = inputPts[cursor].y + (inputPts[cursor + 1].y - inputPts[cursor].y) * t;
        yOut[(size_t) i] = outputPts[cursor].y + (outputPts[cursor + 1].y - outputPts[cursor].y) * t;
        chg[(size_t) i] = yOut[(size_t) i] - yIn; // signed: > 0 cut (down), < 0 boost (up)
        ceil[(size_t) i] = ceilingPts == nullptr ? r.getY() - 1.0e4f
                                                  : ceilingPts[cursor].y + (ceilingPts[cursor + 1].y - ceilingPts[cursor].y) * t;
    }
    // three box passes ~ a gaussian on both the change and where it hangs from: neighbouring
    // columns agree, so no striping, and the notch tapers off sideways instead of a hard edge
    for (auto* v : { &chg, &yOut })
        for (int pass = 0; pass < 3; ++pass) {
            constexpr int R = 2;
            for (int i = 0; i < w; ++i) {
                float sum = 0.0f;
                for (int k = -R; k <= R; ++k) sum += (*v)[(size_t) juce::jlimit(0, w - 1, i + k)];
                tmp[(size_t) i] = sum / (2 * R + 1);
            }
            std::swap(*v, tmp);
        }

    // pass 1: each column's notch. y0 = output line, tipLen = notch, total = notch + bloom.
    struct Col { float y0, tipLen, total, strength, dir; };
    thread_local std::vector<Col> cols;
    thread_local std::vector<juce::Point<float>> tip;
    cols.assign((size_t) w, Col { 0, 0, 0, 0, 0 });
    tip.clear();
    float bbTop = r.getBottom(), bbBot = r.getY();
    for (int i = 0; i < w; ++i) {
        const float change = std::abs(chg[(size_t) i]);
        if (change < 0.15f) continue;
        const float dir = chg[(size_t) i] > 0.0f ? 1.0f : -1.0f;
        // emphasis draws small, surgical changes (a few dB of resonance cut) deeper and brighter;
        // the output contour itself stays exact
        const float depth = change * emphasis;
        // sqrt: a few dB of change already reads clearly; the smoothstep fades tiny changes in
        // from nothing instead of switching on at a threshold
        const float u = juce::jlimit(0.0f, 1.0f, change / 4.0f);
        const float strength = juce::jmin(1.0f, std::sqrt(depth / 30.0f)) * u * u * (3.0f - 2.0f * u);
        const float y0 = yOut[(size_t) i];
        float tipLen = depth, total = depth + 6.0f + 26.0f * strength;
        if (dir < 0.0f) {
            // an upward flare fades out a few px below the ceiling instead of being cut by it
            const float room = y0 - (ceil[(size_t) i] + 6.0f);
            if (room < 2.0f) continue;
            total = juce::jmin(total, room);
            tipLen = juce::jmin(tipLen, total * 0.65f);
        }
        cols[(size_t) i] = { y0, tipLen, total, strength, dir };
        bbTop = juce::jmin(bbTop, dir > 0 ? y0 : y0 - total);
        bbBot = juce::jmax(bbBot, dir > 0 ? y0 + total : y0);
        tip.push_back({ (float) (xStart + i) + 0.5f, y0 + dir * tipLen });
    }

    // The soft fill has one independent sample per logical column. Interpolate that bitmap and draw
    // the tip and contour separately as antialiased vectors at full device resolution.
    // Each column is one gradient from the output line through the notch tip to nothing.
    bbTop = juce::jmax(bbTop, r.getY());
    bbBot = juce::jmin(bbBot, r.getBottom());
    if (bbBot > bbTop) {
        const float scale = juce::jmin(1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        bbTop = std::floor(bbTop * scale) / scale;
        const int pw = (int) std::ceil((float) w * scale), ph = (int) std::ceil((bbBot - bbTop) * scale) + 1;
        if (cache.glow.isNull() || cache.glow.getWidth() < pw || cache.glow.getHeight() < ph)
            cache.glow = juce::Image(juce::Image::ARGB, juce::jmax(pw, cache.glow.isNull() ? 0 : cache.glow.getWidth()),
                                     juce::jmax(ph, cache.glow.isNull() ? 0 : cache.glow.getHeight()), true);
        struct Stop { float t, r, gr, b, a; };
        const auto mc = mid, vc = vivid;
        {
            juce::Image::BitmapData bd(cache.glow, 0, 0, pw, ph, juce::Image::BitmapData::readWrite);
            for (int y = 0; y < ph; ++y) std::memset(bd.getLinePointer(y), 0, (size_t) pw * (size_t) bd.pixelStride);
            for (int px = 0; px < pw; ++px) {
                const auto& c = cols[(size_t) juce::jmin(w - 1, (int) ((float) px / scale))];
                if (c.strength <= 0.0f) continue;
                const float s = c.strength, tipAt = c.tipLen / c.total;
                const Stop st[5] = { { 0.0f, mc.getFloatRed(), mc.getFloatGreen(), mc.getFloatBlue(), 0.18f * s },
                                     { tipAt * 0.5f, vc.getFloatRed(), vc.getFloatGreen(), vc.getFloatBlue(), 0.72f * s },
                                     { tipAt, vc.getFloatRed(), vc.getFloatGreen(), vc.getFloatBlue(), 0.95f * s },
                                     { tipAt + (1.0f - tipAt) * 0.35f, vc.getFloatRed(), vc.getFloatGreen(), vc.getFloatBlue(), 0.36f * s },
                                     { 1.0f, vc.getFloatRed(), vc.getFloatGreen(), vc.getFloatBlue(), 0.0f } };
                const float yA = c.dir > 0 ? c.y0 : c.y0 - c.total, yB = c.dir > 0 ? c.y0 + c.total : c.y0;
                const int r0 = juce::jmax(0, (int) std::floor((yA - bbTop) * scale)), r1 = juce::jmin(ph - 1, (int) std::ceil((yB - bbTop) * scale));
                for (int py = r0; py <= r1; ++py) {
                    const float ly = bbTop + ((float) py + 0.5f) / scale;
                    const float t = (c.dir > 0 ? ly - c.y0 : c.y0 - ly) / c.total;
                    if (t < 0.0f || t > 1.0f) continue;
                    int k = 0;
                    while (k < 3 && t > st[k + 1].t) ++k;
                    const float e = (t - st[k].t) / juce::jmax(1e-6f, st[k + 1].t - st[k].t);
                    const float a = st[k].a + (st[k + 1].a - st[k].a) * e;
                    if (a <= 0.002f) continue;
                    auto* pix = reinterpret_cast<juce::PixelARGB*>(bd.getPixelPointer(px, py));
                    pix->setARGB((juce::uint8) (a * 255.0f),
                                 (juce::uint8) (a * 255.0f * (st[k].r + (st[k + 1].r - st[k].r) * e)),
                                 (juce::uint8) (a * 255.0f * (st[k].gr + (st[k + 1].gr - st[k].gr) * e)),
                                 (juce::uint8) (a * 255.0f * (st[k].b + (st[k + 1].b - st[k].b) * e))); // premultiplied
                }
            }
        }
        juce::Graphics::ScopedSaveState ss(g);
        if (clipToCut) {
            // Clip the filtered bitmap to both visible edges, including gaps between cuts.
            juce::Path cut;
            for (size_t i = 0; i < tip.size(); ++i) {
                if (i == 0 || tip[i].x - tip[i - 1].x > 1.5f)
                    cut.startNewSubPath(tip[i].x, r.getY());
                cut.lineTo(tip[i]);
                if (i + 1 == tip.size() || tip[i + 1].x - tip[i].x > 1.5f) {
                    cut.lineTo(tip[i].x, r.getY());
                    cut.closeSubPath();
                }
            }
            g.reduceClipRegion(outArea);
            g.reduceClipRegion(cut);
        }
        g.setImageResamplingQuality(juce::Graphics::mediumResamplingQuality);
        g.drawImageTransformed(cache.glow.getClippedImage({ 0, 0, pw, ph }),
                               juce::AffineTransform::scale(1.0f / scale).translated((float) xStart, bbTop));
    }
    // thin silver outline along the notch tip; where nothing changes the tip sits on the output
    // line, so the outline melts into it instead of ending abruptly
    if (tip.size() > 1) {
        juce::Path edge;
        edge.startNewSubPath(tip.front());
        for (size_t k = 1; k < tip.size(); ++k) {
            // a gap in the change: run along the output line instead of jumping across
            if (tip[k].x - tip[k - 1].x > 1.5f) edge.startNewSubPath(tip[k]);
            else edge.lineTo(tip[k]);
        }
        g.setColour(Cua::ink.withAlpha(0.42f));
        g.strokePath(edge, juce::PathStrokeType(0.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // 3. One unbroken continuous theme-accent contour along outputPts
    juce::Path outLine;
    addSmooth(outLine, outputPts, n, true);
    trace(g, outLine, hi.withAlpha(0.92f), 1.3f);
}

// Fill for an EQ / sensitivity band shape against its 0 dB line: full alpha away from the line,
// fading to nothing at it (yPlus / yMinus: where the fade completes above / below 0 dB).
inline juce::ColourGradient zeroFade(juce::Colour c, float alpha, float yPlus, float yZero, float yMinus) {
    juce::ColourGradient grad(c.withAlpha(alpha), 0.0f, yPlus, c.withAlpha(alpha), 0.0f, yMinus, false);
    grad.addColour(juce::jlimit(0.0, 1.0, (double) ((yZero - yPlus) / juce::jmax(1e-3f, yMinus - yPlus))), c.withAlpha(0.0f));
    return grad;
}

// Decides whether an animated display needs to redraw this frame: only when something it draws
// moved by a visible amount (or a parameter, the mouse or the theme changed). With the transport
// stopped or a static signal the display settles and costs nothing. Usage per frame:
//   gate.begin(); gate.track(spec, n, 0.05f); gate.value(param); ... if (gate.end()) repaint();
class RedrawGate {
public:
    void begin() { pos_ = 0; valuePos_ = 0; motion_ = 0.0f; dirty_ = force_; force_ = false; ptrs_.clear(); }
    void invalidate() { force_ = true; }
    // values below `floor` count as equal (fully fallen away)
    void track(const float* v, int n, float eps, float floor = -1.0e9f) {
        ensure(n);
        float worst = 0.0f;
        for (int i = 0; i < n; ++i) worst = juce::jmax(worst, std::abs(juce::jmax(floor, v[i]) - store_[(size_t) (pos_ + i)]));
        if (worst > eps) dirty_ = true;
        if (eps > 0.0f) motion_ = juce::jmax(motion_, juce::jmin(1.0e6f, worst / eps));
        ptrs_.push_back({ v, n, floor });
        pos_ += n;
    }
    void value(double v) {
        jassert(valuePos_ < values_.size()); // at most 64 single values per frame
        values_[valuePos_] = (float) v;
        track(&values_[valuePos_++], 1, 0.0f);
    }
    // how far the tracked arrays moved since the last drawn frame, in units of their eps
    float motion() const { return motion_; }
    // true: redraw (and remember what is being drawn)
    bool end() {
        if (!dirty_) return false;
        int at = 0;
        for (const auto& t : ptrs_)
            for (int i = 0; i < t.n; ++i) store_[(size_t) (at++)] = juce::jmax(t.floor, t.v[i]);
        return true;
    }

private:
    struct Tracked { const float* v; int n; float floor; };
    void ensure(int n) { if ((int) store_.size() < pos_ + n) { store_.resize((size_t) (pos_ + n), 1.0e30f); dirty_ = true; } }
    std::vector<float> store_;
    std::vector<Tracked> ptrs_;
    std::array<float, 64> values_ {};
    size_t valuePos_ = 0;
    int pos_ = 0;
    float motion_ = 0.0f;
    bool dirty_ = true, force_ = true;
};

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

// All three spectrogram sources encode -92..-10 dB with a 1.55 power curve.
// JUCE getPixelARGB already premultiplies the colour.
inline constexpr float heatOpacity = 0.25f;
inline const auto& heatLut() {
    static const auto table = [] {
        std::array<juce::PixelARGB, 256> lut;
        for (size_t i = 0; i < lut.size(); ++i) {
            const float u = (float) i / 255.0f;
            lut[i] = v6::col::cryo.interpolatedWith(v6::col::cryoHi, juce::jmax(0.0f, 2.0f * u - 1.0f))
                         .withAlpha(0.96f * u * std::sqrt(u)).getPixelARGB();
        }
        return lut;
    }();
    return table;
}

// Scrolling spectrogram: one row per push (newest at the top), drawn with the finish's heat map.
class SpectroImage {
public:
    SpectroImage(int columns, int rows) : cols(columns), numRows(rows), cells((size_t) (columns * rows)) {}

    // Returns false when the picture can't have changed: a blank row (silence) scrolled into an
    // already blank image, so a stopped host's display can skip the redraw.
    bool push(const float* db, int n, float dbMin = -92.0f, float dbMax = -10.0f) {
        if (cols <= 1 || numRows <= 0 || n <= 0 || db == nullptr || dbMax <= dbMin) return false;
        head = (head + 1) % numRows;
        auto* dst = cells.data() + (size_t) head * (size_t) cols;
        const float invSpan = 1.0f / (dbMax - dbMin);
        const float scale = (float) (n - 1) / (float) (cols - 1);
        bool blank = true;
        for (int i = 0; i < cols; ++i) {
            const int k = cols == n ? i : juce::jlimit(0, n - 1, (int) ((float) i * scale));
            const float d = std::isfinite(db[k]) ? db[k] : dbMin;
            const float v = juce::jlimit(0.0f, 1.0f, (d - dbMin) * invSpan);
            dst[i] = (juce::uint8) (std::pow(v, 1.55f) * 255.0f);
            blank = blank && dst[i] == 0;
        }
        const bool changed = !blank || blankRows < numRows;
        blankRows = blank ? juce::jmin(blankRows + 1, numRows) : 0;
        dirty = dirty || changed;
        return changed;
    }
    void clear() { std::fill(cells.begin(), cells.end(), (juce::uint8) 0); blankRows = numRows; dirty = true; }

    const juce::Image& image() {
        if (img.isNull()) {
            img = juce::Image(juce::Image::ARGB, cols, numRows, true);
        }
        if (dirty) {
            dirty = false;
            const auto& lut = heatLut();
            juce::Image::BitmapData bd(img, juce::Image::BitmapData::writeOnly);
            for (int r = 0; r < numRows; ++r) {
                const auto* src = cells.data() + (size_t) ((head - r + numRows) % numRows) * (size_t) cols;
                auto* line = reinterpret_cast<juce::PixelARGB*>(bd.getLinePointer(r));
                for (int i = 0; i < cols; ++i) line[i] = lut[src[i]];
            }
        }
        return img;
    }

private:
    int cols, numRows, head = 0, blankRows = numRows; // blankRows: newest rows in a row that are blank
    bool dirty = true;
    std::vector<juce::uint8> cells;
    juce::Image img;
};

} // namespace cua::spec
