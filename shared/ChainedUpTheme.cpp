#include "ChainedUpTheme.h"
#include "../plugin/DameLogo.h"

#include <cstdlib>
#include <fstream>
#include <string>

using namespace juce;

// ==================================================================================== palettes

namespace {

struct FinishSpec {
    uint32 voidC, panel, panelHi, panel2, well, edge, edgeHi, bone, steel, dimC, acc, acc2, accInk;
    uint32 knobHi, knobMid, knobLo, knobCap, alt, ref;
};

// Tokens from the 2027 suite (musicbydame.com design system + the cu5 hardware finishes).
const FinishSpec kSpecs[3] = {
    // Chrome: liquid mercury + UV lilac
    { 0xff070709, 0xff101014, 0xff1b1b22, 0xff141419, 0xff050507, 0xff2a2a34, 0xff4d4d5e, 0xffeceae6, 0xffb6b5bd, 0xff74747c,
      0xffa288e3, 0xff5a189a, 0xff0a0a0a, 0xfff7f7fc, 0xff9b9ca8, 0xff22232b, 0xff141419, 0xfff062a8, 0xffe3c27a },
    // Frost: cryogenic titanium + sapphire
    { 0xff04080e, 0xff09121d, 0xff122234, 0xff0c1826, 0xff03070c, 0xff1b3044, 0xff396082, 0xffeaf4ff, 0xff94b1cc, 0xff57738b,
      0xffa4daff, 0xff1e6aa5, 0xff04080e, 0xffffffff, 0xff8ec1e6, 0xff16283b, 0xff0b1623, 0xffff8ec4, 0xffffa8a0 },
    // Lime: obsidian gunmetal + anodized lime
    { 0xff050605, 0xff0c0e0a, 0xff161a12, 0xff10130d, 0xff050604, 0xff252b1d, 0xff485434, 0xffeff4e6, 0xff9ba48b, 0xff626b55,
      0xffb6ff00, 0xff4b7300, 0xff050605, 0xfff7faef, 0xff9da68e, 0xff202618, 0xff0d100a, 0xffff5cab, 0xff8f9dff },
};

Colour* const kTokens[] = { &Cua::bg, &Cua::side, &Cua::well, &Cua::raised, &Cua::line, &Cua::lineHi, &Cua::grid, &Cua::gridMaj,
                            &Cua::track, &Cua::ink, &Cua::dim, &Cua::faint, &Cua::purple, &Cua::purpleHi, &Cua::purpleLo,
                            &Cua::onAccent, &Cua::shade, &Cua::bass, &Cua::alt, &Cua::altPale, &Cua::refTone, &Cua::refPale, &Cua::knobHi, &Cua::knobMid,
                            &Cua::knobLo, &Cua::knobCap, &Cua::knobRim, &Cua::ok, &Cua::warn };
constexpr int kNumTokens = (int) (sizeof(kTokens) / sizeof(kTokens[0]));
Colour previous[kNumTokens];
Colour plateTop, plateBottom, voidCol;

Cua::Finish current = Cua::Finish::Chrome;
int gen = 0;

void apply(Cua::Finish f) {
    const auto& s = kSpecs[(int) f];
    const Colour panel(s.panel), panelHi(s.panelHi), panel2(s.panel2), wellC(s.well), bone(s.bone), acc(s.acc), acc2(s.acc2);
    for (int i = 0; i < kNumTokens; ++i) previous[i] = *kTokens[i];
    voidCol = Colour(s.voidC);
    plateTop = panelHi;
    plateBottom = panel;
    Cua::bg = panel2;
    Cua::side = panel.interpolatedWith(voidCol, 0.55f);
    Cua::well = wellC;
    Cua::raised = panelHi;
    Cua::line = Colour(s.edge);
    Cua::lineHi = Colour(s.edgeHi);
    Cua::grid = wellC.interpolatedWith(bone, 0.05f);
    Cua::gridMaj = wellC.interpolatedWith(bone, 0.11f);
    Cua::track = Colour(s.edge);
    Cua::ink = bone;
    Cua::dim = Colour(s.steel);
    Cua::faint = Colour(s.dimC);
    Cua::purple = acc;
    Cua::purpleHi = acc.interpolatedWith(Colours::white, 0.35f);
    Cua::purpleLo = acc2;
    Cua::onAccent = Colour(s.accInk);
    Cua::shade = acc.interpolatedWith(bone, 0.3f);
    Cua::bass = wellC.interpolatedWith(acc2, 0.45f);
    Cua::alt = Colour(s.alt);
    Cua::altPale = wellC.interpolatedWith(Colour(s.alt), 0.38f);
    // reference / sample material: the accent's complement, about 150 degrees round the wheel, softened
    Cua::refTone = Colour(s.ref);
    Cua::refPale = wellC.interpolatedWith(Colour(s.ref), 0.38f);
    Cua::knobHi = Colour(s.knobHi);
    Cua::knobMid = Colour(s.knobMid);
    Cua::knobLo = Colour(s.knobLo);
    Cua::knobCap = Colour(s.knobCap);
    Cua::knobRim = acc.withAlpha(0.4f);
    Cua::ok = Colour(0xff34d399);
    Cua::warn = Colour(0xfff59e0b);
    current = f;
    ++gen;
}

std::string settingsPath() {
    const char* home = std::getenv("HOME");
    return std::string(home != nullptr ? home : "") + "/Library/Application Support/Chained Up Audio/finish.txt";
}

bool parse(const std::string& s, Cua::Finish& out) {
    if (s.rfind("chrome", 0) == 0) { out = Cua::Finish::Chrome; return true; }
    if (s.rfind("frost", 0) == 0)  { out = Cua::Finish::Frost; return true; }
    if (s.rfind("lime", 0) == 0)   { out = Cua::Finish::Lime; return true; }
    return false;
}

bool readSaved(Cua::Finish& out) {
    std::ifstream in(settingsPath());
    std::string s;
    return in && std::getline(in, s) && parse(s, out);
}

// Runs at load time, before any editor exists: the snapshot tools can force a finish with CUA_FINISH.
struct Init {
    Init() {
        auto f = Cua::Finish::Chrome;
        if (const char* e = std::getenv("CUA_FINISH"); e == nullptr || !parse(e, f)) readSaved(f);
        apply(f);
        apply(f); // twice, so "previous" matches too
    }
} init;

ListenerList<Cua::FinishListener>& listeners() {
    static ListenerList<Cua::FinishListener> l;
    return l;
}

const String kMono { "Menlo" }, kDisplay { "DIN Condensed" };

} // namespace

namespace Cua {

Finish finish() { return current; }
int generation() { return gen; }

void setFinish(Finish f, bool persist) {
    if (f == current) return;
    apply(f);
    if (persist) {
        const File file { String(settingsPath()) };
        file.getParentDirectory().createDirectory();
        file.replaceWithText(finishName(f).toLowerCase());
    }
    listeners().call([](FinishListener& l) { l.finishChanged(); });
}

String finishName(Finish f) { return f == Finish::Frost ? "Frost" : f == Finish::Lime ? "Lime" : "Chrome"; }
String finishDetail(Finish f) {
    return f == Finish::Frost ? "Cryo titanium + ice" : f == Finish::Lime ? "Gunmetal + anodized lime" : "Liquid mercury + UV";
}
Colour finishSwatch(Finish f) { return Colour(kSpecs[(int) f].acc); }

void addListener(FinishListener* l) { listeners().add(l); }
void removeListener(FinishListener* l) { listeners().remove(l); }

void refreshTree(Component& root) {
    std::function<void(Component&)> remap = [&](Component& c) {
        auto& props = c.getProperties();
        for (int i = 0; i < props.size(); ++i) {
            const auto name = props.getName(i).toString();
            if (!name.startsWith("jcclr_")) continue;
            const auto argb = (uint32) (int) props.getValueAt(i);
            for (int t = 0; t < kNumTokens; ++t)
                if (previous[t].getARGB() == argb) { props.set(props.getName(i), (int) kTokens[t]->getARGB()); break; }
        }
        for (auto* ch : c.getChildren()) remap(*ch);
    };
    remap(root);
    root.sendLookAndFeelChange();
    root.repaint();
}

// ==================================================================================== fonts

Font display(float h) { return Font(FontOptions(kDisplay, h, Font::bold)).withExtraKerningFactor(0.02f); }
Font mono(float h) { return Font(FontOptions(kMono, h, Font::plain)); }

// ==================================================================================== painting

void paintChassis(Graphics& g, Rectangle<int> bounds, int sideW) {
    const auto r = bounds.toFloat();
    g.setGradientFill(ColourGradient(plateTop, 0, r.getY(), plateBottom, 0, r.getBottom(), false));
    g.fillRect(r);
    // brushed sheen: a faint accent glow from the top-right corner
    g.setGradientFill(ColourGradient(purple.withAlpha(0.07f), r.getRight(), r.getY(), Colours::transparentBlack, r.getRight() - r.getWidth() * 0.6f,
                                     r.getY() + r.getHeight() * 0.7f, true));
    g.fillRect(r);

    // top bar strip above the main column
    const auto top = Rectangle<float>((float) sideW, r.getY(), r.getWidth() - (float) sideW, 52.0f);
    g.setGradientFill(ColourGradient(ink.withAlpha(0.035f), 0, top.getY(), Colours::transparentBlack, 0, top.getBottom(), false));
    g.fillRect(top);
    g.setColour(line);
    g.fillRect(top.withTop(top.getBottom() - 1.0f));

    // sidebar
    const auto sb = r.withWidth((float) sideW);
    g.setColour(side);
    g.fillRect(sb);
    g.setGradientFill(ColourGradient(ink.withAlpha(0.03f), 0, sb.getY(), Colours::black.withAlpha(0.25f), 0, sb.getBottom(), false));
    g.fillRect(sb);
    g.setColour(line);
    g.fillRect(Rectangle<float>(16.0f, 68.0f, (float) sideW - 32.0f, 1.0f));
    g.setColour(lineHi);
    g.fillRect(Rectangle<float>((float) sideW, r.getY(), 1.0f, r.getHeight()));

    // rivets
    auto rivet = [&](float x, float y) {
        const auto c = Rectangle<float>(0, 0, 7, 7).withCentre({ x, y });
        g.setGradientFill(ColourGradient(knobHi, c.getX() + 2, c.getY() + 2, knobLo, c.getRight(), c.getBottom(), true));
        g.fillEllipse(c);
        g.setColour(Colours::black.withAlpha(0.85f));
        g.drawEllipse(c, 1.0f);
        g.drawLine(c.getX() + 1.5f, c.getCentreY() + 1.0f, c.getRight() - 1.5f, c.getCentreY() - 1.0f, 0.8f);
    };
    rivet(r.getX() + 10, r.getY() + 10);
    rivet(r.getRight() - 10, r.getY() + 10);
    rivet(r.getX() + 10, r.getBottom() - 10);
    rivet(r.getRight() - 10, r.getBottom() - 10);
}

void paintBrand(Graphics& g, const String& name, const String& subtitle, float y, int sideW) {
    static const Path logo = Drawable::parseSVGPath(umbra_brand::kDameLogoPath);
    const float lh = 36.0f, lw = lh * umbra_brand::kDameLogoWidth / umbra_brand::kDameLogoHeight;
    const auto lr = Rectangle<float>(22, y + 2, lw, lh);
    g.setColour(ink);
    g.fillPath(logo, logo.getTransformToScaleToFit(lr, true));
    g.setFont(display(31.0f));
    g.drawText(name, Rectangle<float>(lr.getRight() + 12, y - 2, 190, 30), Justification::centredLeft);
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.setColour(dim);
    const float tw = (float) sideW - 34.0f - (lr.getRight() + 12); // leave room for the finish swatches
    g.drawFittedText(subtitle, Rectangle<float>(lr.getRight() + 12, y + 27, tw, 15).toNearestInt(), Justification::centredLeft, 1, 0.8f);
}

void paintCard(Graphics& g, Rectangle<float> r, bool tick) {
    g.setGradientFill(ColourGradient(bg.interpolatedWith(raised, 0.55f), 0, r.getY(), bg.interpolatedWith(voidCol, 0.35f), 0, r.getBottom(), false));
    g.fillRect(r);
    g.setColour(line);
    g.drawRect(r, 1.0f);
    g.setColour(lineHi.withAlpha(0.7f));
    g.fillRect(r.withHeight(1.0f));
    if (tick) {
        g.setColour(purple);
        g.fillRect(Rectangle<float>(r.getX(), r.getY() - 1.0f, 28.0f, 2.0f));
    }
}

void paintWell(Graphics& g, Rectangle<float> r) {
    g.setColour(well);
    g.fillRect(r);
    g.setGradientFill(ColourGradient(Colours::black.withAlpha(0.55f), 0, r.getY(), Colours::transparentBlack, 0, r.getY() + 16.0f, false));
    g.fillRect(r.withHeight(jmin(16.0f, r.getHeight())));
    g.setColour(lineHi);
    g.drawRect(r, 1.0f);
}

void paintChip(Graphics& g, Rectangle<float> r, Colour dot, const String& text) {
    paintWell(g, r);
    const auto d = Rectangle<float>(0, 0, 7, 7).withCentre({ r.getX() + 15, r.getCentreY() });
    g.setColour(dot.withAlpha(0.35f));
    g.fillEllipse(d.expanded(3.0f));
    g.setColour(dot);
    g.fillEllipse(d);
    g.setColour(ink);
    g.setFont(mono(11.5f));
    g.drawText(text, r.withTrimmedLeft(28).withTrimmedRight(6), Justification::centredLeft);
}

void paintHeading(Graphics& g, const String& text, Rectangle<float> r, Justification j, float size) {
    g.setColour(ink);
    g.setFont(display(size));
    g.drawText(text.toUpperCase(), r, j);
}

} // namespace Cua

// ==================================================================================== finish picker

namespace cua {

FinishPicker::FinishPicker() {
    Cua::addListener(this);
    lastSeen = File(String(settingsPath())).getLastModificationTime();
    startTimer(1000);
}

FinishPicker::~FinishPicker() { Cua::removeListener(this); }

Rectangle<float> FinishPicker::swatch(int i) const {
    const float sz = 10.0f, gap = ((float) getHeight() - 3 * sz) / 2.0f;
    return { ((float) getWidth() - sz) * 0.5f, (float) i * (sz + gap), sz, sz };
}

void FinishPicker::paint(Graphics& g) {
    static const uint32 grads[3][3] = { { 0xffeaeaf4, 0xffa288e3, 0xff5a189a },
                                        { 0xfff2faff, 0xff9fd4ff, 0xff1e6aa5 },
                                        { 0xffb6ff00, 0xff4b7300, 0xff151a11 } };
    for (int i = 0; i < 3; ++i) {
        const auto s = swatch(i);
        ColourGradient grad(Colour(grads[i][0]), s.getX(), s.getY(), Colour(grads[i][2]), s.getRight(), s.getBottom(), false);
        grad.addColour(0.48, Colour(grads[i][1]));
        g.setGradientFill(grad);
        g.fillRect(s);
        const bool sel = (int) Cua::finish() == i;
        g.setColour(sel ? Cua::ink : i == hover ? Cua::dim : Colours::black.withAlpha(0.6f));
        g.drawRect(sel ? s.expanded(2.0f) : s, 1.0f);
    }
}

String FinishPicker::getTooltip() {
    const auto f = hover >= 0 ? (Cua::Finish) hover : Cua::finish();
    return "Finish: " + Cua::finishName(f) + " (" + Cua::finishDetail(f) + "). Click to switch every Chained Up plug-in.";
}

void FinishPicker::mouseMove(const MouseEvent& e) {
    int h = -1;
    for (int i = 0; i < 3; ++i)
        if (swatch(i).expanded(3.0f).contains(e.position)) h = i;
    if (h != hover) {
        hover = h;
        setMouseCursor(h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
        repaint();
    }
}

void FinishPicker::mouseExit(const MouseEvent&) {
    hover = -1;
    repaint();
}

void FinishPicker::mouseUp(const MouseEvent& e) {
    for (int i = 0; i < 3; ++i)
        if (swatch(i).expanded(3.0f).contains(e.position)) {
            Cua::setFinish((Cua::Finish) i, true);
            lastSeen = File(String(settingsPath())).getLastModificationTime();
        }
}

void FinishPicker::timerCallback() {
    // another Chained Up plug-in may have switched the finish
    const auto t = File(String(settingsPath())).getLastModificationTime();
    if (t == lastSeen) return;
    lastSeen = t;
    if (Cua::Finish f; readSaved(f)) Cua::setFinish(f, false);
}

void FinishPicker::finishChanged() {
    if (auto* top = getTopLevelComponent()) Cua::refreshTree(*top);
    else repaint();
}

} // namespace cua

// ==================================================================================== look and feel

namespace {
constexpr int kPillH = 22;
bool isCaption(const Label& l) { return l.getFont().getTypefaceName() == kMono && l.getFont().getHeight() < 11.5f; }
} // namespace

ChainedUpLookAndFeel::ChainedUpLookAndFeel() {
    Cua::addListener(this);
    applyColours();
}

ChainedUpLookAndFeel::~ChainedUpLookAndFeel() { Cua::removeListener(this); }

void ChainedUpLookAndFeel::applyColours() {
    setColour(ResizableWindow::backgroundColourId, Cua::bg);
    setColour(Label::textColourId, Cua::ink);
    setColour(Slider::textBoxTextColourId, Cua::ink);
    setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour(Slider::textBoxHighlightColourId, Cua::purple.withAlpha(0.3f));
    setColour(TextEditor::backgroundColourId, Cua::well);
    setColour(TextEditor::textColourId, Cua::ink);
    setColour(TextEditor::highlightColourId, Cua::purple.withAlpha(0.3f));
    setColour(TextEditor::highlightedTextColourId, Cua::ink);
    setColour(TextEditor::outlineColourId, Cua::lineHi);
    setColour(TextEditor::focusedOutlineColourId, Cua::purple);
    setColour(CaretComponent::caretColourId, Cua::purple);
    setColour(ComboBox::backgroundColourId, Cua::well);
    setColour(ComboBox::textColourId, Cua::ink);
    setColour(ComboBox::outlineColourId, Cua::lineHi);
    setColour(ComboBox::arrowColourId, Cua::dim);
    setColour(PopupMenu::backgroundColourId, Cua::raised);
    setColour(PopupMenu::textColourId, Cua::ink);
    setColour(PopupMenu::headerTextColourId, Cua::dim);
    setColour(PopupMenu::highlightedBackgroundColourId, Cua::purple.withAlpha(0.2f));
    setColour(PopupMenu::highlightedTextColourId, Cua::ink);
    setColour(TextButton::buttonColourId, Cua::raised);
    setColour(TextButton::buttonOnColourId, Cua::purple);
    setColour(TextButton::textColourOffId, Cua::dim);
    setColour(TextButton::textColourOnId, Cua::onAccent);
    setColour(TooltipWindow::backgroundColourId, Cua::raised);
    setColour(TooltipWindow::textColourId, Cua::ink);
    setColour(TooltipWindow::outlineColourId, Cua::lineHi);
    setColour(ScrollBar::thumbColourId, Cua::lineHi);
    setColour(ListBox::backgroundColourId, Cua::well);
    setColour(ListBox::textColourId, Cua::ink);
    setColour(AlertWindow::backgroundColourId, Cua::raised);
    setColour(AlertWindow::textColourId, Cua::ink);
    setColour(AlertWindow::outlineColourId, Cua::lineHi);
}

Font ChainedUpLookAndFeel::font(float height, bool bold) { return Font(FontOptions(height, bold ? Font::bold : Font::plain)); }
Font ChainedUpLookAndFeel::caption() { return Cua::mono(10.0f).withExtraKerningFactor(0.14f); }

// ------------------------------------------------------------------------------------ knobs

Slider::SliderLayout ChainedUpLookAndFeel::getSliderLayout(Slider& s) {
    Slider::SliderLayout l;
    if (!s.isRotary()) {
        l.sliderBounds = s.getLocalBounds();
        l.textBoxBounds = s.getLocalBounds();
        return l;
    }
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
    l->setFont(Cua::mono(12.0f));
    l->setColour(Label::textColourId, Cua::ink);
    l->setColour(Label::backgroundColourId, Colours::transparentBlack);
    l->setColour(Label::outlineColourId, Colours::transparentBlack);
    l->setColour(TextEditor::backgroundColourId, Cua::well);
    l->setColour(TextEditor::textColourId, Cua::ink);
    l->setColour(TextEditor::highlightColourId, Cua::purple.withAlpha(0.3f));
    return l;
}

// The 2027 knob: tick ring, track and glowing value arc, a machined metal body, a dark cap and a
// bone pointer with an accent tip. Drawn in an 84-unit design box, scaled to the slider.
void ChainedUpLookAndFeel::drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos, float start, float end, Slider& s) {
    const float size = (float) jmin(w, h);
    const auto c = Rectangle<float>((float) x, (float) y, (float) w, (float) h).getCentre();
    const float k = size / 84.0f;
    const float angle = start + pos * (end - start);
    const bool enabled = s.isEnabled();
    if (!enabled) g.beginTransparencyLayer(0.42f);
    auto pt = [&](float a, float rad) { return Point<float>(c.x + std::sin(a) * rad * k, c.y - std::cos(a) * rad * k); };

    // tick ring
    for (int i = 0; i <= 10; ++i) {
        const float a = start + (end - start) * (float) i / 10.0f;
        const bool major = i % 5 == 0;
        g.setColour((i == 5 ? Cua::dim : Cua::faint).withAlpha(major ? 0.75f : 0.45f));
        g.drawLine(Line<float>(pt(a, major ? 36.5f : 37.4f), pt(a, 39.8f)), (major ? 1.4f : 0.9f) * jmax(0.8f, k));
    }

    // track and value arc (from the start, or from the centre for bipolar ranges)
    const float arcR = 33.5f * k, thick = jmax(2.2f, 4.0f * k);
    Path trackArc;
    trackArc.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, start, end, true);
    g.setColour(Cua::line);
    g.strokePath(trackArc, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0;
    const float from = bipolar ? start + (float) s.valueToProportionOfLength(0.0) * (end - start) : start;
    if (std::abs(angle - from) > 0.001f) {
        Path valueArc;
        valueArc.addCentredArc(c.x, c.y, arcR, arcR, 0.0f, jmin(from, angle), jmax(from, angle), true);
        const auto col = s.isColourSpecified(Slider::rotarySliderFillColourId) ? s.findColour(Slider::rotarySliderFillColourId) : Cua::purple;
        g.setColour(col.withAlpha(0.22f));
        g.strokePath(valueArc, PathStrokeType(thick * 2.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour(col);
        g.strokePath(valueArc, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // body: drop shadow, machined radial gradient, rim and cap
    const float bodyR = 26.0f * k;
    Path body;
    body.addEllipse(c.x - bodyR, c.y - bodyR, bodyR * 2, bodyR * 2);
    {   // soft shadow under the body: a radial gradient (cheap; a blurred path cost an image blur per repaint)
        const auto sc = c.translated(0, 4.0f * k);
        const float sr = bodyR + 7.0f * k;
        ColourGradient sh(Colours::black.withAlpha(0.6f), sc.x, sc.y, Colours::transparentBlack, sc.x + sr, sc.y, true);
        sh.addColour((double) (bodyR / sr), Colours::black.withAlpha(0.45f));
        g.setGradientFill(sh);
        g.fillEllipse(Rectangle<float>(sr * 2, sr * 2).withCentre(sc));
    }
    ColourGradient metal(Cua::knobHi, c.x - bodyR * 0.36f, c.y - bodyR * 0.52f, Colour(0xff060608), c.x - bodyR * 0.36f + bodyR * 1.64f,
                         c.y - bodyR * 0.52f, true);
    metal.addColour(0.34, Cua::knobMid);
    metal.addColour(0.72, Cua::knobLo);
    g.setGradientFill(metal);
    g.fillPath(body);
    g.setColour(Colours::black);
    g.strokePath(body, PathStrokeType(1.6f * k));
    g.setColour(Cua::knobRim);
    g.drawEllipse(Rectangle<float>(0, 0, 45.6f * k, 45.6f * k).withCentre(c), 1.0f);
    const auto cap = Rectangle<float>(0, 0, 37.2f * k, 37.2f * k).withCentre(c);
    g.setColour(Cua::knobCap);
    g.fillEllipse(cap);
    g.setColour(Cua::lineHi);
    g.drawEllipse(cap, 1.2f * jmax(0.8f, k));

    // pointer
    g.setColour(Cua::ink);
    g.drawLine(Line<float>(pt(angle, 6.0f), pt(angle, 16.5f)), jmax(1.8f, 2.8f * k));
    const auto tip = pt(angle, 16.2f);
    g.setColour(Cua::purple);
    g.fillEllipse(Rectangle<float>(0, 0, 3.4f * k + 0.6f, 3.4f * k + 0.6f).withCentre(tip));
    if (!enabled) g.endTransparencyLayer();
}

void ChainedUpLookAndFeel::drawLabel(Graphics& g, Label& l) {
    if (auto* s = dynamic_cast<Slider*>(l.getParentComponent()); s != nullptr) {
        const float a = s->isEnabled() ? 1.0f : 0.42f;
        if (s->isRotary()) {
            // the value well under a knob
            const auto r = l.getLocalBounds().toFloat().reduced(0.5f);
            g.setColour(Cua::well);
            g.fillRect(r);
            const bool accent = s->isColourSpecified(Slider::rotarySliderFillColourId);
            g.setColour(accent ? s->findColour(Slider::rotarySliderFillColourId).withAlpha(0.55f * a) : Cua::lineHi.withMultipliedAlpha(a));
            g.drawRect(r, 1.0f);
        }
        if (!l.isBeingEdited()) {
            g.setColour(Cua::ink.withMultipliedAlpha(a));
            g.setFont(Cua::mono(12.0f));
            g.drawFittedText(l.getText(), l.getLocalBounds().reduced(5, 0), Justification::centred, 1, 0.8f);
        }
        return;
    }
    if (isCaption(l) && !l.isBeingEdited()) {
        g.setColour(l.findColour(Label::textColourId).withMultipliedAlpha(l.isEnabled() ? 1.0f : 0.5f));
        g.setFont(l.getFont());
        g.drawFittedText(l.getText().toUpperCase(), l.getBorderSize().subtractedFrom(l.getLocalBounds()), l.getJustificationType(), 1, 0.85f);
        return;
    }
    LookAndFeel_V4::drawLabel(g, l);
}

// Mix / Out fields: a recessed value well you drag horizontally, filled with the accent up to the value.
void ChainedUpLookAndFeel::drawLinearSlider(Graphics& g, int x, int y, int w, int h, float pos, float, float,
                                          Slider::SliderStyle style, Slider& s) {
    if (style != Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider(g, x, y, w, h, pos, 0, 0, style, s); return; }
    auto r = Rectangle<float>((float) x, (float) y, (float) w, (float) h).reduced(0.5f);
    g.setColour(Cua::well);
    g.fillRect(r);
    const float frac = (float) s.valueToProportionOfLength(s.getValue());
    const auto fill = r.withWidth(r.getWidth() * frac);
    g.setGradientFill(ColourGradient(Cua::purpleLo.withAlpha(0.5f), fill.getX(), 0, Cua::purple.withAlpha(0.42f), fill.getRight(), 0, false));
    g.fillRect(fill);
    g.setColour(s.isMouseOverOrDragging() ? Cua::dim : Cua::lineHi);
    g.drawRect(r, 1.0f);
}

// ------------------------------------------------------------------------------------ buttons

void ChainedUpLookAndFeel::drawButtonBackground(Graphics& g, Button& b, const Colour&, bool hi, bool down) {
    auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const bool on = b.getToggleState();
    const auto accent = b.findColour(TextButton::buttonOnColourId);
    if (!b.isEnabled()) g.beginTransparencyLayer(0.4f);
    if (b.getProperties().contains("tab")) {
        const bool bandOn = b.getProperties()["bandOn"];
        g.setColour(on ? accent : Cua::well);
        g.fillRect(r);
        g.setColour(on ? accent : hi ? Cua::dim : Cua::lineHi);
        g.drawRect(r, 1.0f);
        if (!on && b.getProperties().contains("bandOn")) {
            g.setColour(bandOn ? accent : Cua::faint.withAlpha(0.5f));
            g.fillEllipse(Rectangle<float>(0, 0, 5, 5).withCentre({ r.getCentreX(), r.getBottom() - 6.0f }));
        }
    } else if (on) {
        DropShadow(accent.withAlpha(0.45f), 12, {}).drawForRectangle(g, r.toNearestInt());
        g.setColour(down ? accent.darker(0.15f) : hi ? accent.brighter(0.08f) : accent);
        g.fillRect(r);
        g.setColour(Colours::white.withAlpha(0.35f));
        g.fillRect(r.withHeight(1.0f));
    } else {
        g.setGradientFill(ColourGradient(down ? Cua::bg : Cua::raised, 0, r.getY(), down ? Cua::raised : Cua::bg, 0, r.getBottom(), false));
        g.fillRect(r);
        g.setColour(Colours::white.withAlpha(0.05f));
        g.fillRect(r.withHeight(1.0f).translated(0, 1.0f));
        g.setColour(hi ? Cua::dim : Cua::lineHi);
        g.drawRect(r, 1.0f);
    }
    if (!b.isEnabled()) g.endTransparencyLayer();
}

void ChainedUpLookAndFeel::drawButtonText(Graphics& g, TextButton& b, bool hi, bool) {
    const bool tab = b.getProperties().contains("tab");
    const bool on = b.getToggleState();
    const bool caps = !b.getProperties().contains("noCaps");
    g.setFont(tab ? Cua::mono(12.0f) : Cua::mono(10.5f).withExtraKerningFactor(caps ? 0.12f : 0.02f));
    g.setColour(on ? Cua::onAccent : !b.isEnabled() ? Cua::faint : (hi || tab) ? Cua::ink : Cua::dim);
    const auto text = caps ? b.getButtonText().toUpperCase() : b.getButtonText();
    g.drawFittedText(text, b.getLocalBounds().reduced(4, 0).withTrimmedBottom(tab && !on && b.getProperties().contains("bandOn") ? 6 : 0), Justification::centred, 1, 0.8f);
}

// ------------------------------------------------------------------------------------ combo

void ChainedUpLookAndFeel::drawComboBox(Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box) {
    auto r = Rectangle<float>(0, 0, (float) w, (float) h).reduced(0.5f);
    if (!box.isEnabled()) g.beginTransparencyLayer(0.42f);
    g.setColour(Cua::well);
    g.fillRect(r);
    g.setColour(box.isMouseOver(true) ? Cua::dim : Cua::lineHi);
    g.drawRect(r, 1.0f);
    const float ax = (float) w - 15.0f, ay = (float) h * 0.5f;
    Path arrow;
    arrow.addTriangle(ax - 4.5f, ay - 2.5f, ax + 4.5f, ay - 2.5f, ax, ay + 3.0f);
    g.setColour(Cua::dim);
    g.fillPath(arrow);
    if (!box.isEnabled()) g.endTransparencyLayer();
}

void ChainedUpLookAndFeel::positionComboBoxText(ComboBox& box, Label& l) {
    l.setBounds(10, 0, box.getWidth() - 30, box.getHeight());
    l.setFont(getComboBoxFont(box));
    l.setJustificationType(Justification::centredLeft);
}

void ChainedUpLookAndFeel::drawPopupMenuBackground(Graphics& g, int w, int h) {
    g.fillAll(Cua::raised);
    g.setColour(Cua::lineHi);
    g.drawRect(0, 0, w, h);
}

void ChainedUpLookAndFeel::drawTooltip(Graphics& g, const String& text, int w, int h) {
    g.fillAll(Cua::raised);
    g.setColour(Cua::lineHi);
    g.drawRect(0, 0, w, h);
    g.setColour(Cua::ink);
    g.setFont(font(13.0f));
    g.drawFittedText(text, Rectangle<int>(w, h).reduced(8, 4), Justification::centredLeft, 8);
}
