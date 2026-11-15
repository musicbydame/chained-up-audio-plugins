#include "SpectrumDisplay.h"
#include "LookAndFeel.h"

using namespace juce;
using namespace quell;

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr double kEqRange = 18.0;   // +-dB shown for the EQ curve
constexpr double kGrRange = 24.0;   // gain reduction scale, hangs from the top
constexpr double kSpecTop = 6.0, kSpecBottom = -90.0;
constexpr float kNodeR = 8.0f;

String hzLabel(double f) {
    if (f >= 1000.0) return String(f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz";
    return String(roundToInt(f)) + " Hz";
}
} // namespace

SpectrumDisplay::SpectrumDisplay(QuellAudioProcessor& p) : proc(p) {
    for (int i = 0; i < P; ++i) { specIn[i] = -120.0f; specOut[i] = -120.0f; gr[i] = 0.0f; }
    setOpaque(true);
    startTimerHz(60);
}

SpectrumDisplay::~SpectrumDisplay() { stopTimer(); }

void SpectrumDisplay::resized() {}

Rectangle<float> SpectrumDisplay::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(34).withTrimmedRight(34).withTrimmedTop(8).withTrimmedBottom(20);
}

float SpectrumDisplay::xForFreq(double f) const {
    const auto r = plot();
    return r.getX() + (float) (std::log(f / kMinHz) / std::log(kMaxHz / kMinHz)) * r.getWidth();
}

double SpectrumDisplay::freqForX(float x) const {
    const auto r = plot();
    return kMinHz * std::pow(kMaxHz / kMinHz, jlimit(0.0, 1.0, (double) ((x - r.getX()) / r.getWidth())));
}

float SpectrumDisplay::yForEqDb(double db) const {
    const auto r = plot();
    return r.getCentreY() - (float) (db / kEqRange) * r.getHeight() * 0.46f;
}

double SpectrumDisplay::eqDbForY(float y) const {
    const auto r = plot();
    return (r.getCentreY() - y) / (r.getHeight() * 0.46f) * kEqRange;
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

void SpectrumDisplay::timerCallback() {
    auto& tap = proc.analysis();
    if (tap.fetch()) {
        const auto& f = tap.front();
        for (int i = 0; i < P; ++i) {
            const float a = haveFrame ? 0.3f : 1.0f;
            specIn[i] += (f.inputDb[i] - specIn[i]) * a;
            specOut[i] += (f.outputDb[i] - specOut[i]) * a;
            gr[i] += (f.gainDb[i] - gr[i]) * (haveFrame ? 0.5f : 1.0f);
        }
        haveFrame = true;
    } else if (haveFrame) {
        // transport stopped or plug-in bypassed by the host: let the display fall away
        for (int i = 0; i < P; ++i) { specIn[i] -= 0.8f; specOut[i] -= 0.8f; gr[i] *= 0.9f; }
    }
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        bands[b] = proc.readBand(b);
        dyn[b] = proc.bandDynamicGainDb(b);
    }
    repaint();
}

double SpectrumDisplay::eqCurveDb(double f, bool includeDynamic) const {
    const double fs = proc.currentSampleRate();
    double sum = 0.0;
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        if (!bands[b].on) continue;
        const double g = bands[b].gainDb + (includeDynamic ? dyn[b] : 0.0f);
        sum += DynamicEq::magnitudeDb(bands[b], g, f, fs);
    }
    return sum;
}

Point<float> SpectrumDisplay::nodePosition(int b) const {
    const auto& p = bands[b];
    const float x = xForFreq(p.freqHz);
    const float y = bandHasGain(p.type) ? yForEqDb(jlimit(-kEqRange, kEqRange, (double) p.gainDb)) : yForEqDb(0.0);
    return { x, y };
}

int SpectrumDisplay::hitBand(Point<float> pt) const {
    int best = -1;
    float bestD = kNodeR + 4.0f;
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        if (!bands[b].on && b != selected) continue;
        const float d = nodePosition(b).getDistanceFrom(pt);
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

int SpectrumDisplay::hitFocus(Point<float> pt) const {
    const auto r = plot();
    if (pt.y < r.getY() || pt.y > r.getBottom()) return -1;
    const float xl = xForFreq(proc.apvts.getRawParameterValue(ParamIDs::focusLo)->load());
    const float xh = xForFreq(proc.apvts.getRawParameterValue(ParamIDs::focusHi)->load());
    if (std::abs(pt.x - xl) < 6.0f) return 0;
    if (std::abs(pt.x - xh) < 6.0f) return 1;
    return -1;
}

RangedAudioParameter* SpectrumDisplay::param(int band, const char* name) const {
    return proc.apvts.getParameter(ParamIDs::band(band, name));
}
RangedAudioParameter* SpectrumDisplay::param(const char* id) const { return proc.apvts.getParameter(id); }

void SpectrumDisplay::setParam(RangedAudioParameter* p, float value) {
    if (p == nullptr) return;
    const bool inGesture = std::find(gestureParams.begin(), gestureParams.end(), p) != gestureParams.end();
    if (!inGesture) p->beginChangeGesture();
    p->setValueNotifyingHost(p->convertTo0to1(value));
    if (!inGesture) p->endChangeGesture();
}

// ------------------------------------------------------------------------------------------ paint

void SpectrumDisplay::paint(Graphics& g) {
    g.fillAll(Palette::face);
    const auto r = plot();
    g.setColour(Palette::panel);
    g.fillRoundedRectangle(r.expanded(2.0f), 6.0f);

    // grid
    g.setFont(QuellLookAndFeel::font(10.5f));
    for (double f : { 30.0, 50.0, 100.0, 200.0, 300.0, 500.0, 1000.0, 2000.0, 3000.0, 5000.0, 10000.0, 20000.0 }) {
        const float x = xForFreq(f);
        g.setColour(Palette::grid);
        g.drawVerticalLine(roundToInt(x), r.getY(), r.getBottom());
        g.setColour(Palette::dim);
        const String t = f >= 1000.0 ? String((int) (f / 1000.0)) + "k" : String((int) f);
        g.drawText(t, Rectangle<float>(x - 20, r.getBottom() + 3, 40, 14), Justification::centred);
    }
    for (double db : { -12.0, -6.0, 0.0, 6.0, 12.0 }) {
        const float y = yForEqDb(db);
        g.setColour(db == 0.0 ? Palette::line.brighter(0.15f) : Palette::grid);
        g.drawHorizontalLine(roundToInt(y), r.getX(), r.getRight());
        g.setColour(Palette::dim);
        g.drawText((db > 0 ? "+" : "") + String((int) db), Rectangle<float>(r.getRight() + 4, y - 7, 28, 14), Justification::centredLeft);
    }
    for (double db : { -6.0, -12.0, -18.0 }) {
        const float y = yForGr(db);
        g.setColour(Palette::orange.withAlpha(0.55f));
        g.drawText(String((int) db), Rectangle<float>(r.getX() - 32, y - 7, 28, 14), Justification::centredRight);
    }

    g.saveState();
    g.reduceClipRegion(r.toNearestInt());

    // focus band: shade what lies outside it
    const float fLo = proc.apvts.getRawParameterValue(ParamIDs::focusLo)->load();
    const float fHi = proc.apvts.getRawParameterValue(ParamIDs::focusHi)->load();
    const bool resOn = proc.apvts.getRawParameterValue(ParamIDs::resOn)->load() > 0.5f;
    g.setColour(Colours::black.withAlpha(0.35f));
    g.fillRect(Rectangle<float>(r.getX(), r.getY(), xForFreq(fLo) - r.getX(), r.getHeight()));
    g.fillRect(Rectangle<float>(xForFreq(fHi), r.getY(), r.getRight() - xForFreq(fHi), r.getHeight()));

    // spectra
    auto specPath = [&](const float* db, bool closed) {
        Path p;
        for (int i = 0; i < P; ++i) {
            const float x = xForFreq(AnalysisFrame::pointHz(i)), y = yForSpecDb(db[i]);
            if (i > 0) p.lineTo(x, y);
            else if (closed) { p.startNewSubPath(x, r.getBottom()); p.lineTo(x, y); }
            else p.startNewSubPath(x, y);
        }
        if (closed) { p.lineTo(r.getRight(), r.getBottom()); p.closeSubPath(); }
        return p;
    };
    g.setColour(Colour(0xff6b6a64).withAlpha(0.25f));
    g.fillPath(specPath(specIn, true));
    g.setColour(Colour(0xff8d8b84).withAlpha(0.55f));
    g.strokePath(specPath(specIn, false), PathStrokeType(1.0f));
    if (resOn) {
        g.setColour(Palette::ink.withAlpha(0.35f));
        g.strokePath(specPath(specOut, false), PathStrokeType(1.0f));
    }

    // resonance gain reduction, hanging from the top
    if (resOn) {
        Path grp;
        grp.startNewSubPath(r.getX(), r.getY());
        for (int i = 0; i < P; ++i) grp.lineTo(xForFreq(AnalysisFrame::pointHz(i)), yForGr(gr[i]));
        grp.lineTo(r.getRight(), r.getY());
        grp.closeSubPath();
        g.setColour(Palette::orange.withAlpha(0.28f));
        g.fillPath(grp);
        Path grl;
        for (int i = 0; i < P; ++i) {
            const float x = xForFreq(AnalysisFrame::pointHz(i)), y = yForGr(gr[i]);
            if (i == 0) grl.startNewSubPath(x, y); else grl.lineTo(x, y);
        }
        g.setColour(Palette::orange);
        g.strokePath(grl, PathStrokeType(1.6f));
    }

    // EQ: selected band's own curve, then the total (static thin, live thick)
    const int W = jmax(2, (int) r.getWidth() / 2);
    auto curve = [&](auto fn) {
        Path p;
        for (int i = 0; i <= W; ++i) {
            const float x = r.getX() + r.getWidth() * (float) i / (float) W;
            const float y = yForEqDb(jlimit(-kEqRange * 1.3, kEqRange * 1.3, fn(freqForX(x))));
            if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
        }
        return p;
    };
    const double fs = proc.currentSampleRate();
    if (bands[selected].on) {
        const auto& sb = bands[selected];
        Path p = curve([&](double f) { return DynamicEq::magnitudeDb(sb, sb.gainDb + dyn[selected], f, fs); });
        Path fill = p;
        fill.lineTo(r.getRight(), yForEqDb(0));
        fill.lineTo(r.getX(), yForEqDb(0));
        fill.closeSubPath();
        g.setColour(Palette::band(selected).withAlpha(0.14f));
        g.fillPath(fill);
    }
    bool anyDyn = false;
    for (int b = 0; b < DynamicEq::kNumBands; ++b) anyDyn |= bands[b].on && std::abs(dyn[b]) > 0.01f;
    if (anyDyn) {
        g.setColour(Palette::ink.withAlpha(0.35f));
        g.strokePath(curve([&](double f) { return eqCurveDb(f, false); }), PathStrokeType(1.0f));
    }
    g.setColour(Palette::ink.withAlpha(0.95f));
    g.strokePath(curve([&](double f) { return eqCurveDb(f, true); }), PathStrokeType(2.0f));

    // focus handles
    for (int i = 0; i < 2; ++i) {
        const float x = xForFreq(i == 0 ? fLo : fHi);
        g.setColour(Palette::blue.withAlpha(dragFocus == i ? 1.0f : 0.75f));
        g.drawLine(x, r.getY(), x, r.getBottom(), 1.5f);
        const float hy = r.getBottom() - 16.0f;
        g.setColour(Palette::face);
        g.fillEllipse(x - 6, hy - 6, 12, 12);
        g.setColour(Palette::blue);
        g.drawEllipse(x - 6, hy - 6, 12, 12, 2.0f);
    }

    // band nodes
    g.setFont(QuellLookAndFeel::font(10.5f, true));
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        if (!bands[b].on && b != selected) continue;
        const auto pos = nodePosition(b);
        const auto col = Palette::band(b);
        if (bands[b].on && bandHasGain(bands[b].type) && std::abs(dyn[b]) > 0.05f) {
            const float yd = yForEqDb(jlimit(-kEqRange, kEqRange, (double) (bands[b].gainDb + dyn[b])));
            g.setColour(col.withAlpha(0.8f));
            g.drawLine(pos.x, pos.y, pos.x, yd, 2.0f);
            g.fillEllipse(pos.x - 3, yd - 3, 6, 6);
        }
        const float rr = kNodeR + (b == hover || b == dragBand ? 1.5f : 0.0f);
        if (bands[b].on) {
            g.setColour(col);
            g.fillEllipse(pos.x - rr, pos.y - rr, rr * 2, rr * 2);
            g.setColour(Palette::panel);
        } else {
            g.setColour(col.withAlpha(0.6f));
            g.drawEllipse(pos.x - rr, pos.y - rr, rr * 2, rr * 2, 1.5f);
        }
        g.drawText(String(b + 1), Rectangle<float>(pos.x - rr, pos.y - rr, rr * 2, rr * 2), Justification::centred);
        if (b == selected) {
            g.setColour(Palette::ink);
            g.drawEllipse(pos.x - rr - 3, pos.y - rr - 3, (rr + 3) * 2, (rr + 3) * 2, 1.2f);
        }
        if (bands[b].dynamic && bandHasGain(bands[b].type)) {
            g.setColour(col);
            g.drawEllipse(pos.x - rr - 5.5f, pos.y - rr - 5.5f, (rr + 5.5f) * 2, (rr + 5.5f) * 2, 0.8f);
        }
    }
    g.restoreState();

    // readout
    if (mouseInside && r.contains(mousePos)) {
        const double f = freqForX(mousePos.x);
        const int idx = jlimit(0, P - 1, roundToInt(std::log(f / AnalysisFrame::kMinHz) / std::log(AnalysisFrame::kMaxHz / AnalysisFrame::kMinHz) * (P - 1)));
        String t = hzLabel(f) + "   EQ " + String(eqCurveDb(f, true), 1) + " dB";
        if (resOn) t << "   cut " << String(gr[idx], 1) << " dB";
        g.setFont(QuellLookAndFeel::font(11.5f));
        g.setColour(Palette::ink.withAlpha(0.85f));
        g.drawText(t, Rectangle<float>(r.getRight() - 300, r.getY() + 4, 292, 16), Justification::centredRight);
    }
}

// ------------------------------------------------------------------------------------------ mouse

void SpectrumDisplay::mouseMove(const MouseEvent& e) {
    mousePos = e.position;
    mouseInside = true;
    hover = hitBand(e.position);
    setMouseCursor(hover >= 0 ? MouseCursor::DraggingHandCursor
                   : hitFocus(e.position) >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
}

void SpectrumDisplay::mouseExit(const MouseEvent&) { mouseInside = false; hover = -1; }

void SpectrumDisplay::mouseDown(const MouseEvent& e) {
    const int b = hitBand(e.position);
    if (b >= 0) {
        selected = b;
        if (onBandSelected) onBandSelected(b);
        if (e.mods.isPopupMenu()) { showBandMenu(b); return; }
        dragBand = b;
        for (auto* p : { param(b, "freq"), param(b, "gain") }) { p->beginChangeGesture(); gestureParams.push_back(p); }
        return;
    }
    const int f = hitFocus(e.position);
    if (f >= 0) {
        dragFocus = f;
        auto* p = param(f == 0 ? ParamIDs::focusLo : ParamIDs::focusHi);
        p->beginChangeGesture();
        gestureParams.push_back(p);
    }
}

void SpectrumDisplay::mouseDrag(const MouseEvent& e) {
    mousePos = e.position;
    if (dragBand >= 0) {
        const double f = freqForX(e.position.x);
        setParam(param(dragBand, "freq"), (float) f);
        if (bandHasGain(bands[dragBand].type))
            setParam(param(dragBand, "gain"), (float) jlimit(-24.0, 24.0, eqDbForY(e.position.y)));
    } else if (dragFocus >= 0) {
        double f = freqForX(e.position.x);
        const float lo = proc.apvts.getRawParameterValue(ParamIDs::focusLo)->load();
        const float hi = proc.apvts.getRawParameterValue(ParamIDs::focusHi)->load();
        if (dragFocus == 0) f = jmin(f, hi / 1.5);
        else f = jmax(f, lo * 1.5);
        setParam(param(dragFocus == 0 ? ParamIDs::focusLo : ParamIDs::focusHi), (float) f);
    }
}

void SpectrumDisplay::mouseUp(const MouseEvent&) {
    for (auto* p : gestureParams) p->endChangeGesture();
    gestureParams.clear();
    dragBand = -1;
    dragFocus = -1;
}

void SpectrumDisplay::mouseDoubleClick(const MouseEvent& e) {
    const int b = hitBand(e.position);
    if (b >= 0) {
        setParam(param(b, "on"), bands[b].on ? 0.0f : 1.0f);
        return;
    }
    if (!plot().contains(e.position)) return;
    int free = -1;
    for (int i = 0; i < DynamicEq::kNumBands && free < 0; ++i) if (!bands[i].on) free = i;
    if (free < 0) return;
    const double f = freqForX(e.position.x);
    const int type = f < 35.0 ? (int) BandType::LowCut : f > 17000.0 ? (int) BandType::HighCut : (int) BandType::Bell;
    setParam(param(free, "type"), (float) type);
    setParam(param(free, "freq"), (float) f);
    setParam(param(free, "gain"), type == (int) BandType::Bell ? (float) jlimit(-24.0, 24.0, eqDbForY(e.position.y)) : 0.0f);
    setParam(param(free, "q"), type == (int) BandType::Bell ? 1.0f : 0.707f);
    setParam(param(free, "on"), 1.0f);
    selected = free;
    if (onBandSelected) onBandSelected(free);
}

void SpectrumDisplay::mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) {
    const int b = hitBand(e.position) >= 0 ? hitBand(e.position) : (bands[selected].on ? selected : -1);
    if (b < 0) return;
    const float q = bands[b].q * std::pow(2.0f, w.deltaY * (w.isReversed ? -1.0f : 1.0f) * 1.5f);
    setParam(param(b, "q"), jlimit(0.1f, 18.0f, q));
}

void SpectrumDisplay::showBandMenu(int b) {
    PopupMenu m;
    const char* names[] = { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" };
    for (int t = 0; t < 6; ++t) m.addItem(t + 1, names[t], true, (int) bands[b].type == t);
    m.addSeparator();
    m.addItem(10, "Dynamic", bandHasGain(bands[b].type), bands[b].dynamic);
    m.addItem(11, bands[b].on ? "Disable band" : "Enable band");
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMousePosition(),
                    [this, b, safe = Component::SafePointer<SpectrumDisplay>(this)](int r) {
                        if (safe == nullptr || r == 0) return;
                        if (r <= 6) setParam(param(b, "type"), (float) (r - 1));
                        else if (r == 10) setParam(param(b, "dyn"), bands[b].dynamic ? 0.0f : 1.0f);
                        else if (r == 11) setParam(param(b, "on"), bands[b].on ? 0.0f : 1.0f);
                    });
}
