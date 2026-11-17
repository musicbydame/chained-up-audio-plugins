#include "ChainedUpTheme.h"

using namespace juce;

namespace {
constexpr int kPillH = 22;
} // namespace

ChainedUpLookAndFeel::ChainedUpLookAndFeel() {
    setColour(ResizableWindow::backgroundColourId, Cua::bg);
    setColour(Label::textColourId, Cua::ink);
    setColour(Slider::textBoxTextColourId, Cua::ink);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(Slider::textBoxHighlightColourId, Cua::purple.withAlpha(0.2f));
    setColour(TextEditor::backgroundColourId, Cua::bg);
    setColour(TextEditor::textColourId, Cua::ink);
    setColour(TextEditor::highlightColourId, Cua::purple.withAlpha(0.2f));
    setColour(TextEditor::outlineColourId, Cua::line);
    setColour(TextEditor::focusedOutlineColourId, Cua::purple);
    setColour(CaretComponent::caretColourId, Cua::ink);
    setColour(ComboBox::backgroundColourId, Cua::bg);
    setColour(ComboBox::textColourId, Cua::ink);
    setColour(ComboBox::outlineColourId, Cua::line);
    setColour(ComboBox::arrowColourId, Cua::dim);
    setColour(PopupMenu::backgroundColourId, Cua::bg);
    setColour(PopupMenu::textColourId, Cua::ink);
    setColour(PopupMenu::highlightedBackgroundColourId, Cua::purple.withAlpha(0.1f));
    setColour(PopupMenu::highlightedTextColourId, Cua::ink);
    setColour(TextButton::buttonColourId, Cua::bg);
    setColour(TextButton::buttonOnColourId, Cua::purple);
    setColour(TextButton::textColourOffId, Cua::dim);
    setColour(TextButton::textColourOnId, Colours::white);
    setColour(TooltipWindow::backgroundColourId, Cua::ink);
    setColour(TooltipWindow::textColourId, Colours::white);
    setColour(TooltipWindow::outlineColourId, Cua::ink);
}

Font ChainedUpLookAndFeel::font(float height, bool bold) { return Font(FontOptions(height, bold ? Font::bold : Font::plain)); }
Font ChainedUpLookAndFeel::caption() { return font(12.0f).withExtraKerningFactor(0.04f); }

// ------------------------------------------------------------------------------------ knobs

Slider::SliderLayout ChainedUpLookAndFeel::getSliderLayout(Slider& s) {
    if (!s.isRotary()) {
        Slider::SliderLayout l;
        l.sliderBounds = s.getLocalBounds();
        l.textBoxBounds = s.getLocalBounds();
        return l;
    }
    Slider::SliderLayout l;
    auto r = s.getLocalBounds();
    auto pill = r.removeFromBottom(kPillH);
    r.removeFromBottom(6);
    l.sliderBounds = r;
    l.textBoxBounds = pill.withSizeKeepingCentre(jmin(pill.getWidth() - 8, 78), kPillH);
    return l;
}

Label* ChainedUpLookAndFeel::createSliderTextBox(Slider& s) {
    auto* l = LookAndFeel_V4::createSliderTextBox(s);
    l->setJustificationType(Justification::centred);
    l->setFont(font(13.0f, s.isRotary()));
    l->setColour(Label::textColourId, Cua::ink);
    l->setColour(Label::backgroundColourId, Colours::transparentBlack);
    l->setColour(Label::outlineColourId, Colours::transparentBlack);
    l->setColour(TextEditor::backgroundColourId, Cua::bg);
    l->setColour(TextEditor::textColourId, Cua::ink);
    return l;
}

void ChainedUpLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    const float size = (float) jmin(w, h);
    const auto c = Rectangle<float>((float) x, (float) y, (float) w, (float) h).getCentre();
    const float r = size * 0.5f - 2.0f;
    const float thick = jmax(3.0f, size * 0.075f);
    const float arcR = r - thick * 0.5f;
    const float angle = start + pos * (end - start);
    const bool enabled = s.isEnabled();

    Path trackArc;
    trackArc.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour(Cua::track);
    g.strokePath(trackArc, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));

    // value arc from the start (or from the centre for bipolar ranges)
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength(0.0) * (end - start) : start;
    if (std::abs(angle - from) > 0.001f) {
        Path valueArc;
        valueArc.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, jmin(from, angle), jmax(from, angle), true);
        if (s.isColourSpecified(Slider::rotarySliderFillColourId)) {
            g.setColour(s.findColour(Slider::rotarySliderFillColourId));
        } else {
            ColourGradient grad(Cua::purpleHi, c.x - r, c.y + r, Cua::purpleLo, c.x + r, c.y - r, false);
            g.setGradientFill(grad);
        }
        if (!enabled) g.setColour(Cua::faint);
        g.strokePath(valueArc, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // knob face: white disc with a soft shadow
    const float faceR = arcR - thick * 1.25f;
    Path face;
    face.addEllipse(c.x - faceR, c.y - faceR, faceR * 2.0f, faceR * 2.0f);
    DropShadow(Cua::purpleLo.withAlpha(0.22f), jmax(4, (int) (size * 0.08f)), { 0, (int) jmax(1.0f, size * 0.025f) }).drawForPath(g, face);
    g.setColour(Colours::white);
    g.fillPath(face);
    g.setColour(Cua::line);
    g.strokePath(face, PathStrokeType(1.0f));

    // pointer
    const float p0 = faceR * 0.28f, p1 = faceR * 0.78f;
    const Point<float> dir(std::sin(angle), -std::cos(angle));
    g.setColour(enabled ? Cua::ink : Cua::faint);
    g.drawLine(Line<float>(c + dir * p0, c + dir * p1), jmax(2.0f, size * 0.035f));
}

void ChainedUpLookAndFeel::drawLabel(Graphics& g, Label& l) {
    // a rotary slider's value box: a rounded lavender pill (tinted with the knob's accent if it has one)
    if (auto* s = dynamic_cast<Slider*>(l.getParentComponent()); s != nullptr && s->isRotary()) {
        const auto r = l.getLocalBounds().toFloat();
        const bool accent = s->isColourSpecified(Slider::rotarySliderFillColourId);
        g.setColour(accent ? Cua::bg.overlaidWith(s->findColour(Slider::rotarySliderFillColourId).withAlpha(0.12f)) : Cua::well);
        g.fillRoundedRectangle(r, r.getHeight() * 0.5f);
        if (!l.isBeingEdited()) {
            g.setColour(Cua::ink.withMultipliedAlpha(s->isEnabled() ? 1.0f : 0.4f));
            g.setFont(l.getFont());
            g.drawFittedText(l.getText(), l.getLocalBounds().reduced(6, 0), Justification::centred, 1, 0.8f);
        }
        return;
    }
    LookAndFeel_V4::drawLabel(g, l);
}

// Mix / Out fields: a value box you drag horizontally, with a faint fill for the position.
void ChainedUpLookAndFeel::drawLinearSlider(Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                          Slider::SliderStyle style, Slider& s) {
    if (style != Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, pos, 0, 0, style, s); return; }
    auto r = Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(0.5f);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(r, 7.0f);
    const float frac = (float) s.valueToProportionOfLength(s.getValue());
    g.saveState();
    g.reduceClipRegion(r.withWidth(r.getWidth() * frac).toNearestInt());
    g.setColour(Cua::purple.withAlpha(0.12f));
    g.fillRoundedRectangle(r, 7.0f);
    g.restoreState();
    g.setColour(Cua::line);
    g.drawRoundedRectangle(r, 7.0f, 1.0f);
}

// ------------------------------------------------------------------------------------ buttons

void ChainedUpLookAndFeel::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool hi, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    if (b.getProperties().contains("tab")) {
        const auto accent = b.findColour(TextButton::buttonOnColourId);
        const bool on = b.getToggleState(), bandOn = b.getProperties()["bandOn"];
        g.setColour(on ? accent : bandOn ? Cua::bg.overlaidWith(accent.withAlpha(0.10f)) : Cua::bg);
        g.fillRoundedRectangle(r, 8.0f);
        g.setColour(on ? accent : bandOn ? accent.withAlpha(0.45f) : hi ? Cua::purple.withAlpha(0.45f) : Cua::line);
        g.drawRoundedRectangle(r, 8.0f, 1.0f);
        if (bandOn && !on) {
            g.setColour(accent);
            g.fillRoundedRectangle(r.withSizeKeepingCentre(10.0f, 3.0f).withY(r.getBottom() - 6.0f), 1.5f);
        }
        return;
    }
    const float rad = r.getHeight() * 0.5f;
    if (b.getToggleState()) {
        g.setColour(down ? Cua::purpleLo : hi ? Cua::purple.brighter(0.08f) : Cua::purple);
        g.fillRoundedRectangle(r, rad);
    } else {
        g.setColour(down ? Cua::well : hi ? Cua::side : Cua::bg);
        g.fillRoundedRectangle(r, rad);
        g.setColour(hi ? Cua::purple.withAlpha(0.45f) : Cua::line);
        g.drawRoundedRectangle(r, rad, 1.0f);
    }
}

void ChainedUpLookAndFeel::drawButtonText(Graphics& g, TextButton& b, bool, bool) {
    const bool tab = b.getProperties().contains("tab");
    g.setFont(font(13.0f, b.getToggleState() || tab));
    g.setColour(b.getToggleState() ? Colours::white : b.isEnabled() ? Cua::ink : Cua::faint);
    g.drawText(b.getButtonText(), b.getLocalBounds().withTrimmedBottom(tab ? 2 : 0), Justification::centred);
}

// ------------------------------------------------------------------------------------ combo

void ChainedUpLookAndFeel::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) {
    auto r = Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
    g.setColour(Cua::bg);
    g.fillRoundedRectangle(r, 8.0f);
    g.setColour(box.isMouseOver(true) ? Cua::purple.withAlpha(0.45f) : Cua::line);
    g.drawRoundedRectangle(r, 8.0f, 1.0f);
    const float ax = (float) w - 16.0f, ay = (float) h * 0.5f;
    Path arrow;
    arrow.startNewSubPath(ax - 4.0f, ay - 2.0f);
    arrow.lineTo(ax, ay + 2.0f);
    arrow.lineTo(ax + 4.0f, ay - 2.0f);
    g.setColour(Cua::dim);
    g.strokePath(arrow, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
}

void ChainedUpLookAndFeel::positionComboBoxText(ComboBox& box, Label& l) {
    l.setBounds(10, 0, box.getWidth() - 30, box.getHeight());
    l.setFont(getComboBoxFont(box));
    l.setJustificationType(Justification::centredLeft);
}

void ChainedUpLookAndFeel::drawPopupMenuBackground(Graphics& g, int w, int h) {
    g.fillAll(Cua::bg);
    g.setColour(Cua::line);
    g.drawRect(0, 0, w, h);
}
