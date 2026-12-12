#pragma once
// Studio V6 drawing for VAULTZ's JUCE widgets (buttons with changing labels, menus, text fields,
// scrollbars) and its audition waveform. Values come from ChainedUpV6.h / umbra.html.

#include "ChainedUpV6.h"

#include <juce_gui_basics/juce_gui_basics.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace vaultz::ui {

namespace v6 = cua::v6;

inline const juce::Identifier kDotButton { "dot" };   // TextButton with the HTML's status dot (.tgl)
inline const juce::Identifier kSearchField { "search" };

class ActionButton : public juce::TextButton {
public:
    using juce::TextButton::TextButton;
    v6::HoverFade hover { *this };
};

// .btn / .preset / .seg surfaces on plain JUCE widgets. A lit button is one whose toggle state is on.
class VaultzLookAndFeel : public juce::LookAndFeel_V4 {
public:
    VaultzLookAndFeel() {
        using namespace juce;
        setColour(TextEditor::textColourId, v6::col::ink1);
        setColour(TextEditor::highlightColourId, v6::col::cryoA(0.35f));
        setColour(TextEditor::highlightedTextColourId, v6::col::ink1);
        setColour(CaretComponent::caretColourId, v6::col::cryo);
        setColour(ComboBox::textColourId, v6::col::ink1);
        setColour(PopupMenu::backgroundColourId, Colour(0xff11141a));
        setColour(PopupMenu::textColourId, v6::col::ink1);
        setColour(PopupMenu::highlightedBackgroundColourId, v6::col::cryoA(0.16f));
        setColour(PopupMenu::highlightedTextColourId, v6::col::cryoHi);
    }

    static juce::Font buttonFont() { return v6::sans(11, 500, 0.06f); }
    static int buttonWidth(const juce::String& label) { return juce::roundToInt(v6::textWidth(buttonFont(), label.toUpperCase()) + 24); }

    static float hoverAmount(juce::Button& b, bool over) {
        if (auto* action = dynamic_cast<ActionButton*>(&b)) {
            action->hover.highlight(over && b.isEnabled() ? 0 : -1);
            return action->hover.amount();
        }
        return over && b.isEnabled() ? 1.0f : 0.0f;
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool) override {
        if (!b.isEnabled()) g.beginTransparencyLayer(0.4f);
        v6::btnFrame(g, b.getLocalBounds().toFloat(), b.getToggleState(), hoverAmount(b, over));
        if (!b.isEnabled()) g.endTransparencyLayer();
    }

    void drawButtonText(juce::Graphics& g, juce::TextButton& b, bool over, bool) override {
        const bool on = b.getToggleState(), hasDot = b.getProperties().contains(kDotButton);
        const auto label = b.getButtonText().toUpperCase();
        auto r = b.getLocalBounds().toFloat();
        if (hasDot) { // dot, 6 px gap, label: centred together
            const float x = r.getCentreX() - (12.0f + v6::textWidth(buttonFont(), label)) * 0.5f;
            v6::dot(g, { x + 3.0f, r.getCentreY() }, on && b.isEnabled());
            r.translate(6.0f, 0);
        }
        const auto ink = on ? v6::col::cryoHi : v6::col::ink2.interpolatedWith(v6::col::ink1, hoverAmount(b, over));
        v6::text(g, label, r, buttonFont(), ink.withMultipliedAlpha(b.isEnabled() ? 1.0f : 0.4f));
    }

    // ---- menus
    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override {
        const juce::Rectangle<float> r(0, 0, (float) w, (float) h);
        const bool over = box.isEnabled() && box.isMouseOver(true);
        float a = over ? 1.0f : 0.0f;
        if (auto* menu = dynamic_cast<v6::MenuBox*>(&box)) {
            menu->hover.highlight(over ? 0 : -1);
            a = menu->hover.amount();
        }
        field(g, r, v6::col::white(0.10f + 0.08f * a));
        juce::Path chevron;
        const float cx = r.getRight() - 12.0f, cy = r.getCentreY();
        chevron.startNewSubPath(cx - 3.5f, cy - 1.75f);
        chevron.lineTo(cx, cy + 1.75f);
        chevron.lineTo(cx + 3.5f, cy - 1.75f);
        g.setColour(v6::col::ink3.interpolatedWith(v6::col::ink1, a));
        g.strokePath(chevron, juce::PathStrokeType(1.25f));
    }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return v6::sans(12); }
    void positionComboBoxText(juce::ComboBox& box, juce::Label& l) override {
        l.setBounds(4, 1, box.getWidth() - 24, box.getHeight() - 2);
        l.setFont(getComboBoxFont(box));
        l.setMinimumHorizontalScale(1.0f);
    }
    juce::Font getPopupMenuFont() override { return v6::sans(12); }

    // ---- text fields
    void fillTextEditorBackground(juce::Graphics& g, int w, int h, juce::TextEditor& te) override {
        const juce::Rectangle<float> r(0, 0, (float) w, (float) h);
        field(g, r, te.hasKeyboardFocus(true) ? v6::col::cryoA(0.45f) : v6::col::white(0.10f));
        if (te.getProperties().contains(kSearchField)) {
            const float cx = 16.0f, cy = r.getCentreY() - 1.0f;
            g.setColour(v6::col::ink3);
            g.drawEllipse(cx - 4, cy - 4, 8, 8, 1.25f);
            g.drawLine(cx + 3, cy + 3, cx + 6.5f, cy + 6.5f, 1.25f);
        }
    }
    void drawTextEditorOutline(juce::Graphics&, int, int, juce::TextEditor&) override {}

    void drawScrollbar(juce::Graphics& g, juce::ScrollBar&, int x, int y, int w, int h, bool vertical, int start, int size,
                       bool over, bool down) override {
        if (size <= 0) return;
        const auto thumb = (vertical ? juce::Rectangle<int>(x, start, w, size) : juce::Rectangle<int>(start, y, size, h)).toFloat().reduced(2.0f);
        g.setColour(over || down ? v6::col::cryoA(0.55f) : v6::col::white(0.16f));
        g.fillRoundedRectangle(thumb, 2.0f);
    }

private:
    static void field(juce::Graphics& g, juce::Rectangle<float> r, juce::Colour edge) { // .preset
        g.setColour(juce::Colour(0xff07080b));
        g.fillRoundedRectangle(r, 5.0f);
        g.setColour(edge);
        g.drawRoundedRectangle(r.reduced(0.5f), 4.5f, 1.0f);
    }
};

// The audition waveform: peak body, RMS core and peak outline. lit = the part already played.
inline void paintWaveform(juce::Graphics& g, juce::Rectangle<float> area, const std::vector<float>& lo, const std::vector<float>& hi,
                          const std::vector<float>& rms, bool lit) {
    const int n = (int) hi.size();
    if (n < 2 || lo.size() != hi.size()) return;
    const float cy = area.getCentreY(), half = area.getHeight() * 0.46f;
    const auto xOf = [&](int i) { return area.getX() + area.getWidth() * (float) i / (float) (n - 1); };
    const auto level = [](float v) { return juce::jlimit(0.0f, 1.0f, std::abs(v)); };
    const auto line = [&](juce::Path& p, const std::vector<float>& v, float sign, bool startNew, bool reversed) {
        for (int k = 0; k < n; ++k) {
            const int i = reversed ? n - 1 - k : k;
            const juce::Point<float> pt(xOf(i), cy + sign * level(v[(size_t) i]) * half);
            if (k == 0 && startNew) p.startNewSubPath(pt); else p.lineTo(pt);
        }
    };
    const auto body = [&](const std::vector<float>& up, const std::vector<float>& down) {
        juce::Path p;
        line(p, up, -1.0f, true, false);
        line(p, down, 1.0f, false, true);
        p.closeSubPath();
        return p;
    };
    const auto grey = [](float a) { return v6::col::rgba(150, 165, 190, a); };
    g.setColour(lit ? v6::col::cryoA(0.24f) : grey(0.14f));
    g.fillPath(body(hi, lo));
    if (rms.size() == hi.size()) {
        g.setColour(lit ? v6::col::cryoA(0.60f) : grey(0.20f));
        g.fillPath(body(rms, rms));
    }
    juce::Path top, bottom;
    line(top, hi, -1.0f, true, false);
    line(bottom, lo, 1.0f, true, false);
    if (lit) {
        for (auto* p : { &top, &bottom }) {
            g.setColour(v6::col::cryoA(0.14f));
            g.strokePath(*p, juce::PathStrokeType(5.5f, juce::PathStrokeType::curved));
            g.setColour(v6::col::cryoHi);
            g.strokePath(*p, juce::PathStrokeType(1.25f, juce::PathStrokeType::curved));
        }
    } else {
        g.setColour(juce::Colour(0xff9aa6ba).withAlpha(0.45f));
        g.strokePath(top, juce::PathStrokeType(1.05f, juce::PathStrokeType::curved));
        g.strokePath(bottom, juce::PathStrokeType(1.05f, juce::PathStrokeType::curved));
    }
}

} // namespace vaultz::ui
