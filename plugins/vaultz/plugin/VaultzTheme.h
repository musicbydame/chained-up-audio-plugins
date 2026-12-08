#pragma once

#include "ChainedUpTheme.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace vaultz::ui {

// Draws the machined hexagonal Vaultz emblem + 4-point star inside the 24x24 V5 header brand tile.
inline void paintVaultzTileIcon(juce::Graphics& g, juce::Rectangle<float> tileBounds) {
    const auto inner = tileBounds.reduced(1.0f);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(inner, 3.0f);

    const auto c = tileBounds.getCentre();
    const float hexR = tileBounds.getWidth() * 0.34f;
    juce::Path hex;
    for (int i = 0; i < 6; ++i) {
        const float a = juce::MathConstants<float>::pi / 6.0f
                      + static_cast<float>(i) * juce::MathConstants<float>::pi / 3.0f;
        const float px = c.x + hexR * std::cos(a);
        const float py = c.y + hexR * std::sin(a);
        if (i == 0) hex.startNewSubPath(px, py);
        else hex.lineTo(px, py);
    }
    hex.closeSubPath();
    g.setColour(Cua::purple.withAlpha(0.75f));
    g.strokePath(hex, juce::PathStrokeType(1.1f));

    const float arm = tileBounds.getWidth() * 0.28f;
    const float waist = tileBounds.getWidth() * 0.065f;
    juce::Path star;
    star.startNewSubPath(c.x, c.y - arm);
    star.lineTo(c.x + waist, c.y - waist);
    star.lineTo(c.x + arm, c.y);
    star.lineTo(c.x + waist, c.y + waist);
    star.lineTo(c.x, c.y + arm);
    star.lineTo(c.x - waist, c.y + waist);
    star.lineTo(c.x - arm, c.y);
    star.lineTo(c.x - waist, c.y - waist);
    star.closeSubPath();
    g.setGradientFill(juce::ColourGradient(Cua::ink, c.x - arm * 0.4f, c.y - arm * 0.4f,
                                           Cua::purple, c.x + arm * 0.5f, c.y + arm * 0.5f, false));
    g.fillPath(star);

    g.setColour(Cua::edge);
    g.drawRoundedRectangle(tileBounds.reduced(0.5f), 4.0f, 1.0f);
}

// Recessed Studio V5 glass aperture for the 4-column browser and sample table.
inline void paintVaultzAperture(juce::Graphics& g, juce::Rectangle<float> r) {
    constexpr float rad = 8.0f;
    g.setColour(Cua::well);
    g.fillRoundedRectangle(r, rad);
    {
        juce::Graphics::ScopedSaveState ss(g);
        juce::Path clip;
        clip.addRoundedRectangle(r, rad);
        g.reduceClipRegion(clip);
        g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.72f), 0.0f, r.getY(),
                                               juce::Colours::transparentBlack, 0.0f, r.getY() + 8.0f, false));
        g.fillRect(r.withHeight(8.0f));
    }
    g.setColour(juce::Colours::white.withAlpha(0.11f));
    g.drawRoundedRectangle(r.reduced(0.5f), rad, 1.0f);
}

// Studio V5 audition waveform display (beat gridlines, zero line, soft peak polygon, bright RMS core, bone playhead).
inline void paintStudioWaveform(juce::Graphics& g,
                                juce::Rectangle<float> area,
                                const std::vector<float>& waveLo,
                                const std::vector<float>& waveHi,
                                const std::vector<float>& waveRms,
                                float playheadNorm,
                                bool isPlaying) {
    if (area.getWidth() < 20.0f || area.getHeight() < 20.0f) return;

    const float cy = area.getCentreY();
    const float halfH = area.getHeight() * 0.43f;

    // Subtle vertical beat gridlines (4 divisions) + horizontal center line
    g.setColour(juce::Colours::white.withAlpha(0.035f));
    for (int i = 1; i < 4; ++i) {
        const float gx = area.getX() + area.getWidth() * (static_cast<float>(i) / 4.0f);
        g.drawVerticalLine(juce::roundToInt(gx), area.getY() + 4.0f, area.getBottom() - 4.0f);
    }
    g.setColour(juce::Colours::white.withAlpha(0.06f));
    g.drawHorizontalLine(juce::roundToInt(cy), area.getX(), area.getRight());

    const int n = static_cast<int>(waveHi.size());
    if (n < 2 || waveLo.size() != waveHi.size()) return;

    juce::Path peakPoly;
    juce::Path rmsPoly;
    juce::Path topEdge;
    juce::Path botEdge;

    for (int i = 0; i < n; ++i) {
        const float frac = static_cast<float>(i) / static_cast<float>(n - 1);
        const float x = area.getX() + frac * area.getWidth();
        const float hi = juce::jlimit(0.0f, 1.0f, std::abs(waveHi[static_cast<std::size_t>(i)]));
        const float yTop = cy - hi * halfH;
        if (i == 0) {
            peakPoly.startNewSubPath(x, yTop);
            topEdge.startNewSubPath(x, yTop);
        } else {
            peakPoly.lineTo(x, yTop);
            topEdge.lineTo(x, yTop);
        }
    }
    for (int i = n - 1; i >= 0; --i) {
        const float frac = static_cast<float>(i) / static_cast<float>(n - 1);
        const float x = area.getX() + frac * area.getWidth();
        const float lo = juce::jlimit(0.0f, 1.0f, std::abs(waveLo[static_cast<std::size_t>(i)]));
        const float yBot = cy + lo * halfH;
        peakPoly.lineTo(x, yBot);
        if (i == n - 1) botEdge.startNewSubPath(x, yBot);
        else botEdge.lineTo(x, yBot);
    }
    peakPoly.closeSubPath();

    // Soft outer waveform fill
    g.setGradientFill(juce::ColourGradient(Cua::purple.withAlpha(0.30f), 0.0f, area.getY(),
                                           Cua::purpleLo.withAlpha(0.18f), 0.0f, area.getBottom(), false));
    g.fillPath(peakPoly);

    // Dense inner RMS core polygon
    if (waveRms.size() == waveHi.size()) {
        for (int i = 0; i < n; ++i) {
            const float frac = static_cast<float>(i) / static_cast<float>(n - 1);
            const float x = area.getX() + frac * area.getWidth();
            const float r = juce::jlimit(0.0f, 1.0f, waveRms[static_cast<std::size_t>(i)]);
            if (i == 0) rmsPoly.startNewSubPath(x, cy - r * halfH);
            else rmsPoly.lineTo(x, cy - r * halfH);
        }
        for (int i = n - 1; i >= 0; --i) {
            const float frac = static_cast<float>(i) / static_cast<float>(n - 1);
            const float x = area.getX() + frac * area.getWidth();
            const float r = juce::jlimit(0.0f, 1.0f, waveRms[static_cast<std::size_t>(i)]);
            rmsPoly.lineTo(x, cy + r * halfH);
        }
        rmsPoly.closeSubPath();
        g.setColour(Cua::purple.withAlpha(0.56f));
        g.fillPath(rmsPoly);
    }

    // Crisp bright optical traces along peak envelopes
    g.setColour(Cua::purpleHi.withAlpha(0.76f));
    g.strokePath(topEdge, juce::PathStrokeType(1.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(Cua::purple.withAlpha(0.45f));
    g.strokePath(botEdge, juce::PathStrokeType(0.9f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Playhead cursor
    if (isPlaying || playheadNorm > 0.001f) {
        const float px = area.getX() + juce::jlimit(0.0f, 1.0f, playheadNorm) * area.getWidth();
        g.setColour(Cua::purple.withAlpha(0.24f));
        g.fillRect(px - 2.5f, area.getY() + 2.0f, 5.0f, area.getHeight() - 4.0f);
        g.setColour(Cua::ink);
        g.fillRect(px - 0.75f, area.getY() + 2.0f, 1.5f, area.getHeight() - 4.0f);
    }
}

// Studio V5 LookAndFeel for VAULTZ: inherits all V5 controls from ChainedUpLookAndFeel,
// adding recessed search slot / TextEditor styling and thin scrollbars.
class VaultzLookAndFeel : public ChainedUpLookAndFeel {
public:
    VaultzLookAndFeel() = default;

    void fillTextEditorBackground(juce::Graphics& g, int width, int height, juce::TextEditor& te) override {
        const auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height));
        Cua::studio::paintInset(g, r, 4.0f);
        if (te.hasKeyboardFocus(true)) {
            g.setColour(Cua::purple.withAlpha(0.75f));
            g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
        }
        if (te.getProperties().contains("search")) {
            // 13x13 stroked magnifying glass at x=13, vertically centred
            const float cx = 13.0f + 5.2f;
            const float cy = static_cast<float>(height) * 0.5f - 0.8f;
            const float rad = 4.2f;
            g.setColour(Cua::faint);
            g.drawEllipse(cx - rad, cy - rad, rad * 2.0f, rad * 2.0f, 1.3f);
            g.drawLine(cx + rad * 0.72f, cy + rad * 0.72f, cx + rad + 3.0f, cy + rad + 3.0f, 1.4f);
        }
    }

    void drawTextEditorOutline(juce::Graphics&, int, int, juce::TextEditor&) override {}

    void drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height,
                       bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                       bool isMouseOver, bool isMouseDown) override {
        if (thumbSize <= 0) return;
        const juce::Rectangle<float> thumb = isScrollbarVertical
            ? juce::Rectangle<float>(static_cast<float>(x) + 2.0f, static_cast<float>(thumbStartPosition),
                                     static_cast<float>(width) - 4.0f, static_cast<float>(thumbSize))
            : juce::Rectangle<float>(static_cast<float>(thumbStartPosition), static_cast<float>(y) + 2.0f,
                                     static_cast<float>(thumbSize), static_cast<float>(height) - 4.0f);
        g.setColour((isMouseOver || isMouseDown) ? Cua::purple.withAlpha(0.65f) : Cua::edge);
        g.fillRoundedRectangle(thumb, 3.0f);
    }
};

} // namespace vaultz::ui
