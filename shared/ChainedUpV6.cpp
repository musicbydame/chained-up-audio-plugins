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

Image loadImage(const void* data, int size) { return ImageCache::getFromMemory(data, size); }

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

void segItem(Graphics& g, Rectangle<float> r, const String& s, const Font& f, bool on, bool hover) {
    if (on) {
        // 0 1px 2px rgba(0,0,0,.6)
        g.setColour(col::black(0.3f));
        g.fillRoundedRectangle(r.translated(0, 1.0f).expanded(0.5f), 3.5f);
        roundedFill(g, r, 3.0f, Colour(0xff242a36), Colour(0xff171b24));
        border(g, r, 3.0f, col::white(0.14f));
        insetTop(g, r, 3.0f, col::white(0.12f));
    }
    text(g, s, r, f, on ? col::ink1 : hover ? col::ink2 : col::ink3);
}

void btnFrame(Graphics& g, Rectangle<float> r, bool on, bool hover, bool inGroup) {
    const float rad = inGroup ? 0.0f : 5.0f;
    if (on) roundedFill(g, r, rad, col::cryoA(0.16f), col::cryoA(0.06f));
    else roundedFill(g, r, rad, Colour(0xff181c24), Colour(0xff11141a));
    if (inGroup) return;
    border(g, r, rad, on ? col::cryoA(0.45f) : col::white(hover ? 0.18f : 0.10f));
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

void chassis(Graphics& g, Rectangle<float> r) {
    g.fillAll(col::page);
    g.setColour(col::chassis);
    g.fillRoundedRectangle(r, 8.0f);
}

void headerBg(Graphics& g, Rectangle<float> r) {
    g.setGradientFill(ColourGradient(Colour(0xff10131a), 0, r.getY(), Colour(0xff0c0e13), 0, r.getBottom(), false));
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

void legend(Graphics& g, float x, float y, std::initializer_list<std::pair<Colour, const char*>> items) {
    const auto f = sans(10.5f, 500, 0.08f);
    for (const auto& [c, label] : items) {
        g.setColour(c);
        g.fillRoundedRectangle(x, y + 6.0f, 9.0f, 2.0f, 1.0f);
        const float w = textWidth(f, label);
        text(g, label, { x + 15.0f, y, w + 4.0f, 14.0f }, f, col::ink2, Justification::centredLeft);
        x += 15.0f + w + 16.0f;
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
    attach = std::make_unique<ParameterAttachment>(*param, [cb = std::move(onChange)](float) { if (cb) cb(); }, undo);
    attach->sendInitialUpdate();
}
void Binding::begin() { if (attach) attach->beginGesture(); }
void Binding::setNorm(float n) { if (attach) attach->setValueAsPartOfGesture(param->convertFrom0to1(jlimit(0.0f, 1.0f, n))); }
void Binding::end() { if (attach) attach->endGesture(); }

// ------------------------------------------------------------------------------------------- Seg

Seg::Seg(StringArray l, Style s) : labels(std::move(l)), style(s) { setRepaintsOnMouseActivity(true); setBufferedToImage(true); }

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

Rectangle<float> Seg::item(int i) const {
    const auto f = segFont(style);
    const float h = (float) getHeight() - 6;
    float x = 3;
    if (fixedW > 0) {
        const float each = ((float) getWidth() - 6 - 2 * (float) (labels.size() - 1)) / (float) labels.size();
        return { 3 + (float) i * (each + 2), 3, each, h };
    }
    for (int k = 0; k < i; ++k) x += textWidth(f, labels[k]) + 2 * style.padX + 2 + 2;
    return { x, 3, textWidth(f, labels[i]) + 2 * style.padX + 2, h };
}

int Seg::itemAt(Point<float> p) const {
    for (int i = 0; i < labels.size(); ++i) if (item(i).expanded(1, 3).contains(p)) return i;
    return -1;
}

void Seg::paint(Graphics& g) {
    segFrame(g, getLocalBounds().toFloat());
    const int on = current ? current() : -1;
    const auto mp = getMouseXYRelative().toFloat();
    const int hov = isMouseOver() ? itemAt(mp) : -1;
    for (int i = 0; i < labels.size(); ++i) segItem(g, item(i), labels[i], segFont(style), lit ? lit(i) : i == on, i == hov);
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
    const bool on = isOn && isOn(), hover = isMouseOver();
    const auto r = getLocalBounds().toFloat();
    btnFrame(g, r, on, hover, style.inGroup);
    const Colour ink = on ? col::cryoHi : hover ? col::ink1 : col::ink2;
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

Knob::Knob(String l, float s, bool h) : label(std::move(l)), size(s), hero(h) {
    setMouseCursor(MouseCursor::UpDownResizeCursor);
    setBufferedToImage(true); // macOS merges dirty rects, so the deck is redrawn under every animated view
}

void Knob::attach(APVTS& s, const String& id, UndoManager* u) { b.bind(s, id, [this] { repaint(); }, u); }

float Knob::preferredHeight() const { return hero ? 14 + 4 + size + 4 + 18 : 14 + 5 + size + 5 + 15; }

void Knob::paint(Graphics& g) {
    const float w = (float) getWidth(), gap = hero ? 4.0f : 5.0f;
    const auto lf = hero ? sans(11, 400, 0.12f) : sans(10.5f, 500, 0.1f);
    text(g, label, { 0, 0, w, 14 }, lf, hero ? Colour(0xffc4cddb) : col::ink2);
    knobFace(g, { (w - size) / 2, 14 + gap }, size, b.norm(), hero);
    const String v = valueText ? valueText() : (b.param != nullptr ? b.param->getCurrentValueAsText() : String());
    text(g, v, { -20, 14 + gap + size + gap, w + 40, hero ? 18.0f : 15.0f }, mono(hero ? 13.5f : 12, 500), col::ink1);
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

void Knob::mouseUp(const MouseEvent&) { b.end(); }

void Knob::mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) {
    if (w.deltaY == 0.0f) return;
    b.begin();
    b.setNorm(b.norm() + (w.deltaY > 0 ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 0.004f : 0.02f));
    b.end();
}

// ------------------------------------------------------------------------------------- FooterBar

FooterBar::FooterBar(String l, bool bi) : label(std::move(l)), bipolar(bi) { setMouseCursor(MouseCursor::LeftRightResizeCursor); setBufferedToImage(true); }

void FooterBar::attach(APVTS& s, const String& id, UndoManager* u) { b.bind(s, id, [this] { repaint(); }, u); }

float FooterBar::trackX() const { return textWidth(sans(10.5f, 500, 0.1f), label) + 9; }
float FooterBar::naturalWidth() const { return trackX() + 72 + 9 + 48; }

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
    text(g, v, { tx + 72 + 9, cy - 7.5f, 60, 15 }, mono(11.5f, 500), col::ink1, Justification::centredLeft);
}

void FooterBar::mouseDown(const MouseEvent& e) { b.begin(); mouseDrag(e); }
void FooterBar::mouseDrag(const MouseEvent& e) { b.setNorm((e.position.x - trackX()) / 72.0f); }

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

ABSlots::ABSlots(APVTS& s, cua::PresetManager& p, UndoManager* u) : apvts(s), presets(p), undo(u) {}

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

PresetBox::PresetBox(cua::PresetManager& p) : presets(p) { setBufferedToImage(true); startTimerHz(10); timerCallback(); }

void PresetBox::timerCallback() {
    const auto t = presets.name().toUpperCase() + (presets.edited() ? " *" : "");
    if (t != shown) { shown = t; repaint(); }
}

void PresetBox::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    g.setColour(Colour(0xff07080b));
    g.fillRoundedRectangle(r, 5);
    border(g, r, 5, col::white(0.10f));
    const auto mp = getMouseXYRelative().toFloat();
    const Rectangle<float> prev(5, (r.getHeight() - 24) / 2, 24, 24), next(r.getWidth() - 29, prev.getY(), 24, 24);
    for (auto [box, glyph] : { std::pair { prev, "\xe2\x80\xb9" }, std::pair { next, "\xe2\x80\xba" } }) {
        const bool hov = isMouseOver() && box.contains(mp);
        if (hov) { g.setColour(col::white(0.05f)); g.fillRoundedRectangle(box, 3); }
        text(g, String::fromUTF8(glyph), box, sans(14), hov ? col::ink1 : col::ink3);
    }
    const auto f = mono(11.5f, 500, 0.05f);
    String s = shown;
    while (s.length() > 2 && textWidth(f, s) > 160) s = s.dropLastCharacters(2) + String::fromUTF8("\xe2\x80\xa6");
    text(g, s, r.reduced(30, 0), f, col::ink1);
}

void PresetBox::mouseUp(const MouseEvent& e) {
    if (e.position.x < 29) step(-1);
    else if (e.position.x > (float) getWidth() - 29) step(1);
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
        const auto& pr = presets.factoryPreset(i);
        if (pr.category != lastCat) { m.addSectionHeader(pr.category); lastCat = pr.category; }
        m.addItem(i + 1, pr.name, true, presets.factoryIndex() == i);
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

Header::Header(String n, Image l, cua::PresetManager& p, APVTS& s, UndoManager& u)
    : name(std::move(n)), logo(std::move(l)), preset(p), ab(s, p, &u), abSeg({ "A", "B" }, {}),
      saveBtn(icon(kIconSave)), undoBtn(icon(kIconUndo), 30, 28, true), redoBtn(icon(kIconRedo), 30, 28, true), undo(u) {
    abSeg.current = [this] { return ab.current(); };
    abSeg.pick = [this](int i) { ab.select(i); };
    saveBtn.setTooltip("Save preset");
    saveBtn.onClick = [this] { preset.save(); };
    undoBtn.setTooltip("Undo");
    undoBtn.onClick = [this] { undo.undo(); };
    redoBtn.setTooltip("Redo");
    redoBtn.onClick = [this] { undo.redo(); };
    for (Component* c : std::initializer_list<Component*> { &preset, &abSeg, &saveBtn, &undoBtn, &redoBtn }) addAndMakeVisible(c);
}

void Header::paint(Graphics& g) {
    headerBg(g, getLocalBounds().toFloat());
    const Rectangle<float> lr(16, 11.5f, 32, 32);
    if (logo.isValid()) {
        g.setOpacity(1.0f); // drawImage uses the current colour's alpha
        // drop-shadow(0 0 8px rgba(72,190,255,.35)): a blurred copy of the mark under it
        const float sc = jlimit(1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        if (logoGlow.isNull() || glowScale != sc) {
            const int pad = roundToInt(16 * sc), px = roundToInt(32 * sc);
            Image src(Image::ARGB, px + 2 * pad, px + 2 * pad, true);
            { Graphics sg(src); sg.drawImage(logo, Rectangle<float>((float) pad, (float) pad, (float) px, (float) px)); }
            logoGlow = Image(Image::ARGB, src.getWidth(), src.getHeight(), true);
            { Graphics gg(logoGlow); DropShadow(col::cryoA(0.35f), roundToInt(8 * sc), {}).drawForImage(gg, src); }
            glowScale = sc;
        }
        g.drawImageTransformed(logoGlow, AffineTransform::scale(1.0f / glowScale).translated(lr.getX() - 16, lr.getY() - 16));
        g.setImageResamplingQuality(Graphics::highResamplingQuality);
        g.drawImage(logo, lr);
    }
    text(g, name, { 57, 15.5f, 200, 24 }, sans(19, 600, 0.04f), Colour(0xfff4f7fb), Justification::centredLeft);
}

void Header::resized() {
    const float cy = 27.5f;
    const float abW = abSeg.naturalWidth(), total = 214 + 8 + abW + 8 + 30 + 8 + 62;
    float x = 579.0f - total / 2;
    auto place = [&](Component& c, float w, float h) { c.setBounds(Rectangle<float>(x, cy - h / 2, w, h).toNearestInt()); x += w + 8; };
    // the HTML's fractional positions round to whole px here
    place(preset, 214, 30);
    place(abSeg, abW, 28);
    place(saveBtn, 30, 28);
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

} // namespace cua::v6
