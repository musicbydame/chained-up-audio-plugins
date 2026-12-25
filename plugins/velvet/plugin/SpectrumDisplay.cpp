#include "SpectrumDisplay.h"

using namespace juce;
using namespace velvet;
namespace v6 = cua::v6;
namespace col = cua::v6::col;

// --------------------------------------------------------------------------------- shared helpers

namespace {
const auto PL = v6::stagePlot();
float raw(VelvetAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }
} // namespace

namespace velvet_ui {
String noteOf(double f) {
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int m = roundToInt(69 + 12 * std::log2(f / 440.0));
    return String(names[((m % 12) + 12) % 12]) + String((int) std::floor(m / 12.0) - 1);
}
} // namespace velvet_ui

using v6::hzText;

// ---------------------------------------------------------------------------------------- display

SpectrumDisplay::SpectrumDisplay(VelvetAudioProcessor& p) : proc(p), util({ "HOLD", "FREEZE" }, { 10, 9, 24 }),
      range(p.apvts, { ParamIDs::focusLoOn, ParamIDs::focusLo, ParamIDs::focusHiOn, ParamIDs::focusHi }, p.undo), spectrum(PL, 24) {
    for (int i = 0; i < P; ++i) { specIn[i] = specOut[i] = hold[i] = -120.0f; gr[i] = holdT[i] = 0.0f; smHold[i] = 0; }
    // HOLD and FREEZE are both "on" buttons in one .seg (either, both or neither lit)
    util.lit = [this](int i) { return i == 0 ? holdEnabled : isFrozen; };
    util.pick = [this](int i) { if (i == 0) toggleHold(); else toggleFreeze(); };
    util.setTooltip("H: peak hold.  F: freeze display.");
    addAndMakeVisible(util);
    setOpaque(true);
    setMouseCursor(MouseCursor::CrosshairCursor);
    proc.setAnalysisEnabled(true);
    startTimerHz(30);
}

SpectrumDisplay::~SpectrumDisplay() { stopTimer(); proc.setAnalysisEnabled(false); }

void SpectrumDisplay::toggleHold() {
    holdEnabled = !holdEnabled;
    if (holdEnabled) std::fill(hold, hold + P, -120.0f);
    util.repaint();
    gate.invalidate();
}
void SpectrumDisplay::toggleFreeze() { isFrozen = !isFrozen; util.repaint(); gate.invalidate(); }

void SpectrumDisplay::timerCallback() {
    if (Time::getMillisecondCounterHiRes() / 1000.0 - lastTick > 0.1 && (getPeer() == nullptr || isShowing())) tick();
}

bool SpectrumDisplay::res() const { return raw(proc, ParamIDs::resOn) > 0.5f && raw(proc, ParamIDs::bypass) < 0.5f; }

void SpectrumDisplay::resized() {
    util.setBounds(getWidth() - 16 - roundToInt(util.naturalWidth()) + 1, 9, roundToInt(util.naturalWidth()), 24);
    staticLayer = {};
    gate.invalidate();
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
            const cua::spec::SpectrumEase easing(dt, !have);
            easing.apply(specIn, f.inputDb, P);
            easing.apply(specOut, f.outputDb, P);
            const float gIn = have ? ease(0.02f) : 1, gOut = have ? ease(0.12f) : 1;
            for (int i = 0; i < P; ++i) {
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

    const float out = raw(proc, ParamIDs::output);
    spectrum.update(specIn, gr, r, range.lowHz(), range.highHz(), out > 0.05f ? out : 0.f);
    const auto& smGr = spectrum.gainDb;
    auto inRange = [&](int i) { return spectrum.inRange(spectrum.x[i]); };
    if (holdEnabled) {
        cua::spec::smoothDisplay(smHold, hold, P);
        for (int i = 0; i < P; ++i) yHold[i] = spectrum.yForSpec(smHold[i]);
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
            const float tx = spectrum.x[marker.idx];
            marker.x = std::abs(tx - marker.x) > 16 ? tx : marker.x + (tx - marker.x) * (1.0f - std::pow(1.0f - 0.35f, k60));
        }
    } else {
        marker.a = 0;
    }

    // redraw only when something visible moved
    gate.begin();
    gate.track(spectrum.yIn, P, 0.05f);
    gate.track(spectrum.yOut, P, 0.05f);
    gate.track(spectrum.yGain, P, 0.05f);
    if (holdEnabled) gate.track(yHold, P, 0.05f);
    for (const char* id : { ParamIDs::resOn, ParamIDs::bypass, ParamIDs::focusLoOn, ParamIDs::focusLo, ParamIDs::focusHiOn, ParamIDs::focusHi, ParamIDs::output })
        gate.value(raw(proc, id));
    gate.value(hover.on ? hover.x : -1.0f);
    gate.value(range.dragging());
    gate.value(holdEnabled);
    gate.value(isFrozen);
    gate.value(std::round(marker.a * 100.0f));
    gate.value(std::round(marker.x * 4.0f));
    gate.value(marker.idx);
    vblank.setFps(rate.fps(now, gate.motion() > 10.0f || hover.on || range.dragging() >= 0));
    if (gate.end()) repaint();
}

// ------------------------------------------------------------------------------------------ paint

void SpectrumDisplay::paintStatic(Graphics& g) const {
    g.fillAll(col::well);
    g.setColour(col::line);
    g.fillRect(0.0f, (float) getHeight() - 1.0f, (float) getWidth(), 1.0f); // .stage border-bottom
    // one grid, two scales: spectrum lines every 12 dB from -18 coincide with GR -6/-12/-18/-24
    for (int k = 0; k < 6; ++k) v6::stageLine(g, PL, spectrum.yForSpec(-18.0f - 12.0f * (float) k), k == 2);
    v6::stageFreqGrid(g, PL, [this](double f) { return spectrum.xForFreq(f); });
    v6::stageScale(g, "GR", PL.getX() - 10, PL.getY(), Justification::right);
    for (int gdb : { -6, -12, -18, -24 }) v6::stageScale(g, String(gdb), PL.getX() - 10, spectrum.yForGain((float) gdb), Justification::right);
    for (int db : { -18, -30, -54, -66 }) v6::stageScale(g, String(db), PL.getRight() + 9, spectrum.yForSpec((float) db), Justification::left, true);
    using Icon = v6::LegendIcon;
    v6::legend(g, 18, 13, { { Colour(0xffeef2f7), Icon::tamed, "OUTPUT" }, { Colour(0xff7c8596), Icon::spectrum, "INPUT" },
                            { col::cryo, Icon::cut, "SHAPING" }, { col::cryoA(0.55f), Icon::range, "RANGE" } });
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

    const bool r = spectrum.processing;
    spectrum.paint(g);
    if (holdEnabled) {
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(PL.toNearestInt());
        Path p, dashed;
        v6::smoothLines(p, spectrum.x, yHold, P);
        const float dash[] = { 2.0f, 3.0f };
        PathStrokeType(1.0f).createDashedStroke(dashed, p, dash, 2);
        g.setColour(col::rgba(225, 235, 248, 0.38f));
        g.fillPath(dashed);
    }
    spectrum.paintHandles(g, range.dragging(), hover.on ? spectrum.handleNear(hover.x) : -1);
    if (r) paintMarker(g);
    if (hover.on && range.dragging() < 0) paintHover(g, r);
    if (isFrozen) {
        g.setFont(v6::mono(10, 500));
        g.setColour(col::rgba(200, 236, 255, 0.7f));
        g.drawSingleLineText("FROZEN", roundToInt(PL.getRight() - 6), roundToInt(PL.getY() + 14), Justification::right);
    }
}

void SpectrumDisplay::paintMarker(Graphics& g) {
    if (marker.idx < 0 || marker.a < 0.02f) return;
    const float x = marker.x, gdb = spectrum.gainDb[marker.idx], yg = spectrum.sampleAt(spectrum.yGain, x), yo = spectrum.sampleAt(spectrum.yOut, x);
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
    const double f = spectrum.freqForX(x);
    const bool right = x + 95 > spectrum.xHi || x > PL.getX() + PL.getWidth() * 0.75f;
    v6::pill(g, PL, hzText(f) + String::fromUTF8(" \xc2\xb7 ") + velvet_ui::noteOf(f) + String::fromUTF8(" \xc2\xb7 ") + String(gdb, 1) + " dB",
         right ? x - 8 : x, yg + 14, right ? 1 : 0, marker.a);
}

void SpectrumDisplay::paintHover(Graphics& g, bool r) {
    const float x = jlimit(PL.getX(), PL.getRight(), hover.x);
    const double f = spectrum.freqForX(x);
    const float yi = spectrum.sampleAt(spectrum.yIn, x), yo = spectrum.sampleAt(spectrum.yOut, x), inDb = spectrum.sampleAt(spectrum.inputDb, x), gdb = spectrum.gainAt(x);
    g.setColour(col::white(0.14f));
    g.fillRect(std::round(x), PL.getY(), 1.0f, PL.getHeight());
    g.setColour(Colours::white);
    g.fillEllipse(Rectangle<float>(7, 7).withCentre({ x, yo }));
    if (r && gdb < -0.2f) {
        g.setColour(col::rgba(170, 182, 200, 0.9f));
        g.fillEllipse(Rectangle<float>(5, 5).withCentre({ x, yi }));
    }
    const String dotSep = String::fromUTF8(" \xc2\xb7 ");
    String t = hzText(f) + dotSep + velvet_ui::noteOf(f) + dotSep + "IN " + String(inDb, 1) + " dB";
    if (r) t << dotSep << "CUT " << String(gdb, 1) << " dB";
    v6::pill(g, PL, t, x + 12, PL.getY() + 8, x > PL.getX() + PL.getWidth() * 0.62f ? 1 : -1);
}

// ------------------------------------------------------------------------------------------ mouse

void SpectrumDisplay::mouseMove(const MouseEvent& e) {
    hover = { true, e.position.x, e.position.y };
    setMouseCursor(spectrum.handleNear(e.position.x) >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::CrosshairCursor);
}
void SpectrumDisplay::mouseExit(const MouseEvent&) { if (range.dragging() < 0) hover.on = false; }

void SpectrumDisplay::mouseDown(const MouseEvent& e) {
    grabKeyboardFocus();
    range.begin(spectrum.handleNear(e.position.x));
}

void SpectrumDisplay::mouseDrag(const MouseEvent& e) {
    hover = { true, e.position.x, e.position.y };
    range.move(spectrum.freqForX(e.position.x));
}

void SpectrumDisplay::mouseUp(const MouseEvent& e) {
    range.end();
    if (!getLocalBounds().contains(e.getPosition())) hover.on = false;
}

void SpectrumDisplay::mouseDoubleClick(const MouseEvent& e) {
    range.reset(spectrum.handleNear(e.position.x));
}
