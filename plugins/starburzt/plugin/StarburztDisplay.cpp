#include "StarburztDisplay.h"
#include "LookAndFeel.h"

using namespace juce;
using namespace starburzt;

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr double kChangeRange = 20.0;  // full depth: half the plot height
constexpr double kSpecTop = 0.0, kSpecBottom = -96.0;
constexpr float kLaneH = 70.0f, kLaneGap = 10.0f;

String hzLabel(double f) {
    if (f >= 1000.0) return String(f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz";
    return String(roundToInt(f)) + " Hz";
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
    activity.setBounds(lane().expanded(2.0f).getSmallestIntegerContainer());
}

Rectangle<int> StarburztDisplay::spectrumArea() const { return getLocalBounds().withBottom(activity.getY()); }

Rectangle<float> StarburztDisplay::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(42).withTrimmedRight(36).withTrimmedTop(44).withTrimmedBottom(28 + kLaneH + kLaneGap);
}

Rectangle<float> StarburztDisplay::lane() const {
    const auto r = plot();
    return { r.getX(), (float) getHeight() - kLaneH - 2.0f, r.getWidth(), kLaneH };
}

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
    gate.value(Cua::generation());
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

    Cua::paintLegend(g, 12.0f, 8.0f,
                     { { Cua::ink, "Output" }, { Cua::faint, "Input" }, { Cua::purple, "Shaping" }, { Palette::blue, "Range" } });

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
    for (double db : { 5.0, 10.0, 15.0 }) {
        const float y = r.getY() + hForChange(db);
        g.setColour(Palette::dim.withAlpha(0.85f));
        g.drawText(String((int) db), Rectangle<float>(r.getX() - 34, y - 7, 28, 14), Justification::centredRight);
    }
    g.drawText("dB", Rectangle<float>(r.getX() - 34, r.getY() - 1, 28, 14), Justification::centredRight);

}

void StarburztDisplay::paint(Graphics& g) {
    const auto r = plot();
    const bool boost = boostMode();

    const float scale = jlimit(0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (staticLayer.isNull() || std::abs(staticScale - scale) > 1e-3f || staticGen != Cua::generation()
        || staticLayer.getWidth() != roundToInt((float) getWidth() * scale)) {
        staticLayer = Image(Image::ARGB, jmax(1, roundToInt((float) getWidth() * scale)), jmax(1, roundToInt((float) getHeight() * scale)), true);
        Graphics sg(staticLayer);
        sg.addTransform(AffineTransform::scale(scale));
        if (auto* parent = getParentComponent()) { // the glass display well and chassis behind us
            Graphics::ScopedSaveState ss(sg);
            sg.addTransform(AffineTransform::translation((float) -getX(), (float) -getY()));
            parent->paint(sg);
        }
        paintStatic(sg);
        staticScale = scale;
        staticGen = Cua::generation();
    }
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.drawImageTransformed(staticLayer, AffineTransform::scale(1.0f / staticScale));

    {
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(r.toNearestInt());

        // Perceptually ERB-smoothed live spectrum + theme-reactive transient cut/boost glow
        float smIn[P], smCh[P];
        cua::spec::smoothERB(smIn, specIn, P, 1.45f);
        cua::spec::smoothERB(smCh, change, P, 1.25f);

        const Colour loCol = boost ? Cua::altPale : Cua::purpleLo;
        const Colour midCol = boost ? Cua::alt : Cua::purple;
        const Colour hiCol = boost ? Cua::alt.interpolatedWith(Colours::white, 0.35f) : Cua::purpleHi;

        Point<float> inPts[P], outPts[P], cp[P];
        for (int i = 0; i < P; ++i) {
            const float x = xForFreq(Frame::pointHz(i));
            const float inY = yForSpecDb(smIn[i]);
            inPts[i] = { x, inY };
            outPts[i] = { x, yForSpecDb(smIn[i] + smCh[i]) }; // change < 0 cut (dips), > 0 boost (glows up)
            cp[i] = { x, r.getY() + hForChange(smCh[i]) };
        }

        // 1. Live spectrum: cut dips down, boost glows up, in the mode colours
        // the curtain is the ceiling: a boost flaring up fades out below it instead of running into it
        cua::spec::paintSpectrumChange(g, glowCache, r, inPts, outPts, P, loCol, midCol, hiCol, 1.0f, cp);

        // 2. Top theme-reactive velvet transient curtain hanging from 0 dB
        cua::spec::paintThemeCurtain(g, glowCache, r, cp, P, r.getY(), r.getHeight() * 0.54f, loCol, midCol, hiCol);

        // outside the multiband range nothing is processed: dim it, fading like the DSP does
        range.paintShade(g, r);
    }

    // range bars (outside the plot clip so a 20 Hz / 20 kHz handle isn't sliced in half)
    range.paintBars(g, r, Palette::blue);

    // readout
    if (mouseInside && r.contains(mousePos)) {
        const double f = freqForX(mousePos.x);
        const int idx = jlimit(0, P - 1, roundToInt(std::log(f / kMinHz) / std::log(kMaxHz / kMinHz) * (P - 1)));
        String t = hzLabel(f) + "   " + (change[idx] < 0 ? "cut " : "boost ") + String(std::abs(change[idx]), 1) + " dB";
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
    gate.value(Cua::generation());
    if (gate.end()) repaint();
}

void StarburztLane::paint(Graphics& g) {
    const auto box = getLocalBounds().toFloat();
    const auto ln = box.reduced(2.0f);
    g.setColour(Cua::well);
    g.fillRect(box);
    g.setColour(Cua::lineHi);
    g.drawRect(box, 1.0f);
    g.setColour(Cua::grid);
    g.drawHorizontalLine(roundToInt(ln.getCentreY()), ln.getX(), ln.getRight());

    // input level (grey, mirrored) and the change on top of it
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
    g.setColour(Palette::ink.withAlpha(0.16f));
    g.fillPath(lvl.done());
    g.setColour((boost ? Cua::alt : Cua::shade).withAlpha(0.85f));
    g.fillPath(chg.done());
    g.setFont(UmbraLookAndFeel::caption());
    g.setColour(Palette::dim);
    g.drawText("TRANSIENT ACTIVITY", Rectangle<float>(ln.getX() + 8, ln.getY() + 4, 220, 12), Justification::centredLeft);
    g.drawText("NOW", Rectangle<float>(ln.getRight() - 48, ln.getY() + 4, 40, 12), Justification::centredRight);
}
