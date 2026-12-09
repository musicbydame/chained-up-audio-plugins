#include "StarburztDisplay.h"

using namespace juce;
using namespace starburzt;
namespace v6 = cua::v6;
namespace col = cua::v6::col;

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr double kChangeRange = 20.0;  // full depth: half the plot height
constexpr double kSpecTop = 0.0, kSpecBottom = -96.0;
// the stage (1158 x 434): UMBRA's plot margins, the activity lane under the frequency labels
const Rectangle<float> kPlot { 48, 44, 1068, 258 }, kLane { 48, 334, 1068, 70 };

float activityOf(float changeDb) { return jlimit(0.0f, 1.0f, std::abs(changeDb) / 4.5f); }
Colour crestColour(float a) {
    const float t = jlimit(0.0f, 1.0f, (a - 0.05f) / 0.4f);
    return col::rgba(205, 216, 232, 0.62f * t * t * (3 - 2 * t));
}

} // namespace

StarburztDisplay::StarburztDisplay(StarburztProcessor& p)
    : proc(p), range(p.apvts, SbIDs::loCutOn, SbIDs::loCut, SbIDs::hiCutOn, SbIDs::hiCut), activity(p) {
    addAndMakeVisible(activity);
    range.xOf = [this](double f) { return xForFreq(f); };
    range.fOf = [this](float x) { return freqForX(x); };
    for (int i = 0; i < P; ++i) { specIn[i] = -120.0f; change[i] = 0.0f; }
    // Opaque: the static layer carries the editor background behind the display, so the editor
    // never has to repaint under it every frame.
    setOpaque(true);
    startTimerHz(30);
}

StarburztDisplay::~StarburztDisplay() { stopTimer(); }

void StarburztDisplay::timerCallback() {
    if (Time::getMillisecondCounterHiRes() / 1000.0 - lastTick > 0.1) tick();
}

bool StarburztDisplay::boostMode() const { return proc.apvts.getRawParameterValue(SbIDs::mode)->load() > 0.5f; }

void StarburztDisplay::resized() {
    staticLayer = {};
    gate.invalidate();
    activity.setBounds(lane().getSmallestIntegerContainer());
}

Rectangle<int> StarburztDisplay::spectrumArea() const { return getLocalBounds().withBottom(activity.getY()); }

Rectangle<float> StarburztDisplay::plot() const { return kPlot; }
Rectangle<float> StarburztDisplay::lane() const { return kLane; }

float StarburztDisplay::xForFreq(double f) const {
    const auto r = plot();
    return r.getX() + (float) (std::log(f / kMinHz) / std::log(kMaxHz / kMinHz)) * r.getWidth();
}

double StarburztDisplay::freqForX(float x) const {
    const auto r = plot();
    return kMinHz * std::pow(kMaxHz / kMinHz, jlimit(0.0, 1.0, (double) ((x - r.getX()) / r.getWidth())));
}

float StarburztDisplay::yForSpecDb(double db) const {
    const auto r = plot();
    const double t = (jlimit(kSpecBottom, kSpecTop, db) - kSpecBottom) / (kSpecTop - kSpecBottom);
    return r.getBottom() - (float) t * r.getHeight();
}

float StarburztDisplay::hForChange(double db) const {
    return (float) (jlimit(0.0, kChangeRange, std::abs(db)) / kChangeRange) * plot().getHeight() * 0.5f;
}

// Once per screen refresh; easing uses real elapsed time so it looks the same at 60 / 120 Hz.
void StarburztDisplay::tick() {
    const double t = Time::getMillisecondCounterHiRes() / 1000.0;
    const float dt = lastTick > 0.0 ? (float) jlimit(0.0, 0.1, t - lastTick) : 1.0f / 60.0f;
    lastTick = t;
    auto ease = [dt](float tau) { return 1.0f - std::exp(-dt / tau); };

    auto& tap = proc.analysis();
    if (tap.fetch()) {
        const auto& f = tap.front();
        const float up = haveFrame ? ease(0.02f) : 1.0f, down = haveFrame ? ease(0.16f) : 1.0f;
        const float chIn = haveFrame ? ease(0.008f) : 1.0f, chOut = haveFrame ? ease(0.10f) : 1.0f;
        for (int i = 0; i < P; ++i) {
            specIn[i] += (f.inputDb[i] - specIn[i]) * (f.inputDb[i] > specIn[i] ? up : down);
            // transients are brief: a new change shows at once, then falls back gently
            change[i] += (f.gainDb[i] - change[i]) * (std::abs(f.gainDb[i]) > std::abs(change[i]) ? chIn : chOut);
        }
        activity.push(f);
        haveFrame = true;
    } else if (haveFrame) {
        const float fall = 48.0f * dt, rel = ease(0.12f);
        // clamped at the floor, so a stopped transport settles instead of falling forever
        for (int i = 0; i < P; ++i) { specIn[i] = jmax(-140.0f, specIn[i] - fall); change[i] -= change[i] * rel; }
    }

    // redraw only when something drawn moved visibly or a parameter, the mouse or the theme changed
    gate.begin();
    gate.track(specIn, P, 0.05f, (float) kSpecBottom - 1.0f);
    gate.track(change, P, 0.02f);
    for (const char* id : { SbIDs::loCutOn, SbIDs::loCut, SbIDs::hiCutOn, SbIDs::hiCut })
        gate.value(proc.apvts.getRawParameterValue(id)->load());
    gate.value(mouseInside ? mousePos.x : -1.0f);
    gate.value(mouseInside ? mousePos.y : -1.0f);
    gate.value(range.dragging());
    // 60 fps while the spectrum moves fast or the user works in it, else 30
    vblank.setFps(rate.fps(t, gate.motion() > 10.0f || mouseInside || range.dragging() >= 0));
    if (gate.end()) repaint(spectrumArea()); // the lane redraws itself
}

float StarburztDisplay::peakChangeDb() const {
    float m = 0.0f;
    for (int i = 0; i < P; ++i) if (std::abs(change[i]) > std::abs(m)) m = change[i];
    return m;
}

// ------------------------------------------------------------------------------------------ paint

void StarburztDisplay::paintStatic(Graphics& g) const {
    const auto r = plot();
    g.fillAll(col::well);
    g.setColour(col::line);
    g.fillRect(0.0f, (float) getHeight() - 1.0f, (float) getWidth(), 1.0f); // .stage border-bottom
    for (int db : { 5, 10, 15 }) v6::stageLine(g, r, r.getY() + hForChange(db), db == 10);
    v6::stageFreqGrid(g, r, [this](double f) { return xForFreq(f); });
    v6::stageScale(g, "dB", r.getX() - 10, r.getY(), Justification::right);
    for (int db : { 5, 10, 15 }) v6::stageScale(g, String(db), r.getX() - 10, r.getY() + hForChange(db), Justification::right);
    v6::legend(g, 18, 13, { { Colour(0xffeef2f7), "OUTPUT" }, { Colour(0xff7c8596), "INPUT" }, { col::cryo, "SHAPING" }, { col::cryoA(0.55f), "RANGE" } });
}

void StarburztDisplay::paint(Graphics& g) {
    const auto r = plot();

    const float scale = jlimit(0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (staticLayer.isNull() || std::abs(staticScale - scale) > 1e-3f || staticLayer.getWidth() != roundToInt((float) getWidth() * scale)) {
        staticLayer = Image(Image::RGB, jmax(1, roundToInt((float) getWidth() * scale)), jmax(1, roundToInt((float) getHeight() * scale)), false);
        Graphics sg(staticLayer);
        sg.addTransform(AffineTransform::scale(scale));
        paintStatic(sg);
        staticScale = scale;
    }
    g.drawImageTransformed(staticLayer, AffineTransform::scale(1.0f / staticScale));

    // perceptually (ERB) smoothed input and change
    float smIn[P], smCh[P], xs[P], yIn[P], yOut[P], yCh[P], act[P];
    cua::spec::smoothERB(smIn, specIn, P, 1.45f);
    cua::spec::smoothERB(smCh, change, P, 1.25f);
    for (int i = 0; i < P; ++i) {
        xs[i] = xForFreq(Frame::pointHz(i));
        yIn[i] = yForSpecDb(smIn[i]);
        // change < 0 cut (dips), > 0 boost (lifts), drawn 2.35x deep like UMBRA's (the line only)
        yOut[i] = yForSpecDb(smIn[i] + 2.35f * smCh[i]);
        yCh[i] = r.getY() + hForChange(smCh[i]);
        act[i] = activityOf(smCh[i]);
    }

    {
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(r.toNearestInt());

        // input body
        Path body;
        body.startNewSubPath(xs[0], r.getBottom());
        v6::smoothLines(body, xs, yIn, P, false);
        body.lineTo(xs[P - 1], r.getBottom());
        body.closeSubPath();
        ColourGradient bg(col::rgba(150, 165, 190, 0.11f), 0, r.getY() + r.getHeight() * 0.18f, Colours::transparentBlack, 0, r.getBottom(), false);
        bg.addColour(0.6, col::rgba(120, 135, 160, 0.045f));
        g.setGradientFill(bg);
        g.fillPath(body);

        // calm base contours, the input crest where transients are shaped, then the light
        Path in, out, curtainEdge;
        v6::smoothLines(in, xs, yIn, P);
        v6::smoothLines(out, xs, yOut, P);
        v6::smoothLines(curtainEdge, xs, yCh, P);
        g.setColour(col::rgba(154, 166, 186, 0.34f));
        g.strokePath(in, PathStrokeType(1.05f));
        g.setColour(col::rgba(162, 174, 192, 0.58f));
        g.strokePath(out, PathStrokeType(1.35f));
        g.setGradientFill(v6::activityGradient(r, xs, act, P, crestColour));
        g.strokePath(in, PathStrokeType(1.2f));
        pocket.paint(g, r, xs, yIn, yOut, smCh, P, r.getX(), r.getRight());

        // the change curtain hanging from the top
        Path c;
        c.startNewSubPath(r.getX(), r.getY());
        v6::smoothLines(c, xs, yCh, P, false);
        c.lineTo(r.getRight(), r.getY());
        c.closeSubPath();
        ColourGradient cg(col::cryoA(0.03f), 0, r.getY(), col::rgba(155, 228, 255, 0.38f), 0, r.getY() + hForChange(14), false);
        cg.addColour(0.55, col::cryoA(0.16f));
        g.setGradientFill(cg);
        g.fillPath(c);
        v6::strokeGlow(g, curtainEdge, 1.15f, r, xs, act, P);
        v6::strokeGlow(g, out, 1.6f, r, xs, act, P);

        // outside the multiband range nothing is processed: veil it, fading like the DSP does
        const auto veil = col::rgba(1, 2, 4, 0.58f);
        for (int e = 0; e < 2; ++e) {
            if (!range.edgeOn(e)) continue;
            const double f = range.edgeHz(e);
            const float x0 = xForFreq(f), x1 = xForFreq(e == 0 ? f / std::sqrt(2.0) : f * std::sqrt(2.0)); // edge -> fully veiled
            g.setGradientFill(ColourGradient(veil.withAlpha(0.0f), x0, 0.0f, veil, x1, 0.0f, false));
            g.fillRect(Rectangle<float>(jmin(x0, x1), r.getY(), std::abs(x1 - x0), r.getHeight()));
            g.setColour(veil);
            if (e == 0) g.fillRect(Rectangle<float>(r.getX(), r.getY(), jmax(0.0f, jmin(x0, x1) - r.getX()), r.getHeight()));
            else g.fillRect(Rectangle<float>(jmax(x0, x1), r.getY(), jmax(0.0f, r.getRight() - jmax(x0, x1)), r.getHeight()));
        }
    }

    // range handles (outside the plot clip so a 20 Hz / 20 kHz handle isn't sliced in half)
    for (int e = 0; e < 2; ++e) {
        if (!range.edgeOn(e)) continue;
        const float x = xForFreq(range.edgeHz(e));
        const bool hot = range.dragging() == e || range.hovered() == e;
        g.setColour(col::cryoA(hot ? 0.9f : 0.55f));
        g.fillRect(std::round(x), r.getY(), 1.2f, r.getHeight());
        const float hy = r.getBottom() - 14, rad = hot ? 6.5f : 5.5f;
        const auto c = Rectangle<float>(2 * rad, 2 * rad).withCentre({ x + 0.6f, hy });
        g.setColour(col::well);
        g.fillEllipse(c);
        g.setColour(hot ? col::cryoHi : col::cryo);
        g.drawEllipse(c, 1.8f);
    }

    // hover readout
    if (mouseInside && r.contains(mousePos) && range.dragging() < 0) {
        const float x = mousePos.x;
        const double f = freqForX(x);
        const int idx = jlimit(0, P - 1, roundToInt(std::log(f / kMinHz) / std::log(kMaxHz / kMinHz) * (P - 1)));
        g.setColour(col::white(0.14f));
        g.fillRect(std::round(x), r.getY(), 1.0f, r.getHeight());
        const String dotSep = String::fromUTF8(" \xc2\xb7 ");
        const String t = v6::hzText(f) + dotSep + (change[idx] > 0 ? "BOOST " : "CUT ") + String(std::abs(change[idx]), 1) + " dB";
        v6::pill(g, r, t, x + 12, r.getY() + 8, x > r.getX() + r.getWidth() * 0.62f ? 1 : -1);
    }
}

// ------------------------------------------------------------------------------------------ mouse

void StarburztDisplay::mouseMove(const MouseEvent& e) {
    mousePos = e.position;
    mouseInside = true;
    setMouseCursor(range.mouseMove(e.position, plot()) ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
}

void StarburztDisplay::mouseExit(const MouseEvent&) { mouseInside = false; range.mouseExit(); }
void StarburztDisplay::mouseDown(const MouseEvent& e) { range.mouseDown(e.position, plot()); }

void StarburztDisplay::mouseDrag(const MouseEvent& e) {
    mousePos = e.position;
    range.mouseDrag(e.position.x);
}

void StarburztDisplay::mouseUp(const MouseEvent&) { range.mouseUp(); }

void StarburztDisplay::mouseDoubleClick(const MouseEvent& e) { // a handle resets its frequency
    const int h = range.hit(e.position, plot());
    if (h < 0) return;
    if (auto* p = proc.apvts.getParameter(h == 0 ? SbIDs::loCut : SbIDs::hiCut)) {
        p->beginChangeGesture();
        p->setValueNotifyingHost(p->getDefaultValue());
        p->endChangeGesture();
    }
}

// ------------------------------------------------------------------------------------------ activity lane

StarburztLane::StarburztLane(StarburztProcessor& p) : proc(p) {
    for (auto& l : laneLevel) l = -120.0f;
    setOpaque(true); // fills its whole box
    vblank.setFps(30.0);
}

void StarburztLane::push(const Frame& f) {
    // append the entries not seen yet
    const int fresh = lastHistEnd < 0 ? Frame::kHist : jlimit(0, Frame::kHist, f.histEnd - lastHistEnd);
    for (int i = Frame::kHist - fresh; i < Frame::kHist; ++i) {
        laneGain[laneHead] = f.histGain[i];
        laneLevel[laneHead] = f.histLevel[i];
        laneHead = (laneHead + 1) % kLane;
    }
    lastHistEnd = f.histEnd;
}

void StarburztLane::tick() {
    // it scrolls on every analysis frame, but while it is empty (silence) that shows nothing
    bool visible = false;
    for (int i = 0; i < kLane && !visible; ++i) visible = laneLevel[i] > -60.0f || std::abs(laneGain[i]) > 0.03f;
    gate.begin();
    gate.value(visible ? laneHead : -1);
    gate.value(proc.apvts.getRawParameterValue(SbIDs::mode)->load());
    if (gate.end()) repaint();
}

void StarburztLane::paint(Graphics& g) {
    const auto box = getLocalBounds().toFloat();
    g.setColour(col::well);
    g.fillRect(box);
    g.setColour(col::line);
    g.drawRect(box, 1.0f);
    const auto ln = box.reduced(2.0f);
    g.setColour(col::white(0.032f));
    g.fillRect(ln.getX(), std::round(ln.getCentreY()), ln.getWidth(), 1.0f);

    // input level (mirrored) and the change on top of it
    const bool boost = proc.apvts.getRawParameterValue(SbIDs::mode)->load() > 0.5f;
    const float half = ln.getHeight() * 0.5f - 2.0f, cy = ln.getCentreY();
    const float bw = ln.getWidth() / (float) kLane;
    cua::spec::Envelope lvl(bw * 0.5f, 0.0f), chg(bw * 0.5f, 0.0f);
    for (int i = 0; i < kLane; ++i) {
        const int idx = (laneHead + i) % kLane;
        const float x = ln.getX() + ((float) i + 0.5f) * bw;
        const float lh = jlimit(0.0f, 1.0f, (laneLevel[idx] + 60.0f) / 60.0f) * half;
        if (lh > 0.3f) lvl.add(x, cy - lh, cy + lh); else lvl.gap();
        const float chh = jlimit(0.0f, 1.0f, std::abs(laneGain[idx]) / 12.0f) * half;
        if (chh > 0.3f) chg.add(x, cy - chh, cy + chh); else chg.gap();
    }
    g.setColour(col::rgba(154, 166, 186, 0.16f));
    g.fillPath(lvl.done());
    g.setColour(boost ? col::rgba(196, 236, 255, 0.8f) : col::cryoA(0.75f));
    g.fillPath(chg.done());
    const auto f = v6::sans(10.5f, 500, 0.1f);
    v6::text(g, "TRANSIENT ACTIVITY", { ln.getX() + 8, ln.getY() + 3, 220, 14 }, f, col::ink3, Justification::centredLeft);
    v6::text(g, "NOW", { ln.getRight() - 58, ln.getY() + 3, 50, 14 }, f, col::ink3, Justification::centredRight);
}
