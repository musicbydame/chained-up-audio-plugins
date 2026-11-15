#include "LookAndFeel.h"

using namespace juce;

namespace {
constexpr int kValuePillH = 20;
} // namespace

UmbraLookAndFeel::UmbraLookAndFeel() {
    setColour(ResizableWindow::backgroundColourId, Palette::face);
    setColour(Label::textColourId, Palette::ink);
    setColour(Slider::textBoxTextColourId, Palette::ink);
    setColour(Slider::rotarySliderFillColourId, Palette::blue);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(Slider::textBoxHighlightColourId, Palette::blue.withAlpha(0.25f));
    setColour(TextEditor::backgroundColourId, Palette::panel);
    setColour(TextEditor::textColourId, Palette::ink);
    setColour(TextEditor::highlightColourId, Palette::blue.withAlpha(0.25f));
    setColour(TextEditor::outlineColourId, Palette::line);
    setColour(TextEditor::focusedOutlineColourId, Palette::blue);
    setColour(CaretComponent::caretColourId, Palette::ink);
    setColour(ComboBox::backgroundColourId, Palette::raised);
    setColour(ComboBox::textColourId, Palette::ink);
    setColour(ComboBox::outlineColourId, Palette::line);
    setColour(ComboBox::arrowColourId, Palette::dim);
    setColour(PopupMenu::backgroundColourId, Palette::panel);
    setColour(PopupMenu::textColourId, Palette::ink);
    setColour(PopupMenu::highlightedBackgroundColourId, Palette::blue.withAlpha(0.12f));
    setColour(PopupMenu::highlightedTextColourId, Palette::ink);
    setColour(TextButton::buttonColourId, Palette::panel);
    setColour(TextButton::buttonOnColourId, Palette::blue);
    setColour(TextButton::textColourOffId, Palette::dim);
    setColour(TextButton::textColourOnId, Colours::white);
    setColour(TooltipWindow::backgroundColourId, Palette::ink);
    setColour(TooltipWindow::textColourId, Colours::white);
    setColour(TooltipWindow::outlineColourId, Palette::ink);
}

Font UmbraLookAndFeel::font(float height, bool bold) {
    return Font(FontOptions(height, bold ? Font::bold : Font::plain));
}

Font UmbraLookAndFeel::caption() {
    return font(10.0f, true).withExtraKerningFactor(0.09f);
}

// ------------------------------------------------------------------------------------ knobs

Slider::SliderLayout UmbraLookAndFeel::getSliderLayout(Slider& s) {
    if (!s.isRotary()) return LookAndFeel_V4::getSliderLayout(s);
    // knob on top, value pill underneath
    Slider::SliderLayout l;
    auto r = s.getLocalBounds();
    auto pill = r.removeFromBottom(kValuePillH);
    r.removeFromBottom(5);
    l.sliderBounds = r;
    l.textBoxBounds = pill.withSizeKeepingCentre(jmin(pill.getWidth(), 72), kValuePillH);
    return l;
}

void UmbraLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    const float size = (float) jmin(w, h);
    const auto c = Rectangle<int>(x, y, w, h).toFloat().getCentre();
    const float r = size * 0.5f - 1.0f;
    const float stroke = jmax(3.5f, r * 0.17f);
    const float arcR = r - stroke * 0.5f;
    const float angle = start + pos * (end - start);
    const bool enabled = s.isEnabled();
    const auto accent = s.findColour(Slider::rotarySliderFillColourId).withMultipliedAlpha(enabled ? 1.0f : 0.35f);

    Path track;
    track.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour(Palette::track);
    g.strokePath(track, PathStrokeType(stroke, PathStrokeType::curved, PathStrokeType::rounded));

    // bipolar parameters draw from the centre
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength(0.0) * (end - start) : start;
    {
        Path val;
        const float a0 = jmin(from, angle), a1 = jmax(jmax(from, angle), jmin(from, angle) + 0.01f);
        val.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, a0, a1, true);
        g.setColour(accent);
        g.strokePath(val, PathStrokeType(stroke, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // face: soft white button with a little shadow
    const float faceR = arcR - stroke * 1.35f;
    const auto face = Rectangle<float>(faceR * 2, faceR * 2).withCentre(c);
    g.setColour(Colour(0x22161a23));
    g.fillEllipse(face.translated(0.0f, 1.2f).expanded(0.6f));
    g.setGradientFill(ColourGradient(Colours::white, face.getX() + faceR * 0.6f, face.getY() + faceR * 0.4f,
                                     Colour(0xffe3e8f0), face.getRight(), face.getBottom(), true));
    g.fillEllipse(face);
    g.setColour(s.isMouseOverOrDragging() && enabled ? Colour(0xffb9c1cf) : Colour(0xffd3d9e3));
    g.drawEllipse(face, 1.0f);

    const auto p1 = c.getPointOnCircumference(faceR * 0.3f, angle), p2 = c.getPointOnCircumference(faceR * 0.75f, angle);
    g.setColour(accent);
    g.drawLine({ p1, p2 }, 2.5f);

    if (s.hasKeyboardFocus(false)) {
        g.setColour(Palette::blue.withAlpha(0.6f));
        g.drawEllipse(Rectangle<float>(size, size).withCentre(c).reduced(0.5f), 1.5f);
    }
}

Label* UmbraLookAndFeel::createSliderTextBox(Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setFont(font(12.5f, true));
    l->setColour(Label::textColourId, Palette::ink);
    l->setColour(Label::outlineColourId, Colours::transparentBlack);
    l->setColour(Label::backgroundColourId, Colours::transparentBlack);
    l->setJustificationType(Justification::centred);
    return l;
}

void UmbraLookAndFeel::drawLabel(Graphics& g, Label& l) {
    // a slider's value box is drawn as a pill tinted with the knob's colour
    if (auto* s = dynamic_cast<Slider*>(l.getParentComponent()); s != nullptr && s->isRotary()) {
        const auto r = l.getLocalBounds().toFloat();
        const auto accent = s->findColour(Slider::rotarySliderFillColourId);
        g.setColour(accent.withAlpha(s->isEnabled() ? 0.11f : 0.05f));
        g.fillRoundedRectangle(r, r.getHeight() * 0.5f);
        if (!l.isBeingEdited()) {
            g.setColour(Palette::ink.withMultipliedAlpha(s->isEnabled() ? 1.0f : 0.4f));
            g.setFont(l.getFont());
            g.drawFittedText(l.getText(), l.getLocalBounds().reduced(6, 0), Justification::centred, 1, 0.8f);
        }
        return;
    }
    LookAndFeel_V4::drawLabel(g, l);
}

// ------------------------------------------------------------------------------------ buttons

void UmbraLookAndFeel::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool highlighted, bool down) {
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool on = b.getToggleState();
    const auto accent = b.findColour(TextButton::buttonOnColourId);
    const auto& props = b.getProperties();
    const float radius = props.contains("pill") ? r.getHeight() * 0.5f : 9.0f;

    // band selector tab: filled when selected, tinted with a colour stripe when the band is on
    if (props.contains("tab")) {
        const bool bandOn = props["bandOn"];
        Colour fill = on ? accent : bandOn ? Palette::panel.overlaidWith(accent.withAlpha(0.08f)) : Palette::panel;
        if (highlighted && !on) fill = fill.darker(0.03f);
        g.setColour(fill);
        g.fillRoundedRectangle(r, radius);
        g.setColour(on ? accent : bandOn ? accent.withAlpha(0.35f) : Palette::border);
        g.drawRoundedRectangle(r, radius, 1.0f);
        if (bandOn || on) {
            g.saveState();
            Path clip;
            clip.addRoundedRectangle(r, radius);
            g.reduceClipRegion(clip);
            g.setColour(on ? Colours::black.withAlpha(0.12f) : accent);
            g.fillRect(r.withTop(r.getBottom() - 3.0f));
            g.restoreState();
        }
        return;
    }

    Colour fill = on ? accent : Palette::panel;
    if (highlighted) fill = on ? fill.brighter(0.08f) : Palette::raised;
    if (down) fill = on ? fill.darker(0.08f) : fill.darker(0.04f);
    if (!b.isEnabled()) fill = fill.withMultipliedAlpha(0.5f);
    g.setColour(fill);
    g.fillRoundedRectangle(r, radius);
    g.setColour(on ? accent : highlighted ? Colour(0xffc3cad7) : Palette::line);
    g.drawRoundedRectangle(r, radius, 1.0f);
    if (b.hasKeyboardFocus(false)) {
        g.setColour(Palette::blue.withAlpha(0.6f));
        g.drawRoundedRectangle(r.expanded(1.5f), radius + 1.5f, 1.5f);
    }
}

void UmbraLookAndFeel::drawButtonText(Graphics& g, TextButton& b, bool, bool) {
    const bool on = b.getToggleState();
    Colour c = on ? b.findColour(TextButton::textColourOnId) : b.findColour(TextButton::textColourOffId);
    if (b.getProperties().contains("tab") && !on && (bool) b.getProperties()["bandOn"]) c = Palette::ink;
    if (!b.isEnabled()) c = c.withMultipliedAlpha(0.45f);
    g.setColour(c);
    auto f = getTextButtonFont(b, b.getHeight());
    if (!b.getProperties().contains("tab")) f = f.withExtraKerningFactor(0.08f);
    g.setFont(f);
    g.drawFittedText(b.getButtonText(), b.getLocalBounds().reduced(4, 0).withTrimmedBottom(b.getProperties().contains("tab") ? 2 : 0),
                     Justification::centred, 1);
}

Font UmbraLookAndFeel::getTextButtonFont(TextButton&, int h) { return font(jmin(12.5f, (float) h * 0.42f), true); }

// ------------------------------------------------------------------------------------ combo boxes

void UmbraLookAndFeel::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) {
    const auto r = Rectangle<int>(0, 0, w, h).toFloat().reduced(0.5f);
    const bool enabled = box.isEnabled();
    g.setColour(box.findColour(ComboBox::backgroundColourId).withMultipliedAlpha(enabled ? 1.0f : 0.5f));
    g.fillRoundedRectangle(r, 9.0f);
    g.setColour(box.hasKeyboardFocus(false) ? Palette::blue
                : box.isMouseOver(true) && enabled ? Colour(0xffc3cad7) : Palette::line);
    g.drawRoundedRectangle(r, 9.0f, 1.0f);
    Path arrow;
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    arrow.startNewSubPath(ax - 4, ay - 2);
    arrow.lineTo(ax, ay + 2);
    arrow.lineTo(ax + 4, ay - 2);
    g.setColour(Palette::dim.withMultipliedAlpha(enabled ? 1.0f : 0.5f));
    g.strokePath(arrow, PathStrokeType(1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

Font UmbraLookAndFeel::getComboBoxFont(ComboBox&) { return font(13.5f); }

void UmbraLookAndFeel::positionComboBoxText(ComboBox& box, Label& l) {
    l.setBounds(10, 1, box.getWidth() - 34, box.getHeight() - 2);
    l.setFont(getComboBoxFont(box));
}

Font UmbraLookAndFeel::getLabelFont(Label& l) { return l.getFont(); }

void UmbraLookAndFeel::drawPopupMenuBackground(Graphics& g, int w, int h) {
    g.fillAll(Palette::panel);
    g.setColour(Palette::line);
    g.drawRect(0, 0, w, h);
}
