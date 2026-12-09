#include "SpectrumDisplay.h"
#include "LookAndFeel.h"

using namespace juce;
using namespace umbra;

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr double kGrRange = 24.0;   // gain reduction scale, hangs from the top
constexpr double kSpecTop = 6.0, kSpecBottom = -90.0;

String hzLabel(double f) {
    if (f >= 1000.0) return String(f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz";
    return String(roundToInt(f)) + " Hz";
}
} // namespace

SpectrumDisplay::SpectrumDisplay(UmbraAudioProcessor& p)
    : proc(p), range(p.apvts, ParamIDs::focusLoOn, ParamIDs::focusLo, ParamIDs::focusHiOn, ParamIDs::focusHi) {
    range.xOf = [this](double f) { return xForFreq(f); };
    range.fOf = [this](float x) { return freqForX(x); };
    for (int i = 0; i < P; ++i) { specIn[i] = -120.0f; specOut[i] = -120.0f; gr[i] = 0.0f; }
    // Opaque: the static layer carries the editor background behind the display, so the editor
    // never has to repaint under it every frame.
    setOpaque(true);
    startTimerHz(30);
}

SpectrumDisplay::~SpectrumDisplay() { stopTimer(); }

void SpectrumDisplay::timerCallback() {
    if (Time::getMillisecondCounterHiRes() / 1000.0 - lastTick > 0.1) tick();
}

bool SpectrumDisplay::resonanceOn() const { return proc.apvts.getRawParameterValue(ParamIDs::resOn)->load() > 0.5f; }

void SpectrumDisplay::resized() { staticLayer = {}; gate.invalidate(); }

Rectangle<float> SpectrumDisplay::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(42).withTrimmedRight(36).withTrimmedTop(44).withTrimmedBottom(28);
}

float SpectrumDisplay::xForFreq(double f) const {
    const auto r = plot();
    return r.getX() + (float) (std::log(f / kMinHz) / std::log(kMaxHz / kMinHz)) * r.getWidth();
}

double SpectrumDisplay::freqForX(float x) const {
    const auto r = plot();
    return kMinHz * std::pow(kMaxHz / kMinHz, jlimit(0.0, 1.0, (double) ((x - r.getX()) / r.getWidth())));
}

float SpectrumDisplay::yForSpecDb(double db) const {
    const auto r = plot();
    const double t = (jlimit(kSpecBottom, kSpecTop, db) - kSpecBottom) / (kSpecTop - kSpecBottom);
    return r.getBottom() - (float) t * r.getHeight();
}

float SpectrumDisplay::yForGr(double db) const {
    const auto r = plot();
    return r.getY() + (float) (jlimit(0.0, kGrRange, -db) / kGrRange) * r.getHeight() * 0.5f;
}

// Runs once per screen refresh. All easing uses the real elapsed time, so motion is smooth and
// the same speed whatever the display rate (60 or 120 Hz) or if a frame is dropped.
void SpectrumDisplay::tick() {
    const double t = Time::getMillisecondCounterHiRes() / 1000.0;
    const float dt = lastTick > 0.0 ? (float) jlimit(0.0, 0.1, t - lastTick) : 1.0f / 60.0f;
    lastTick = t;
    auto ease = [dt](float tau) { return 1.0f - std::exp(-dt / tau); };

    auto& tap = proc.analysis();
    if (tap.fetch()) {
        const auto& f = tap.front();
        // meter ballistics: quick rise, slow fall, so the analyzer glides instead of flickering
        const float up = haveFrame ? ease(0.025f) : 1.0f, down = haveFrame ? ease(0.14f) : 1.0f;
        const float grIn = haveFrame ? ease(0.02f) : 1.0f, grOut = haveFrame ? ease(0.12f) : 1.0f;
        for (int i = 0; i < P; ++i) {
            specIn[i] += (f.inputDb[i] - specIn[i]) * (f.inputDb[i] > specIn[i] ? up : down);
            specOut[i] += (f.outputDb[i] - specOut[i]) * (f.outputDb[i] > specOut[i] ? up : down);
            gr[i] += (f.gainDb[i] - gr[i]) * (f.gainDb[i] < gr[i] ? grIn : grOut); // gr <= 0: deeper cuts arrive fast
        }
        haveFrame = true;
    } else if (haveFrame) {
        // transport stopped or plug-in bypassed by the host: let the display fall away
        const float fall = 48.0f * dt, rel = ease(0.15f);
        // clamped at the floor, so a stopped transport settles instead of falling forever
        for (int i = 0; i < P; ++i) {
            specIn[i] = jmax(-140.0f, specIn[i] - fall);
            specOut[i] = jmax(-140.0f, specOut[i] - fall);
            gr[i] -= gr[i] * rel;
        }
    }

    // redraw only when something drawn moved visibly (spectra 0.05 dB, cut 0.02 dB) or a
    // parameter, the mouse or the theme changed: a stopped or steady display costs nothing
    gate.begin();
    gate.track(specIn, P, 0.05f, (float) kSpecBottom - 1.0f);
    gate.track(specOut, P, 0.05f, (float) kSpecBottom - 1.0f);
    gate.track(gr, P, 0.02f);
    for (const char* id : { ParamIDs::resOn, ParamIDs::focusLoOn, ParamIDs::focusLo, ParamIDs::focusHiOn, ParamIDs::focusHi })
        gate.value(proc.apvts.getRawParameterValue(id)->load());
    gate.value(mouseInside ? mousePos.x : -1.0f);
    gate.value(mouseInside ? mousePos.y : -1.0f);
    gate.value(range.dragging());
    gate.value(Cua::generation());
    // 60 fps while the spectra move fast (> 10 x the visible step) or the user works in the
    // display, else 30: slow motion looks the same at half the cost
    vblank.setFps(rate.fps(t, gate.motion() > 10.0f || mouseInside || range.dragging() >= 0));
    if (gate.end()) repaint();
}

// ------------------------------------------------------------------------------------------ paint

float SpectrumDisplay::maxCutDb() const {
    float m = 0.0f;
    for (int i = 0; i < P; ++i) m = jmin(m, gr[i]);
    return m;
}

void SpectrumDisplay::paintStatic(Graphics& g, bool resOn) const {
    const auto r = plot();

    Cua::paintLegend(g, 12.0f, 8.0f,
                     { { Cua::purpleHi, "Output" }, { Palette::faint, "Input" }, { Palette::coral, "Shaping" }, { Palette::blue, "Range" } });

    // grid
    for (double f : { 30.0, 40.0, 60.0, 70.0, 80.0, 90.0, 300.0, 400.0, 600.0, 700.0, 800.0, 900.0, 3000.0, 4000.0, 6000.0, 7000.0, 8000.0, 9000.0 }) {
        g.setColour(Palette::grid);
        g.drawVerticalLine(roundToInt(xForFreq(f)), r.getY(), r.getBottom());
    }
    g.setFont(UmbraLookAndFeel::font(11.5f));
    for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 }) {
        const float x = xForFreq(f);
        g.setColour(Palette::gridMaj);
        g.drawVerticalLine(roundToInt(x), r.getY(), r.getBottom());
        g.setColour(Palette::dim);
        const String t = f >= 1000.0 ? String((int) (f / 1000.0)) + "k" : String((int) f);
        g.drawText(t, Rectangle<float>(x - 20, r.getBottom() + 4, 40, 14), Justification::centred);
    }
    cua::spec::freqTicks(g, [this](float f) { return xForFreq(f); }, r.getBottom());
    cua::spec::atmosGrid(g, r);
    g.setColour(Palette::coral);
    if (resOn) g.drawText("GR", Rectangle<float>(r.getX() - 34, r.getY() - 1, 28, 14), Justification::centredRight);
    for (double db : { -6.0, -12.0, -18.0 }) {
        if (!resOn) break;
        const float y = yForGr(db);
        g.setColour(Palette::coral.withAlpha(0.8f));
        g.drawText(String((int) db), Rectangle<float>(r.getX() - 34, y - 7, 28, 14), Justification::centredRight);
    }
}

void SpectrumDisplay::paint(Graphics& g) {
    const auto r = plot();
    const bool resOn = resonanceOn();

    // static layer (legend, plot background, grid, labels) is cached at the on-screen pixel density.
    // The context knows the real device-pixel scale (editor transform x retina); multiplying the
    // display and peer scales by hand double-counts on some platforms and makes a 4x larger image.
    // The cap keeps the cache bounded on very large windows; beyond it the layer is upscaled a little.
    const float scale = jlimit(0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (staticLayer.isNull() || std::abs(staticScale - scale) > 1e-3f || staticResOn != resOn || staticGen != Cua::generation()
        || staticLayer.getWidth() != roundToInt((float) getWidth() * scale)) {
        staticLayer = Image(Image::ARGB, jmax(1, roundToInt((float) getWidth() * scale)), jmax(1, roundToInt((float) getHeight() * scale)), true);
        Graphics sg(staticLayer);
        sg.addTransform(AffineTransform::scale(scale));
        if (auto* parent = getParentComponent()) { // the glass display well and chassis behind us
            Graphics::ScopedSaveState ss(sg);
            sg.addTransform(AffineTransform::translation((float) -getX(), (float) -getY()));
            parent->paint(sg);
        }
        paintStatic(sg, resOn);
        staticScale = scale;
        staticResOn = resOn;
        staticGen = Cua::generation();
    }
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.drawImageTransformed(staticLayer, AffineTransform::scale(1.0f / staticScale));

    g.saveState();
    g.reduceClipRegion(r.toNearestInt());

    // Perceptually ERB-smoothed live spectra + downward theme-reactive suppression
    float smIn[P], smOut[P], smGr[P];
    cua::spec::smoothERB(smIn, specIn, P, 1.45f);
    cua::spec::smoothERB(smOut, specOut, P, 1.45f);
    cua::spec::smoothERB(smGr, gr, P, 1.25f);

    Point<float> inPts[P], outPts[P], grPts[P];
    for (int i = 0; i < P; ++i) {
        const float x = xForFreq(AnalysisFrame::pointHz(i));
        const float inY = yForSpecDb(smIn[i]);
        // Output dips cleanly downward below input wherever suppression acts
        const float outDb = resOn ? jmin(smIn[i], smOut[i]) : smIn[i];
        inPts[i] = { x, inY };
        outPts[i] = { x, yForSpecDb(outDb) };
        grPts[i] = { x, yForGr(smGr[i]) };
    }

    if (resOn) {
        // 1. Live frequency spectrum: suppressed resonances dip and glow
        cua::spec::paintSpectrumChange(g, glowCache, r, inPts, outPts, P, Cua::purpleLo, Cua::purple, Cua::purpleHi, 2.2f, nullptr, true);

        // 2. Top theme-reactive velvet resonance suppression curtain hanging from 0 dB
        cua::spec::paintThemeCurtain(g, glowCache, r, grPts, P, r.getY(), yForGr(-kGrRange * 0.72) - r.getY(),
                                     Cua::purpleLo, Cua::purple, Cua::purpleHi);
    } else {
        Path mainFill, mainLine;
        mainFill.startNewSubPath(inPts[0].x, r.getBottom());
        cua::spec::addSmooth(mainFill, inPts, P, false);
        mainFill.lineTo(r.getRight(), r.getBottom());
        mainFill.closeSubPath();
        ColourGradient vel(Cua::purpleHi.withAlpha(0.54f), 0.0f, r.getY() + r.getHeight() * 0.2f,
                           Cua::purpleLo.withAlpha(0.04f), 0.0f, r.getBottom(), false);
        vel.addColour(0.45, Cua::purple.withAlpha(0.30f));
        g.setGradientFill(vel);
        g.fillPath(mainFill);
        cua::spec::addSmooth(mainLine, inPts, P);
        cua::spec::trace(g, mainLine, Cua::purpleHi.withAlpha(0.92f), 1.35f);
    }

    // outside the range nothing is suppressed: dim it, fading like the DSP does
    range.paintShade(g, r, resOn);
    g.restoreState();

    // range bars (outside the plot clip so a 20 Hz / 20 kHz handle isn't sliced in half)
    range.paintBars(g, r, Palette::blue, resOn);

    // readout
    if (mouseInside && r.contains(mousePos)) {
        const double f = freqForX(mousePos.x);
        const int idx = jlimit(0, P - 1, roundToInt(std::log(f / AnalysisFrame::kMinHz) / std::log(AnalysisFrame::kMaxHz / AnalysisFrame::kMinHz) * (P - 1)));
        String t = hzLabel(f);
        if (resOn) t << "   cut " << String(gr[idx], 1) << " dB";
        g.setFont(UmbraLookAndFeel::font(12.0f));
        const float tw = GlyphArrangement::getStringWidth(g.getCurrentFont(), t) + 20.0f;
        const auto box = Rectangle<float>(r.getRight() - tw - 8, r.getBottom() - 30, tw, 22);
        g.setColour(Cua::raised.withAlpha(0.94f));
        g.fillRect(box);
        g.setColour(Cua::lineHi);
        g.drawRect(box, 1.0f);
        g.setColour(Palette::ink);
        g.drawText(t, box, Justification::centred);
    }
}

// ------------------------------------------------------------------------------------------ mouse

void SpectrumDisplay::mouseMove(const MouseEvent& e) {
    mousePos = e.position;
    mouseInside = true;
    setMouseCursor(range.mouseMove(e.position, plot(), resonanceOn()) ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
}

void SpectrumDisplay::mouseExit(const MouseEvent&) { mouseInside = false; range.mouseExit(); }
void SpectrumDisplay::mouseDown(const MouseEvent& e) { range.mouseDown(e.position, plot(), resonanceOn()); }

void SpectrumDisplay::mouseDrag(const MouseEvent& e) {
    mousePos = e.position;
    range.mouseDrag(e.position.x);
}

void SpectrumDisplay::mouseUp(const MouseEvent&) { range.mouseUp(); }
