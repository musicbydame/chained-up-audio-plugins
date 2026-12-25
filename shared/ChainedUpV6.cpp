#include "ChainedUpV6.h"
#include "CuaV6Data.h"

namespace cua::v6 {

using namespace juce;

// ------------------------------------------------------------------------------------------- fonts

namespace {
Typeface::Ptr typeface(Face f) {
    // leaked on purpose: destroying typefaces after JUCE shuts down (static teardown) crashes
    static auto* cache = new Typeface::Ptr[5];
    auto& t = cache[(int) f];
    if (t == nullptr) {
        switch (f) {
            case Face::Sans400: t = Typeface::createSystemTypefaceFor(CuaV6Data::IBMPlexSansRegular_ttf, CuaV6Data::IBMPlexSansRegular_ttfSize); break;
            case Face::Sans500: t = Typeface::createSystemTypefaceFor(CuaV6Data::IBMPlexSansMedium_ttf, CuaV6Data::IBMPlexSansMedium_ttfSize); break;
            case Face::Sans600: t = Typeface::createSystemTypefaceFor(CuaV6Data::IBMPlexSansSemiBold_ttf, CuaV6Data::IBMPlexSansSemiBold_ttfSize); break;
            case Face::Mono400: t = Typeface::createSystemTypefaceFor(CuaV6Data::IBMPlexMonoRegular_ttf, CuaV6Data::IBMPlexMonoRegular_ttfSize); break;
            case Face::Mono500: t = Typeface::createSystemTypefaceFor(CuaV6Data::IBMPlexMonoMedium_ttf, CuaV6Data::IBMPlexMonoMedium_ttfSize); break;
        }
    }
    return t;
}

Font make(Face f, float px, float trackingEm) {
    Font font { FontOptions(typeface(f)).withPointHeight(px) };
    // JUCE's extra kerning is a multiple of the font height; CSS letter-spacing is in em
    if (trackingEm != 0.0f) font = font.withExtraKerningFactor(trackingEm * px / font.getHeight());
    return font;
}
} // namespace

Font sans(float px, int weight, float tr) { return make(weight >= 600 ? Face::Sans600 : weight >= 500 ? Face::Sans500 : Face::Sans400, px, tr); }
Font mono(float px, int weight, float tr) { return make(weight >= 500 ? Face::Mono500 : Face::Mono400, px, tr); }

float textWidth(const Font& f, const String& s) { return GlyphArrangement::getStringWidth(f, s); }

void text(Graphics& g, const String& s, Rectangle<float> r, const Font& f, Colour c, Justification j) {
    g.setFont(f);
    g.setColour(c);
    g.drawText(s, r, j, false);
}

// ------------------------------------------------------------------------------------ paint atoms

void roundedFill(Graphics& g, Rectangle<float> r, float radius, Colour top, Colour bottom) {
    g.setGradientFill(ColourGradient(top, 0, r.getY(), bottom, 0, r.getBottom(), false));
    g.fillRoundedRectangle(r, radius);
}

// a 1 px CSS border: drawn inside the box edge
static void border(Graphics& g, Rectangle<float> r, float radius, Colour c) {
    g.setColour(c);
    g.drawRoundedRectangle(r.reduced(0.5f), jmax(0.0f, radius - 0.5f), 1.0f);
}

// box-shadow: inset 0 1px 0 c (a highlight along the inside of the top edge)
static void insetTop(Graphics& g, Rectangle<float> r, float radius, Colour c) {
    Graphics::ScopedSaveState ss(g);
    Path p;
    p.addRoundedRectangle(r.reduced(1.0f), jmax(0.0f, radius - 1.0f));
    g.reduceClipRegion(p);
    g.setColour(c);
    g.fillRect(r.getX(), r.getY() + 1.0f, r.getWidth(), 1.0f);
}

void segFrame(Graphics& g, Rectangle<float> r) {
    g.setColour(Colour(0xff07080b));
    g.fillRoundedRectangle(r, 5.0f);
    border(g, r, 5.0f, col::white(0.09f));
}

void segItem(Graphics& g, Rectangle<float> r, const String& s, const Font& f, bool on, float hover) {
    if (on) {
        // 0 1px 2px rgba(0,0,0,.6)
        g.setColour(col::black(0.3f));
        g.fillRoundedRectangle(r.translated(0, 1.0f).expanded(0.5f), 3.5f);
        roundedFill(g, r, 3.0f, Colour(0xff242a36), Colour(0xff171b24));
        border(g, r, 3.0f, col::white(0.14f));
        insetTop(g, r, 3.0f, col::white(0.12f));
    }
    text(g, s, r, f, on ? col::ink1 : col::ink3.interpolatedWith(col::ink2, hover));
}

void btnFrame(Graphics& g, Rectangle<float> r, bool on, float hover, bool inGroup) {
    const float rad = inGroup ? 0.0f : 5.0f;
    if (on) roundedFill(g, r, rad, col::cryoA(0.16f), col::cryoA(0.06f));
    else {
        const Colour over(0xff1c2a3c); // Hub --bg-key-hover
        roundedFill(g, r, rad, Colour(0xff181c24).interpolatedWith(over, hover),
                    Colour(0xff11141a).interpolatedWith(over, hover));
    }
    if (inGroup) return;
    border(g, r, rad, on ? col::cryoA(0.45f) : col::white(0.10f + 0.08f * hover));
    if (!on) insetTop(g, r, rad, col::white(0.07f));
}

void dot(Graphics& g, Point<float> c, bool on) {
    if (on) { // box-shadow 0 0 7px rgba(cryo, .9)
        for (int i = 3; i >= 1; --i) {
            g.setColour(col::cryoA(0.9f * 0.16f));
            g.fillEllipse(Rectangle<float>(6.0f + 3.5f * (float) i, 6.0f + 3.5f * (float) i).withCentre(c));
        }
    }
    g.setColour(on ? col::cryo : col::ink4);
    g.fillEllipse(Rectangle<float>(6.0f, 6.0f).withCentre(c));
}

static const Colour headerTop { 0xff10131a };
static bool panelInTitleBar = false;
void setPanelInTitleBar(bool on) { panelInTitleBar = on; }

void chassis(Graphics& g, Rectangle<float> r) {
    g.fillAll(col::page);
    g.setColour(col::chassis);
    g.fillRoundedRectangle(r, 8.0f);
    if (panelInTitleBar) {
        g.setColour(headerTop);
        g.fillRect(r.withHeight(8.0f));
    }
}

void titleStrip(Graphics& g, Rectangle<float> strip, float panelW) {
    g.setColour(headerTop);
    g.fillRect(strip);
    g.setColour(col::white(0.13f));
    for (float x : { 0.0f, panelW - 1.0f }) g.fillRect(x, strip.getY(), 1.0f, strip.getHeight());
}

void headerBg(Graphics& g, Rectangle<float> r) {
    g.setGradientFill(ColourGradient(headerTop, 0, r.getY(), Colour(0xff0c0e13), 0, r.getBottom(), false));
    g.fillRect(r);
    g.setColour(col::line);
    g.fillRect(r.getX(), r.getBottom() - 1.0f, r.getWidth(), 1.0f);
}

void footerBg(Graphics& g, Rectangle<float> r) {
    g.setColour(Colour(0xff090a0d));
    g.fillRect(r);
    g.setColour(col::line);
    g.fillRect(r.getX(), r.getY(), r.getWidth(), 1.0f);
}

// Each icon's outline, left to right: -1 bottom, 1 top
static Path legendIcon(LegendIcon icon, Rectangle<float> box) {
    Path p;
    const auto draw = [&](std::initializer_list<float> heights, bool smooth = true) {
        float xs[24], ys[24];
        jassert(heights.size() <= std::size(xs));
        int n = 0;
        for (const float h : heights) {
            xs[n] = box.getX() + box.getWidth() * (float) n / (float) (heights.size() - 1);
            ys[n++] = box.getCentreY() - h * box.getHeight() * 0.5f;
        }
        if (smooth) smoothLines(p, xs, ys, n);
        else for (int i = 0; i < n; ++i) i == 0 ? p.startNewSubPath(xs[i], ys[i]) : p.lineTo(xs[i], ys[i]);
    };
    switch (icon) {
        case LegendIcon::sub:       draw({ 0, 0.7f, 1, 0.7f, 0, -0.7f, -1, -0.7f, 0, 0.7f, 1, 0.7f, 0 }); break;
        case LegendIcon::top:       draw({ 0, 0.35f, -0.4f, 1, -0.9f, 0.45f, -0.3f, 0.8f, -1, 0.5f, -0.3f, 0 }, false); break;
        case LegendIcon::spectrum:  draw({ -1, -0.7f, -0.1f, 0.2f, -0.2f, 0.1f, 1, 0.1f, -0.3f, 0, 0.5f, -0.1f, -0.6f, -1 }); break;
        case LegendIcon::tamed:     draw({ -1, -0.7f, -0.1f, 0.2f, 0, 0.05f, 0.2f, 0.05f, -0.15f, -0.1f, 0, -0.2f, -0.6f, -1 }); break;
        case LegendIcon::cut:       draw({ 1, 1, 1, 0.8f, -0.2f, -1, -0.2f, 0.8f, 1, 1, 1 }); break;
        case LegendIcon::wave:      draw({ 0, 1, 0, -1, 0, 1, 0, -1, 0, 1, 0, -1, 0 }); break;
        case LegendIcon::ducked:    draw({ 0, 0.12f, 0, -0.2f, 0, 0.4f, 0, -0.65f, 0, 0.9f, 0, -1, 0 }); break;
        case LegendIcon::kick:      draw({ 0, 1, -1, 0.75f, 0.1f, -0.6f, -0.35f, 0.25f, 0.35f, 0.05f, -0.15f, -0.1f, 0 }); break;
        case LegendIcon::duckCurve: draw({ -1, -1, -1, -0.85f, -0.3f, 0.4f, 0.85f, 1, 1, 1 }); break;
        case LegendIcon::riser:     draw({ 0, 0.05f, -0.08f, 0.14f, -0.2f, 0.3f, -0.42f, 0.56f, -0.72f, 0.88f, -1, 1 }, false); break;
        case LegendIcon::hit:       draw({ 0, 1, -1, 0.75f, -0.6f, 0.45f, -0.35f, 0.25f, -0.18f, 0.12f, -0.06f, 0 }, false); break;
        case LegendIcon::clash: // two waves pulling against each other
            for (const float s : { 1.0f, -1.0f }) draw({ 0, 0.7f * s, s, 0.7f * s, 0, -0.7f * s, -s, -0.7f * s, 0, 0.7f * s, s, 0.7f * s, 0 });
            break;
        case LegendIcon::range: // the two cut lines with their drag handles
            for (const float x : { box.getX() + 4.0f, box.getRight() - 4.0f }) {
                p.startNewSubPath(x, box.getY());
                p.lineTo(x, box.getBottom() - 4.0f);
                p.addEllipse(x - 2.0f, box.getBottom() - 4.0f, 4.0f, 4.0f);
            }
            break;
    }
    return p;
}

void legend(Graphics& g, float x, float y, std::initializer_list<LegendItem> items) {
    constexpr float width = 22.0f, height = 11.0f;
    const auto f = sans(10.5f, 500, 0.08f);
    for (const auto& [c, icon, label] : items) {
        g.setColour(c);
        g.strokePath(legendIcon(icon, { x, y + 1.5f, width, height }), PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
        const float w = textWidth(f, label);
        text(g, label, { x + width + 8.0f, y, w + 4.0f, 14.0f }, f, col::ink2, Justification::centredLeft);
        x += width + 8.0f + w + 20.0f;
    }
}

// canvas angle (from +x, clockwise with y down) -> JUCE arc angle (from 12 o'clock, clockwise)
static float arcAngle(float a) { return a + MathConstants<float>::halfPi; }

void knobFace(Graphics& g, Point<float> tl, float size, float n, bool hero) {
    const float cx = tl.x + size / 2, cy = tl.y + size / 2, pi = MathConstants<float>::pi;
    const float a0 = pi * 0.75f, a1 = pi * 2.25f, ac = a0 + n * (a1 - a0);
    const float rArc = size * 0.415f, rCap = size * 0.30f;
    const int nt = hero ? 25 : 13, major = hero ? 6 : 3;
    for (int i = 0; i < nt; ++i) {
        const float a = a0 + (float) i / (float) (nt - 1) * (a1 - a0);
        const bool mj = i % major == 0;
        const float r0 = size * 0.465f, r1 = size * (mj ? 0.5f : 0.488f);
        g.setColour(col::white(mj ? 0.30f : 0.12f));
        g.drawLine(cx + std::cos(a) * r0, cy + std::sin(a) * r0, cx + std::cos(a) * r1, cy + std::sin(a) * r1, 1.0f);
    }
    auto arc = [&](float from, float to, float width, Colour c) {
        Path p;
        p.addCentredArc(cx, cy, rArc, rArc, 0.0f, arcAngle(from), arcAngle(to), true);
        g.setColour(c);
        g.strokePath(p, PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded));
    };
    arc(a0, a1, size * 0.034f, col::white(0.075f));
    if (n > 0.004f) {
        arc(a0, ac, size * 0.095f, col::cryoA(0.16f));
        arc(a0, ac, size * 0.034f, col::cryo);
    }
    auto circle = [&](float x, float y, float r) { return Rectangle<float>(2 * r, 2 * r).withCentre({ x, y }); };
    // bezel + soft drop shadow
    g.setColour(col::black(0.55f));
    g.fillEllipse(circle(cx, cy + size * 0.02f, rCap + size * 0.045f));
    g.setColour(Colour(0xff07080b));
    g.fillEllipse(circle(cx, cy, rCap + size * 0.03f));
    // anodised cap (canvas: radial from (cx-.3r, cy-.45r, .05r) to (cx, cy, r))
    ColourGradient base(Colour(0xff3a404c), cx - rCap * 0.3f, cy - rCap * 0.45f, Colour(0xff101217), cx - rCap * 0.3f + rCap * 1.45f, cy - rCap * 0.45f, true);
    base.addColour(0.55, Colour(0xff1d2129));
    g.setGradientFill(base);
    g.fillEllipse(circle(cx, cy, rCap));
    { // brushed sheen: conic gradient from -45 deg
        Graphics::ScopedSaveState ss(g);
        Path cap;
        cap.addEllipse(circle(cx, cy, rCap));
        g.reduceClipRegion(cap);
        static const float stops[9][2] = { { 0, 0.13f }, { 0.125f, -0.12f }, { 0.25f, 0.05f }, { 0.375f, -0.16f }, { 0.5f, 0.12f },
                                           { 0.625f, -0.12f }, { 0.75f, 0.04f }, { 0.875f, -0.16f }, { 1, 0.13f } };
        constexpr int kSlices = 96;
        for (int i = 0; i < kSlices; ++i) {
            const float t = ((float) i + 0.5f) / kSlices;
            int k = 0;
            while (k < 7 && t > stops[k + 1][0]) ++k;
            const float e = (t - stops[k][0]) / (stops[k + 1][0] - stops[k][0]);
            const float v = stops[k][1] + (stops[k + 1][1] - stops[k][1]) * e;
            // canvas interpolates the premultiplied rgba stops; white <-> black through transparent
            g.setColour(v > 0 ? col::white(v) : col::black(-v));
            const float s0 = -pi / 4 + 2 * pi * (float) i / kSlices, s1 = s0 + 2 * pi / kSlices + 0.01f;
            Path wedge;
            wedge.addPieSegment(circle(cx, cy, rCap + 1), arcAngle(s0), arcAngle(s1), 0.0f);
            g.fillPath(wedge);
        }
    }
    g.setColour(col::white(0.022f));
    for (float r = rCap * 0.25f; r < rCap * 0.95f; r += rCap * 0.13f) g.drawEllipse(circle(cx, cy, r), 1.0f);
    ColourGradient rim(col::white(0.32f), 0, cy - rCap, col::black(0.6f), 0, cy + rCap, false);
    rim.addColour(0.5, col::white(0.06f));
    g.setGradientFill(rim);
    g.drawEllipse(circle(cx, cy, rCap - 0.5f), 1.2f);
    g.setColour(Colour(0xfff4f8fc));
    g.drawLine({ cx + std::cos(ac) * rCap * 0.3f, cy + std::sin(ac) * rCap * 0.3f, cx + std::cos(ac) * rCap * 0.86f, cy + std::sin(ac) * rCap * 0.86f },
               size * 0.034f);
}

const char* const kIconSave = "M3 2.5h8l2.5 2.5v8.5H2.5V2.5z M5 2.5v3.5h5V2.5M5 13.5V9.5h6v4";
const char* const kIconUndo = "M5.5 4L2.5 7l3 3 M2.8 7H10a3.5 3.5 0 010 7H7";
const char* const kIconRedo = "M10.5 4l3 3-3 3 M13.2 7H6a3.5 3.5 0 000 7h3";
Path icon(const char* d) { return Drawable::parseSVGPath(d); }

// ------------------------------------------------------------------------------------- behaviour

void Binding::bind(APVTS& s, const String& id, std::function<void()> onChange, UndoManager* u) {
    param = s.getParameter(id);
    jassert(param != nullptr);
    undo = u;
    state = &s;
    attach = std::make_unique<ParameterAttachment>(*param, [cb = std::move(onChange)](float) { if (cb) cb(); }, undo);
    attach->sendInitialUpdate();
}
void Binding::begin() { if (attach) attach->beginGesture(); }
void Binding::setNorm(float n) {
    if (!attach) return;
    attach->setValueAsPartOfGesture(param->convertFrom0to1(jlimit(0.0f, 1.0f, n)));
    // The APVTS copies changed parameters into its tree on a timer, through its own UndoManager.
    // Writing the value there first, without one, leaves it nothing to record.
    if (undo == nullptr && state->undoManager != nullptr)
        if (auto t = state->state.getChildWithProperty("id", param->getParameterID()); t.isValid())
            t.setProperty("value", state->getRawParameterValue(param->getParameterID())->load(), nullptr);
}
void Binding::end() { if (attach) attach->endGesture(); }

// --------------------------------------------------------------------------- hover and menu rows

constexpr double hoverMs = 120.0;

void HoverFade::highlight(int index) {
    if (target == index) return;
    target = index;
    for (auto& level : levels) level.from = level.value;
    if (!owner.isShowing() || reduceMotion()) {
        update(1.0f);
    } else {
        started = Time::getMillisecondCounterHiRes();
        if (!isTimerRunning()) startTimer(17);
    }
}

void HoverFade::timerCallback() {
    const auto elapsed = Time::getMillisecondCounterHiRes() - started;
    update(owner.isShowing() ? jlimit(0.0f, 1.0f, (float) (elapsed / hoverMs)) : 1.0f);
}

void HoverFade::update(float t) {
    const float ease = t * (2.0f - t);
    for (int i = 0; i < (int) levels.size(); ++i) {
        auto& level = levels[(size_t) i];
        level.value = jmap(ease, level.from, i == target ? 1.0f : 0.0f);
    }
    if (t >= 1.0f) stopTimer();
    owner.repaint();
}

namespace {
class MenuRow final : public PopupMenu::CustomComponent {
public:
    explicit MenuRow(int h) : rowHeight(h) { setInterceptsMouseClicks(false, false); }

    void getIdealSize(int& w, int& h) override {
        if (const auto* row = getItem())
            getLookAndFeel().getIdealPopupMenuItemSize(row->text, false, rowHeight, w, h);
    }

    void paint(Graphics& g) override {
        const auto* row = getItem();
        if (row == nullptr) return;
        // JUCE repaints when the highlight changes, including keyboard navigation.
        hover.highlight(isItemHighlighted() ? 0 : -1);
        const auto a = hover.amount();
        const auto ink = findColour(PopupMenu::textColourId).interpolatedWith(findColour(PopupMenu::highlightedTextColourId), a);
        if (a > 0) {
            g.setColour(findColour(PopupMenu::highlightedBackgroundColourId).withMultipliedAlpha(a));
            g.fillRoundedRectangle(getLocalBounds().toFloat().reduced(1), 3);
        }
        getLookAndFeel().drawPopupMenuItem(g, getLocalBounds(), false, row->isEnabled, false, row->isTicked,
                                           false, row->text, row->shortcutKeyDescription, row->image.get(), &ink);
    }

private:
    const int rowHeight;
    HoverFade hover { *this };
};
} // namespace

void animateMenuItems(PopupMenu& menu, int rowHeight) {
    if (reduceMotion()) return;
    for (PopupMenu::MenuItemIterator it(menu); it.next();) {
        auto& row = it.getItem();
        if (row.itemID > 0 && row.isEnabled && !row.isSectionHeader && !row.isSeparator
            && row.subMenu == nullptr && row.customComponent == nullptr)
            row.customComponent = new MenuRow(rowHeight);
    }
}

void MenuBox::showPopup() {
    // ComboBox copies its menu for the async popup. Keep live row components out of the stored list.
    auto& menu = *getRootMenu();
    auto original = menu;
    animateMenuItems(menu, getHeight() - 2);
    ComboBox::showPopup();
    menu = std::move(original);
}

// ------------------------------------------------------------------------------------------- Seg

Seg::Seg(StringArray l, Style s) : labels(std::move(l)), style(s) { setBufferedToImage(true); }

void Seg::attach(APVTS& s, const String& id, UndoManager* undo) {
    b.bind(s, id, [this] { repaint(); }, undo);
    current = [this] { return roundToInt(b.value()); };
    pick = [this](int i) { b.setValue((float) i); };
}

static Font segFont(const Seg::Style& s) { return s.mono ? mono(s.fontPx, s.weight, s.tracking) : sans(s.fontPx, s.weight, s.tracking); }

float Seg::naturalWidth() const {
    if (fixedW > 0) return fixedW;
    float w = 2 + 2 + 2 * (float) (labels.size() - 1); // border + padding, gaps
    for (auto& l : labels) w += textWidth(segFont(style), l) + 2 * style.padX + 2;
    return w;
}

// Measure labels once per layout. Hit-testing and fade frames share the same rectangles.
void Seg::resized() {
    const auto f = segFont(style);
    const auto n = labels.size();
    items.clear();
    float x = 3;
    for (int i = 0; i < n; ++i) {
        const float w = fixedW > 0 ? ((float) getWidth() - 6 - 2 * (float) (n - 1)) / (float) n
                                   : textWidth(f, labels[i]) + 2 * style.padX + 2;
        items.emplace_back(x, 3, w, (float) getHeight() - 6);
        x += w + 2;
    }
}

int Seg::itemAt(Point<float> p) const {
    for (int i = 0; i < (int) items.size(); ++i) if (items[(size_t) i].expanded(1, 3).contains(p)) return i;
    return -1;
}

void Seg::paint(Graphics& g) {
    segFrame(g, getLocalBounds().toFloat());
    const int on = current ? current() : -1;
    const auto f = segFont(style);
    for (int i = 0; i < (int) items.size(); ++i)
        segItem(g, items[(size_t) i], labels[i], f, lit ? lit(i) : i == on, hover.amount(i));
}

void Seg::mouseUp(const MouseEvent& e) {
    const int i = itemAt(e.position);
    if (i < 0 || !getLocalBounds().toFloat().contains(e.position)) return;
    if (!lit && current && current() == i) return;
    if (pick) pick(i);
    repaint();
}

// ---------------------------------------------------------------------------------------- Button

Button::Button(String l, Style s) : label(std::move(l)), style(s) { setBufferedToImage(true); }
Button::Button(Path p, float w, float h, bool inGroup) : iconPath(std::move(p)), iconW(w) {
    style.height = h;
    style.inGroup = inGroup;
    setBufferedToImage(true);
}

void Button::attach(APVTS& s, const String& id, UndoManager* u) {
    b.bind(s, id, [this] { repaint(); }, u);
    isOn = [this] { return b.value() > 0.5f; };
    onClick = [this] { b.setValue(b.value() > 0.5f ? 0.0f : 1.0f); };
}

float Button::naturalWidth() const {
    if (iconW > 0) return iconW;
    return textWidth(sans(style.fontPx, 500, 0.06f), label) + 2 * style.padX + 2 + (style.dot ? 6 + style.gap : 0);
}

void Button::paint(Graphics& g) {
    const bool on = isOn && isOn();
    const auto r = getLocalBounds().toFloat();
    btnFrame(g, r, on, hover.amount(), style.inGroup);
    const Colour ink = on ? col::cryoHi : col::ink2.interpolatedWith(col::ink1, hover.amount());
    if (iconW > 0) {
        auto p = iconPath;
        p.applyTransform(AffineTransform::scale(14.0f / 16.0f).translated(r.getCentreX() - 7, r.getCentreY() - 7));
        g.setColour(ink);
        g.strokePath(p, PathStrokeType(1.25f * 14.0f / 16.0f, PathStrokeType::mitered, PathStrokeType::butt));
        return;
    }
    float x = 1 + style.padX;
    if (style.dot) {
        dot(g, { x + 3, r.getCentreY() }, on);
        x += 6 + style.gap;
    }
    text(g, label, { x, 0, r.getRight() - x, r.getHeight() }, sans(style.fontPx, 500, 0.06f), ink, Justification::centredLeft);
}

void Button::mouseUp(const MouseEvent& e) {
    if (getLocalBounds().toFloat().contains(e.position) && onClick) onClick();
    repaint();
}

// ------------------------------------------------------------------------------------------ Knob

ValueEntry::ValueEntry(Component& owner, Binding& bound, Font font, Justification j) : b(bound) {
    setFont(font);
    setJustificationType(j);
    setEditable(false, false, false);
    setColour(Label::textColourId, Colours::transparentBlack);
    setColour(Label::textWhenEditingColourId, col::ink1);
    setColour(TextEditor::backgroundColourId, col::well);
    setColour(TextEditor::highlightColourId, col::cryoA(0.35f));
    setColour(TextEditor::highlightedTextColourId, col::ink1);
    setColour(TextEditor::outlineColourId, col::cryoA(0.45f));
    setColour(TextEditor::focusedOutlineColourId, col::cryoA(0.45f));
    setColour(CaretComponent::caretColourId, col::cryo);
    owner.addChildComponent(this);
    onTextChange = [this] {
        if (b.param == nullptr || !getText().containsAnyOf("0123456789")) return;
        float v = b.param->convertFrom0to1(b.param->getValueForText(getText()));
        if (limit != nullptr) v = limit(v);
        b.setValue(v);
    };
}

void ValueEntry::open(Rectangle<float> where) {
    if (b.param == nullptr) return;
    setBounds(where.getSmallestIntegerContainer());
    setText(b.param->getCurrentValueAsText(), dontSendNotification);
    setVisible(true);
    showEditor();
}

void ValueEntry::editorShown(TextEditor* ed) {
    ed->setJustification(getJustificationType());
    ed->setBorder({});
    ed->setIndents(2, 0);
    ed->selectAll();
}

void ValueEntry::editorAboutToBeHidden(TextEditor*) { setVisible(false); }

Knob::Knob(String l, float s, bool h) : label(std::move(l)), size(s), hero(h), entry(*this, b, mono(h ? 13.5f : 12, 500), Justification::centred) {
    setMouseCursor(MouseCursor::UpDownResizeCursor);
    setBufferedToImage(true); // macOS merges dirty rects, so the deck is redrawn under every animated view
}

void Knob::attach(APVTS& s, const String& id, UndoManager* u) { b.bind(s, id, [this] { repaint(); }, u); }

float Knob::preferredHeight() const { return hero ? 14 + 4 + size + 4 + 18 : 14 + 5 + size + 5 + 15; }

Rectangle<float> Knob::valueRect() const {
    const float gap = hero ? 4.0f : 5.0f;
    return { 0, 14 + gap + size + gap, (float) getWidth(), hero ? 18.0f : 15.0f };
}

void Knob::paint(Graphics& g) {
    const float w = (float) getWidth(), gap = hero ? 4.0f : 5.0f;
    const auto lf = hero ? sans(11, 400, 0.12f) : sans(10.5f, 500, 0.1f);
    text(g, label, { 0, 0, w, 14 }, lf, hero ? Colour(0xffc4cddb) : col::ink2);
    knobFace(g, { (w - size) / 2, 14 + gap }, size, b.norm(), hero);
    const String v = valueText ? valueText() : (b.param != nullptr ? b.param->getCurrentValueAsText() : String());
    text(g, v, valueRect().expanded(20, 0), mono(hero ? 13.5f : 12, 500), col::ink1);
}

void Knob::mouseDown(const MouseEvent&) { dragNorm = b.norm(); lastTotal = 0; b.begin(); }

void Knob::mouseDrag(const MouseEvent& e) {
    // the HTML adds dy / (Shift ? 700 : 200) per pointer move (design px), so Shift can change
    // mid-drag; the position is kept unsnapped here so fine moves on stepped parameters still add up
    const float total = -(float) e.getDistanceFromDragStartY();
    dragNorm = jlimit(0.0f, 1.0f, dragNorm + (total - lastTotal) / (e.mods.isShiftDown() ? 700.0f : 200.0f));
    lastTotal = total;
    b.setNorm(dragNorm);
}

void Knob::mouseUp(const MouseEvent& e) {
    b.end();
    if (!e.mouseWasDraggedSinceMouseDown() && valueRect().contains(e.position)) entry.open(valueRect());
}

void Knob::mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) {
    if (w.deltaY == 0.0f) return;
    b.begin();
    b.setNorm(b.norm() + (w.deltaY > 0 ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.004f : 0.02f));
    b.end();
}

// ------------------------------------------------------------------------------------- FooterBar

FooterBar::FooterBar(String l, bool bi) : label(std::move(l)), bipolar(bi), entry(*this, b, mono(11.5f, 500), Justification::centredLeft) { setMouseCursor(MouseCursor::LeftRightResizeCursor); setBufferedToImage(true); }

void FooterBar::attach(APVTS& s, const String& id, UndoManager* u) { b.bind(s, id, [this] { repaint(); }, u); }

float FooterBar::trackX() const { return textWidth(sans(10.5f, 500, 0.1f), label) + 9; }
float FooterBar::naturalWidth() const { return trackX() + 72 + 9 + 48; }

Rectangle<float> FooterBar::valueRect() const { return { trackX() + 72 + 9, (float) getHeight() / 2 - 7.5f, 60, 15 }; }

void FooterBar::paint(Graphics& g) {
    const float h = (float) getHeight(), cy = h / 2, tx = trackX();
    text(g, label, { 0, cy - 7, tx, 14 }, sans(10.5f, 500, 0.1f), col::ink3, Justification::centredLeft);
    const Rectangle<float> track(tx, cy - 3, 72, 6);
    g.setColour(Colour(0xff040507));
    g.fillRoundedRectangle(track, 3);
    { // inset 0 1px 2px rgba(0,0,0,.8)
        Graphics::ScopedSaveState ss(g);
        Path p; p.addRoundedRectangle(track, 3);
        g.reduceClipRegion(p);
        g.setGradientFill(ColourGradient(col::black(0.8f), 0, track.getY(), col::black(0.0f), 0, track.getY() + 3, false));
        g.fillRect(track);
    }
    border(g, track, 3, col::white(0.08f));
    const auto in = track.reduced(1);
    const float n = b.norm();
    if (bipolar) {
        g.setColour(col::white(0.22f));
        g.fillRect(in.getX() + in.getWidth() * 0.5f, in.getY() - 3, 1.0f, in.getHeight() + 6);
    }
    const float f0 = bipolar ? jmin(0.5f, n) : 0.0f, f1 = bipolar ? jmax(0.5f, n) : n;
    if (f1 > f0) {
        const Rectangle<float> fill(in.getX() + f0 * in.getWidth(), in.getY(), (f1 - f0) * in.getWidth(), in.getHeight());
        g.setGradientFill(ColourGradient(col::cryoA(0.35f), fill.getX(), 0, col::cryo, fill.getRight(), 0, false));
        g.fillRoundedRectangle(fill, 3);
    }
    g.setColour(col::white(0.18f));
    for (float x = 0; x < in.getWidth(); x += 17.75f) g.fillRect(in.getX() + std::floor(x), in.getY() + 7, 1.0f, 3.0f);
    const Rectangle<float> tip(in.getX() + n * in.getWidth() - 1, in.getY() - 3, 2, 10);
    g.setColour(col::rgba(200, 236, 255, 0.25f));
    g.fillRoundedRectangle(tip.expanded(2.5f), 3);
    g.setColour(Colours::white);
    g.fillRoundedRectangle(tip, 1);
    const String v = valueText ? valueText() : b.param->getCurrentValueAsText();
    text(g, v, valueRect(), mono(11.5f, 500), col::ink1, Justification::centredLeft);
}

void FooterBar::mouseDown(const MouseEvent& e) {
    onValue = e.position.x >= valueRect().getX() - 4;
    if (onValue) return;
    b.begin();
    mouseDrag(e);
}
void FooterBar::mouseDrag(const MouseEvent& e) { if (!onValue) b.setNorm((e.position.x - trackX()) / 72.0f); }
void FooterBar::mouseUp(const MouseEvent&) { if (onValue) entry.open(valueRect().getIntersection(getLocalBounds().toFloat())); else b.end(); }

// ------------------------------------------------------------------------------------------ Leds

Leds::Leds(cua::OutputLevel& l) : level(l) { setInterceptsMouseClicks(false, false); }

void Leds::step(float dt) {
    bool changed = false;
    for (int c = 0; c < 2; ++c) {
        const float lv = Decibels::gainToDecibels(level.take(c), -120.0f);
        lvl[c] += (lv - lvl[c]) * (lv > lvl[c] ? 1.0f - std::exp(-dt / 0.01f) : 1.0f - std::exp(-dt / 0.3f));
        const int n = roundToInt(jlimit(0.0f, 1.0f, (lvl[c] + 48.0f) / 48.0f) * 12.0f);
        changed |= n != lit[c];
        lit[c] = n;
    }
    if (changed) repaint();
}

void Leds::paint(Graphics& g) {
    for (int row = 0; row < 2; ++row)
        for (int c = 0; c < 12; ++c) {
            const Rectangle<float> r((float) c * 6.0f, (float) row * 6.0f, 4, 3);
            if (c < lit[row]) {
                const Colour k = c >= 11 ? Colour(0xffff5a6a) : c >= 9 ? Colour(0xfff2c14e) : col::cryo;
                if (c < 9) { g.setColour(col::cryoA(0.6f * 0.3f)); g.fillRoundedRectangle(r.expanded(1.5f), 2); }
                g.setColour(k);
            } else {
                g.setColour(col::white(0.09f));
            }
            g.fillRoundedRectangle(r, 1);
        }
}

// ---------------------------------------------------------------------------------------- ABSlots

ABSlots::ABSlots(APVTS& s, cua::PresetSource& p) : apvts(s), presets(p) {}

std::vector<std::pair<String, float>> ABSlots::capture() const {
    std::vector<std::pair<String, float>> v;
    for (auto* prm : apvts.processor.getParameters())
        if (auto* r = dynamic_cast<RangedAudioParameter*>(prm))
            if (!presets.excludes(r->getParameterID())) v.emplace_back(r->getParameterID(), r->convertFrom0to1(r->getValue()));
    return v;
}

void ABSlots::select(int to) {
    if (to == cur) return;
    slots[cur] = capture();
    if (slots[to].empty()) slots[to] = slots[cur];
    presets.restoreSnapshot(slots[to]);
    cur = to;
}

// -------------------------------------------------------------------------------------- PresetBox

PresetBox::PresetBox(cua::PresetSource& p) : presets(p) { setBufferedToImage(true); startTimerHz(10); timerCallback(); }

void PresetBox::timerCallback() {
    const auto t = presets.name().toUpperCase() + (presets.edited() ? " *" : "");
    if (t != shown) { shown = t; repaint(); }
}

void PresetBox::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    g.setColour(Colour(0xff07080b));
    g.fillRoundedRectangle(r, 5);
    border(g, r, 5, col::white(0.10f));
    for (int i : { 0, 2 }) {
        const Rectangle<float> box(i == 0 ? 5 : r.getWidth() - 29, (r.getHeight() - 24) / 2, 24, 24);
        const auto a = hover.amount(i);
        if (a > 0) { g.setColour(col::white(0.05f * a)); g.fillRoundedRectangle(box, 3); }
        text(g, String::fromUTF8(i == 0 ? "\xe2\x80\xb9" : "\xe2\x80\xba"), box, sans(14), col::ink3.interpolatedWith(col::ink1, a));
    }
    if (hover.amount(1) > 0) {
        g.setColour(col::white(0.05f * hover.amount(1)));
        g.fillRoundedRectangle(r.reduced(30, 3), 3);
    }
    const auto f = mono(11.5f, 500, 0.05f);
    String s = shown;
    while (s.length() > 2 && textWidth(f, s) > 160) s = s.dropLastCharacters(2) + String::fromUTF8("\xe2\x80\xa6");
    text(g, s, r.reduced(30, 0), f, col::ink1);
}

void PresetBox::mouseUp(const MouseEvent& e) {
    const int delta = zone(e.position.x) - 1;
    if (delta != 0) step(delta);
    else showMenu();
}

void PresetBox::step(int delta) {
    const auto user = presets.userPresets();
    const int nf = presets.numFactory(), total = nf + user.size();
    if (total == 0) return;
    int cur = presets.factoryIndex();
    if (cur < 0) {
        cur = 0;
        for (int i = 0; i < user.size(); ++i)
            if (user[i].getFileNameWithoutExtension() == presets.name()) cur = nf + i;
    }
    const int nxt = ((cur + delta) % total + total) % total;
    if (nxt < nf) presets.loadFactory(nxt);
    else presets.loadUser(user[nxt - nf]);
    timerCallback();
}

void PresetBox::showMenu() {
    PopupMenu m;
    String lastCat;
    for (int i = 0; i < presets.numFactory(); ++i) {
        const auto cat = presets.factoryCategory(i);
        if (cat != lastCat) { m.addSectionHeader(cat); lastCat = cat; }
        m.addItem(i + 1, presets.factoryName(i), true, presets.factoryIndex() == i);
    }
    const auto user = presets.userPresets();
    m.addSectionHeader("Your presets");
    if (user.isEmpty()) m.addItem(-1, "(none saved yet)", false);
    for (int i = 0; i < user.size(); ++i)
        m.addItem(10000 + i, user[i].getFileNameWithoutExtension(), true,
                  presets.factoryIndex() < 0 && presets.name() == user[i].getFileNameWithoutExtension());
    m.addSeparator();
    m.addItem(20000, "Save as...");
    m.addItem(20001, "Show presets folder");
    animateMenuItems(m);
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this), [this, user, safe = Component::SafePointer<PresetBox>(this)](int r) {
        if (safe == nullptr) return;
        if (r >= 1 && r <= presets.numFactory()) presets.loadFactory(r - 1);
        else if (r >= 10000 && r < 10000 + user.size()) presets.loadUser(user[r - 10000]);
        else if (r == 20000) save();
        else if (r == 20001) { auto folder = presets.userFolder(); folder.createDirectory(); folder.revealToUser(); }
        timerCallback();
    });
}

void PresetBox::save() {
    if (saveDialog != nullptr) return;
    saveDialog = std::make_unique<AlertWindow>("Save preset", "Name your preset. It will appear under \"Your presets\".", MessageBoxIconType::NoIcon, this);
    auto* dlg = saveDialog.get();
    saveDialog->addTextEditor("name", presets.factoryIndex() > 0 ? presets.name() + " (mine)" : presets.name());
    saveDialog->addButton("Save", 1, KeyPress(KeyPress::returnKey));
    saveDialog->addButton("Cancel", 0, KeyPress(KeyPress::escapeKey));
    saveDialog->enterModalState(true, ModalCallbackFunction::create([this, dlg, safe = Component::SafePointer<PresetBox>(this)](int result) {
        if (safe == nullptr) return;
        if (result == 1 && saveDialog.get() == dlg && !presets.saveUser(saveDialog->getTextEditorContents("name")))
            AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Couldn't save", "Check the name and try again.");
        MessageManager::callAsync([safe, dlg] { if (safe != nullptr && safe->saveDialog.get() == dlg) safe->saveDialog.reset(); });
        timerCallback();
    }));
}

// ----------------------------------------------------------------------------------------- Header

Header::Header(const char* svg, int bytes, UndoManager& u)
    : logo(Drawable::createFromImageData(svg, static_cast<size_t>(bytes))), abSeg({ "A", "B" }, {}),
      saveBtn(icon(kIconSave)), undoBtn(icon(kIconUndo), 30, 28, true), redoBtn(icon(kIconRedo), 30, 28, true), undo(u) {
    jassert(logo != nullptr);
    undoBtn.setTooltip("Undo");
    undoBtn.onClick = [this] { undo.undo(); };
    redoBtn.setTooltip("Redo");
    redoBtn.onClick = [this] { undo.redo(); };
    addAndMakeVisible(undoBtn);
    addAndMakeVisible(redoBtn);
}

Header::Header(const char* svg, int bytes, cua::PresetSource& p, APVTS& s, UndoManager& u) : Header(svg, bytes, u) {
    preset = std::make_unique<PresetBox>(p);
    ab = std::make_unique<ABSlots>(s, p);
    abSeg.current = [this] { return ab->current(); };
    abSeg.pick = [this](int i) { ab->select(i); };
    saveBtn.setTooltip("Save preset");
    saveBtn.onClick = [this] { preset->save(); };
    for (Component* c : std::initializer_list<Component*> { preset.get(), &abSeg, &saveBtn }) addAndMakeVisible(c);
}

void Header::paint(Graphics& g) {
    headerBg(g, getLocalBounds().toFloat());
    if (logo)
        logo->drawWithin(g, { 17, 10.5f, 220, 34 }, RectanglePlacement::xLeft | RectanglePlacement::yMid, 1.0f);
}

void Header::resized() {
    const float cy = 27.5f;
    const float abW = abSeg.naturalWidth(), total = (preset ? 214 + 8 + abW + 8 + 30 + 8 : 0.0f) + 62;
    float x = 579.0f - total / 2;
    auto place = [&](Component& c, float w, float h) { c.setBounds(Rectangle<float>(x, cy - h / 2, w, h).toNearestInt()); x += w + 8; };
    // the HTML's fractional positions round to whole px here
    if (preset) {
        place(*preset, 214, 30);
        place(abSeg, abW, 28);
        place(saveBtn, 30, 28);
    }
    undoBtn.setBounds(Rectangle<float>(x + 1, cy - 14, 30, 28).toNearestInt());
    redoBtn.setBounds(Rectangle<float>(x + 31, cy - 14, 30, 28).toNearestInt());
    grp = Rectangle<float>(x, cy - 15, 62, 30);
    float rx = (float) getWidth() - 16;
    for (size_t i = right.size(); i-- > 0;) {
        const float w = i < rightWidths.size() && rightWidths[i] > 0 ? rightWidths[i] : (float) right[i]->getWidth();
        const float h = (float) right[i]->getHeight() > 0 ? (float) right[i]->getHeight() : 28.0f;
        rx -= w;
        right[i]->setBounds(Rectangle<float>(rx, cy - h / 2, w, h).toNearestInt());
        addAndMakeVisible(right[i]);
        rx -= 10;
    }
}

void Header::paintOverChildren(Graphics& g) {
    // .grp: one 1 px frame round undo / redo, a hairline between them
    g.setColour(col::white(0.08f));
    g.fillRect(grp.getX() + 31, grp.getY() + 1, 1.0f, grp.getHeight() - 2);
    g.setColour(col::white(0.10f));
    g.drawRoundedRectangle(grp.reduced(0.5f), 4.5f, 1.0f);
}

// ----------------------------------------------------------------------------------------- Footer

void Footer::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    footerBg(g, r);
    const auto f = sans(11, 500, 0.2f);
    const String brand = "CHAINED UP AUDIO ";
    const float tw = textWidth(f, brand), starW = 9.0f, cx = r.getCentreX(), cy = 20.5f;
    const float x0 = cx - (tw + starW + 2.2f) / 2;
    text(g, brand, { x0, cy - 7, tw + 4, 14 }, f, col::ink3, Justification::centredLeft);
    // the ✦ (not in Plex): a four-point star
    Path star;
    const float sx = x0 + tw + starW / 2, sy = cy - 0.5f, R = 4.5f, k = 1.1f;
    star.startNewSubPath(sx, sy - R);
    star.quadraticTo(sx + k * 0.3f, sy - k * 0.3f, sx + R, sy);
    star.quadraticTo(sx + k * 0.3f, sy + k * 0.3f, sx, sy + R);
    star.quadraticTo(sx - k * 0.3f, sy + k * 0.3f, sx - R, sy);
    star.quadraticTo(sx - k * 0.3f, sy - k * 0.3f, sx, sy - R);
    star.closeSubPath();
    g.setColour(col::ink3);
    g.fillPath(star);
    g.setColour(col::white(0.09f));
    for (float x : seps) g.fillRect(x, 12.5f, 1.0f, 16.0f);
}

void Footer::resized() {
    const float cy = 20.5f;
    float x = 16;
    for (auto* c : left) {
        c->setBounds(Rectangle<float>(x, cy - 12, (float) c->getWidth(), 24).toNearestInt());
        addAndMakeVisible(c);
        x += (float) c->getWidth() + 6;
    }
    seps.clear();
    float rx = (float) getWidth() - 16;
    for (size_t i = right.size(); i-- > 0;) {
        auto* c = right[i];
        const float w = (float) c->getWidth(), h = (float) c->getHeight();
        rx -= w;
        c->setBounds(Rectangle<float>(rx, cy - h / 2, w, h).toNearestInt());
        addAndMakeVisible(c);
        if (i > 0) { rx -= 14; seps.push_back(rx); rx -= 1 + 14; }
    }
}

void meterBar(Graphics& g, Rectangle<float> box, const String& label, const String& value, float fillFrac, float hold, float ceiling,
              const StringArray& scale) {
    const auto f = sans(10.5f, 500, 0.08f);
    text(g, label, { box.getX(), box.getY(), 160, 14 }, f, col::ink2, Justification::centredLeft);
    text(g, value, { box.getRight() - 100, box.getY(), 100, 14 }, mono(10.5f, 500), col::ink1, Justification::centredRight);
    const Rectangle<float> tr(box.getX(), box.getY() + 19, box.getWidth(), 7);
    g.setColour(Colour(0xff040507));
    g.fillRoundedRectangle(tr, 4);
    {
        Graphics::ScopedSaveState ss(g);
        Path p; p.addRoundedRectangle(tr, 4);
        g.reduceClipRegion(p);
        g.setGradientFill(ColourGradient(col::black(0.8f), 0, tr.getY(), col::black(0), 0, tr.getY() + 3, false));
        g.fillRect(tr);
    }
    g.setColour(col::white(0.07f));
    g.drawRoundedRectangle(tr.reduced(0.5f), 3.5f, 1);
    const auto in = tr.reduced(1); // 271 x 5
    const float gf = jlimit(0.0f, 1.0f, fillFrac);
    if (gf > 0) {
        const Rectangle<float> fill(in.getX(), in.getY(), gf * in.getWidth(), in.getHeight());
        g.setGradientFill(ColourGradient(col::cryoA(0.35f), fill.getX(), 0, col::cryo, fill.getRight(), 0, false));
        g.fillRoundedRectangle(fill, jmin(4.0f, fill.getWidth() / 2));
    }
    if (hold >= 0) {
        g.setColour(col::cryoA(0.85f));
        g.fillRect(in.getX() + hold * in.getWidth(), in.getY(), 1.0f, in.getHeight());
    }
    if (ceiling >= 0) {
        g.setColour(col::white(0.55f));
        g.fillRect(in.getX() + ceiling * in.getWidth(), in.getY() - 4, 1.0f, in.getHeight() + 8);
    }
    const Rectangle<float> tip(in.getX() + gf * in.getWidth() - 1, in.getY() - 2, 2, 9);
    g.setColour(col::rgba(200, 236, 255, 0.25f));
    g.fillRoundedRectangle(tip.expanded(2.5f), 3);
    g.setColour(Colours::white);
    g.fillRoundedRectangle(tip, 1);
    // scale: first left-aligned, last right-aligned, the rest centred on their mark
    const auto sf = mono(9.5f);
    const int n = scale.size();
    const float sy = box.getY() + 32;
    for (int i = 0; i < n; ++i) {
        const float x = tr.getX() + tr.getWidth() * (float) i / (float) jmax(1, n - 1);
        const auto j = i == 0 ? Justification::centredLeft : i == n - 1 ? Justification::centredRight : Justification::centred;
        const Rectangle<float> r = i == 0 ? Rectangle<float>(x, sy, 30, 14) : i == n - 1 ? Rectangle<float>(x - 30, sy, 30, 14) : Rectangle<float>(x - 15, sy, 30, 14);
        text(g, scale[i], r, sf, col::ink3, j);
    }
}

void deckBg(Graphics& g, std::initializer_list<float> dividers) {
    g.setColour(col::deck);
    g.fillRect(Rectangle<float>(1, 491, 1158, 210));
    g.setColour(col::line);
    for (float x : dividers) g.fillRect(x, 491.0f, 1.0f, 210.0f);
}

void panelBorder(Graphics& g, Rectangle<float> r) {
    g.setColour(col::white(0.13f));
    if (panelInTitleBar && r.getY() <= 0.0f) // the panel itself, not a dialog on it
        r = r.withTop(-16.0f);               // top edge and corners fall outside the window
    g.drawRoundedRectangle(r.reduced(0.5f), 7.5f, 1.0f);
}

void stageFreqGrid(Graphics& g, Rectangle<float> pl, const std::function<float(double)>& xOf) {
    g.setColour(col::white(0.026f));
    for (double f : { 30, 40, 60, 70, 80, 90, 300, 400, 600, 700, 800, 900, 3000, 4000, 6000, 7000, 8000, 9000 })
        g.fillRect(std::round(xOf(f)), pl.getY(), 1.0f, pl.getHeight());
    for (double f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) {
        const float x = std::round(xOf(f));
        g.setColour(col::white(0.058f));
        g.fillRect(x, pl.getY(), 1.0f, pl.getHeight());
        const String t = f >= 1000 ? String((int) (f / 1000)) + "k" : String((int) f);
        g.setFont(mono(10.5f));
        g.setColour(col::axis);
        g.drawSingleLineText(t, roundToInt(x + 0.5f), roundToInt(pl.getBottom() + 19), Justification::horizontallyCentred);
    }
    for (int d : { 10, 100, 1000, 10000 })
        for (int m = 1; m < 10; ++m) {
            const int f = d * m;
            if (f < 20 || f > 20000) continue;
            const float len = m == 1 ? 5.0f : m == 5 ? 3.5f : 2.0f;
            g.setColour(col::white(m == 1 ? 0.24f : m == 5 ? 0.15f : 0.08f));
            g.fillRect(std::round(xOf(f)), pl.getBottom() - len, 1.0f, len);
        }
}

void stageLine(Graphics& g, Rectangle<float> pl, float y, bool major) {
    g.setColour(col::white(major ? 0.058f : 0.026f));
    g.fillRect(pl.getX(), std::round(y), pl.getWidth(), 1.0f);
}

void stageScale(Graphics& g, const String& t, float x, float y, Justification j, bool dim) {
    g.setFont(mono(10.5f));
    g.setColour(dim ? col::axis : col::ink2);
    g.drawSingleLineText(t, roundToInt(x), roundToInt(y + 4), j);
}

namespace {
float sstepf(float a, float b, float x) { const float t = jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3 - 2 * t); }
} // namespace

Colour glowLitColour(float a) {
    const float t = sstepf(0, 1, a);
    const auto mix = [t](float from, float to) { return (uint8) (from + (to - from) * t * t); };
    return Colour(mix(72, 240), mix(192, 250), (uint8) 255, sstepf(0.03f, 0.28f, a));
}
Colour glowCoreColour(float a) { return Colours::white.withAlpha(0.98f * sstepf(0.30f, 0.82f, a)); }
Colour glowHaloColour(float a) { return col::cryoA(0.46f * sstepf(0.05f, 0.65f, a)); }
// the thinner (weight < 1) lit line: two half-strength halo passes for a falloff instead of a solid
// band, and a dimmer, cooler core so a sub-pixel white line doesn't shimmer
Colour glowHaloSoftColour(float a) { return col::cryoA(0.24f * sstepf(0.05f, 0.65f, a)); }
Colour glowCoreSoftColour(float a) { return Colour(236, 246, 255).withAlpha(0.82f * sstepf(0.30f, 0.86f, a)); }

ColourGradient activityGradient(Rectangle<float> pl, const float* xs, const float* act, int n, Colour (*fn)(float)) {
    ColourGradient g(fn(act[0]), pl.getX(), 0, fn(act[n - 2]), pl.getRight(), 0, false);
    for (int i = 2; i < n - 2; i += 2) g.addColour(jlimit(0.0f, 1.0f, (xs[i] - pl.getX()) / pl.getWidth()), fn(act[i]));
    return g;
}

void strokeGlow(Graphics& g, const Path& p, float width, Rectangle<float> pl, const float* xs, const float* act, int n) {
    const auto j = PathStrokeType::curved;
    // the prototype adds these ("lighter"); over a near-black well plain blending matches closely
    auto fill = [&](Colour (*fn)(float)) {
        if (act != nullptr) g.setGradientFill(activityGradient(pl, xs, act, n, fn));
        else g.setColour(fn(1.0f));
    };
    fill(glowHaloColour);
    g.strokePath(p, PathStrokeType(8.5f, j, PathStrokeType::rounded));
    fill(glowLitColour);
    g.strokePath(p, PathStrokeType(width + 0.65f, j, PathStrokeType::rounded));
    fill(glowCoreColour);
    g.strokePath(p, PathStrokeType(1.25f, j, PathStrokeType::rounded));
}

void pill(Graphics& g, Rectangle<float> pl, const String& t, float x, float y, int align, float alpha) {
    const auto f = mono(11, 500);
    const float w = textWidth(f, t) + 18, h = 22;
    float bx = align > 0 ? x - w : align == 0 ? x - w / 2 : x;
    bx = jlimit(pl.getX() + 4, jmax(pl.getX() + 4, pl.getRight() - w - 4), bx);
    const Rectangle<float> r(bx, y, w, h);
    g.setColour(col::rgba(9, 11, 15, 0.92f * alpha));
    g.fillRoundedRectangle(r, 4);
    g.setColour(col::white(0.15f * alpha));
    g.drawRoundedRectangle(r, 4, 1);
    text(g, t, r.withTrimmedLeft(9).translated(0, 0.5f), f, Colour(0xffe9eef6).withMultipliedAlpha(alpha), Justification::centredLeft);
}

namespace {
// points first..last of the curve through all n (so a stretch matches the whole curve exactly)
void smoothSpan(Path& p, const float* xs, const float* ys, int n, int first, int last, bool startNew) {
    if (startNew) p.startNewSubPath(xs[first], ys[first]); else p.lineTo(xs[first], ys[first]);
    for (int i = first; i < last; ++i) {
        const int i0 = jmax(0, i - 1), i3 = jmin(n - 1, i + 2);
        // the cubic's midpoint: within 0.1 px of the curve at the spacing displays use (~4 px)
        const float y1 = ys[i] + (ys[i + 1] - ys[i0]) / 6, y2 = ys[i + 1] - (ys[i3] - ys[i]) / 6;
        const float x1 = xs[i] + (xs[i + 1] - xs[i0]) / 6, x2 = xs[i + 1] - (xs[i3] - xs[i]) / 6;
        p.lineTo((xs[i] + 3 * (x1 + x2) + xs[i + 1]) / 8, (ys[i] + 3 * (y1 + y2) + ys[i + 1]) / 8);
        p.lineTo(xs[i + 1], ys[i + 1]);
    }
}
} // namespace

void strokeActive(Graphics& g, Rectangle<float> pl, const float* xs, const float* ys, const float* act, int n, float width, float floor,
                  Colour (*fn)(float)) {
    Path p;
    for (int i = 0; i < n; ++i) {
        if (act[i] <= floor) continue;
        const int first = jmax(0, i - 1);
        while (i < n && act[i] > floor) ++i;
        const int last = jmin(n - 1, i);
        if (last > first) smoothSpan(p, xs, ys, n, first, last, true);
    }
    if (p.isEmpty()) return;
    g.setGradientFill(activityGradient(pl, xs, act, n, fn));
    g.strokePath(p, PathStrokeType(width, PathStrokeType::curved, PathStrokeType::rounded));
}

void strokeGlowCurve(Graphics& g, Rectangle<float> pl, const float* xs, const float* ys, const float* act, int n, float width, bool halo, float weight) {
    // floors: where each pass's colour reaches zero alpha
    if (weight >= 1.0f) {
        if (halo) strokeActive(g, pl, xs, ys, act, n, 8.5f, 0.05f, glowHaloColour);
        strokeActive(g, pl, xs, ys, act, n, width + 0.65f, 0.03f, glowLitColour);
        strokeActive(g, pl, xs, ys, act, n, 1.25f, 0.30f, glowCoreColour);
        return;
    }
    if (halo) {
        strokeActive(g, pl, xs, ys, act, n, 8.5f * weight * 1.5f, 0.05f, glowHaloSoftColour);
        strokeActive(g, pl, xs, ys, act, n, 8.5f * weight * 0.75f, 0.05f, glowHaloSoftColour);
    }
    strokeActive(g, pl, xs, ys, act, n, width + 0.65f * weight, 0.03f, glowLitColour);
    strokeActive(g, pl, xs, ys, act, n, jmax(1.0f, 1.25f * weight), 0.30f, glowCoreSoftColour);
}

void smoothLines(Path& p, const float* xs, const float* ys, int n, bool startNew) { smoothSpan(p, xs, ys, n, 0, n - 1, startNew); }

float litActivity(float inDb, float outDb) {
    // a cut lights only where there is signal to cut (Velvet's plot ends at -78 dB, so it never shows the floor)
    const float cut = jlimit(0.0f, 1.0f, (inDb - outDb) / 4.5f) * sstepf(-84.0f, -60.0f, inDb);
    const float boost = jlimit(0.0f, 1.0f, (outDb - inDb) / 5.0f) * sstepf(-68.0f, -32.0f, jmax(inDb, outDb));
    return jmax(cut, boost);
}

namespace {
// 1 inside, easing to 0 over 32 px towards a light limit that sits inside the plot (plot edges stay hard)
float edgeFade(float x, Rectangle<float> PL, float xLo, float xHi) {
    constexpr float w = 32.0f;
    return (xLo > PL.getX() + 1 ? sstepf(xLo, xLo + w, x) : 1.0f) * (xHi < PL.getRight() - 1 ? 1.0f - sstepf(xHi - w, xHi, x) : 1.0f);
}
Colour crestColour(float a) { return col::rgba(205, 216, 232, 0.62f * sstepf(0.05f, 0.45f, a)); }
} // namespace

void litSpectrum(Graphics& g, Rectangle<float> PL, PocketGlow& pocket, const float* px, const float* yIn, const float* yOut,
                 const float* gainDb, const float* act, int n, float xLo, float xHi, bool processing, float weight) {
    if (n < 2) return;
    Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(PL.toNearestInt());

    Path body; // input body
    body.startNewSubPath(px[0], PL.getBottom());
    smoothLines(body, px, yIn, n, false);
    body.lineTo(px[n - 1], PL.getBottom());
    body.closeSubPath();
    ColourGradient bg(col::rgba(150, 165, 190, 0.11f), 0, PL.getY() + PL.getHeight() * 0.18f, Colours::transparentBlack, 0, PL.getBottom(), false);
    bg.addColour(0.6, col::rgba(120, 135, 160, 0.045f));
    g.setGradientFill(bg);
    g.fillPath(body);

    auto stroke = [&](const float* ys, Colour c, float w) {
        Path p;
        smoothLines(p, px, ys, n);
        g.setColour(c);
        g.strokePath(p, PathStrokeType(w));
    };
    stroke(yIn, col::rgba(154, 166, 186, 0.34f), 1.05f);
    stroke(yOut, processing ? col::rgba(162, 174, 192, 0.58f) : col::rgba(214, 222, 234, 0.85f), 1.35f);

    if (!processing || xHi <= xLo) return;
    g.reduceClipRegion(Rectangle<float>(xLo, PL.getY(), xHi - xLo, PL.getHeight()).toNearestIntEdges());
    // Full-width plots can use the caller's activity directly.
    std::vector<float> faded;
    if (xLo > PL.getX() + 1 || xHi < PL.getRight() - 1) {
        faded.reserve((size_t) n);
        for (int i = 0; i < n; ++i) faded.push_back(act[i] * edgeFade(px[i], PL, xLo, xHi));
        act = faded.data();
    }
    if (std::none_of(act, act + n, [](float a) { return a > 0.0f; })) return;
    strokeActive(g, PL, px, yIn, act, n, 1.2f, 0.05f, crestColour);
    pocket.paint(g, PL, px, yIn, yOut, gainDb, n, xLo, xHi, act, 8.5f * weight, true);
    strokeGlowCurve(g, PL, px, yOut, act, n, 1.6f * weight, false, weight);
}

String hzText(double f) {
    return f >= 1000.0 ? String(f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz" : String(roundToInt(f)) + " Hz";
}

// ---------------------------------------------------------------------------------- passband graph

namespace {
constexpr float kPbW = 272, kPbH = 74;
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
float clampf(float v, float a, float b) { return jlimit(a, b, v); }
float pbX(double f) { return 6 + (float) (std::log(f / kMinHz) / std::log(kMaxHz / kMinHz)) * (kPbW - 12); }
double pbF(float x) { return kMinHz * std::pow(kMaxHz / kMinHz, (double) clampf((x - 6) / (kPbW - 12), 0, 1)); }
} // namespace

PassbandGraph::PassbandGraph(APVTS& s, RangeIds ids, UndoManager* u) {
    auto rp = [this] { repaint(); };
    lo.bind(s, ids.lo, rp, u);
    hi.bind(s, ids.hi, rp, u);
    loOn.bind(s, ids.loOn, rp, u);
    hiOn.bind(s, ids.hiOn, rp, u);
    setMouseCursor(MouseCursor::LeftRightResizeCursor);
    setBufferedToImage(true);
}

void PassbandGraph::repaintOn(APVTS& s, const String& id) {
    watched.push_back(std::make_unique<Binding>());
    watched.back()->bind(s, id, [this] { repaint(); }, nullptr);
}

void PassbandGraph::paint(Graphics& g) {
    // .pb: 274 x 76 box, the 272 x 74 canvas inside its border
    const auto box = getLocalBounds().toFloat();
    g.setColour(col::well);
    g.fillRoundedRectangle(box, 5);
    {
        Graphics::ScopedSaveState ss(g);
        Path clip; clip.addRoundedRectangle(box, 5);
        g.reduceClipRegion(clip);
        g.setGradientFill(ColourGradient(col::black(0.7f), 0, 0, col::black(0), 0, 4, false)); // inset 0 1px 3px
        g.fillRect(box);
    }
    g.setColour(col::white(0.08f));
    g.drawRoundedRectangle(box.reduced(0.5f), 4.5f, 1);
    g.reduceClipRegion(Rectangle<int>(1, 1, (int) kPbW, (int) kPbH));
    g.addTransform(AffineTransform::translation(1, 1));

    g.setColour(col::white(0.05f));
    for (double f : { 100.0, 1000.0, 10000.0 }) g.fillRect(std::round(pbX(f)), 0.0f, 1.0f, kPbH);
    const bool lowOn = loOn.value() > 0.5f, highOn = hiOn.value() > 0.5f;
    const float top = 14, bot = kPbH - 6;
    const double fLo = lowOn ? lo.value() : 0.0, fHi = highOn ? hi.value() : 1e9;
    const bool on = active == nullptr || active();
    const float xLo = lowOn ? pbX(lo.value()) : 6, xHi = highOn ? pbX(hi.value()) : kPbW - 6;
    Path line;
    float xs[141], ys[141];
    for (int i = 0; i <= 140; ++i) {
        xs[i] = 6 + (float) i / 140 * (kPbW - 12);
        ys[i] = bot - (float) (weight != nullptr ? weight(pbF(xs[i]), fLo, fHi) : 1.0) * (bot - top);
        if (i == 0) line.startNewSubPath(xs[i], ys[i]); else line.lineTo(xs[i], ys[i]);
    }
    const PathStrokeType::JointStyle round = PathStrokeType::curved;
    g.setColour(col::rgba(130, 142, 160, 0.42f));
    g.strokePath(line, PathStrokeType(1.25f, round));
    {
    Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(Rectangle<float>(xLo, 0, jmax(0.0f, xHi - xLo), kPbH).toNearestIntEdges());
    Path fill;
    fill.startNewSubPath(xs[0], bot + 6);
    for (int i = 0; i <= 140; ++i) fill.lineTo(xs[i], ys[i]);
    fill.lineTo(xs[140], bot + 6);
    fill.closeSubPath();
    g.setGradientFill(ColourGradient(col::cryoA(on ? 0.30f : 0.08f), 0, top, col::cryoA(0.02f), 0, bot, false));
    g.fillPath(fill);
    g.setColour(col::cryoA(on ? 0.36f : 0.1f));
    g.strokePath(line, PathStrokeType(5.5f, round));
    g.setColour(on ? col::rgba(240, 248, 255, 0.96f) : col::rgba(150, 160, 175, 0.6f));
    g.strokePath(line, PathStrokeType(1.5f, round));
    }
    for (auto [en, f] : { std::pair { lowOn, (double) lo.value() }, std::pair { highOn, (double) hi.value() } }) {
        if (!en) continue;
        const auto c = Rectangle<float>(8, 8).withCentre({ pbX(f), bot - (bot - top) * 0.5f });
        g.setColour(col::well);
        g.fillEllipse(c);
        g.setColour(on ? col::cryo : Colour(0xff5a6270));
        g.drawEllipse(c, 1.5f);
    }
}

void PassbandGraph::mouseDown(const MouseEvent& e) {
    const float x = e.position.x - 1;
    const float dl = loOn.value() > 0.5f ? std::abs(x - pbX(lo.value())) : 1e9f, dh = hiOn.value() > 0.5f ? std::abs(x - pbX(hi.value())) : 1e9f;
    if (dl == 1e9f && dh == 1e9f) return;
    dragging = dl <= dh ? 0 : 1;
    (dragging == 0 ? lo : hi).begin();
}

void PassbandGraph::mouseDrag(const MouseEvent& e) {
    if (dragging < 0) return;
    auto& edge = dragging == 0 ? lo : hi;
    const float other = dragging == 0 ? (hiOn.value() > 0.5f ? hi.value() : 0.f) : (loOn.value() > 0.5f ? lo.value() : 0.f);
    const float hz = limitRangeEdge(dragging == 1, (float) pbF(e.position.x - 1), other);
    edge.setNorm(edge.param->convertTo0to1(hz));
}

void PassbandGraph::mouseUp(const MouseEvent&) {
    if (dragging >= 0) (dragging == 0 ? lo : hi).end();
    dragging = -1;
}

// ------------------------------------------------------------------------------------- readouts

RangeReadout::RangeReadout(APVTS& s, RangeIds ids, bool h, UndoManager* u) : high(h), entry(*this, b, mono(12, 500), Justification::centred) {
    auto rp = [this] { repaint(); };
    b.bind(s, h ? ids.hi : ids.lo, rp, u);
    on.bind(s, h ? ids.hiOn : ids.loOn, rp, u);
    other.bind(s, h ? ids.lo : ids.hi, nullptr, u);
    otherOn.bind(s, h ? ids.loOn : ids.hiOn, nullptr, u);
    entry.limit = [this](float hz) { return limited(hz); };
    setMouseCursor(MouseCursor::UpDownResizeCursor);
}

void RangeReadout::paint(Graphics& g) {
    const float w = (float) getWidth();
    text(g, high ? "HIGH" : "LOW", { 0, 0, w, 14 }, sans(10.5f, 500, 0.1f), col::ink2);
    text(g, hzText(b.value()), { 0, 16, w, 15 }, mono(12, 500), on.value() > 0.5f ? col::ink1 : col::ink4);
}

void RangeReadout::mouseDown(const MouseEvent&) { dragNorm = b.norm(); lastTotal = 0; b.begin(); }

void RangeReadout::mouseDrag(const MouseEvent& e) {
    const float total = -(float) e.getDistanceFromDragStartY();
    dragNorm = clampf(dragNorm + (total - lastTotal) / (e.mods.isShiftDown() ? 900.0f : 260.0f), 0, 1);
    lastTotal = total;
    b.setNorm(b.param->convertTo0to1(limited(b.param->convertFrom0to1(dragNorm))));
}

float RangeReadout::limited(float hz) const { return limitRangeEdge(high, hz, otherOn.value() > 0.5f ? other.value() : 0.f); }

void RangeReadout::mouseUp(const MouseEvent& e) {
    b.end();
    if (e.mouseWasDraggedSinceMouseDown() || e.getNumberOfClicks() != 1 || e.position.y < 15) return;
    // the prototype resets on double-click here too, so wait to see whether this is one
    Timer::callAfterDelay(MouseEvent::getDoubleClickTimeout(), [safe = Component::SafePointer<RangeReadout>(this), n = ++clicks] {
        if (safe != nullptr && safe->clicks == n) safe->entry.open({ 0, 15, (float) safe->getWidth(), 16 });
    });
}

namespace {
float lerpf(float a, float b, float t) { return a + (b - a) * t; }
float sstep(float a, float b, float x) { const float t = jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3 - 2 * t); }
// one column of the "light curtain": the prototype's 1 x 256 gradient strips, as premultiplied floats
struct Strip {
    float c[256][4];
    Strip(std::initializer_list<std::array<float, 5>> stops) {
        std::vector<std::array<float, 5>> s(stops);
        for (int i = 0; i < 256; ++i) {
            const float t = ((float) i + 0.5f) / 256.0f;
            size_t k = 0;
            while (k + 2 < s.size() && t > s[k + 1][0]) ++k;
            const float e = jlimit(0.0f, 1.0f, (t - s[k][0]) / (s[k + 1][0] - s[k][0]));
            const float a = lerpf(s[k][4], s[k + 1][4], e);
            for (size_t ch = 0; ch < 3; ++ch) c[i][ch] = lerpf(s[k][ch + 1], s[k + 1][ch + 1], e) / 255.0f * a;
            c[i][3] = a;
        }
    }
};
const Strip& pocketStrip() { static Strip s { { 0, 44, 132, 235, 0.22f }, { 0.38f, 66, 180, 255, 0.58f }, { 0.78f, 132, 220, 255, 0.88f }, { 1, 232, 248, 255, 0.98f } }; return s; }
const Strip& bleedStrip() { static Strip s { { 0, 124, 216, 255, 0.68f }, { 0.22f, 72, 190, 255, 0.38f }, { 0.55f, 44, 132, 238, 0.14f }, { 1, 30, 96, 215, 0 } }; return s; }
const Strip& boostStrip() { static Strip s { { 0, 216, 245, 255, 0.88f }, { 0.28f, 96, 204, 255, 0.52f }, { 0.68f, 56, 154, 245, 0.18f }, { 1, 38, 110, 220, 0 } }; return s; }

} // namespace

// drawPocketGlow(): per 1 px column, a gradient from the input down to the cut output (pocket),
// then a waterfall below it (bleed), or a lift above it for an output boost. Rendered into one
// bitmap at device resolution and drawn once.
void PocketGlow::paint(Graphics& g, Rectangle<float> PL, const float* px, const float* yIn, const float* yOut, const float* gainDb,
                       int P, float xLo, float xHi, const float* act, float haloWidth, bool feather) {
    const float sc = jlimit(1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int W = roundToInt(PL.getWidth() * sc) + 2, H = roundToInt(PL.getHeight() * sc) + 2;
    if (img.getWidth() != W || img.getHeight() != H) { img = Image(Image::ARGB, W, H, true); dirty = {}; }
    Image::BitmapData bd(img, Image::BitmapData::readWrite);
    if (!dirty.isEmpty())
        for (int y = dirty.getY(); y < dirty.getBottom(); ++y)
            std::memset(bd.getPixelPointer(dirty.getX(), y), 0, (size_t) dirty.getWidth() * (size_t) bd.pixelStride);
    Rectangle<int> drawn;
    auto column = [&](int x0, int x1, float yA, float len, const Strip& st, float alpha) {
        // device rows covering [yA, yA + len), the strip stretched over them (canvas drawImage)
        if (len <= 0.0f || alpha <= 0.0f) return;
        const float top = (yA - PL.getY()) * sc, bot = (yA + len - PL.getY()) * sc;
        const int r0 = jmax(0, (int) std::floor(top)), r1 = jmin(H, (int) std::ceil(bot));
        for (int ry = r0; ry < r1; ++ry) {
            const float cov = jmin((float) ry + 1.0f, bot) - jmax((float) ry, top); // edge antialiasing
            if (cov <= 0) continue;
            const float t = ((float) ry + 0.5f - top) / (bot - top);
            const auto& c = st.c[jlimit(0, 255, (int) (t * 256.0f))];
            const float a = alpha * cov;
            for (int rx = x0; rx < x1; ++rx) {
                auto* p = reinterpret_cast<PixelARGB*>(bd.getPixelPointer(rx, ry));
                p->setARGB((uint8) jmin(255.0f, c[3] * a * 255.0f + p->getAlpha()), (uint8) jmin(255.0f, c[0] * a * 255.0f + p->getRed()),
                           (uint8) jmin(255.0f, c[1] * a * 255.0f + p->getGreen()), (uint8) jmin(255.0f, c[2] * a * 255.0f + p->getBlue()));
            }
        }
        drawn = drawn.getUnion({ x0, r0, x1 - x0, r1 - r0 });
    };
    const int startX = jmax((int) std::floor(PL.getX()), (int) std::floor(xLo));
    const int endX = jmin((int) std::ceil(PL.getRight()), (int) std::ceil(xHi));
    int c = 0;
    for (int x = startX; x < endX; ++x) {
        const float fx = (float) x + 0.5f;
        if (fx < xLo || fx > xHi) continue;
        while (c < P - 2 && px[c + 1] < fx) ++c;
        const float t = jlimit(0.0f, 1.0f, (fx - px[c]) / (px[c + 1] - px[c]));
        const float yi = lerpf(yIn[c], yIn[c + 1], t), yo = lerpf(yOut[c], yOut[c + 1], t);
        const float ga = jlimit(0.0f, 1.0f, -lerpf(gainDb[c], gainDb[c + 1], t) / 4.5f);
        const float drop = yo - yi;
        const int x0 = jmax(0, roundToInt(((float) x - PL.getX()) * sc)), x1 = jmin(W, roundToInt(((float) x + 1 - PL.getX()) * sc));
        const float fade = feather ? edgeFade(fx, PL, xLo, xHi) : 1.0f;
        if (drop > 0.5f) {
            const float s = jmax(sstep(0.5f, 22, drop), ga) * fade;
            column(x0, x1, yi, drop, pocketStrip(), jlimit(0.0f, 1.0f, s * 0.96f));
            const float tail = 10 + ga * 28 + drop * 0.55f;
            column(x0, x1, yo, jmin(tail, PL.getBottom() - yo), bleedStrip(), jlimit(0.0f, 1.0f, s * 0.84f));
        } else if (drop < -0.5f) {
            const float lift = -drop;
            // feather: a lift fades in with its height instead of popping in at 45 %
            column(x0, x1, yo, lift + 14, boostStrip(), jlimit(0.0f, 1.0f, 0.45f + lift / 26) * (feather ? sstep(0.5f, 6.0f, lift) * fade : 1.0f));
        }
    }
    if (act != nullptr) { // a round 8.5 px stroke of yOut: each column covers the discs centred near it
        const float R = haloWidth * 0.5f;
        const int reach = (int) std::ceil(R * sc), a = jmax(0, (int) std::floor((xLo - PL.getX()) * sc)), b = jmin(W, (int) std::ceil((xHi - PL.getX()) * sc));
        thread_local std::vector<float> cy, ca;
        cy.resize((size_t) W); ca.resize((size_t) W);
        int k = 0;
        for (int i = 0; i < W; ++i) {
            const float x = PL.getX() + ((float) i + 0.5f) / sc;
            while (k < P - 2 && px[k + 1] < x) ++k;
            const float t = jlimit(0.0f, 1.0f, (x - px[k]) / (px[k + 1] - px[k]));
            const int k0 = jmax(0, k - 1), k3 = jmin(P - 1, k + 2); // the curve's own Catmull-Rom
            const float y1 = yOut[k] + (yOut[k + 1] - yOut[k0]) / 6, y2 = yOut[k + 1] - (yOut[k3] - yOut[k]) / 6, u = 1 - t;
            cy[(size_t) i] = u * u * u * yOut[k] + 3 * u * u * t * y1 + 3 * u * t * t * y2 + t * t * t * yOut[k + 1];
            ca[(size_t) i] = 0.46f * sstep(0.05f, 0.65f, lerpf(act[k], act[k + 1], t));
        }
        for (int i = a; i < b; ++i) {
            const float al = ca[(size_t) i];
            if (al <= 0.002f) continue;
            float top = 1e9f, bot = -1e9f;
            for (int j = jmax(0, i - reach); j <= jmin(W - 1, i + reach); ++j) {
                const float dx = (float) (j - i) / sc, h2 = R * R - dx * dx;
                if (h2 <= 0.0f) continue;
                const float h = std::sqrt(h2);
                top = jmin(top, cy[(size_t) j] - h);
                bot = jmax(bot, cy[(size_t) j] + h);
            }
            top = (top - PL.getY()) * sc; bot = (bot - PL.getY()) * sc;
            const int r0 = jlimit(0, H, (int) std::floor(top)), r1 = jlimit(0, H, (int) std::ceil(bot));
            const float mid = (top + bot) * 0.5f, half = jmax(0.5f, (bot - top) * 0.5f);
            for (int ry = r0; ry < r1; ++ry) {
                // feather: brightest on the curve, easing to nothing at the halo's rim instead of a flat band
                const float soft = feather ? 1.25f * (1.0f - sstep(0.0f, 1.0f, std::abs((float) ry + 0.5f - mid) / half)) : 1.0f;
                const float c = jmin(255.0f, al * soft * 255.0f * jlimit(0.0f, 1.0f, jmin((float) ry + 1.0f, bot) - jmax((float) ry, top)));
                auto* p = reinterpret_cast<PixelARGB*>(bd.getPixelPointer(i, ry));
                p->setARGB((uint8) jmin(255.0f, c + p->getAlpha()), (uint8) jmin(255.0f, c * (72.0f / 255.0f) + p->getRed()),
                           (uint8) jmin(255.0f, c * (190.0f / 255.0f) + p->getGreen()), (uint8) jmin(255.0f, c + p->getBlue()));
            }
            if (r1 > r0) drawn = drawn.getUnion({ i, r0, 1, r1 - r0 });
        }
    }
    dirty = drawn;
    if (drawn.isEmpty()) return;
    g.setImageResamplingQuality(Graphics::lowResamplingQuality);
    g.drawImageTransformed(img.getClippedImage(drawn),
                           AffineTransform::translation((float) drawn.getX(), (float) drawn.getY()).scaled(1.0f / sc).translated(PL.getX(), PL.getY()));
}

} // namespace cua::v6
