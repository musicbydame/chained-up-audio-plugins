#include "LookAndFeel.h"

using namespace juce;

QuellLookAndFeel::QuellLookAndFeel() {
    setColour(ResizableWindow::backgroundColourId, Palette::face);
    setColour(Label::textColourId, Palette::ink);
    setColour(Slider::textBoxTextColourId, Palette::ink);
    setColour(Slider::rotarySliderFillColourId, Palette::blue);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(Slider::textBoxHighlightColourId, Palette::blue.withAlpha(0.4f));
    setColour(TextEditor::backgroundColourId, Palette::raised);
    setColour(TextEditor::textColourId, Palette::ink);
    setColour(TextEditor::highlightColourId, Palette::blue.withAlpha(0.4f));
    setColour(TextEditor::outlineColourId, Palette::line);
    setColour(TextEditor::focusedOutlineColourId, Palette::blue);
    setColour(CaretComponent::caretColourId, Palette::ink);
    setColour(ComboBox::backgroundColourId, Palette::panel);
    setColour(ComboBox::textColourId, Palette::ink);
    setColour(ComboBox::outlineColourId, Palette::line);
    setColour(ComboBox::arrowColourId, Palette::dim);
    setColour(PopupMenu::backgroundColourId, Palette::raised);
    setColour(PopupMenu::textColourId, Palette::ink);
    setColour(PopupMenu::highlightedBackgroundColourId, Palette::blue);
    setColour(PopupMenu::highlightedTextColourId, Colours::white);
    setColour(TextButton::buttonColourId, Palette::panel);
    setColour(TextButton::buttonOnColourId, Palette::blue);
    setColour(TextButton::textColourOffId, Palette::dim);
    setColour(TextButton::textColourOnId, Colours::white);
    setColour(TooltipWindow::backgroundColourId, Palette::raised);
    setColour(TooltipWindow::textColourId, Palette::ink);
    setColour(TooltipWindow::outlineColourId, Palette::line);
}

Font QuellLookAndFeel::font(float height, bool bold) {
    return Font(FontOptions(height, bold ? Font::bold : Font::plain));
}

void QuellLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    const auto bounds = Rectangle<int>(x, y, w, h).toFloat().reduced(4.0f);
    const float r = jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
    const auto c = bounds.getCentre();
    const float stroke = jmax(3.0f, r * 0.16f);
    const float arcR = r - stroke * 0.5f;
    const float angle = start + pos * (end - start);
    const auto accent = s.findColour(Slider::rotarySliderFillColourId);

    Path track;
    track.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour(Palette::line.brighter(0.05f));
    g.strokePath(track, PathStrokeType(stroke, PathStrokeType::curved, PathStrokeType::rounded));

    // bipolar parameters draw from the centre
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength(0.0) * (end - start) : start;
    if (std::abs(angle - from) > 0.001f && s.isEnabled()) {
        Path val;
        val.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, jmin(from, angle), jmax(from, angle), true);
        g.setColour(accent);
        g.strokePath(val, PathStrokeType(stroke, PathStrokeType::curved, PathStrokeType::rounded));
    }

    const float knobR = arcR - stroke * 1.1f;
    g.setColour(Palette::raised);
    g.fillEllipse(c.x - knobR, c.y - knobR, knobR * 2, knobR * 2);
    const Point<float> p1 = c.getPointOnCircumference(knobR * 0.35f, angle), p2 = c.getPointOnCircumference(knobR * 0.9f, angle);
    g.setColour(s.isEnabled() ? Palette::ink : Palette::dim);
    g.drawLine({ p1, p2 }, 2.0f);
}

void QuellLookAndFeel::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool highlighted, bool down) {
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool on = b.getToggleState();
    auto accent = b.findColour(TextButton::buttonOnColourId);
    Colour fill = on ? accent : Palette::panel;
    if (highlighted && !on) fill = fill.brighter(0.08f);
    if (down) fill = fill.brighter(0.15f);
    g.setColour(fill);
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(on ? accent : Palette::line);
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
}

Font QuellLookAndFeel::getTextButtonFont(TextButton&, int h) { return font(jmin(12.0f, (float) h * 0.5f), true); }

void QuellLookAndFeel::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) {
    const auto r = Rectangle<int>(0, 0, w, h).toFloat().reduced(0.5f);
    g.setColour(box.findColour(ComboBox::backgroundColourId));
    g.fillRoundedRectangle(r, 5.0f);
    g.setColour(box.hasKeyboardFocus(false) ? Palette::blue : Palette::line);
    g.drawRoundedRectangle(r, 5.0f, 1.0f);
    Path arrow;
    const float ax = (float) w - 14.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath(ax - 4, ay - 2);
    arrow.lineTo(ax, ay + 2);
    arrow.lineTo(ax + 4, ay - 2);
    g.setColour(Palette::dim);
    g.strokePath(arrow, PathStrokeType(1.5f));
}

Font QuellLookAndFeel::getComboBoxFont(ComboBox&) { return font(12.5f); }
Font QuellLookAndFeel::getLabelFont(Label& l) { return l.getFont(); }

Label* QuellLookAndFeel::createSliderTextBox(Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setFont(font(12.0f, true));
    l->setColour(Label::textColourId, Palette::ink);
    l->setColour(Label::outlineColourId, Colours::transparentBlack);
    l->setColour(Label::backgroundColourId, Colours::transparentBlack);
    l->setJustificationType(Justification::centred);
    return l;
}
