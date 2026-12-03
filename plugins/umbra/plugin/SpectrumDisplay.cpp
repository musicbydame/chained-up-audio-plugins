#include "SpectrumDisplay.h"
#include "LookAndFeel.h"
#include "ChainedUpEqIcons.h"

using namespace juce;
using namespace umbra;

namespace {
constexpr double kMinHz = 20.0, kMaxHz = 20000.0;
constexpr double kEqRange = 18.0;   // +-dB shown for the EQ curve
constexpr double kGrRange = 24.0;   // gain reduction scale, hangs from the top
constexpr double kSpecTop = 6.0, kSpecBottom = -90.0;
constexpr float kNodeR = 10.0f;

String hzLabel(double f) {
    if (f >= 1000.0) return String(f / 1000.0, f >= 10000.0 ? 1 : 2) + " kHz";
    return String(roundToInt(f)) + " Hz";
}
} // namespace

SpectrumDisplay::SpectrumDisplay(UmbraAudioProcessor& p) : proc(p) {
    for (int i = 0; i < P; ++i) { specIn[i] = -120.0f; specOut[i] = -120.0f; gr[i] = 0.0f; }
    for (int i = 0; i < kCurvePts; ++i) curveHz[i] = (float) (kMinHz * std::pow(kMaxHz / kMinHz, (double) i / (kCurvePts - 1)));
    setOpaque(true);
    startTimerHz(30);
}

SpectrumDisplay::~SpectrumDisplay() { stopTimer(); }

void SpectrumDisplay::timerCallback() {
    if (Time::getMillisecondCounterHiRes() / 1000.0 - lastTick > 0.1) tick();
}

bool SpectrumDisplay::resonanceOn() const { return proc.apvts.getRawParameterValue(ParamIDs::resOn)->load() > 0.5f; }

void SpectrumDisplay::resized() { staticLayer = {}; sweepStrip = {}; }

Rectangle<float> SpectrumDisplay::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(38).withTrimmedRight(34).withTrimmedTop(30).withTrimmedBottom(22);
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
        for (int i = 0; i < P; ++i) { specIn[i] -= fall; specOut[i] -= fall; gr[i] -= gr[i] * rel; }
    }
    if (haveFrame) peak.update(resonanceOn() ? specOut : specIn, P, dt);
    // dynamic EQ gain: the audio-side value moves in blocks; glide between them
    const float dynEase = ease(0.045f);
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        bands[b] = proc.readBand(b);
        const float target = (bands[b].on && bands[b].dynamic && bandHasGain(bands[b].type)) ? proc.bandDynamicGainDb(b) : 0.0f;
        dyn[b] += (target - dyn[b]) * dynEase;
    }
    updateCurves();
    repaint();
}

void SpectrumDisplay::updateCurves() {
    const double fs = proc.currentSampleRate();
    auto refresh = [&](CurveKey& key, float* out, const BandParams& p, float gain) {
        const bool same = key.valid && key.type == p.type && key.slope == p.slope && std::abs(key.freq - p.freqHz) < 1e-4f
                          && std::abs(key.q - p.q) < 1e-5f && std::abs(key.gain - gain) < 0.002f && std::abs(key.fs - fs) < 0.5;
        if (same) return;
        key = { true, p.type, p.slope, p.freqHz, p.q, gain, 0.0f, fs };
        for (int i = 0; i < kCurvePts; ++i) out[i] = (float) DynamicEq::magnitudeDb(p, gain, curveHz[i], fs);
    };
    std::fill(std::begin(liveSum), std::end(liveSum), 0.0f);
    std::fill(std::begin(staticSum), std::end(staticSum), 0.0f);
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        if (!bands[b].on) continue;
        refresh(liveKey[b], bandLive[b], bands[b], bands[b].gainDb + dyn[b]);
        const bool moving = std::abs(dyn[b]) > 0.01f;
        if (moving) refresh(staticKey[b], bandStatic[b], bands[b], bands[b].gainDb);
        const float* st = moving ? bandStatic[b] : bandLive[b];
        for (int i = 0; i < kCurvePts; ++i) { liveSum[i] += bandLive[b][i]; staticSum[i] += st[i]; }
    }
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
        if (!bands[b].on) continue;
        const float d = nodePosition(b).getDistanceFrom(pt);
        if (d < bestD) { bestD = d; best = b; }
    }
    return best;
}

int SpectrumDisplay::hitFocus(Point<float> pt) const {
    if (!resonanceOn()) return -1; // the focus range belongs to the resonance section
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

float SpectrumDisplay::maxCutDb() const {
    float m = 0.0f;
    for (int i = 0; i < P; ++i) m = jmin(m, gr[i]);
    return m;
}

void SpectrumDisplay::paintStatic(Graphics& g, bool resOn) const {
    g.fillAll(Palette::panel);
    const auto r = plot();

    // legend
    {
        auto lg = getLocalBounds().toFloat().withHeight(18.0f).withTrimmedLeft(r.getX() - 2);
        g.setFont(UmbraLookAndFeel::font(12.0f));
        auto item = [&](const String& t, auto swatch) {
            const float tw = GlyphArrangement::getStringWidth(g.getCurrentFont(), t);
            auto sw = lg.removeFromLeft(14.0f).withSizeKeepingCentre(14.0f, 4.0f);
            swatch(sw);
            lg.removeFromLeft(7.0f);
            g.setColour(Palette::dim);
            g.drawText(t, lg.removeFromLeft(tw + 2), Justification::centredLeft);
            lg.removeFromLeft(18.0f);
        };
        item("Output", [&](Rectangle<float> s) {
            g.setGradientFill(ColourGradient(Cua::purpleHi, s.getX(), 0, Cua::purpleLo, s.getRight(), 0, false));
            g.fillRoundedRectangle(s, 2.0f);
        });
        item("Input", [&](Rectangle<float> s) { g.setColour(Palette::faint); g.fillRoundedRectangle(s, 2.0f); });
        item("Resonance cut", [&](Rectangle<float> s) { g.setColour(Palette::coral); g.fillRoundedRectangle(s, 2.0f); });
        item("EQ curve", [&](Rectangle<float> s) { g.setColour(Palette::curve); g.fillRoundedRectangle(s, 2.0f); });
        g.setColour(Palette::dim);
        g.drawText(String(CharPointer_UTF8("Drag a node  \xc2\xb7  wheel for Q  \xc2\xb7  double-click to add a band")), lg.withTrimmedRight((float) getWidth() - r.getRight()),
                   Justification::centredRight);
    }

    // plot background
    g.setGradientFill(ColourGradient(Cua::well.interpolatedWith(Cua::raised, 0.35f), 0, r.getY(), Cua::well, 0, r.getBottom(), false));
    g.fillRect(r.expanded(2.0f));
    g.setColour(Cua::lineHi);
    g.drawRect(r.expanded(2.0f), 1.0f);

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
    for (double db : { -12.0, -6.0, 0.0, 6.0, 12.0 }) {
        const float y = yForEqDb(db);
        g.setColour(db == 0.0 ? Cua::gridMaj.brighter(0.4f) : Cua::grid);
        g.drawHorizontalLine(roundToInt(y), r.getX(), r.getRight());
        g.setColour(Palette::dim);
        g.drawText(db == 0.0 ? "0" : (db > 0 ? "+" : "-") + String((int) std::abs(db)), Rectangle<float>(r.getRight() + 6, y - 7, 28, 14),
                   Justification::centredLeft);
    }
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
        staticLayer = Image(Image::RGB, jmax(1, roundToInt((float) getWidth() * scale)), jmax(1, roundToInt((float) getHeight() * scale)), true);
        Graphics sg(staticLayer);
        sg.addTransform(AffineTransform::scale(scale));
        paintStatic(sg, resOn);
        staticScale = scale;
        staticResOn = resOn;
        staticGen = Cua::generation();
    }
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.drawImageTransformed(staticLayer, AffineTransform::scale(1.0f / staticScale));

    g.saveState();
    g.reduceClipRegion(r.toNearestInt());

    // focus band (resonance only): shade what lies outside it
    const float fLo = proc.apvts.getRawParameterValue(ParamIDs::focusLo)->load();
    const float fHi = proc.apvts.getRawParameterValue(ParamIDs::focusHi)->load();
    if (resOn) {
        g.setColour(Palette::ink.withAlpha(0.045f));
        g.fillRect(Rectangle<float>(r.getX(), r.getY(), xForFreq(fLo) - r.getX(), r.getHeight()));
        g.fillRect(Rectangle<float>(xForFreq(fHi), r.getY(), r.getRight() - xForFreq(fHi), r.getHeight()));
    }

    // spectra: input as a grey line, output filled with the colour sweep
    // smooth curves through the analysis points (they still pass through every measured value)
    auto specPath = [&](const float* db, bool closed) {
        Point<float> pts[P];
        for (int i = 0; i < P; ++i) pts[i] = { xForFreq(AnalysisFrame::pointHz(i)), yForSpecDb(db[i]) };
        Path p;
        if (closed) {
            p.startNewSubPath(pts[0].x, r.getBottom());
            cua::spec::addSmooth(p, pts, P, false);
            p.lineTo(r.getRight(), r.getBottom());
            p.closeSubPath();
        } else {
            cua::spec::addSmooth(p, pts, P);
        }
        return p;
    };
    auto sweep = [&](float alpha) {
        ColourGradient cg(Cua::purpleHi.withAlpha(alpha), r.getX(), 0, Cua::purpleLo.withAlpha(alpha * 0.8f), r.getRight(), 0, false);
        cg.addColour(0.5, Cua::purple.withAlpha(alpha));
        return cg;
    };
    const float* main = resOn ? specOut : specIn;
    const Path mainFill = specPath(main, true), mainLine = specPath(main, false);
    g.setGradientFill(sweep(cua::spec::fillAlpha(0.26f)));
    g.fillPath(mainFill);
    cua::spec::fadeDown(g, mainFill, r.getY() + r.getHeight() * 0.25f, r.getBottom(), 0.5f);
    if (resOn) {
        if (cua::spec::atmosphere()) {
            cua::spec::neon(g, specPath(specIn, false), Cua::alt.withAlpha(0.75f), 1.1f);
        } else {
            g.setColour(Palette::faint);
            g.strokePath(specPath(specIn, false), PathStrokeType(1.1f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }
    // The outline's colour sweep is blitted through the stroke shape, which is much cheaper than a
    // gradient stroke every frame. The sweep is horizontal, so a 1-pixel-tall strip stretched to
    // the full height is enough: a few KB instead of a second full-size bitmap.
    if (sweepStrip.getWidth() != staticLayer.getWidth()) {
        sweepStrip = Image(Image::ARGB, staticLayer.getWidth(), 1, true);
        Graphics sg(sweepStrip);
        sg.addTransform(AffineTransform::scale(staticScale, 1.0f));
        sg.setGradientFill(sweep(1.0f));
        sg.fillRect(getLocalBounds().withHeight(1));
    }
    // peak hold, dotted, hanging a moment before it falls
    if ((int) peak.v.size() == P) {
        Point<float> pts[P];
        for (int i = 0; i < P; ++i) pts[i] = { xForFreq(AnalysisFrame::pointHz(i)), yForSpecDb(peak.v[(size_t) i]) };
        Path pk, dotted;
        cua::spec::addSmooth(pk, pts, P);
        const float dashes[] = { 2.0f, 3.0f };
        PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded).createDashedStroke(dotted, pk, dashes, 2);
        g.setColour(Palette::ink.withAlpha(0.26f));
        g.fillPath(dotted);
    }
    // soft glow under the output line, then the crisp line in the colour sweep
    if (cua::spec::atmosphere()) {
        for (const auto& b : { std::pair<float, float> { 12.6f, 0.045f }, { 7.0f, 0.09f }, { 3.6f, 0.2f } }) {
            g.setColour(Cua::purple.withAlpha(b.second));
            g.strokePath(mainLine, PathStrokeType(b.first, PathStrokeType::curved, PathStrokeType::rounded));
        }
    } else {
        g.setColour(Cua::purple.withAlpha(0.13f));
        g.strokePath(mainLine, PathStrokeType(4.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    {
        Path line;
        PathStrokeType(1.4f, PathStrokeType::curved, PathStrokeType::rounded).createStrokedPath(line, mainLine);
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(line);
        g.drawImageTransformed(sweepStrip, AffineTransform::scale(1.0f / staticScale, (float) getHeight()));
    }

    // resonance gain reduction, hanging from the top
    if (resOn) {
        Path grp;
        grp.startNewSubPath(r.getX(), r.getY());
        for (int i = 0; i < P; ++i) grp.lineTo(xForFreq(AnalysisFrame::pointHz(i)), yForGr(gr[i]));
        grp.lineTo(r.getRight(), r.getY());
        grp.closeSubPath();
        g.setGradientFill(ColourGradient(Cua::shade.withAlpha(0.30f), 0, r.getY(), Cua::shade.withAlpha(0.12f),
                                         0, yForGr(-kGrRange * 0.5), false));
        g.fillPath(grp);
        Path grl;
        for (int i = 0; i < P; ++i) {
            const float x = xForFreq(AnalysisFrame::pointHz(i)), y = yForGr(gr[i]);
            if (i == 0) grl.startNewSubPath(x, y); else grl.lineTo(x, y);
        }
        g.setColour(Palette::coral);
        g.strokePath(grl, PathStrokeType(1.8f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // EQ: selected band's own curve, then the total (static thin, live thick), all from the cache
    auto curve = [&](const float* db) {
        Path p;
        p.preallocateSpace(kCurvePts * 3 + 3);
        for (int i = 0; i < kCurvePts; ++i) {
            const float x = xForFreq(curveHz[i]);
            const float y = yForEqDb(jlimit(-kEqRange * 1.3, kEqRange * 1.3, (double) db[i]));
            if (i == 0) p.startNewSubPath(x, y); else p.lineTo(x, y);
        }
        return p;
    };
    if (bands[selected].on) {
        Path p = curve(bandLive[selected]);
        Path fill = p;
        fill.lineTo(r.getRight(), yForEqDb(0));
        fill.lineTo(r.getX(), yForEqDb(0));
        fill.closeSubPath();
        g.setColour(Palette::band(selected).withAlpha(0.14f));
        g.fillPath(fill);
        g.setColour(Palette::band(selected).withAlpha(0.55f));
        g.strokePath(p, PathStrokeType(1.2f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    bool anyDyn = false;
    for (int b = 0; b < DynamicEq::kNumBands; ++b) anyDyn |= bands[b].on && std::abs(dyn[b]) > 0.01f;
    if (anyDyn) {
        g.setColour(Palette::curve.withAlpha(0.3f));
        g.strokePath(curve(staticSum), PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    bool anyOn = false;
    for (int b = 0; b < DynamicEq::kNumBands; ++b) anyOn |= bands[b].on;
    if (!anyOn) {
        // nothing engaged: just a quiet 0 dB reference
        g.setColour(Palette::curve.withAlpha(0.25f));
        g.drawHorizontalLine(roundToInt(yForEqDb(0.0)), r.getX(), r.getRight());
    } else {
        const Path total = curve(liveSum);
        g.setColour(Palette::curve.withAlpha(0.12f));
        g.strokePath(total, PathStrokeType(4.0f, PathStrokeType::curved, PathStrokeType::rounded),
                     AffineTransform::translation(0.0f, 1.5f));
        g.setColour(Palette::curve);
        g.strokePath(total, PathStrokeType(2.4f, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // focus handles
    for (int i = 0; i < (resOn ? 2 : 0); ++i) {
        const float x = xForFreq(i == 0 ? fLo : fHi);
        g.setColour(Palette::blue.withAlpha(dragFocus == i ? 0.9f : 0.55f));
        g.drawLine(x, r.getY(), x, r.getBottom(), 1.5f);
        const float hy = r.getBottom() - 16.0f;
        g.setColour(Cua::well);
        g.fillEllipse(x - 6, hy - 6, 12, 12);
        g.setColour(Palette::blue);
        g.drawEllipse(x - 6, hy - 6, 12, 12, 2.0f);
    }

    // band nodes
    g.setFont(UmbraLookAndFeel::font(11.5f, true));
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        if (!bands[b].on) continue;
        const auto pos = nodePosition(b);
        const auto col = Palette::band(b);
        if (bandHasGain(bands[b].type) && std::abs(dyn[b]) > 0.02f) {
            // fade the stem in with the amount of movement, so it never pops on or off
            const float vis = jlimit(0.0f, 1.0f, std::abs(dyn[b]) / 0.6f);
            const float yd = yForEqDb(jlimit(-kEqRange, kEqRange, (double) (bands[b].gainDb + dyn[b])));
            Path stem;
            stem.startNewSubPath(pos.x, pos.y);
            stem.lineTo(pos.x, yd);
            Path dashed;
            const float dashes[] = { 3.0f, 4.0f };
            PathStrokeType(2.0f).createDashedStroke(dashed, stem, dashes, 2);
            g.setColour(col.withAlpha(vis));
            g.fillPath(dashed);
            g.fillEllipse(pos.x - 5, yd - 5, 10, 10);
            g.setColour(Cua::well.withAlpha(vis));
            g.drawEllipse(pos.x - 5, yd - 5, 10, 10, 1.5f);
        }
        const float rr = kNodeR + (b == hover || b == dragBand ? 1.5f : 0.0f);
        if (b == selected) {
            const float sr = rr + 7.0f;
            g.setColour(col.withAlpha(0.16f));
            g.fillEllipse(pos.x - sr, pos.y - sr, sr * 2, sr * 2);
            g.setColour(col.withAlpha(0.7f));
            g.drawEllipse(pos.x - sr, pos.y - sr, sr * 2, sr * 2, 1.5f);
        }
        const auto node = Rectangle<float>(rr * 2, rr * 2).withCentre(pos);
        {
            g.setColour(Palette::ink.withAlpha(0.18f));
            g.fillEllipse(node.translated(0, 1.5f).expanded(1.0f));
            g.setColour(col);
            g.fillEllipse(node);
            g.setColour(Cua::well);
            g.drawEllipse(node.expanded(1.0f), 2.5f);
            g.setColour(Cua::onAccent);
            g.drawText(String(b + 1), node, Justification::centred);
        }
        if (bands[b].dynamic && bandHasGain(bands[b].type)) {
            g.setColour(col);
            g.drawEllipse(node.expanded(4.5f), 1.0f);
        }
    }
    g.restoreState();

    // readout
    if (mouseInside && r.contains(mousePos)) {
        const double f = freqForX(mousePos.x);
        const int idx = jlimit(0, P - 1, roundToInt(std::log(f / AnalysisFrame::kMinHz) / std::log(AnalysisFrame::kMaxHz / AnalysisFrame::kMinHz) * (P - 1)));
        String t = hzLabel(f) + "   EQ " + String(eqCurveDb(f, true), 1) + " dB";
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
    for (int t = 0; t < 6; ++t)
        m.addItem(PopupMenu::Item(names[t]).setID(t + 1).setTicked((int) bands[b].type == t).setImage(cua::eq::makeIcon(t, Colour(0xffd8dde4))));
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
