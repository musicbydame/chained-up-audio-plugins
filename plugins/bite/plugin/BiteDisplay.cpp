#include "BiteDisplay.h"

using namespace juce;
using namespace bite;
namespace v6 = cua::v6;
namespace col = cua::v6::col;

namespace {
// the stage (1158 x 434): Velvet's plot margins, the activity lane under the frequency labels
const auto kPlot = v6::stagePlot(44, 258), kLane = v6::stagePlot(334, 70);

} // namespace

BiteDisplay::BiteDisplay(BiteProcessor& p)
    : proc(p), range(p.apvts, { SbIDs::loCutOn, SbIDs::loCut, SbIDs::hiCutOn, SbIDs::hiCut }, p.undo), activity(p), spectrum(kPlot, 20) {
    addAndMakeVisible(activity);
    for (int i = 0; i < P; ++i) { specIn[i] = -120.0f; change[i] = 0.0f; }
    // Opaque: the static layer carries the editor background behind the display, so the editor
    // never has to repaint under it every frame.
    setOpaque(true);
    startTimerHz(30);
}

BiteDisplay::~BiteDisplay() { stopTimer(); }

void BiteDisplay::timerCallback() {
    if (Time::getMillisecondCounterHiRes() / 1000.0 - lastTick > 0.1 && (getPeer() == nullptr || isShowing())) tick();
}

void BiteDisplay::resized() {
    staticLayer = {};
    gate.invalidate();
    activity.setBounds(lane().getSmallestIntegerContainer());
}

Rectangle<int> BiteDisplay::spectrumArea() const { return getLocalBounds().withBottom(activity.getY()); }

Rectangle<float> BiteDisplay::plot() const { return kPlot; }
Rectangle<float> BiteDisplay::lane() const { return kLane; }

// Once per screen refresh; easing uses real elapsed time so it looks the same at 60 / 120 Hz.
void BiteDisplay::tick() {
    const double t = Time::getMillisecondCounterHiRes() / 1000.0;
    const float dt = lastTick > 0.0 ? (float) jlimit(0.0, 0.1, t - lastTick) : 1.0f / 60.0f;
    lastTick = t;
    auto ease = [dt](float tau) { return 1.0f - std::exp(-dt / tau); };

    auto& tap = proc.analysis();
    if (tap.fetch()) {
        const auto& f = tap.front();
        cua::spec::SpectrumEase(dt, !haveFrame).apply(specIn, f.inputDb, P);
        const float chIn = haveFrame ? ease(0.008f) : 1.0f, chOut = haveFrame ? ease(0.10f) : 1.0f;
        for (int i = 0; i < P; ++i) {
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

    const bool enabled = proc.apvts.getRawParameterValue(SbIDs::bypass)->load() < 0.5f;
    spectrum.update(specIn, change, enabled, range.lowHz(), range.highHz());

    gate.begin();
    gate.track(spectrum.yIn, P, 0.05f);
    gate.track(spectrum.yOut, P, 0.05f);
    gate.track(spectrum.yGain, P, 0.05f);
    gate.value(enabled);
    gate.value(spectrum.lo);
    gate.value(spectrum.hi);
    gate.value(mouseInside ? mousePos.x : -1.0f);
    gate.value(mouseInside ? mousePos.y : -1.0f);
    gate.value(range.dragging());
    // 60 fps while the spectrum moves fast or the user works in it, else 30
    vblank.setFps(rate.fps(t, gate.motion() > 10.0f || mouseInside || range.dragging() >= 0));
    if (gate.end()) repaint(spectrumArea()); // the lane redraws itself
}

float BiteDisplay::peakChangeDb() const {
    float m = 0.0f;
    for (float g : spectrum.gainDb) if (std::abs(g) > std::abs(m)) m = g;
    return m;
}

// ------------------------------------------------------------------------------------------ paint

void BiteDisplay::paintStatic(Graphics& g) const {
    const auto r = plot();
    g.fillAll(col::well);
    g.setColour(col::line);
    g.fillRect(0.0f, (float) getHeight() - 1.0f, (float) getWidth(), 1.0f); // .stage border-bottom
    for (int db : { 5, 10, 15 }) v6::stageLine(g, r, spectrum.yForGain((float) db), db == 10);
    v6::stageFreqGrid(g, r, [this](double f) { return spectrum.xForFreq(f); });
    v6::stageScale(g, "dB", r.getX() - 10, r.getY(), Justification::right);
    for (int db : { 5, 10, 15 }) v6::stageScale(g, String(db), r.getX() - 10, spectrum.yForGain((float) db), Justification::right);
    using Icon = v6::LegendIcon;
    v6::legend(g, 18, 13, { { Colour(0xffeef2f7), Icon::tamed, "OUTPUT" }, { Colour(0xff7c8596), Icon::spectrum, "INPUT" },
                            { col::cryo, Icon::cut, "SHAPING" }, { col::cryoA(0.55f), Icon::range, "RANGE" } });
}

void BiteDisplay::paint(Graphics& g) {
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

    spectrum.paint(g);
    spectrum.paintHandles(g, range.dragging(), mouseInside ? handleAt(mousePos) : -1);

    // hover readout
    if (mouseInside && r.contains(mousePos) && range.dragging() < 0) {
        const float x = mousePos.x;
        const double f = spectrum.freqForX(x);
        const float gain = spectrum.gainAt(x);
        g.setColour(col::white(0.14f));
        g.fillRect(std::round(x), r.getY(), 1.0f, r.getHeight());
        const String dotSep = String::fromUTF8(" \xc2\xb7 ");
        const String t = v6::hzText(f) + dotSep + (gain > 0 ? "BOOST " : "CUT ") + String(std::abs(gain), 1) + " dB";
        v6::pill(g, r, t, x + 12, r.getY() + 8, x > r.getX() + r.getWidth() * 0.62f ? 1 : -1);
    }
}

// ------------------------------------------------------------------------------------------ mouse

void BiteDisplay::mouseMove(const MouseEvent& e) {
    mousePos = e.position;
    mouseInside = true;
    setMouseCursor(handleAt(e.position) >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::CrosshairCursor);
}

int BiteDisplay::handleAt(Point<float> pt) const {
    return pt.y >= kPlot.getY() && pt.y <= kPlot.getBottom() ? spectrum.handleNear(pt.x) : -1;
}

void BiteDisplay::mouseExit(const MouseEvent&) { mouseInside = false; }
void BiteDisplay::mouseDown(const MouseEvent& e) { range.begin(handleAt(e.position)); }

void BiteDisplay::mouseDrag(const MouseEvent& e) {
    mousePos = e.position;
    range.move(spectrum.freqForX(e.position.x));
}

void BiteDisplay::mouseUp(const MouseEvent&) { range.end(); }
void BiteDisplay::mouseDoubleClick(const MouseEvent& e) { range.reset(handleAt(e.position)); }

// ------------------------------------------------------------------------------------------ activity lane

BiteLane::BiteLane(BiteProcessor& p) : proc(p) {
    for (auto& l : laneLevel) l = -120.0f;
    setOpaque(true); // fills its whole box
    vblank.setFps(30.0);
}

void BiteLane::push(const Frame& f) {
    // append the entries not seen yet
    const int fresh = lastHistEnd < 0 ? Frame::kHist : jlimit(0, Frame::kHist, f.histEnd - lastHistEnd);
    for (int i = Frame::kHist - fresh; i < Frame::kHist; ++i) {
        laneGain[laneHead] = f.histGain[i];
        laneLevel[laneHead] = f.histLevel[i];
        laneHead = (laneHead + 1) % kLane;
    }
    lastHistEnd = f.histEnd;
}

void BiteLane::tick() {
    // it scrolls on every analysis frame, but while it is empty (silence) that shows nothing
    bool visible = false;
    for (int i = 0; i < kLane && !visible; ++i) visible = laneLevel[i] > -60.0f || std::abs(laneGain[i]) > 0.03f;
    gate.begin();
    gate.value(visible ? laneHead : -1);
    gate.value(proc.apvts.getRawParameterValue(SbIDs::mode)->load());
    if (gate.end()) repaint();
}

void BiteLane::paint(Graphics& g) {
    const auto box = getLocalBounds().toFloat();
    g.setColour(col::well);
    g.fillRect(box);
    g.setColour(col::line);
    g.drawRect(box, 1.0f);
    const auto ln = box.reduced(2.0f);
    v6::stageLine(g, ln, ln.getCentreY(), true);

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
