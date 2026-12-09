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

// one column of the "light curtain": the prototype's 1 x 256 gradient strips, as premultiplied floats
struct Strip {
    float c[256][4];
    Strip(std::initializer_list<std::array<float, 5>> stops) {
        std::vector<std::array<float, 5>> s(stops);
        for (int i = 0; i < 256; ++i) {
            const float t = ((float) i + 0.5f) / 256.0f;
            size_t k = 0;
            while (k + 2 < s.size() && t > s[k + 1][0]) ++k;
            const float e = clampf((t - s[k][0]) / (s[k + 1][0] - s[k][0]), 0, 1);
            const float a = lerpf(s[k][4], s[k + 1][4], e);
            for (int ch = 0; ch < 3; ++ch) c[i][ch] = lerpf(s[k][ch + 1], s[k + 1][ch + 1], e) / 255.0f * a;
            c[i][3] = a;
        }
    }
};
const Strip& pocketStrip() { static Strip s { { 0, 44, 132, 235, 0.22f }, { 0.38f, 66, 180, 255, 0.58f }, { 0.78f, 132, 220, 255, 0.88f }, { 1, 232, 248, 255, 0.98f } }; return s; }
const Strip& bleedStrip() { static Strip s { { 0, 124, 216, 255, 0.68f }, { 0.22f, 72, 190, 255, 0.38f }, { 0.55f, 44, 132, 238, 0.14f }, { 1, 30, 96, 215, 0 } }; return s; }
const Strip& boostStrip() { static Strip s { { 0, 216, 245, 255, 0.88f }, { 0.28f, 96, 204, 255, 0.52f }, { 0.68f, 56, 154, 245, 0.18f }, { 1, 38, 110, 220, 0 } }; return s; }

Colour litColour(float a) {
    const float t = sstep(0, 1, a);
    return Colour((uint8) lerpf(72, 240, t * t), (uint8) lerpf(192, 250, t * t), (uint8) 255, sstep(0.03f, 0.28f, a));
}
Colour coreColour(float a) { return Colours::white.withAlpha(0.98f * sstep(0.30f, 0.82f, a)); }
Colour glowColour(float a) { return col::cryoA(0.46f * sstep(0.05f, 0.65f, a)); }
Colour crestColour(float a) { return col::rgba(205, 216, 232, 0.62f * sstep(0.05f, 0.45f, a)); }

ColourGradient activityStroke(const float* act, Colour (*fn)(float)) {
    ColourGradient g(fn(act[0]), PL.getX(), 0, fn(act[SpectrumDisplay::P - 2]), PL.getRight(), 0, false);
    for (int i = 2; i < SpectrumDisplay::P - 2; i += 2)
        g.addColour(clampf((PX().x[i] - PL.getX()) / PL.getWidth(), 0, 1), fn(act[i]));
    return g;
}

float raw(UmbraAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }
} // namespace

namespace umbra_ui {
String hzText(double f) {
    return f >= 1000.0 ? String(f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz" : String(roundToInt(f)) + " Hz";
}
String noteOf(double f) {
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int m = roundToInt(69 + 12 * std::log2(f / 440.0));
    return String(names[((m % 12) + 12) % 12]) + String((int) std::floor(m / 12.0) - 1);
}
} // namespace umbra_ui

using umbra_ui::hzText;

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
    for (int k = 0; k < 6; ++k) {
        const float y = std::round(yForSpec(-18.0f - 12.0f * (float) k)) + 0.5f;
        g.setColour(col::white(k == 2 ? 0.055f : 0.032f));
        g.fillRect(PL.getX(), y - 0.5f, PL.getWidth(), 1.0f);
    }
    g.setColour(col::white(0.026f));
    for (double f : { 30, 40, 60, 70, 80, 90, 300, 400, 600, 700, 800, 900, 3000, 4000, 6000, 7000, 8000, 9000 })
        g.fillRect(std::round(xForFreq(f)), PL.getY(), 1.0f, PL.getHeight());
    const auto f105 = v6::mono(10.5f);
    for (double f : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) {
        const float x = std::round(xForFreq(f));
        g.setColour(col::white(0.058f));
        g.fillRect(x, PL.getY(), 1.0f, PL.getHeight());
        const String t = f >= 1000 ? String((int) (f / 1000)) + "k" : String((int) f);
        // fillText at baseline PL.bottom + 19, centred on x + 0.5
        g.setFont(f105);
        g.setColour(Colour(0xff6a7383));
        g.drawSingleLineText(t, roundToInt(x + 0.5f), roundToInt(PL.getBottom() + 19), Justification::horizontallyCentred);
    }
    for (int d : { 10, 100, 1000, 10000 })
        for (int m = 1; m < 10; ++m) {
            const int f = d * m;
            if (f < 20 || f > 20000) continue;
            const float len = m == 1 ? 5.0f : m == 5 ? 3.5f : 2.0f;
            g.setColour(col::white(m == 1 ? 0.24f : m == 5 ? 0.15f : 0.08f));
            g.fillRect(std::round(xForFreq(f)), PL.getBottom() - len, 1.0f, len);
        }
    g.setFont(f105);
    g.setColour(Colour(0xff6a7383));
    g.drawSingleLineText("GR", roundToInt(PL.getX() - 10), roundToInt(PL.getY() + 4), Justification::right);
    for (int gdb : { -6, -12, -18, -24 }) g.drawSingleLineText(String(gdb), roundToInt(PL.getX() - 10), roundToInt(yForGr((float) gdb) + 4), Justification::right);
    g.setColour(Colour(0xff454c59));
    for (int db : { -18, -30, -54, -66 }) g.drawSingleLineText(String(db), roundToInt(PL.getRight() + 9), roundToInt(yForSpec((float) db) + 4));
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
            paintPocketGlow(g, xLo, xHi);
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
    // the same Catmull-Rom, pre-flattened (4 lines per span): CoreGraphics offsetting 255 cubics for
    // three wide strokes was most of the UI thread
    Path p;
    const float* xs = PX().x;
    p.preallocateSpace(3 * 4 * P);
    p.startNewSubPath(xs[0], ys[0]);
    for (int i = 0; i < P - 1; ++i) {
        const int i0 = jmax(0, i - 1), i3 = jmin(P - 1, i + 2);
        const float x1 = xs[i] + (xs[i + 1] - xs[i0]) / 6, y1 = ys[i] + (ys[i + 1] - ys[i0]) / 6;
        const float x2 = xs[i + 1] - (xs[i3] - xs[i]) / 6, y2 = ys[i + 1] - (ys[i3] - ys[i]) / 6;
        for (int s = 1; s <= 4; ++s) {
            const float t = s / 4.0f, u = 1 - t, a = u * u * u, b = 3 * u * u * t, c = 3 * u * t * t, d = t * t * t;
            p.lineTo(a * xs[i] + b * x1 + c * x2 + d * xs[i + 1], a * ys[i] + b * y1 + c * y2 + d * ys[i + 1]);
        }
    }
    const PathStrokeType::JointStyle j = PathStrokeType::curved;
    // the prototype adds these two ("lighter"); over a near-black well plain blending matches closely
    g.setGradientFill(activityStroke(act, glowColour));
    g.strokePath(p, PathStrokeType(8.5f, j, PathStrokeType::rounded));
    g.setGradientFill(activityStroke(act, litColour));
    g.strokePath(p, PathStrokeType(width + 0.65f, j, PathStrokeType::rounded));
    g.setGradientFill(activityStroke(act, coreColour));
    g.strokePath(p, PathStrokeType(1.25f, j, PathStrokeType::rounded));
}

// drawPocketGlow(): per 1 px column, a gradient from the input down to the cut output (pocket),
// then a waterfall below it (bleed), or a lift above it for an output boost. Rendered into one
// bitmap at device resolution and drawn once.
void SpectrumDisplay::paintPocketGlow(Graphics& g, float xLo, float xHi) {
    const float sc = jlimit(1.0f, 3.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int W = roundToInt(PL.getWidth() * sc) + 2, H = roundToInt(PL.getHeight() * sc) + 2;
    if (glow.getWidth() != W || glow.getHeight() != H) { glow = Image(Image::ARGB, W, H, true); glowDirty = {}; }
    Image::BitmapData bd(glow, Image::BitmapData::readWrite);
    if (!glowDirty.isEmpty())
        for (int y = glowDirty.getY(); y < glowDirty.getBottom(); ++y)
            std::memset(bd.getPixelPointer(glowDirty.getX(), y), 0, (size_t) glowDirty.getWidth() * (size_t) bd.pixelStride);
    Rectangle<int> drawn;
    const auto& px = PX().x;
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
        const float t = clampf((fx - px[c]) / (px[c + 1] - px[c]), 0, 1);
        const float yi = lerpf(yIn[c], yIn[c + 1], t), yo = lerpf(yOut[c], yOut[c + 1], t);
        const float ga = grActivity(lerpf(smGr[c], smGr[c + 1], t));
        const float drop = yo - yi;
        const int x0 = jmax(0, roundToInt(((float) x - PL.getX()) * sc)), x1 = jmin(W, roundToInt(((float) x + 1 - PL.getX()) * sc));
        if (drop > 0.5f) {
            const float s = jmax(sstep(0.5f, 22, drop), ga);
            column(x0, x1, yi, drop, pocketStrip(), clampf(s * 0.96f, 0, 1));
            const float tail = 10 + ga * 28 + drop * 0.55f;
            column(x0, x1, yo, jmin(tail, PL.getBottom() - yo), bleedStrip(), clampf(s * 0.84f, 0, 1));
        } else if (drop < -0.5f) {
            const float lift = -drop;
            column(x0, x1, yo, lift + 14, boostStrip(), clampf(0.45f + lift / 26, 0, 1));
        }
    }
    glowDirty = drawn;
    if (drawn.isEmpty()) return;
    g.setImageResamplingQuality(Graphics::lowResamplingQuality);
    g.drawImageTransformed(glow.getClippedImage(drawn),
                           AffineTransform::translation((float) drawn.getX(), (float) drawn.getY()).scaled(1.0f / sc).translated(PL.getX(), PL.getY()));
}

void SpectrumDisplay::pill(Graphics& g, const String& t, float x, float y, int align, float alpha) const {
    const auto f = v6::mono(11, 500);
    const float w = v6::textWidth(f, t) + 18, h = 22;
    float bx = align > 0 ? x - w : align == 0 ? x - w / 2 : x;
    bx = clampf(bx, PL.getX() + 4, PL.getRight() - w - 4);
    const Rectangle<float> r(bx, y, w, h);
    g.setColour(col::rgba(9, 11, 15, 0.92f * alpha));
    g.fillRoundedRectangle(r, 4);
    g.setColour(col::white(0.15f * alpha));
    g.drawRoundedRectangle(r, 4, 1);
    v6::text(g, t, r.withTrimmedLeft(9).translated(0, 0.5f), f, Colour(0xffe9eef6).withMultipliedAlpha(alpha), Justification::centredLeft);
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
    pill(g, hzText(f) + String::fromUTF8(" \xc2\xb7 ") + umbra_ui::noteOf(f) + String::fromUTF8(" \xc2\xb7 ") + String(gdb, 1) + " dB",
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
    pill(g, t, x + 12, PL.getY() + 8, x > PL.getX() + PL.getWidth() * 0.62f ? 1 : -1);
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
    if (dragHandle == 0) f = jlimit(20.0, (double) raw(proc, ParamIDs::focusHi) / 1.26, f);
    else f = jlimit((double) raw(proc, ParamIDs::focusLo) * 1.26, 20000.0, f);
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

// ---------------------------------------------------------------------------------- passband graph

namespace {
constexpr float kPbW = 272, kPbH = 74;
float pbX(double f) { return 6 + (float) (std::log(f / kMinHz) / std::log(kMaxHz / kMinHz)) * (kPbW - 12); }
double pbF(float x) { return kMinHz * std::pow(kMaxHz / kMinHz, (double) clampf((x - 6) / (kPbW - 12), 0, 1)); }
} // namespace

PassbandGraph::PassbandGraph(UmbraAudioProcessor& p) : proc(p) {
    auto rp = [this] { repaint(); };
    lo.bind(p.apvts, ParamIDs::focusLo, rp, &p.undo);
    hi.bind(p.apvts, ParamIDs::focusHi, rp, &p.undo);
    loOn.bind(p.apvts, ParamIDs::focusLoOn, rp, &p.undo);
    hiOn.bind(p.apvts, ParamIDs::focusHiOn, rp, &p.undo);
    skirt.bind(p.apvts, ParamIDs::skirt, rp, &p.undo);
    resOn.bind(p.apvts, ParamIDs::resOn, rp, &p.undo);
    bypass.bind(p.apvts, ParamIDs::bypass, rp, &p.undo);
    setMouseCursor(MouseCursor::LeftRightResizeCursor);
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
    const double sk = roundToInt(skirt.value()) == 0 ? 0.42 : 0.18;
    const bool on = resOn.value() > 0.5f && bypass.value() < 0.5f;
    const float xLo = lowOn ? pbX(lo.value()) : 6, xHi = highOn ? pbX(hi.value()) : kPbW - 6;
    Path line;
    float xs[141], ys[141];
    for (int i = 0; i <= 140; ++i) {
        xs[i] = 6 + (float) i / 140 * (kPbW - 12);
        ys[i] = bot - (float) umbra::rangeWeight(pbF(xs[i]), fLo, fHi, sk) * (bot - top);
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
    const double f = pbF(e.position.x - 1);
    if (dragging == 0) lo.setNorm(lo.param->convertTo0to1((float) jlimit(20.0, (double) hi.value() / 1.26, f)));
    else hi.setNorm(hi.param->convertTo0to1((float) jlimit((double) lo.value() * 1.26, 20000.0, f)));
}

void PassbandGraph::mouseUp(const MouseEvent&) {
    if (dragging >= 0) (dragging == 0 ? lo : hi).end();
    dragging = -1;
}

// ------------------------------------------------------------------------------------- readouts

RangeReadout::RangeReadout(UmbraAudioProcessor& p, bool h) : proc(p), high(h) {
    auto rp = [this] { repaint(); };
    b.bind(p.apvts, h ? ParamIDs::focusHi : ParamIDs::focusLo, rp, &p.undo);
    on.bind(p.apvts, h ? ParamIDs::focusHiOn : ParamIDs::focusLoOn, rp, &p.undo);
    other.bind(p.apvts, h ? ParamIDs::focusLo : ParamIDs::focusHi, nullptr, &p.undo);
    setMouseCursor(MouseCursor::UpDownResizeCursor);
}

void RangeReadout::paint(Graphics& g) {
    const float w = (float) getWidth();
    v6::text(g, high ? "HIGH" : "LOW", { 0, 0, w, 14 }, v6::sans(10.5f, 500, 0.1f), col::ink2);
    v6::text(g, hzText(b.value()), { 0, 16, w, 15 }, v6::mono(12, 500), on.value() > 0.5f ? col::ink1 : col::ink4);
}

void RangeReadout::mouseDown(const MouseEvent&) { dragNorm = b.norm(); lastTotal = 0; b.begin(); }

void RangeReadout::mouseDrag(const MouseEvent& e) {
    const float total = -(float) e.getDistanceFromDragStartY();
    dragNorm = clampf(dragNorm + (total - lastTotal) / (e.mods.isShiftDown() ? 900.0f : 260.0f), 0, 1);
    lastTotal = total;
    float v = b.param->convertFrom0to1(dragNorm);
    v = high ? jmax(v, other.value() * 1.26f) : jmin(v, other.value() / 1.26f);
    b.setNorm(b.param->convertTo0to1(v));
}
