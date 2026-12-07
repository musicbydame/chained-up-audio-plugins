#pragma once

#include "ChainedUpTheme.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace vaultz::ui {

// 2027 Refresh Liquid Glass tokens matching docs/mockups/refresh/styles.css & visuals.js,
// dynamically tracking Cua::finish() (Chrome / Frost / Lime / Sunset).
struct RefreshPalette {
    juce::Colour voidBg;
    juce::Colour panel;
    juce::Colour panelHi;
    juce::Colour panel2;
    juce::Colour side;
    juce::Colour well;
    juce::Colour wellGlass;
    juce::Colour edge;
    juce::Colour edgeHi;
    juce::Colour edgeAccent;
    juce::Colour bone;
    juce::Colour steel;
    juce::Colour dim;
    juce::Colour acc;
    juce::Colour accHi;
    juce::Colour accLo;
    juce::Colour accInk;
    juce::Colour accGlow;
    juce::Colour alt;
    juce::Colour ref;
    juce::Colour ok;
    juce::Colour warn;
    juce::Colour knobHi;
    juce::Colour knobMid;
    juce::Colour knobLo;
    juce::Colour knobCap;
};

inline RefreshPalette palette() {
    switch (Cua::finish()) {
        case Cua::Finish::Frost:
            return {
                juce::Colour(0xff04080e), juce::Colour(0xff09121d), juce::Colour(0xff122234), juce::Colour(0xff0c1826),
                juce::Colour(0xff060d16), juce::Colour(0xff03070c), juce::Colour(0xff050c15),
                juce::Colour(0x17a4daff), juce::Colour(0x30a4daff), juce::Colour(0x61a4daff),
                juce::Colour(0xffeaf4ff), juce::Colour(0xff94b1cc), juce::Colour(0xff57738b),
                juce::Colour(0xffa4daff), juce::Colour(0xffd4eeff), juce::Colour(0xff1e6aa5), juce::Colour(0xff04080e),
                juce::Colour(0x3da4daff), juce::Colour(0xffff8ec4), juce::Colour(0xffffd28e),
                juce::Colour(0xff34d399), juce::Colour(0xfff59e0b),
                juce::Colour(0xffffffff), juce::Colour(0xff8ec1e6), juce::Colour(0xff16283b), juce::Colour(0xff0b1623)
            };
        case Cua::Finish::Lime:
            return {
                juce::Colour(0xff050605), juce::Colour(0xff0c0e0a), juce::Colour(0xff161a12), juce::Colour(0xff10130d),
                juce::Colour(0xff080a07), juce::Colour(0xff050604), juce::Colour(0xff080a06),
                juce::Colour(0x16b6ff00), juce::Colour(0x2eb6ff00), juce::Colour(0x5cb6ff00),
                juce::Colour(0xffeff4e6), juce::Colour(0xff9ba48b), juce::Colour(0xff626b55),
                juce::Colour(0xffb6ff00), juce::Colour(0xffe6ffaa), juce::Colour(0xff4b7300), juce::Colour(0xff050605),
                juce::Colour(0x33b6ff00), juce::Colour(0xffff5cab), juce::Colour(0xff8f9dff),
                juce::Colour(0xff34d399), juce::Colour(0xfff59e0b),
                juce::Colour(0xfff7faef), juce::Colour(0xff9da68e), juce::Colour(0xff202618), juce::Colour(0xff0d100a)
            };
        case Cua::Finish::Sunset:
            return {
                juce::Colour(0xff0c0712), juce::Colour(0xff191122), juce::Colour(0xff21172c), juce::Colour(0xff150e1d),
                juce::Colour(0xff110b18), juce::Colour(0xff0a0610), juce::Colour(0xff0e0916),
                juce::Colour(0x19ffffff), juce::Colour(0x2effffff), juce::Colour(0x5cff6fb5),
                juce::Colour(0xfff2ecf5), juce::Colour(0xffac9fb7), juce::Colour(0xff74687e),
                juce::Colour(0xffff6fb5), juce::Colour(0xffffb0d8), juce::Colour(0xff7a5cff), juce::Colour(0xff22061a),
                juce::Colour(0x38ff6fb5), juce::Colour(0xffffa24d), juce::Colour(0xff9a86ff),
                juce::Colour(0xff34d399), juce::Colour(0xfff59e0b),
                juce::Colour(0xfffbf5fa), juce::Colour(0xffa99bb0), juce::Colour(0xff261b2e), juce::Colour(0xff150e1d)
            };
        case Cua::Finish::Chrome:
        default:
            return {
                juce::Colour(0xff070709), juce::Colour(0xff101014), juce::Colour(0xff1b1b22), juce::Colour(0xff141419),
                juce::Colour(0xff0b0b0e), juce::Colour(0xff050507), juce::Colour(0xff08080c),
                juce::Colour(0x12ffffff), juce::Colour(0x22ffffff), juce::Colour(0x57a288e3),
                juce::Colour(0xffeceae6), juce::Colour(0xffb6b5bd), juce::Colour(0xff74747c),
                juce::Colour(0xffa288e3), juce::Colour(0xffc4b3f0), juce::Colour(0xff5a189a), juce::Colour(0xff0a0a0a),
                juce::Colour(0x38a288e3), juce::Colour(0xfff062a8), juce::Colour(0xffe3c27a),
                juce::Colour(0xff34d399), juce::Colour(0xfff59e0b),
                juce::Colour(0xfff7f7fc), juce::Colour(0xff9b9ca8), juce::Colour(0xff22232b), juce::Colour(0xff141419)
            };
    }
}

inline void paintVaultzChassis(juce::Graphics& g, juce::Rectangle<int> bounds, int sideW) {
    const auto pal = palette();
    const auto r = bounds.toFloat();

    // Main brushed anodized surface
    g.setGradientFill(juce::ColourGradient(pal.panel2, 0.0f, r.getY(), pal.voidBg, 0.0f, r.getBottom(), false));
    g.fillRect(r);

    // Subtle top-center ambient accent glow in main area (matches .main-area::before)
    const float mainX = static_cast<float>(sideW);
    const float mainW = r.getWidth() - mainX;
    g.setGradientFill(juce::ColourGradient(
        pal.accGlow.withMultipliedAlpha(0.45f), mainX + mainW * 0.5f, 0.0f,
        juce::Colours::transparentBlack, mainX + mainW * 0.5f, 220.0f, true));
    g.fillRect(juce::Rectangle<float>(mainX, 0.0f, mainW, 240.0f));

    // Left sidebar
    const auto sb = r.withWidth(static_cast<float>(sideW));
    g.setGradientFill(juce::ColourGradient(pal.panel, 0.0f, 0.0f, pal.side, 0.0f, sb.getBottom(), false));
    g.fillRect(sb);

    // Subtle sidebar header divider & main column hairline separator
    g.setColour(pal.edge);
    g.fillRect(juce::Rectangle<float>(16.0f, 68.0f, static_cast<float>(sideW) - 32.0f, 1.0f));
    g.fillRect(juce::Rectangle<float>(static_cast<float>(sideW), 0.0f, 1.0f, r.getHeight()));

    // Top inner specular highlight
    g.setColour(juce::Colours::white.withAlpha(0.055f));
    g.fillRect(r.withHeight(1.0f));
}

inline void paintVaultzIcon(juce::Graphics& g, juce::Rectangle<float> tileBounds) {
    const auto pal = palette();
    g.setColour(juce::Colours::black.withAlpha(0.48f));
    g.fillRoundedRectangle(tileBounds.translated(0.0f, 2.0f), 8.0f);

    g.setGradientFill(juce::ColourGradient(pal.panelHi, tileBounds.getX(), tileBounds.getY(),
                                           pal.well, tileBounds.getX(), tileBounds.getBottom(), false));
    g.fillRoundedRectangle(tileBounds, 8.0f);
    g.setColour(pal.edgeHi);
    g.drawRoundedRectangle(tileBounds.reduced(0.5f), 8.0f, 1.0f);

    // Machined hexagonal vault frame + 4-point star
    const auto c = tileBounds.getCentre();
    const float hexR = tileBounds.getWidth() * 0.34f;
    juce::Path hex;
    for (int i = 0; i < 6; ++i) {
        const float a = juce::MathConstants<float>::pi / 6.0f + static_cast<float>(i) * juce::MathConstants<float>::pi / 3.0f;
        const float px = c.x + hexR * std::cos(a);
        const float py = c.y + hexR * std::sin(a);
        if (i == 0) hex.startNewSubPath(px, py);
        else hex.lineTo(px, py);
    }
    hex.closeSubPath();
    g.setColour(pal.acc.withAlpha(0.68f));
    g.strokePath(hex, juce::PathStrokeType(1.25f));

    const float arm = tileBounds.getWidth() * 0.31f;
    const float waist = tileBounds.getWidth() * 0.068f;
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
    g.setGradientFill(juce::ColourGradient(pal.bone, c.x - arm * 0.4f, c.y - arm * 0.4f,
                                           pal.acc, c.x + arm * 0.5f, c.y + arm * 0.5f, false));
    g.fillPath(star);
}

inline void paintVaultzBrand(juce::Graphics& g, int sideW) {
    const auto pal = palette();
    const juce::Rectangle<float> iconR(16.0f, 15.0f, 40.0f, 40.0f);
    paintVaultzIcon(g, iconR);

    const float tx = iconR.getRight() + 11.0f;
    const float tw = static_cast<float>(sideW) - 34.0f - tx;
    g.setColour(pal.bone);
    g.setFont(Cua::display(28.0f));
    g.drawText("VAULTZ", juce::Rectangle<float>(tx, 14.0f, tw, 26.0f), juce::Justification::centredLeft, false);

    g.setColour(pal.dim);
    g.setFont(ChainedUpLookAndFeel::font(10.5f));
    g.drawFittedText("sample library organizer", juce::Rectangle<float>(tx, 39.0f, tw, 15.0f).toNearestInt(),
                     juce::Justification::centredLeft, 1, 0.85f);
}

inline void paintVaultzMakerFooter(juce::Graphics& g, juce::Rectangle<float> area) {
    const auto pal = palette();
    g.setColour(pal.edge);
    g.fillRect(area.getX(), area.getY(), area.getWidth(), 1.0f);
    Cua::paintMakerMark(g, area.withTrimmedTop(6.0f));
}

inline void paintSectionTitle(juce::Graphics& g, const juce::String& title, juce::Rectangle<float> area, float fontSize = 16.5f) {
    const auto pal = palette();
    const float barH = 11.0f;
    const float barY = area.getCentreY() - barH * 0.5f;
    g.setColour(pal.accGlow);
    g.fillRoundedRectangle(area.getX() - 1.0f, barY - 1.0f, 4.5f, barH + 2.0f, 1.5f);
    g.setColour(pal.acc);
    g.fillRoundedRectangle(area.getX(), barY, 2.5f, barH, 1.0f);

    g.setColour(pal.bone);
    g.setFont(Cua::display(fontSize));
    g.drawText(title.toUpperCase(), area.withTrimmedLeft(9.0f), juce::Justification::centredLeft, false);
}

inline void paintGlassCard(juce::Graphics& g, juce::Rectangle<float> r, bool accentTick = true) {
    const auto pal = palette();
    constexpr float kRad = 9.0f;

    g.setColour(juce::Colours::black.withAlpha(0.38f));
    g.fillRoundedRectangle(r.translated(0.0f, 3.0f), kRad);

    juce::ColourGradient fill(juce::Colours::white.withAlpha(0.062f), r.getX(), r.getY(),
                              pal.voidBg.withAlpha(0.86f), r.getX(), r.getBottom(), false);
    fill.addColour(0.36, juce::Colours::white.withAlpha(0.015f));
    g.setGradientFill(fill);
    g.fillRoundedRectangle(r, kRad);

    g.setColour(juce::Colours::white.withAlpha(0.105f));
    g.drawRoundedRectangle(r.reduced(0.5f), kRad, 1.0f);

    // Top specular glass rim
    g.setColour(juce::Colours::white.withAlpha(0.14f));
    g.fillRect(r.getX() + 10.0f, r.getY() + 0.5f, juce::jmax(0.0f, r.getWidth() - 20.0f), 1.0f);

    if (accentTick) {
        g.setColour(pal.acc.withAlpha(0.88f));
        g.fillRoundedRectangle(r.getX() + 14.0f, r.getY(), 28.0f, 2.0f, 1.0f);
    }
}

inline void paintOpticalWell(juce::Graphics& g, juce::Rectangle<float> r, bool bottomGlow = true) {
    const auto pal = palette();
    constexpr float kRad = 7.0f;

    g.setGradientFill(juce::ColourGradient(juce::Colour(0xff040406), 0.0f, r.getY(), pal.wellGlass, 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle(r, kRad);

    if (bottomGlow) {
        g.setGradientFill(juce::ColourGradient(
            pal.accGlow.withMultipliedAlpha(0.55f), r.getCentreX(), r.getBottom(),
            juce::Colours::transparentBlack, r.getCentreX(), r.getBottom() - r.getHeight() * 0.55f, true));
        g.fillRoundedRectangle(r, kRad);
    }

    // Inner recessed shadow at top
    g.setGradientFill(juce::ColourGradient(juce::Colours::black.withAlpha(0.58f), 0.0f, r.getY(),
                                           juce::Colours::transparentBlack, 0.0f, r.getY() + 18.0f, false));
    g.fillRoundedRectangle(r.withHeight(juce::jmin(20.0f, r.getHeight())), kRad);

    g.setColour(pal.edgeHi);
    g.drawRoundedRectangle(r.reduced(0.5f), kRad, 1.0f);
}

inline void paintStatusPill(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour dot, const juce::String& text) {
    const auto pal = palette();
    constexpr float kRad = 7.0f;

    g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.068f), 0.0f, r.getY(),
                                           juce::Colour(0x9e0a0a0e), 0.0f, r.getBottom(), false));
    g.fillRoundedRectangle(r, kRad);
    g.setColour(juce::Colours::white.withAlpha(0.11f));
    g.drawRoundedRectangle(r.reduced(0.5f), kRad, 1.0f);

    const auto d = juce::Rectangle<float>(0.0f, 0.0f, 6.0f, 6.0f).withCentre({ r.getX() + 14.0f, r.getCentreY() });
    g.setColour(dot.withAlpha(0.36f));
    g.fillEllipse(d.expanded(3.0f));
    g.setColour(dot);
    g.fillEllipse(d);

    g.setColour(pal.steel);
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.drawFittedText(text, r.withTrimmedLeft(24.0f).withTrimmedRight(8.0f).toNearestInt(),
                     juce::Justification::centredLeft, 1, 0.85f);
}

inline void paintStudioWaveform(juce::Graphics& g,
                                juce::Rectangle<float> area,
                                const std::vector<float>& waveLo,
                                const std::vector<float>& waveHi,
                                const std::vector<float>& waveRms,
                                float playheadNorm,
                                bool isPlaying) {
    const auto pal = palette();
    if (area.getWidth() < 20.0f || area.getHeight() < 20.0f) return;

    const float cy = area.getCentreY();
    const float halfH = area.getHeight() * 0.44f;

    // Subtle horizontal grid + zero-crossing line
    g.setColour(pal.edge.withAlpha(0.45f));
    g.drawHorizontalLine(juce::roundToInt(cy - halfH * 0.5f), area.getX(), area.getRight());
    g.drawHorizontalLine(juce::roundToInt(cy + halfH * 0.5f), area.getX(), area.getRight());
    g.setColour(pal.edgeHi.withAlpha(0.6f));
    g.drawHorizontalLine(juce::roundToInt(cy), area.getX(), area.getRight());

    const int n = static_cast<int>(waveHi.size());
    if (n < 2 || waveLo.size() != waveHi.size()) return;

    // Continuous anti-aliased peak polygon + inner RMS core (no vertical bars / scanlines!)
    juce::Path peakPoly;
    juce::Path rmsPoly;
    juce::Path topEdge;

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
        peakPoly.lineTo(x, cy + lo * halfH);
    }
    peakPoly.closeSubPath();

    // Soft outer waveform fill
    g.setGradientFill(juce::ColourGradient(pal.acc.withAlpha(0.32f), 0.0f, area.getY(),
                                           pal.accLo.withAlpha(0.18f), 0.0f, area.getBottom(), false));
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
        g.setColour(pal.acc.withAlpha(0.56f));
        g.fillPath(rmsPoly);
    }

    // Crisp bright optical trace along top peak envelope
    g.setColour(pal.accHi.withAlpha(0.86f));
    g.strokePath(topEdge, juce::PathStrokeType(1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Playhead cursor
    if (isPlaying || playheadNorm > 0.001f) {
        const float px = area.getX() + juce::jlimit(0.0f, 1.0f, playheadNorm) * area.getWidth();
        g.setColour(pal.acc.withAlpha(0.26f));
        g.fillRect(px - 3.0f, area.getY(), 6.0f, area.getHeight());
        g.setColour(pal.bone);
        g.fillRect(px - 0.75f, area.getY(), 1.5f, area.getHeight());
    }
}

// LookAndFeel subclass applying the 2027 Refresh Liquid Glass styling on top of ChainedUpLookAndFeel
class VaultzLookAndFeel : public ChainedUpLookAndFeel {
public:
    VaultzLookAndFeel() { applyVaultzColours(); }

    void applyVaultzColours() {
        applyColours();
        const auto pal = palette();
        setColour(juce::ResizableWindow::backgroundColourId, pal.voidBg);
        setColour(juce::Label::textColourId, pal.bone);
        setColour(juce::TextEditor::backgroundColourId, pal.well);
        setColour(juce::TextEditor::textColourId, pal.bone);
        setColour(juce::TextEditor::outlineColourId, pal.edgeHi);
        setColour(juce::TextEditor::focusedOutlineColourId, pal.acc);
        setColour(juce::ComboBox::backgroundColourId, pal.well);
        setColour(juce::ComboBox::textColourId, pal.bone);
        setColour(juce::ComboBox::outlineColourId, pal.edge);
        setColour(juce::ComboBox::arrowColourId, pal.dim);
        setColour(juce::PopupMenu::backgroundColourId, pal.panelHi);
        setColour(juce::PopupMenu::textColourId, pal.bone);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, pal.acc.withAlpha(0.24f));
        setColour(juce::TextButton::buttonColourId, pal.panelHi);
        setColour(juce::TextButton::buttonOnColourId, pal.acc);
        setColour(juce::TextButton::textColourOffId, pal.steel);
        setColour(juce::TextButton::textColourOnId, pal.accInk);
        setColour(juce::ScrollBar::thumbColourId, pal.edgeHi);
        setColour(juce::TooltipWindow::backgroundColourId, pal.panelHi);
        setColour(juce::TooltipWindow::textColourId, pal.bone);
        setColour(juce::TooltipWindow::outlineColourId, pal.edgeHi);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool hi, bool down) override {
        const auto pal = palette();
        auto r = b.getLocalBounds().toFloat().reduced(0.5f);
        const bool on = b.getToggleState();
        const bool isSeg = b.getProperties().contains("seg");
        const bool subtle = b.getProperties().contains("subtleActive");

        if (!b.isEnabled()) g.beginTransparencyLayer(0.42f);

        if (isSeg) {
            constexpr float kSegR = 4.0f;
            if (on) {
                g.setColour(pal.acc);
                g.fillRoundedRectangle(r, kSegR);
                g.setColour(juce::Colours::white.withAlpha(0.32f));
                g.fillRect(r.getX() + 3.0f, r.getY() + 0.5f, juce::jmax(0.0f, r.getWidth() - 6.0f), 1.0f);
            } else if (hi) {
                g.setColour(juce::Colours::white.withAlpha(0.05f));
                g.fillRoundedRectangle(r, kSegR);
            }
        } else {
            constexpr float kBtnR = 7.0f;
            if (on && !subtle) {
                auto topC = down ? pal.acc : pal.accHi;
                auto botC = down ? pal.accLo : pal.acc;
                g.setGradientFill(juce::ColourGradient(topC, 0.0f, r.getY(), botC, 0.0f, r.getBottom(), false));
                g.fillRoundedRectangle(r, kBtnR);
                g.setColour(juce::Colours::white.withAlpha(0.38f));
                g.drawRoundedRectangle(r, kBtnR, 1.0f);
                g.fillRect(r.getX() + 6.0f, r.getY() + 0.5f, juce::jmax(0.0f, r.getWidth() - 12.0f), 1.0f);
            } else if (on && subtle) {
                g.setColour(pal.acc.withAlpha(0.16f));
                g.fillRoundedRectangle(r, kBtnR);
                g.setColour(pal.edgeAccent);
                g.drawRoundedRectangle(r, kBtnR, 1.0f);
            } else {
                const float topA = down ? 0.03f : (hi ? 0.11f : 0.075f);
                juce::ColourGradient grad(juce::Colours::white.withAlpha(topA), 0.0f, r.getY(),
                                          juce::Colour(0x2e000000), 0.0f, r.getBottom(), false);
                grad.addColour(0.48, juce::Colours::white.withAlpha(0.02f));
                g.setGradientFill(grad);
                g.fillRoundedRectangle(r, kBtnR);
                g.setColour(hi ? juce::Colours::white.withAlpha(0.22f) : juce::Colours::white.withAlpha(0.105f));
                g.drawRoundedRectangle(r, kBtnR, 1.0f);
                g.setColour(juce::Colours::white.withAlpha(0.14f));
                g.fillRect(r.getX() + 6.0f, r.getY() + 0.5f, juce::jmax(0.0f, r.getWidth() - 12.0f), 1.0f);
            }
        }

        if (!b.isEnabled()) g.endTransparencyLayer();
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool hi, bool) override {
        const auto pal = palette();
        const bool on = b.getToggleState();
        const bool isSeg = b.getProperties().contains("seg");
        const bool subtle = b.getProperties().contains("subtleActive");
        const bool caps = !b.getProperties().contains("noCaps");

        g.setFont(Cua::mono(isSeg ? 10.5f : 11.0f).withExtraKerningFactor(caps ? 0.08f : 0.02f));
        juce::Colour txt = (on && !subtle) ? pal.accInk
                         : (on && subtle) ? pal.accHi
                         : !b.isEnabled() ? pal.dim
                         : hi ? pal.bone
                         : isSeg ? pal.dim
                         : pal.steel;
        g.setColour(txt);
        const auto text = caps ? b.getButtonText().toUpperCase() : b.getButtonText();
        g.drawFittedText(text, b.getLocalBounds().reduced(4, 0), juce::Justification::centred, 1, 0.85f);
    }

    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override {
        const auto pal = palette();
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(w), static_cast<float>(h)).reduced(0.5f);
        if (!box.isEnabled()) g.beginTransparencyLayer(0.42f);
        g.setColour(pal.well);
        g.fillRoundedRectangle(r, 5.0f);
        g.setColour(box.isMouseOver(true) ? pal.edgeHi : pal.edge);
        g.drawRoundedRectangle(r, 5.0f, 1.0f);

        const float ax = static_cast<float>(w) - 13.0f, ay = static_cast<float>(h) * 0.5f;
        juce::Path arrow;
        arrow.addTriangle(ax - 3.8f, ay - 2.0f, ax + 3.8f, ay - 2.0f, ax, ay + 2.8f);
        g.setColour(pal.dim);
        g.fillPath(arrow);
        if (!box.isEnabled()) g.endTransparencyLayer();
    }

    void drawLinearSlider(juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                          juce::Slider::SliderStyle style, juce::Slider& s) override {
        if (style != juce::Slider::LinearBar) {
            ChainedUpLookAndFeel::drawLinearSlider(g, x, y, w, h, pos, minPos, maxPos, style, s);
            return;
        }
        const auto pal = palette();
        auto r = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y), static_cast<float>(w), static_cast<float>(h)).reduced(0.5f);
        g.setColour(pal.well);
        g.fillRoundedRectangle(r, 5.0f);

        const float frac = static_cast<float>(s.valueToProportionOfLength(s.getValue()));
        const auto fill = r.withWidth(r.getWidth() * frac);
        if (fill.getWidth() > 1.0f) {
            g.setGradientFill(juce::ColourGradient(pal.accLo.withAlpha(0.42f), fill.getX(), 0.0f,
                                                   pal.acc.withAlpha(0.38f), fill.getRight(), 0.0f, false));
            g.fillRoundedRectangle(fill, 5.0f);
        }
        g.setColour(s.isMouseOverOrDragging() ? pal.edgeHi : pal.edge);
        g.drawRoundedRectangle(r, 5.0f, 1.0f);
    }

    void drawLabel(juce::Graphics& g, juce::Label& l) override {
        const auto pal = palette();
        if (auto* s = dynamic_cast<juce::Slider*>(l.getParentComponent()); s != nullptr) {
            const bool isEnabled = s->isEnabled();
            const float a = isEnabled ? 1.0f : 0.62f;
            if (s->isRotary()) {
                const auto r = l.getLocalBounds().toFloat().reduced(0.5f);
                g.setColour(pal.well.withAlpha(0.85f));
                g.fillRoundedRectangle(r, 4.0f);
                g.setColour(pal.edge.withMultipliedAlpha(a));
                g.drawRoundedRectangle(r, 4.0f, 1.0f);
            }
            if (!l.isBeingEdited()) {
                g.setColour(pal.bone.withMultipliedAlpha(a));
                g.setFont(Cua::mono(11.5f));
                g.drawFittedText(l.getText(), l.getLocalBounds().reduced(3, 0), juce::Justification::centred, 1, 0.8f);
            }
            return;
        }
        if (Cua::isMonoFace(l.getFont()) && l.getFont().getHeight() < 12.0f && !l.isBeingEdited()) {
            g.setColour(pal.dim.withMultipliedAlpha(l.isEnabled() ? 1.0f : 0.72f));
            g.setFont(l.getFont());
            g.drawFittedText(l.getText().toUpperCase(), l.getBorderSize().subtractedFrom(l.getLocalBounds()),
                             l.getJustificationType(), 1, 0.85f);
            return;
        }
        ChainedUpLookAndFeel::drawLabel(g, l);
    }

    void fillTextEditorBackground(juce::Graphics& g, int width, int height, juce::TextEditor& te) override {
        const auto pal = palette();
        auto r = juce::Rectangle<float>(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height)).reduced(0.5f);
        g.setGradientFill(juce::ColourGradient(juce::Colours::white.withAlpha(0.055f), 0.0f, 0.0f,
                                               juce::Colour(0xa6050508), 0.0f, static_cast<float>(height), false));
        g.fillRoundedRectangle(r, 7.0f);
        g.setColour(te.hasKeyboardFocus(true) ? pal.acc : juce::Colours::white.withAlpha(0.11f));
        g.drawRoundedRectangle(r, 7.0f, 1.0f);
    }

    void drawTextEditorOutline(juce::Graphics&, int, int, juce::TextEditor&) override {}

    void drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int width, int height,
                       bool isScrollbarVertical, int thumbStartPosition, int thumbSize,
                       bool isMouseOver, bool isMouseDown) override {
        const auto pal = palette();
        if (thumbSize <= 0) return;
        juce::Rectangle<float> thumb = isScrollbarVertical
            ? juce::Rectangle<float>(static_cast<float>(x) + 2.0f, static_cast<float>(thumbStartPosition),
                                     static_cast<float>(width) - 4.0f, static_cast<float>(thumbSize))
            : juce::Rectangle<float>(static_cast<float>(thumbStartPosition), static_cast<float>(y) + 2.0f,
                                     static_cast<float>(thumbSize), static_cast<float>(height) - 4.0f);
        g.setColour((isMouseOver || isMouseDown) ? pal.acc.withAlpha(0.65f) : pal.edgeHi);
        g.fillRoundedRectangle(thumb, 3.0f);
    }
};

} // namespace vaultz::ui
