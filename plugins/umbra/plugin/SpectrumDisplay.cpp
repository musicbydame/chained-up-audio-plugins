#include "SpectrumDisplay.h"

using namespace juce;
using namespace umbra;
namespace v6 = cua::v6;
namespace col = cua::v6::col;

// --------------------------------------------------------------------------------- shared helpers

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr float kW = 1160.0f;
const Rectangle<float> PL { 48.0f, 44.0f, kW - 48.0f - 44.0f, 434.0f - 44.0f - 30.0f };
constexpr float kSpecTop = -6.0f, kSpecBot = -78.0f, kGrRange = 24.0f;

float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
float lerpf(float a, float b, float t) { return a + (b - a) * t; }
float sstep(float a, float b, float x) { const float t = clampf((x - a) / (b - a), 0, 1); return t * t * (3 - 2 * t); }

float xForFreq(double f) { return PL.getX() + (float) (std::log(f / kMinHz) / std::log(kMaxHz / kMinHz)) * PL.getWidth(); }
double freqForX(float x) { return kMinHz * std::pow(kMaxHz / kMinHz, (double) clampf((x - PL.getX()) / PL.getWidth(), 0, 1)); }
float yForSpec(float db) { return PL.getBottom() - (clampf(db, kSpecBot, kSpecTop) - kSpecBot) / (kSpecTop - kSpecBot) * PL.getHeight(); }
float yForGr(float db) { return PL.getY() + clampf(-db, 0, kGrRange) / kGrRange * PL.getHeight() * 0.5f; }
float grActivity(float g) { return clampf(-g / 4.5f, 0, 1); }

struct PX_ {
    float x[SpectrumDisplay::P];
    PX_() { for (int i = 0; i < SpectrumDisplay::P; ++i) x[i] = xForFreq(AnalysisFrame::pointHz(i)); }
};
const PX_& PX() { static PX_ p; return p; }

// Catmull-Rom through every point (smoothPath / cua::spec::addSmooth)
void smoothPath(Path& p, const float* xs, const float* ys, int n, bool startNew = true) {
    if (startNew) p.startNewSubPath(xs[0], ys[0]); else p.lineTo(xs[0], ys[0]);
    const float k = 1.0f / 6.0f;
    for (int i = 0; i < n - 1; ++i) {
        const int i0 = jmax(0, i - 1), i3 = jmin(n - 1, i + 2);
        p.cubicTo(xs[i] + (xs[i + 1] - xs[i0]) * k, ys[i] + (ys[i + 1] - ys[i0]) * k,
                  xs[i + 1] - (xs[i3] - xs[i]) * k, ys[i + 1] - (ys[i3] - ys[i]) * k, xs[i + 1], ys[i + 1]);
    }
}

Colour crestColour(float a) { return col::rgba(205, 216, 232, 0.62f * sstep(0.05f, 0.45f, a)); }

ColourGradient activityStroke(const float* act, Colour (*fn)(float)) { return v6::activityGradient(PL, PX().x, act, SpectrumDisplay::P, fn); }

float raw(UmbraAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }
} // namespace

namespace umbra_ui {
String noteOf(double f) {
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int m = roundToInt(69 + 12 * std::log2(f / 440.0));
    return String(names[((m % 12) + 12) % 12]) + String((int) std::floor(m / 12.0) - 1);
}
} // namespace umbra_ui

using v6::hzText;

// ---------------------------------------------------------------------------------------- display

SpectrumDisplay::SpectrumDisplay(UmbraAudioProcessor& p) : proc(p), util({ "HOLD", "FREEZE" }, { 10, 9, 24 }) {
    for (int i = 0; i < P; ++i) { specIn[i] = specOut[i] = hold[i] = -120.0f; gr[i] = holdT[i] = 0.0f; smIn[i] = smOut[i] = smGr[i] = smHold[i] = 0; }
    lo.bind(p.apvts, ParamIDs::focusLo, nullptr, &p.undo);
    hi.bind(p.apvts, ParamIDs::focusHi, nullptr, &p.undo);
    // HOLD and FREEZE are both "on" buttons in one .seg (either, both or neither lit)
    util.lit = [this](int i) { return i == 0 ? holdEnabled : isFrozen; };
    util.pick = [this](int i) { if (i == 0) toggleHold(); else toggleFreeze(); };
    util.setTooltip("H: peak hold.  F: freeze display.");
    addAndMakeVisible(util);
    setOpaque(true);
    setMouseCursor(MouseCursor::CrosshairCursor);
    startTimerHz(30);
}

SpectrumDisplay::~SpectrumDisplay() { stopTimer(); }

void SpectrumDisplay::toggleHold() {
    holdEnabled = !holdEnabled;
    if (holdEnabled) std::fill(hold, hold + P, -120.0f);
    util.repaint();
    gate.invalidate();
}
void SpectrumDisplay::toggleFreeze() { isFrozen = !isFrozen; util.repaint(); gate.invalidate(); }

void SpectrumDisplay::timerCallback() { if (Time::getMillisecondCounterHiRes() / 1000.0 - lastTick > 0.1) tick(); }

bool SpectrumDisplay::res() const { return raw(proc, ParamIDs::resOn) > 0.5f && raw(proc, ParamIDs::bypass) < 0.5f; }

void SpectrumDisplay::resized() {
    util.setBounds(getWidth() - 16 - roundToInt(util.naturalWidth()) + 1, 9, roundToInt(util.naturalWidth()), 24);
    staticLayer = {};
    gate.invalidate();
}

float SpectrumDisplay::sampleAt(const float* arr, float x) const {
    const auto& px = PX().x;
    int c = 0;
    while (c < P - 2 && px[c + 1] < x) ++c;
    const float t = clampf((x - px[c]) / (px[c + 1] - px[c]), 0, 1);
    return lerpf(arr[c], arr[c + 1], t);
}

// displayTick() + the main loop's meter update + the geometry drawStage() computes per frame
void SpectrumDisplay::tick() {
    const double now = Time::getMillisecondCounterHiRes() / 1000.0;
    const float dt = lastTick > 0.0 ? (float) jlimit(0.0, 0.1, now - lastTick) : 1.0f / 60.0f;
    lastTick = now;
    auto ease = [dt](float tau) { return 1.0f - std::exp(-dt / tau); };
    const bool r = res();

    auto& tap = proc.analysis();
    const bool fresh = tap.fetch();
    if (!isFrozen) {
        if (fresh) {
            const auto& f = tap.front();
            const float up = have ? ease(0.025f) : 1, down = have ? ease(0.14f) : 1, gIn = have ? ease(0.02f) : 1, gOut = have ? ease(0.12f) : 1;
            for (int i = 0; i < P; ++i) {
                specIn[i] += (f.inputDb[i] - specIn[i]) * (f.inputDb[i] > specIn[i] ? up : down);
                specOut[i] += (f.outputDb[i] - specOut[i]) * (f.outputDb[i] > specOut[i] ? up : down);
                gr[i] += (f.gainDb[i] - gr[i]) * (f.gainDb[i] < gr[i] ? gIn : gOut);
            }
            have = true;
        } else if (have) {
            const float fall = 48.0f * dt, rel = ease(0.15f);
            // floored so a stopped transport settles instead of falling forever
            for (int i = 0; i < P; ++i) {
                specIn[i] = jmax(-140.0f, specIn[i] - fall);
                specOut[i] = jmax(-140.0f, specOut[i] - fall);
                gr[i] -= gr[i] * rel;
            }
        }
        // peak hold: 0.7 s hold, 18 dB/s fall, on what the output line shows
        for (int i = 0; i < P; ++i) {
            const float v = r ? jmin(specIn[i], specOut[i]) : specIn[i];
            if (v >= hold[i]) { hold[i] = v; holdT[i] = 0.7f; }
            else if (holdT[i] > 0) holdT[i] -= dt;
            else hold[i] = jmax(v, hold[i] - 18.0f * dt);
        }
        float mc = 0;
        if (r) for (int i = 0; i < P; ++i) mc = jmin(mc, gr[i]);
        grShownDb = mc;
        if (mc <= grHoldDb) { grHoldDb = mc; grHoldT = 1.0f; }
        else if ((grHoldT -= dt) <= 0) grHoldDb = jmin(0.0f, grHoldDb + 8.0f * dt);
        if (onFrame) onFrame(dt);
    }

    // drawStage() geometry
    cua::spec::smoothERB(smIn, specIn, P, 1.45f);
    cua::spec::smoothERB(smOut, specOut, P, 1.45f);
    cua::spec::smoothERB(smGr, gr, P, 1.25f);
    if (holdEnabled) cua::spec::smoothERB(smHold, hold, P, 1.45f);
    const bool lowOn = raw(proc, ParamIDs::focusLoOn) > 0.5f, highOn = raw(proc, ParamIDs::focusHiOn) > 0.5f;
    const float fLo = raw(proc, ParamIDs::focusLo), fHi = raw(proc, ParamIDs::focusHi), out = raw(proc, ParamIDs::output);
    const float outBoost = r && out > 0.05f ? out : 0.0f;
    auto inRange = [&](int i) { const double f = AnalysisFrame::pointHz(i); return (!lowOn || f >= fLo) && (!highOn || f <= fHi); };
    for (int i = 0; i < P; ++i) {
        const bool ir = inRange(i);
        const float inDb = smIn[i], gDb = (r && ir) ? smGr[i] : 0.0f;
        // the output line carves DOWN below the input wherever a resonance is cut, drawn 2.35x deep
        // (display only: readouts, the GR meter and the audio use the real gain)
        const float outDb = inDb + (gDb < 0 ? gDb * 2.35f : 0.0f) + (ir && outBoost > 0 ? outBoost : 0.0f);
        yIn[i] = yForSpec(inDb);
        yOut[i] = yForSpec(outDb);
        yGr[i] = yForGr(gDb);
        const float ga = (r && ir) ? grActivity(gDb) : 0.0f;
        const float boostA = (r && ir && outDb > inDb + 0.15f) ? clampf((outDb - inDb) / 5.0f, 0, 1) * sstep(-68, -32, inDb) : 0.0f;
        act[i] = jmax(ga, boostA);
        if (holdEnabled) yHold[i] = yForSpec(smHold[i]);
    }

    // drawMarker()'s state: follow the deepest cut inside the range (eased per 60 Hz frame there)
    const float k60 = dt * 60.0f;
    if (r) {
        if (marker.idx >= 0 && !inRange(marker.idx)) marker.idx = -1;
        if (marker.idx >= 0) {
            int li = marker.idx;
            for (int i = jmax(0, marker.idx - 3); i <= jmin(P - 1, marker.idx + 3); ++i) if (inRange(i) && smGr[i] < smGr[li]) li = i;
            marker.idx = li;
        }
        float best = 0; int bi = -1;
        for (int i = 0; i < P; ++i) if (inRange(i) && smGr[i] < best) { best = smGr[i]; bi = i; }
        const float cur = marker.idx >= 0 ? smGr[marker.idx] : 0.0f;
        if (bi >= 0 && (marker.idx < 0 || best < cur - 1.0f || cur > -0.6f)) marker.idx = bi;
        const float want = marker.idx >= 0 && smGr[marker.idx] < -0.8f && !hover.on ? 1.0f : 0.0f;
        marker.a += (want - marker.a) * (1.0f - std::pow(1.0f - 0.18f, k60));
        if (marker.idx >= 0) {
            const float tx = PX().x[marker.idx];
            marker.x = std::abs(tx - marker.x) > 16 ? tx : marker.x + (tx - marker.x) * (1.0f - std::pow(1.0f - 0.35f, k60));
        }
    } else {
        marker.a = 0;
    }

    // redraw only when something visible moved
    gate.begin();
    gate.track(yIn, P, 0.05f);
    gate.track(yOut, P, 0.05f);
    gate.track(yGr, P, 0.05f);
    if (holdEnabled) gate.track(yHold, P, 0.05f);
    for (const char* id : { ParamIDs::resOn, ParamIDs::bypass, ParamIDs::focusLoOn, ParamIDs::focusLo, ParamIDs::focusHiOn, ParamIDs::focusHi, ParamIDs::output })
        gate.value(raw(proc, id));
    gate.value(hover.on ? hover.x : -1.0f);
    gate.value(dragHandle);
    gate.value(holdEnabled);
    gate.value(isFrozen);
    gate.value(std::round(marker.a * 100.0f));
    gate.value(std::round(marker.x * 4.0f));
    gate.value(marker.idx);
    gate.value(Cua::generation());
    vblank.setFps(rate.fps(now, gate.motion() > 10.0f || hover.on || dragHandle >= 0));
    if (gate.end()) repaint();
}

// ------------------------------------------------------------------------------------------ paint

void SpectrumDisplay::paintStatic(Graphics& g) const {
    g.fillAll(col::well);
    g.setColour(col::line);
    g.fillRect(0.0f, (float) getHeight() - 1.0f, (float) getWidth(), 1.0f); // .stage border-bottom
    // one grid, two scales: spectrum lines every 12 dB from -18 coincide with GR -6/-12/-18/-24
    for (int k = 0; k < 6; ++k) v6::stageLine(g, PL, yForSpec(-18.0f - 12.0f * (float) k), k == 2);
    v6::stageFreqGrid(g, PL, [](double f) { return xForFreq(f); });
    v6::stageScale(g, "GR", PL.getX() - 10, PL.getY(), Justification::right);
    for (int gdb : { -6, -12, -18, -24 }) v6::stageScale(g, String(gdb), PL.getX() - 10, yForGr((float) gdb), Justification::right);
    for (int db : { -18, -30, -54, -66 }) v6::stageScale(g, String(db), PL.getRight() + 9, yForSpec((float) db), Justification::left, true);
    v6::legend(g, 18, 13, { { Colour(0xffeef2f7), "OUTPUT" }, { Colour(0xff7c8596), "INPUT" }, { col::cryo, "SHAPING" }, { col::cryoA(0.55f), "RANGE" } });
}

void SpectrumDisplay::paint(Graphics& g) {
    const float scale = jlimit(0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (staticLayer.isNull() || std::abs(staticScale - scale) > 1e-3f) {
        staticLayer = Image(Image::RGB, jmax(1, roundToInt((float) getWidth() * scale)), jmax(1, roundToInt((float) getHeight() * scale)), false);
        Graphics sg(staticLayer);
        sg.addTransform(AffineTransform::scale(scale));
        paintStatic(sg);
        staticScale = scale;
    }
    g.drawImageTransformed(staticLayer, AffineTransform::scale(1.0f / staticScale));

    const bool r = res();
    const bool lowOn = raw(proc, ParamIDs::focusLoOn) > 0.5f, highOn = raw(proc, ParamIDs::focusHiOn) > 0.5f;
    const float fLo = raw(proc, ParamIDs::focusLo), fHi = raw(proc, ParamIDs::focusHi);
    const float xLo = (r && lowOn) ? clampf(xForFreq(fLo), PL.getX(), PL.getRight()) : PL.getX();
    const float xHi = (r && highOn) ? clampf(xForFreq(fHi), PL.getX(), PL.getRight()) : PL.getRight();
    const auto& px = PX().x;

    {
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(PL.toNearestInt());

        // focus range: obsidian veil strictly outside [xLo, xHi]
        if (r) {
            g.setColour(col::rgba(1, 2, 4, 0.58f));
            if (xLo > PL.getX()) g.fillRect(PL.getX(), PL.getY(), xLo - PL.getX(), PL.getHeight());
            if (xHi < PL.getRight()) g.fillRect(xHi, PL.getY(), PL.getRight() - xHi, PL.getHeight());
        }

        // input body
        Path body;
        body.startNewSubPath(px[0], PL.getBottom());
        smoothPath(body, px, yIn, P, false);
        body.lineTo(px[P - 1], PL.getBottom());
        body.closeSubPath();
        ColourGradient bg(col::rgba(150, 165, 190, 0.11f), 0, PL.getY() + PL.getHeight() * 0.18f, Colours::transparentBlack, 0, PL.getBottom(), false);
        bg.addColour(0.6, col::rgba(120, 135, 160, 0.045f));
        g.setGradientFill(bg);
        g.fillPath(body);

        // 1. calm unlit base contours across the whole plot
        auto stroke = [&](const float* ys, Colour c, float w) {
            Path p;
            smoothPath(p, px, ys, P);
            g.setColour(c);
            g.strokePath(p, PathStrokeType(w));
        };
        stroke(yIn, col::rgba(154, 166, 186, 0.34f), 1.05f);
        stroke(yGr, col::rgba(148, 160, 180, r ? 0.28f : 0.16f), 1.1f);
        stroke(yOut, r ? col::rgba(162, 174, 192, 0.58f) : col::rgba(214, 222, 234, 0.85f), 1.35f);

        // 2. every glow clipped to the active range
        if (r && xHi > xLo) {
            Graphics::ScopedSaveState s2(g);
            g.reduceClipRegion(Rectangle<float>(xLo, PL.getY(), xHi - xLo, PL.getHeight()).toNearestIntEdges());
            {   // un-suppressed input crest over the carved cuts
                Path p;
                smoothPath(p, px, yIn, P);
                g.setGradientFill(activityStroke(act, crestColour));
                g.strokePath(p, PathStrokeType(1.2f));
            }
            pocket.paint(g, PL, PX().x, yIn, yOut, smGr, P, xLo, xHi);
            {   // GR curtain hanging from 0 dB
                Path c;
                c.startNewSubPath(xLo, PL.getY());
                smoothPath(c, px, yGr, P, false);
                c.lineTo(xHi, PL.getY());
                c.closeSubPath();
                ColourGradient cg(col::cryoA(0.03f), 0, PL.getY(), col::rgba(155, 228, 255, 0.38f), 0, yForGr(-14), false);
                cg.addColour(0.55, col::cryoA(0.16f));
                g.setGradientFill(cg);
                g.fillPath(c);
            }
            strokeGlowPasses(g, yGr, 1.15f);
            strokeGlowPasses(g, yOut, 1.6f);
        }

        if (holdEnabled) {
            Path p, dashed;
            smoothPath(p, px, yHold, P);
            const float dash[] = { 2.0f, 3.0f };
            PathStrokeType(1.0f).createDashedStroke(dashed, p, dash, 2);
            g.setColour(col::rgba(225, 235, 248, 0.38f));
            g.fillPath(dashed);
        }
    }

    // focus handles
    if (r) {
        const float xs[2] = { lowOn ? xForFreq(fLo) : -1e9f, highOn ? xForFreq(fHi) : -1e9f };
        for (int i = 0; i < 2; ++i) {
            const float x = xs[i];
            if (x < PL.getX() - 1 || x > PL.getRight() + 1) continue;
            const bool hot = dragHandle == i || (hover.on && std::abs(hover.x - x) < 8);
            g.setColour(col::cryoA(hot ? 0.9f : 0.55f));
            g.fillRect(std::round(x), PL.getY(), 1.2f, PL.getHeight());
            const float hy = PL.getBottom() - 14, rad = hot ? 6.5f : 5.5f;
            const auto c = Rectangle<float>(2 * rad, 2 * rad).withCentre({ x + 0.6f, hy });
            g.setColour(col::well);
            g.fillEllipse(c);
            g.setColour(hot ? col::cryoHi : col::cryo);
            g.drawEllipse(c, 1.8f);
        }
        paintMarker(g);
    }
    if (hover.on && dragHandle < 0) paintHover(g, r);
    if (isFrozen) {
        g.setFont(v6::mono(10, 500));
        g.setColour(col::rgba(200, 236, 255, 0.7f));
        g.drawSingleLineText("FROZEN", roundToInt(PL.getRight() - 6), roundToInt(PL.getY() + 14), Justification::right);
    }
}

void SpectrumDisplay::strokeGlowPasses(Graphics& g, const float* ys, float width) {
    Path p;
    v6::smoothLines(p, PX().x, ys, P);
    v6::strokeGlow(g, p, width, PL, PX().x, act, P);
}



void SpectrumDisplay::paintMarker(Graphics& g) {
    if (marker.idx < 0 || marker.a < 0.02f) return;
    const float x = marker.x, gdb = smGr[marker.idx], yg = sampleAt(yGr, x), yo = sampleAt(yOut, x);
    Path ln, dashed;
    ln.startNewSubPath(x + 0.5f, yg + 6);
    ln.lineTo(x + 0.5f, yo - 4);
    const float dash[] = { 2.0f, 3.0f };
    PathStrokeType(1.0f).createDashedStroke(dashed, ln, dash, 2);
    g.setColour(col::rgba(200, 236, 255, 0.38f * marker.a));
    g.fillPath(dashed);
    g.setColour(col::cryoA(0.22f * marker.a));
    g.fillEllipse(Rectangle<float>(14, 14).withCentre({ x, yg }));
    g.setColour(Colours::white.withAlpha(marker.a));
    g.fillEllipse(Rectangle<float>(7.2f, 7.2f).withCentre({ x, yg }));
    const double f = freqForX(x);
    const bool highOn = raw(proc, ParamIDs::focusHiOn) > 0.5f;
    const float xHiLim = highOn ? xForFreq(raw(proc, ParamIDs::focusHi)) : PL.getRight();
    const bool right = x + 95 > xHiLim || x > PL.getX() + PL.getWidth() * 0.75f;
    v6::pill(g, PL, hzText(f) + String::fromUTF8(" \xc2\xb7 ") + umbra_ui::noteOf(f) + String::fromUTF8(" \xc2\xb7 ") + String(gdb, 1) + " dB",
         right ? x - 8 : x, yg + 14, right ? 1 : 0, marker.a);
}

void SpectrumDisplay::paintHover(Graphics& g, bool r) {
    const float x = clampf(hover.x, PL.getX(), PL.getRight());
    const double f = freqForX(x);
    const float yi = sampleAt(yIn, x), yo = sampleAt(yOut, x), inDb = sampleAt(smIn, x), gdb = r ? sampleAt(smGr, x) : 0.0f;
    g.setColour(col::white(0.14f));
    g.fillRect(std::round(x), PL.getY(), 1.0f, PL.getHeight());
    g.setColour(Colours::white);
    g.fillEllipse(Rectangle<float>(7, 7).withCentre({ x, yo }));
    if (r && gdb < -0.2f) {
        g.setColour(col::rgba(170, 182, 200, 0.9f));
        g.fillEllipse(Rectangle<float>(5, 5).withCentre({ x, yi }));
    }
    const String dotSep = String::fromUTF8(" \xc2\xb7 ");
    String t = hzText(f) + dotSep + umbra_ui::noteOf(f) + dotSep + "IN " + String(inDb, 1) + " dB";
    if (r) t << dotSep << "CUT " << String(gdb, 1) << " dB";
    v6::pill(g, PL, t, x + 12, PL.getY() + 8, x > PL.getX() + PL.getWidth() * 0.62f ? 1 : -1);
}

// ------------------------------------------------------------------------------------------ mouse

int SpectrumDisplay::handleNear(float x) const {
    if (!res()) return -1;
    if (raw(proc, ParamIDs::focusLoOn) > 0.5f && std::abs(x - xForFreq(raw(proc, ParamIDs::focusLo))) < 8) return 0;
    if (raw(proc, ParamIDs::focusHiOn) > 0.5f && std::abs(x - xForFreq(raw(proc, ParamIDs::focusHi))) < 8) return 1;
    return -1;
}

void SpectrumDisplay::mouseMove(const MouseEvent& e) {
    hover = { true, e.position.x, e.position.y };
    setMouseCursor(handleNear(e.position.x) >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::CrosshairCursor);
}
void SpectrumDisplay::mouseExit(const MouseEvent&) { if (dragHandle < 0) hover.on = false; }

void SpectrumDisplay::mouseDown(const MouseEvent& e) {
    grabKeyboardFocus();
    dragHandle = handleNear(e.position.x);
    if (dragHandle >= 0) (dragHandle == 0 ? lo : hi).begin();
}

void SpectrumDisplay::mouseDrag(const MouseEvent& e) {
    hover = { true, e.position.x, e.position.y };
    if (dragHandle < 0) return;
    double f = freqForX(e.position.x);
    if (dragHandle == 0) f = jlimit(20.0, (double) raw(proc, ParamIDs::focusHi) / v6::kMinEdgeRatio, f);
    else f = jlimit((double) raw(proc, ParamIDs::focusLo) * v6::kMinEdgeRatio, 20000.0, f);
    auto& b = dragHandle == 0 ? lo : hi;
    b.setNorm(b.param->convertTo0to1((float) f));
}

void SpectrumDisplay::mouseUp(const MouseEvent& e) {
    if (dragHandle >= 0) (dragHandle == 0 ? lo : hi).end();
    dragHandle = -1;
    if (!getLocalBounds().contains(e.getPosition())) hover.on = false;
}

void SpectrumDisplay::mouseDoubleClick(const MouseEvent& e) {
    const int h = handleNear(e.position.x);
    if (h >= 0) (h == 0 ? lo : hi).reset();
}
