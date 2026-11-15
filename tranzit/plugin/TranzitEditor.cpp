#include "TranzitEditor.h"
#include "DameLogo.h"

using namespace juce;
using tranzit::Ducker;

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 640.0; // the highest band
constexpr double kLevelTop = 0.0, kLevelBottom = -60.0;
constexpr double kCutMax = 24.0;
constexpr float kCutSpan = 0.62f; // the cut curve uses the top 62 % of the plot

// Catmull-Rom through the band values, in log frequency; flat beyond the outer bands.
float interp(const float* v, double hz) {
    const double pos = std::log2(hz / Ducker::bandHz(0)) * 3.0;
    if (pos <= 0.0) return v[0];
    if (pos >= Ducker::kBands - 1) return v[Ducker::kBands - 1];
    const int i = (int) pos;
    const float t = (float) (pos - i);
    auto at = [&](int k) { return v[jlimit(0, Ducker::kBands - 1, k)]; };
    const float p0 = at(i - 1), p1 = at(i), p2 = at(i + 1), p3 = at(i + 2);
    return 0.5f * ((2.0f * p1) + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t
                   + (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t * t * t);
}

String hzLabel(double hz) { return hz >= 1000.0 ? String(hz / 1000.0, 0) + "k" : String(roundToInt(hz)); }
} // namespace

// ------------------------------------------------------------------------------------ widgets

TzKnob::TzKnob(const String& caption, TzAPVTS& state, const char* id, const String& tip)
    : slider(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), attachment(state, id, slider) {
    slider.setRotaryParameters(MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Cua::well);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setJustificationType(Justification::centred);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void TzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

TzField::TzField(const String& caption, TzAPVTS& state, const char* id, const String& tip)
    : slider(Slider::LinearBar, Slider::TextBoxLeft), attachment(state, id, slider) {
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setJustificationType(Justification::centredRight);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void TzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(34));
    r.removeFromLeft(8);
    slider.setBounds(r);
}

TzToggle::TzToggle(const String& text, TzAPVTS& state, const char* id, const String& tip)
    : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

// ------------------------------------------------------------------------------------ graph

TranzitGraph::TranzitGraph(TranzitAudioProcessor& p)
    : proc(p),
      thrParam(p.apvts.getParameter(TzIds::threshold)),
      rangeParam(p.apvts.getParameter(TzIds::range)),
      loParam(p.apvts.getParameter(TzIds::focusLo)),
      hiParam(p.apvts.getParameter(TzIds::focusHi)) {
    for (int i = 0; i < Ducker::kBands; ++i) kick[i] = bass[i] = -120.0f;
    setOpaque(false);
}

Rectangle<float> TranzitGraph::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(44).withTrimmedRight(40).withTrimmedTop(34).withTrimmedBottom(28);
}

float TranzitGraph::xOf(double hz) const {
    const auto p = plot();
    return p.getX() + p.getWidth() * (float) (std::log(hz / kMinHz) / std::log(kMaxHz / kMinHz));
}

double TranzitGraph::hzAt(float x) const {
    const auto p = plot();
    return kMinHz * std::pow(kMaxHz / kMinHz, (double) ((x - p.getX()) / p.getWidth()));
}

float TranzitGraph::yLevel(double db) const {
    const auto p = plot();
    const double t = (jlimit(kLevelBottom, kLevelTop, db) - kLevelTop) / (kLevelBottom - kLevelTop);
    return p.getY() + p.getHeight() * (float) t;
}

double TranzitGraph::levelAt(float y) const {
    const auto p = plot();
    return kLevelTop + (kLevelBottom - kLevelTop) * (double) ((y - p.getY()) / p.getHeight());
}

float TranzitGraph::yCut(double db) const {
    const auto p = plot();
    return p.getY() + p.getHeight() * kCutSpan * (float) (jlimit(0.0, kCutMax, -db) / kCutMax);
}

float TranzitGraph::handleY() const { return plot().getBottom() - 26.0f; }

TranzitGraph::Target TranzitGraph::hit(Point<float> m) const {
    const float lo = xOf(loParam->convertFrom0to1(loParam->getValue()));
    const float hi = xOf(hiParam->convertFrom0to1(hiParam->getValue()));
    const float hy = handleY();
    if (std::abs(m.y - hy) < 22.0f) {
        if (std::abs(m.x - lo) < 9.0f) return FocusLo;
        if (std::abs(m.x - hi) < 9.0f) return FocusHi;
    }
    const float ty = yLevel(thrParam->convertFrom0to1(thrParam->getValue()));
    if (std::abs(m.y - ty) < 6.0f && plot().contains(m)) return Threshold;
    return None;
}

RangedAudioParameter* TranzitGraph::paramFor(Target t) const {
    return t == FocusLo ? loParam : t == FocusHi ? hiParam : t == Threshold ? thrParam : nullptr;
}

void TranzitGraph::mouseMove(const MouseEvent& e) {
    const auto h = hit(e.position);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor(h == Threshold ? MouseCursor::UpDownResizeCursor : h != None ? MouseCursor::LeftRightResizeCursor
                                                                                 : MouseCursor::NormalCursor);
}

void TranzitGraph::mouseDown(const MouseEvent& e) {
    drag = hit(e.position);
    if (auto* p = paramFor(drag)) p->beginChangeGesture();
}

void TranzitGraph::mouseDrag(const MouseEvent& e) {
    auto* p = paramFor(drag);
    if (!p) return;
    const double v = drag == Threshold ? levelAt(e.position.y) : hzAt(jlimit(plot().getX(), plot().getRight(), e.position.x));
    p->setValueNotifyingHost(p->convertTo0to1((float) v));
    repaint();
}

void TranzitGraph::mouseUp(const MouseEvent&) {
    if (auto* p = paramFor(drag)) p->endChangeGesture();
    drag = None;
}

void TranzitGraph::mouseDoubleClick(const MouseEvent& e) {
    if (auto* p = paramFor(hit(e.position))) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->getDefaultValue());
        p->endChangeGesture();
    }
}

void TranzitGraph::tick() {
    const auto& d = proc.engine();
    bool any = false;
    for (int i = 0; i < Ducker::kBands; ++i) {
        // levels fall at most 1 dB per frame so the display reads smoothly; cuts are shown as they are
        kick[i] = jmax(d.kickDb(i), kick[i] - 1.0f);
        bass[i] = jmax(d.bassDb(i), bass[i] - 1.0f);
        cut[i] = d.cutDb(i);
        any = any || kick[i] > -90.0f;
    }
    kickPresent = any;
    repaint();
}

void TranzitGraph::paint(Graphics& g) {
    const auto p = plot();
    const double fs = proc.currentSampleRate();

    // ---- grid
    for (double base : { 10.0, 100.0 })
        for (int m = 1; m <= 9; ++m) {
            const double hz = base * m;
            if (hz < kMinHz || hz > kMaxHz) continue;
            const bool major = m == 1 || m == 2 || m == 5;
            g.setColour(major ? Cua::gridMaj : Cua::grid);
            g.drawVerticalLine(roundToInt(xOf(hz)), p.getY(), p.getBottom());
        }
    g.setColour(Cua::gridMaj);
    g.drawVerticalLine(roundToInt(xOf(1000.0)), p.getY(), p.getBottom());
    for (int db = -12; db >= -48; db -= 12) {
        g.setColour(Cua::grid);
        g.drawHorizontalLine(roundToInt(yLevel(db)), p.getX(), p.getRight());
    }

    // ---- threshold and range band
    const double thr = thrParam->convertFrom0to1(thrParam->getValue());
    const double rng = rangeParam->convertFrom0to1(rangeParam->getValue());
    {
        const float y0 = yLevel(thr), y1 = yLevel(thr - rng);
        ColourGradient fill(Cua::purple.withAlpha(0.10f), 0, y0, Cua::purple.withAlpha(0.0f), 0, y1, false);
        g.setGradientFill(fill);
        g.fillRect(Rectangle<float>(p.getX(), y0, p.getWidth(), y1 - y0));
    }

    auto curvePath = [&](const float* v, bool closeToBottom) {
        Path path;
        bool started = false;
        for (float x = p.getX(); x <= p.getRight() + 0.5f; x += 2.0f) {
            const float y = yLevel(interp(v, hzAt(x)));
            if (!started) { path.startNewSubPath(x, y); started = true; } else path.lineTo(x, y);
        }
        if (closeToBottom) {
            path.lineTo(p.getRight(), p.getBottom());
            path.lineTo(p.getX(), p.getBottom());
            path.closeSubPath();
        }
        return path;
    };

    // ---- bass (main input) as a filled area, kick as a line
    g.setColour(Cua::bass.withAlpha(0.75f));
    g.fillPath(curvePath(bass, true));
    g.setColour(Cua::bass.darker(0.15f));
    g.strokePath(curvePath(bass, false), PathStrokeType(1.2f));
    if (kickPresent) {
        g.setColour(Cua::purpleHi.withAlpha(0.10f));
        g.fillPath(curvePath(kick, true));
        g.setColour(Cua::purpleHi);
        g.strokePath(curvePath(kick, false), PathStrokeType(1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // ---- threshold line
    {
        const float y = yLevel(thr);
        Path dashed, base;
        base.startNewSubPath(p.getX(), y);
        base.lineTo(p.getRight(), y);
        const float dash[] = { 5.0f, 4.0f };
        PathStrokeType(hover == Threshold || drag == Threshold ? 2.0f : 1.2f).createDashedStroke(dashed, base, dash, 2);
        g.setColour(Cua::purpleLo.withAlpha(0.8f));
        g.fillPath(dashed);
        g.setFont(ChainedUpLookAndFeel::font(11.5f, true));
        g.setColour(Cua::purpleLo);
        g.drawText("threshold " + String(thr, 1) + " dB", Rectangle<float>(p.getX() + 6, y - 17, 160, 14), Justification::centredLeft);
    }

    // ---- the cut: a shadow hanging from the top edge
    {
        Path shadow, line;
        bool started = false;
        for (float x = p.getX(); x <= p.getRight() + 0.5f; x += 2.0f) {
            const float y = yCut(Ducker::responseDb(cut, hzAt(x), fs));
            if (!started) { line.startNewSubPath(x, y); started = true; } else line.lineTo(x, y);
        }
        shadow = line;
        shadow.lineTo(p.getRight(), p.getY());
        shadow.lineTo(p.getX(), p.getY());
        shadow.closeSubPath();
        ColourGradient fill(Cua::shade.withAlpha(0.30f), 0, p.getY(), Cua::shade.withAlpha(0.12f), 0, yCut(-kCutMax), false);
        g.setGradientFill(fill);
        g.fillPath(shadow);
        g.setColour(Cua::shade);
        g.strokePath(line, PathStrokeType(2.6f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // ---- focus range: dim what is outside, handles at the edges
    const double lo = loParam->convertFrom0to1(loParam->getValue()), hi = hiParam->convertFrom0to1(hiParam->getValue());
    const float xl = xOf(jmin(lo, hi)), xh = xOf(jmax(lo, hi));
    g.setColour(Colours::white.withAlpha(0.55f));
    g.fillRect(Rectangle<float>(p.getX(), p.getY(), xl - p.getX(), p.getHeight()));
    g.fillRect(Rectangle<float>(xh, p.getY(), p.getRight() - xh, p.getHeight()));
    for (auto [x, t] : { std::pair<float, Target> { xOf(lo), FocusLo }, { xOf(hi), FocusHi } }) {
        const bool active = hover == t || drag == t;
        g.setColour(Cua::purple.withAlpha(0.35f));
        g.drawVerticalLine(roundToInt(x), p.getY(), p.getBottom());
        auto h = Rectangle<float>(0, 0, active ? 12.0f : 10.0f, 30.0f).withCentre({ x, handleY() });
        g.setColour(Colours::white);
        g.fillRoundedRectangle(h.expanded(2.0f), 6.0f);
        g.setColour(t == FocusLo ? Cua::purple : Cua::purpleLo);
        g.fillRoundedRectangle(h, 5.0f);
    }

    // ---- axes
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.setColour(Cua::dim);
    for (double hz : { 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0 })
        g.drawText(hzLabel(hz), Rectangle<float>(xOf(hz) - 20, p.getBottom() + 6, 40, 14), Justification::centred);
    for (int db = 0; db >= -48; db -= 12)
        g.drawText(String(db), Rectangle<float>(0, yLevel(db) - 7, p.getX() - 8, 14), Justification::centredRight);
    g.setColour(Cua::shade);
    for (int db = 0; db >= -24; db -= 6)
        g.drawText(String(db), Rectangle<float>(p.getRight() + 6, yCut(db) - 7, 34, 14), Justification::centredLeft);

    // ---- legend
    {
        struct Item { const char* name; Colour c; } items[] = { { "bass", Cua::bass.darker(0.25f) }, { "kick", Cua::purpleHi }, { "cut", Cua::shade } };
        float x = p.getRight() - 196.0f;
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        for (auto& it : items) {
            g.setColour(it.c);
            g.fillRoundedRectangle(Rectangle<float>(x, p.getY() - 19, 14, 4), 2.0f);
            g.setColour(Cua::dim);
            g.drawText(it.name, Rectangle<float>(x + 19, p.getY() - 26, 44, 18), Justification::centredLeft);
            x += 66.0f;
        }
    }

    // ---- sidechain hint
    if (!proc.sidechainConnected() || !proc.engine().sidechainActive()) {
        const bool connected = proc.sidechainConnected();
        auto box = Rectangle<float>(0, 0, 440, connected ? 46.0f : 64.0f).withCentre(p.getCentre().translated(0, 20));
        g.setColour(Colours::white.withAlpha(0.92f));
        g.fillRoundedRectangle(box, 12.0f);
        g.setColour(Cua::line);
        g.drawRoundedRectangle(box, 12.0f, 1.0f);
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(14.0f, true));
        g.drawText(connected ? "Waiting for the kick" : "No kick on the sidechain", box.reduced(14, 8).removeFromTop(20),
                   Justification::centred);
        if (!connected) {
            g.setFont(ChainedUpLookAndFeel::font(12.0f));
            g.setColour(Cua::dim);
            g.drawText("In Live, open the sidechain panel and choose your kick track.",
                       box.reduced(14, 8).withTrimmedTop(24), Justification::centred);
        }
    }
}

// ------------------------------------------------------------------------------------ panel

TranzitPanel::TranzitPanel(TranzitAudioProcessor& p)
    : proc(p),
      depth("depth", p.apvts, TzIds::depth, "The deepest cut, reached where the kick is at or above the threshold"),
      threshold("threshold", p.apvts, TzIds::threshold, "Kick level that gives the full depth. Also draggable on the graph"),
      range("range", p.apvts, TzIds::range, "How far below the threshold the cut starts. Lower is more on/off"),
      precision("precision", p.apvts, TzIds::precision, "How strictly the cut follows the kick's own spectrum. Higher spares more of the bass"),
      attack("attack", p.apvts, TzIds::attack, "How fast the cut closes in"),
      hold("hold", p.apvts, TzIds::hold, "How long the cut stays after the kick drops"),
      release("release", p.apvts, TzIds::release, "How fast the bass comes back"),
      graph(p),
      bypass("bypass", p.apvts, TzIds::bypass, "Bypass, keeping the lookahead delay so timing doesn't jump"),
      delta("delta", p.apvts, TzIds::delta, "Hear only what is being removed"),
      listen("listen to kick", p.apvts, TzIds::listen, "Hear the sidechain, to check the routing"),
      mix("mix", p.apvts, TzIds::mix, "Blend of ducked and dry"),
      output("out", p.apvts, TzIds::output, "Output gain") {
    setLookAndFeel(&lnf);
    for (auto* c : std::initializer_list<Component*> { &depth, &threshold, &range, &precision, &attack, &hold, &release, &graph,
                                                       &bypass, &delta, &listen, &mix, &output })
        addAndMakeVisible(c);

    lookahead.addItemList(p.apvts.getParameter(TzIds::lookahead)->getAllValueStrings(), 1);
    lookahead.setTooltip("Starts the cut before the kick lands. Adds this much latency; Live compensates it");
    lookaheadAttachment = std::make_unique<TzAPVTS::ComboBoxAttachment>(p.apvts, TzIds::lookahead, lookahead);
    addAndMakeVisible(lookahead);
    lookaheadLabel.setText("lookahead", dontSendNotification);
    lookaheadLabel.setFont(ChainedUpLookAndFeel::caption());
    lookaheadLabel.setColour(Label::textColourId, Cua::dim);
    lookaheadLabel.setJustificationType(Justification::centredRight);
    addAndMakeVisible(lookaheadLabel);
    setSize(kWidth, kHeight);
    startTimerHz(4);
}

TranzitPanel::~TranzitPanel() { setLookAndFeel(nullptr); }

void TranzitPanel::paint(Graphics& g) {
    g.fillAll(Cua::bg);
    // sidebar
    g.setColour(Cua::side);
    g.fillRect(0, 0, 250, kHeight);
    g.setColour(Cua::line);
    g.drawVerticalLine(250, 0.0f, (float) kHeight);

    // logo and name
    static const Path logo = Drawable::parseSVGPath(umbra_brand::kDameLogoPath);
    const float lh = 38.0f, lw = lh * umbra_brand::kDameLogoWidth / umbra_brand::kDameLogoHeight;
    const auto lr = Rectangle<float>(22, 22, lw, lh);
    g.setColour(Cua::ink);
    g.fillPath(logo, logo.getTransformToScaleToFit(lr, true));
    g.setFont(ChainedUpLookAndFeel::font(23.0f, true).withExtraKerningFactor(0.06f));
    g.drawText("TRANZIT", Rectangle<float>(lr.getRight() + 12, 20, 160, 26), Justification::centredLeft);
    g.setFont(ChainedUpLookAndFeel::font(12.0f));
    g.setColour(Cua::dim);
    g.drawText("kick / bass spectral ducker", Rectangle<float>(lr.getRight() + 12, 44, 170, 16), Justification::centredLeft);
    g.setColour(Cua::faint);
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.drawText("Chained Up Audio", Rectangle<float>(0, (float) kHeight - 30, 250, 16), Justification::centred);

    // sidechain status pill
    const bool connected = proc.sidechainConnected(), active = connected && proc.engine().sidechainActive();
    const auto pill = Rectangle<float>(268, 16, 168, 28);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(pill, 14.0f);
    g.setColour(active ? Cua::ok : connected ? Cua::faint : Cua::warn);
    g.fillEllipse(Rectangle<float>(0, 0, 8, 8).withCentre({ pill.getX() + 16, pill.getCentreY() }));
    g.setColour(Cua::ink);
    g.setFont(ChainedUpLookAndFeel::font(12.5f));
    g.drawText(active ? "kick detected" : connected ? "sidechain silent" : "no sidechain", pill.withTrimmedLeft(28),
               Justification::centredLeft);

    // graph card
    g.setColour(Cua::line);
    g.drawRoundedRectangle(graph.getBounds().toFloat().expanded(1.0f), 12.0f, 1.0f);
}

void TranzitPanel::resized() {
    depth.setBounds(35, 84, 180, 200);
    const int kw = 72, kh = 112;
    const int xs[3] = { 16, 89, 162 };
    threshold.setBounds(xs[0], 304, kw, kh);
    range.setBounds(xs[1], 304, kw, kh);
    precision.setBounds(xs[2], 304, kw, kh);
    attack.setBounds(xs[0], 432, kw, kh);
    hold.setBounds(xs[1], 432, kw, kh);
    release.setBounds(xs[2], 432, kw, kh);

    listen.setBounds(kWidth - 16 - 128, 16, 128, 28);
    lookahead.setBounds(listen.getX() - 12 - 96, 16, 96, 28);
    lookaheadLabel.setBounds(lookahead.getX() - 84, 16, 80, 28);

    graph.setBounds(268, 58, kWidth - 268 - 16, 476);

    const int by = kHeight - 16 - 30;
    bypass.setBounds(268, by, 86, 30);
    delta.setBounds(362, by, 76, 30);
    output.setBounds(kWidth - 16 - 130, by, 130, 30);
    mix.setBounds(output.getX() - 12 - 130, by, 130, 30);
}

// ------------------------------------------------------------------------------------ editor

TranzitEditor::TranzitEditor(TranzitAudioProcessor& p) : AudioProcessorEditor(p), panel(p) {
    addAndMakeVisible(panel);
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio((double) TranzitPanel::kWidth / TranzitPanel::kHeight);
    setResizeLimits(TranzitPanel::kWidth * 4 / 5, TranzitPanel::kHeight * 4 / 5, TranzitPanel::kWidth * 3, TranzitPanel::kHeight * 3);
    setSize(TranzitPanel::kWidth, TranzitPanel::kHeight);
}

void TranzitEditor::resized() {
    const float scale = (float) getWidth() / (float) TranzitPanel::kWidth;
    panel.setTransform({});
    panel.setBounds(0, 0, TranzitPanel::kWidth, TranzitPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
}
