#include "StarburztDisplay.h"
#include "ChainedUpEqIcons.h"
#include "LookAndFeel.h"

using namespace juce;
using namespace starburzt;

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr double kCurveRange = 12.0;   // +-dB of the sensitivity curve
constexpr double kChangeRange = 20.0;  // full depth: half the plot height
constexpr double kSpecTop = 0.0, kSpecBottom = -96.0;
constexpr float kNodeR = 10.0f, kLaneH = 70.0f, kLaneGap = 10.0f;
const char* const kNodeText[5] = { "L", "1", "2", "3", "H" };

String hzLabel(double f) {
    if (f >= 1000.0) return String(f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz";
    return String(roundToInt(f)) + " Hz";
}

int shapeFor(int band, CurveType t) {
    if (band == Curve::kLoCut) return cua::eq::LowCut;
    if (band == Curve::kHiCut) return cua::eq::HighCut;
    return t == CurveType::Tilt ? (int) cua::eq::Tilt : (int) t;
}
} // namespace

StarburztDisplay::StarburztDisplay(StarburztProcessor& p) : proc(p) {
    for (int i = 0; i < P; ++i) { specIn[i] = -120.0f; change[i] = 0.0f; }
    for (int i = 0; i < kLane; ++i) laneLevel[i] = -120.0f;
    for (int i = 0; i < kCurvePts; ++i) curveHz[i] = (float) (kMinHz * std::pow(kMaxHz / kMinHz, (double) i / (kCurvePts - 1)));
    curve = proc.readCurve();
    setOpaque(true);
    startTimerHz(30);
}

StarburztDisplay::~StarburztDisplay() { stopTimer(); }

void StarburztDisplay::timerCallback() {
    if (Time::getMillisecondCounterHiRes() / 1000.0 - lastTick > 0.1) tick();
}

bool StarburztDisplay::boostMode() const { return proc.apvts.getRawParameterValue(SbIDs::mode)->load() > 0.5f; }
float StarburztDisplay::maxDepth() const { return (float) kChangeRange; }

void StarburztDisplay::resized() { staticLayer = {}; }

Rectangle<float> StarburztDisplay::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(38).withTrimmedRight(34).withTrimmedTop(30).withTrimmedBottom(22 + kLaneH + kLaneGap);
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

float StarburztDisplay::yForCurveDb(double db) const {
    const auto r = plot();
    return r.getCentreY() - (float) (db / kCurveRange) * r.getHeight() * 0.42f;
}

double StarburztDisplay::curveDbForY(float y) const {
    const auto r = plot();
    return (r.getCentreY() - y) / (r.getHeight() * 0.42f) * kCurveRange;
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
        // append the lane entries we have not seen yet
        const int fresh = lastHistEnd < 0 ? Frame::kHist : jlimit(0, Frame::kHist, f.histEnd - lastHistEnd);
        for (int i = Frame::kHist - fresh; i < Frame::kHist; ++i) {
            laneGain[laneHead] = f.histGain[i];
            laneLevel[laneHead] = f.histLevel[i];
            laneHead = (laneHead + 1) % kLane;
        }
        lastHistEnd = f.histEnd;
        haveFrame = true;
    } else if (haveFrame) {
        const float fall = 48.0f * dt, rel = ease(0.12f);
        for (int i = 0; i < P; ++i) { specIn[i] -= fall; change[i] -= change[i] * rel; }
    }
    if (haveFrame) peak.update(specIn, P, dt);
    curve = proc.readCurve();
    updateCurve();
    repaint();
}

void StarburztDisplay::updateCurve() {
    const double fs = proc.currentSampleRate();
    if (curveValid && curve == curveKey && curveKeySel == selected && std::abs(curveKeyFs - fs) < 0.5) return;
    curveKey = curve;
    curveKeySel = selected;
    curveKeyFs = fs;
    curveValid = true;
    for (int i = 0; i < kCurvePts; ++i) {
        curveSum[i] = (float) curveDb(curve, curveHz[i]);
        curveSel[i] = (float) bandDb(curve.band[selected], selected, curveHz[i]);
    }
}

float StarburztDisplay::peakChangeDb() const {
    float m = 0.0f;
    for (int i = 0; i < P; ++i) if (std::abs(change[i]) > std::abs(m)) m = change[i];
    return m;
}

Point<float> StarburztDisplay::nodePosition(int b) const {
    const auto& c = curve.band[b];
    const float x = xForFreq(jlimit(kMinHz, kMaxHz, (double) c.freqHz));
    const bool cut = b == Curve::kLoCut || b == Curve::kHiCut;
    return { x, yForCurveDb(cut ? 0.0 : jlimit(-kCurveRange, kCurveRange, (double) c.gainDb)) };
}

int StarburztDisplay::hitBand(Point<float> pt) const {
    int best = -1;
    float bestD = kNodeR + 4.0f;
    for (int b = 0; b < Curve::kBands; ++b) {
        const float d = nodePosition(b).getDistanceFrom(pt);
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

RangedAudioParameter* StarburztDisplay::param(int band, const char* name) const { return proc.apvts.getParameter(SbIDs::band(band, name)); }

void StarburztDisplay::setParam(RangedAudioParameter* p, float value) {
    if (p == nullptr) return;
    const bool inGesture = std::find(gestureParams.begin(), gestureParams.end(), p) != gestureParams.end();
    if (!inGesture) p->beginChangeGesture();
    p->setValueNotifyingHost(p->convertTo0to1(value));
    if (!inGesture) p->endChangeGesture();
}

void StarburztDisplay::setListen(int band) {
    if (auto* p = proc.apvts.getParameter(SbIDs::listen)) p->setValueNotifyingHost(p->convertTo0to1((float) (band + 1)));
}

// ------------------------------------------------------------------------------------------ paint

void StarburztDisplay::paintStatic(Graphics& g) const {
    g.fillAll(Palette::panel);
    const auto r = plot();

    // legend
    {
        auto lg = getLocalBounds().toFloat().withHeight(18.0f).withTrimmedLeft(r.getX() - 2);
        g.setFont(UmbraLookAndFeel::font(12.0f));
        auto item = [&](const String& t, Colour c) {
            const float tw = GlyphArrangement::getStringWidth(g.getCurrentFont(), t);
            g.setColour(c);
            g.fillRoundedRectangle(lg.removeFromLeft(14.0f).withSizeKeepingCentre(14.0f, 4.0f), 2.0f);
            lg.removeFromLeft(7.0f);
            g.setColour(Palette::dim);
            g.drawText(t, lg.removeFromLeft(tw + 2), Justification::centredLeft);
            lg.removeFromLeft(18.0f);
        };
        item("Input", Cua::purple);
        item("Cut", Cua::shade);
        item("Boost", Cua::alt);
        item("Sensitivity curve", Palette::curve);
        g.setColour(Palette::dim);
        g.drawText(String(CharPointer_UTF8("Drag a node  \xc2\xb7  wheel for width  \xc2\xb7  alt-drag to listen")),
                   lg.withTrimmedRight((float) getWidth() - r.getRight()), Justification::centredRight);
    }

    g.setGradientFill(ColourGradient(Cua::well.interpolatedWith(Cua::raised, 0.35f), 0, r.getY(), Cua::well, 0, r.getBottom(), false));
    g.fillRect(r.expanded(2.0f));
    g.setColour(Cua::lineHi);
    g.drawRect(r.expanded(2.0f), 1.0f);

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
    for (double db : { -12.0, -6.0, 0.0, 6.0, 12.0 }) {
        const float y = yForCurveDb(db);
        g.setColour(db == 0.0 ? Cua::gridMaj.brighter(0.4f) : Cua::grid);
        g.drawHorizontalLine(roundToInt(y), r.getX(), r.getRight());
        g.setColour(Palette::dim);
        g.drawText(db == 0.0 ? "0" : (db > 0 ? "+" : "-") + String((int) std::abs(db)), Rectangle<float>(r.getRight() + 6, y - 7, 28, 14),
                   Justification::centredLeft);
    }
    for (double db : { 5.0, 10.0, 15.0 }) {
        const float y = r.getY() + hForChange(db);
        g.setColour(Palette::dim.withAlpha(0.85f));
        g.drawText(String((int) db), Rectangle<float>(r.getX() - 34, y - 7, 28, 14), Justification::centredRight);
    }
    g.drawText("dB", Rectangle<float>(r.getX() - 34, r.getY() - 1, 28, 14), Justification::centredRight);

    // activity lane
    const auto ln = lane();
    g.setColour(Cua::well);
    g.fillRect(ln.expanded(2.0f));
    g.setColour(Cua::lineHi);
    g.drawRect(ln.expanded(2.0f), 1.0f);
    g.setColour(Cua::grid);
    g.drawHorizontalLine(roundToInt(ln.getCentreY()), ln.getX(), ln.getRight());
}

void StarburztDisplay::paint(Graphics& g) {
    const auto r = plot();
    const bool boost = boostMode();
    const Colour changeCol = boost ? Cua::alt : Cua::shade;

    const float scale = jlimit(0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (staticLayer.isNull() || std::abs(staticScale - scale) > 1e-3f || staticGen != Cua::generation()
        || staticLayer.getWidth() != roundToInt((float) getWidth() * scale)) {
        staticLayer = Image(Image::RGB, jmax(1, roundToInt((float) getWidth() * scale)), jmax(1, roundToInt((float) getHeight() * scale)), true);
        Graphics sg(staticLayer);
        sg.addTransform(AffineTransform::scale(scale));
        paintStatic(sg);
        staticScale = scale;
        staticGen = Cua::generation();
    }
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.drawImageTransformed(staticLayer, AffineTransform::scale(1.0f / staticScale));

    {
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(r.toNearestInt());

        // input spectrum: filled in the finish's colour sweep, a neon line on top
        Point<float> pts[P];
        for (int i = 0; i < P; ++i) pts[i] = { xForFreq(Frame::pointHz(i)), yForSpecDb(specIn[i]) };
        Path line, fill;
        cua::spec::addSmooth(line, pts, P);
        fill.startNewSubPath(pts[0].x, r.getBottom());
        cua::spec::addSmooth(fill, pts, P, false);
        fill.lineTo(r.getRight(), r.getBottom());
        fill.closeSubPath();
        ColourGradient cg(Cua::purpleHi.withAlpha(cua::spec::fillAlpha(0.26f)), r.getX(), 0, Cua::purpleLo.withAlpha(cua::spec::fillAlpha(0.2f)), r.getRight(), 0, false);
        cg.addColour(0.5, Cua::purple.withAlpha(cua::spec::fillAlpha(0.26f)));
        g.setGradientFill(cg);
        g.fillPath(fill);
        cua::spec::fadeDown(g, fill, r.getY() + r.getHeight() * 0.25f, r.getBottom(), 0.5f);
        cua::spec::trace(g, line, Cua::purple.withAlpha(0.9f), 1.3f);

        if ((int) peak.v.size() == P) {
            Point<float> pk[P];
            for (int i = 0; i < P; ++i) pk[i] = { xForFreq(Frame::pointHz(i)), yForSpecDb(peak.v[(size_t) i]) };
            Path pp, dotted;
            cua::spec::addSmooth(pp, pk, P);
            const float dashes[] = { 2.0f, 3.0f };
            PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded).createDashedStroke(dotted, pp, dashes, 2);
            g.setColour(Palette::ink.withAlpha(0.22f));
            g.fillPath(dotted);
        }

        // the processing map: what is being cut (or boosted) right now, hanging from the top
        Path ch;
        ch.startNewSubPath(r.getX(), r.getY());
        Point<float> cp[P];
        for (int i = 0; i < P; ++i) cp[i] = { xForFreq(Frame::pointHz(i)), r.getY() + hForChange(change[i]) };
        cua::spec::addSmooth(ch, cp, P, false);
        ch.lineTo(r.getRight(), r.getY());
        ch.closeSubPath();
        g.setGradientFill(ColourGradient(changeCol.withAlpha(0.42f), 0, r.getY(), changeCol.withAlpha(0.10f), 0, r.getY() + r.getHeight() * 0.5f, false));
        g.fillPath(ch);
        Path cl;
        cua::spec::addSmooth(cl, cp, P);
        cua::spec::trace(g, cl, changeCol, 1.6f);

        // sensitivity curve: selected band's own shape, then the total
        auto curvePath = [&](const float* db) {
            Path p;
            p.preallocateSpace(kCurvePts * 3 + 3);
            for (int i = 0; i < kCurvePts; ++i) {
                const float x = xForFreq(curveHz[i]);
                const float y = yForCurveDb(jlimit(-kCurveRange * 1.25, kCurveRange * 1.25, (double) db[i]));
                if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
            }
            return p;
        };
        const auto selCol = Palette::band(selected);
        if (curve.band[selected].on) {
            Path p = curvePath(curveSel), f = p;
            f.lineTo(r.getRight(), yForCurveDb(0));
            f.lineTo(r.getX(), yForCurveDb(0));
            f.closeSubPath();
            g.setColour(selCol.withAlpha(0.13f));
            g.fillPath(f);
            g.setColour(selCol.withAlpha(0.55f));
            g.strokePath(p, PathStrokeType(1.2f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        const Path total = curvePath(curveSum);
        g.setColour(Palette::curve.withAlpha(0.12f));
        g.strokePath(total, PathStrokeType(4.0f, PathStrokeType::curved, PathStrokeType::rounded), AffineTransform::translation(0.0f, 1.5f));
        g.setColour(Palette::curve);
        g.strokePath(total, PathStrokeType(2.2f, PathStrokeType::curved, PathStrokeType::rounded));

        // band listen: shade the range being heard
        const int listen = roundToInt(proc.apvts.getRawParameterValue(SbIDs::listen)->load()) - 1;
        if (listen >= 0) {
            cua::spec::Envelope cols(1.5f, 0.0f);
            for (float x = r.getX(); x < r.getRight(); x += 3.0f) {
                const float w = (float) listenWeight(curve, listen, freqForX(x + 1.5f));
                if (w > 0.02f) cols.add(x + 1.5f, r.getY(), r.getY() + r.getHeight() * w);
                else cols.gap();
            }
            g.setColour(Palette::band(listen).withAlpha(0.10f));
            g.fillPath(cols.done());
        }
    }

    // nodes (drawn outside plot clip so 20 Hz / 20 kHz handles aren't sliced in half)
    g.setFont(UmbraLookAndFeel::font(11.5f, true));
    for (int b = 0; b < Curve::kBands; ++b) {
        const auto pos = nodePosition(b);
        const bool on = curve.band[b].on;
        const auto col = Palette::band(b);
        const float rr = kNodeR + (b == hover || b == dragBand ? 1.5f : 0.0f);
        if (b == selected) {
            const float sr = rr + 7.0f;
            g.setColour(col.withAlpha(on ? 0.16f : 0.07f));
            g.fillEllipse(pos.x - sr, pos.y - sr, sr * 2, sr * 2);
            g.setColour(col.withAlpha(on ? 0.7f : 0.35f));
            g.drawEllipse(pos.x - sr, pos.y - sr, sr * 2, sr * 2, 1.5f);
        }
        const auto node = Rectangle<float>(rr * 2, rr * 2).withCentre(pos);
        g.setColour(Palette::ink.withAlpha(0.18f));
        g.fillEllipse(node.translated(0, 1.5f).expanded(1.0f));
        g.setColour(on ? col : Cua::well);
        g.fillEllipse(node);
        g.setColour(on ? Cua::well : col.withAlpha(0.6f));
        g.drawEllipse(node.expanded(on ? 1.0f : 0.0f), on ? 2.5f : 1.5f);
        g.setColour(on ? Cua::onAccent : col.withAlpha(0.8f));
        g.drawText(kNodeText[b], node, Justification::centred);
    }

    // activity lane: input level (grey, mirrored) and the change on top of it, newest at the right
    {
        const auto ln = lane();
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
        g.setColour(changeCol.withAlpha(0.85f));
        g.fillPath(chg.done());
        g.setFont(UmbraLookAndFeel::caption());
        g.setColour(Palette::dim);
        g.drawText("ACTIVITY", Rectangle<float>(ln.getX() + 8, ln.getY() + 4, 120, 12), Justification::centredLeft);
        g.drawText("NOW", Rectangle<float>(ln.getRight() - 48, ln.getY() + 4, 40, 12), Justification::centredRight);
    }

    // readout
    if (mouseInside && r.contains(mousePos)) {
        const double f = freqForX(mousePos.x);
        const int idx = jlimit(0, P - 1, roundToInt(std::log(f / kMinHz) / std::log(kMaxHz / kMinHz) * (P - 1)));
        String t = hzLabel(f) + "   weight " + String(curveDb(curve, f), 1) + " dB   " + (change[idx] < 0 ? "cut " : "boost ")
                   + String(std::abs(change[idx]), 1) + " dB";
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
    hover = hitBand(e.position);
    setMouseCursor(hover >= 0 ? MouseCursor::DraggingHandCursor : MouseCursor::NormalCursor);
}

void StarburztDisplay::mouseExit(const MouseEvent&) { mouseInside = false; hover = -1; }

void StarburztDisplay::mouseDown(const MouseEvent& e) {
    const int b = hitBand(e.position);
    if (b < 0) return;
    selected = b;
    if (onBandSelected) onBandSelected(b);
    if (e.mods.isPopupMenu()) { showBandMenu(b); return; }
    dragBand = b;
    if (!curve.band[b].on) setParam(param(b, "on"), 1.0f); // grabbing a sleeping node wakes it
    for (auto* p : { param(b, "freq"), param(b, "gain") }) { p->beginChangeGesture(); gestureParams.push_back(p); }
    if (e.mods.isAltDown()) { listenWhileDrag = b; setListen(b); }
}

void StarburztDisplay::mouseDrag(const MouseEvent& e) {
    mousePos = e.position;
    if (dragBand < 0) return;
    setParam(param(dragBand, "freq"), (float) freqForX(e.position.x));
    if (dragBand != Curve::kLoCut && dragBand != Curve::kHiCut)
        setParam(param(dragBand, "gain"), (float) jlimit(-kCurveRange, kCurveRange, curveDbForY(e.position.y)));
}

void StarburztDisplay::mouseUp(const MouseEvent&) {
    for (auto* p : gestureParams) p->endChangeGesture();
    gestureParams.clear();
    dragBand = -1;
    if (listenWhileDrag >= 0) { setListen(-1); listenWhileDrag = -1; }
}

void StarburztDisplay::mouseDoubleClick(const MouseEvent& e) {
    const int b = hitBand(e.position);
    if (b >= 0) setParam(param(b, "on"), curve.band[b].on ? 0.0f : 1.0f);
}

void StarburztDisplay::mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) {
    const int b = hitBand(e.position) >= 0 ? hitBand(e.position) : selected;
    const float dir = w.deltaY * (w.isReversed ? -1.0f : 1.0f);
    if (b == Curve::kLoCut || b == Curve::kHiCut) {
        if (std::abs(dir) < 0.01f) return;
        setParam(param(b, "slope"), (float) jlimit(0, 3, (int) curve.band[b].slope + (dir > 0 ? 1 : -1)));
        return;
    }
    setParam(param(b, "q"), jlimit(0.2f, 6.0f, curve.band[b].q * std::pow(2.0f, dir * 1.5f)));
}

void StarburztDisplay::showBandMenu(int b) {
    PopupMenu m;
    if (b != Curve::kLoCut && b != Curve::kHiCut) {
        const char* names[] = { "Bell", "Low Shelf", "High Shelf", "Tilt" };
        for (int t = 0; t < 4; ++t)
            m.addItem(PopupMenu::Item(names[t]).setID(t + 1).setTicked((int) curve.band[b].type == t)
                          .setImage(cua::eq::makeIcon(shapeFor(b, (CurveType) t), Colour(0xffd8dde4))));
    } else {
        const char* slopes[] = { "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct" };
        for (int s = 0; s < 4; ++s) m.addItem(PopupMenu::Item(slopes[s]).setID(20 + s).setTicked((int) curve.band[b].slope == s));
    }
    m.addSeparator();
    m.addItem(11, curve.band[b].on ? "Disable band" : "Enable band");
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMousePosition(),
                    [this, b, safe = Component::SafePointer<StarburztDisplay>(this)](int r) {
                        if (safe == nullptr || r == 0) return;
                        if (r <= 4) setParam(param(b, "type"), (float) (r - 1));
                        else if (r >= 20) setParam(param(b, "slope"), (float) (r - 20));
                        else if (r == 11) setParam(param(b, "on"), curve.band[b].on ? 0.0f : 1.0f);
                    });
}
