#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

#include <cmath>
#include <memory>

// Small filter-shape icons (the response each EQ type draws): bell, low / high shelf, low / high
// cut and notch (order matches umbra::BandType and UMBRA's "type" parameter), plus tilt (STARBURZT).
namespace cua::eq {

enum Shape { Bell = 0, LowShelf, HighShelf, LowCut, HighCut, Notch, Tilt, NumShapes };

// The response for u = 0..1 across the icon, in -1..1 (0 = unity, up = boost).
inline float response(int type, float u) {
    auto smooth = [](float a, float b, float x) { const float t = juce::jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3.0f - 2.0f * t); };
    switch (type) {
        case Bell: return 0.95f * std::exp(-std::pow((u - 0.5f) / 0.17f, 2.0f));
        case LowShelf: return 0.75f * (1.0f - smooth(0.28f, 0.72f, u));
        case HighShelf: return 0.75f * smooth(0.28f, 0.72f, u);
        case LowCut: return -std::pow(1.0f - smooth(0.06f, 0.5f, u), 1.6f);
        case HighCut: return -std::pow(smooth(0.5f, 0.94f, u), 1.6f);
        case Notch: return -1.0f * std::exp(-std::pow((u - 0.5f) / 0.07f, 2.0f));
        case Tilt: return 0.7f * (2.0f * smooth(0.12f, 0.88f, u) - 1.0f);
        default: return 0.0f;
    }
}

// The shape as a path filling r (unity sits in the middle, or near the top for the cuts).
inline juce::Path shapePath(int type, juce::Rectangle<float> r) {
    const bool cut = type == LowCut || type == HighCut || type == Notch;
    const float zero = cut ? r.getY() + r.getHeight() * 0.22f : r.getCentreY();
    const float span = cut ? r.getHeight() * 0.72f : r.getHeight() * 0.48f;
    juce::Path p;
    constexpr int n = 32;
    for (int i = 0; i <= n; ++i) {
        const float u = (float) i / (float) n;
        const juce::Point<float> pt { r.getX() + u * r.getWidth(), zero - response(type, u) * span };
        if (i == 0) p.startNewSubPath(pt);
        else p.lineTo(pt);
    }
    return p;
}

inline void drawShape(juce::Graphics& g, int type, juce::Rectangle<float> r, juce::Colour c, float thickness = 1.5f) {
    g.setColour(c);
    g.strokePath(shapePath(type, r), juce::PathStrokeType(thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

// A menu icon (the menu draws it beside the item's name).
inline std::unique_ptr<juce::Drawable> makeIcon(int type, juce::Colour c) {
    auto d = std::make_unique<juce::DrawablePath>();
    d->setPath(shapePath(type, { 1.0f, 3.0f, 22.0f, 14.0f }));
    d->setFill(juce::FillType());
    d->setStrokeFill(c);
    d->setStrokeType(juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    return d;
}

// Puts the shapes on a type box's items (items in Shape order) and marks the box so the theme
// draws the selected shape on its face.
inline void addIcons(juce::ComboBox& box, juce::Colour c) {
    box.getProperties().set("eqIcons", true);
    juce::PopupMenu::MenuItemIterator it(*box.getRootMenu());
    int i = 0;
    while (it.next() && i < NumShapes) it.getItem().image = makeIcon(i++, c);
}

} // namespace cua::eq
