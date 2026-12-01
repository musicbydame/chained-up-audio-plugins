#include "TranzitEditor.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpWindow.h"

using namespace juce;
using tranzit::Ducker;


// ------------------------------------------------------------------------------------ widgets

TzKnob::TzKnob(const String& caption, TzAPVTS& state, const char* id, const String& tip)
    : slider(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), attachment(state, id, slider) {
    slider.setRotaryParameters(MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Cua::well);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setJustificationType(Justification::centred);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void TzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

TzField::TzField(const String& caption, TzAPVTS& state, const char* id, const String& tip, int captionWidth)
    : captionW(captionWidth), slider(Slider::LinearBar, Slider::TextBoxLeft), attachment(state, id, slider) {
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setJustificationType(Justification::centredRight);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void TzField::resized() {
    auto r = getLocalBounds();
    if (captionW > 0) {
        label.setBounds(r.removeFromLeft(captionW));
        r.removeFromLeft(8);
    }
    slider.setBounds(r);
}

TzChoice::TzChoice(const String& caption, TzAPVTS& state, const char* id, const String& tip) {
    box.addItemList(state.getParameter(id)->getAllValueStrings(), 1);
    box.setTooltip(tip);
    attachment = std::make_unique<TzAPVTS::ComboBoxAttachment>(state, id, box);
    label.setText(caption, dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setJustificationType(Justification::centredLeft);
    addAndMakeVisible(label);
    addAndMakeVisible(box);
}

void TzChoice::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(70));
    box.setBounds(r);
}

TzToggle::TzToggle(const String& text, TzAPVTS& state, const char* id, const String& tip)
    : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

// ------------------------------------------------------------------------------------ waveform view

namespace {
const Identifier kViewProp { "scopeView2" }; // 0 curve editor, 1 one bar, 2 two bars, 3 meter, 4 spectrum
constexpr double kCutMaxDb = 24.0;
} // namespace

TranzitScope::TranzitScope(TranzitAudioProcessor& p) : spectrum(p), proc(p) { setOpaque(false); }

Rectangle<float> TranzitScope::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(16).withTrimmedRight(44).withTrimmedTop(34).withTrimmedBottom(28);
}

void TranzitScope::setBeats(double b) {
    if (std::abs(b - beats) < 1e-9) return;
    beats = b;
    for (auto& bin : bins) bin = {};
    lastBin = -1;
    repaint();
}

void TranzitScope::store(std::vector<Bin>& into, int& last, int bin, const tranzit::ScopeFrame& f) {
    if (bin == last && into[(size_t) bin].set) { // several columns land in one bin: merge them
        auto& b = into[(size_t) bin];
        b.inMin = jmin(b.inMin, f.inMin); b.inMax = jmax(b.inMax, f.inMax);
        b.outMin = jmin(b.outMin, f.outMin); b.outMax = jmax(b.outMax, f.outMax);
        b.kickMin = jmin(b.kickMin, f.kickMin); b.kickMax = jmax(b.kickMax, f.kickMax);
        b.cut = jmin(b.cut, f.cutDb);
        if (f.bassHz > 0.0f) b.hz = f.bassHz;
        return;
    }
    const Bin fresh { f.inMin, f.inMax, f.outMin, f.outMax, f.kickMin, f.kickMax, f.cutDb, f.bassHz, true };
    // a column wider than a bin: repeat it so the trace stays continuous
    if (last >= 0) {
        const int gap = (bin - last + kBins) % kBins;
        if (gap > 1 && gap < kBins / 8)
            for (int k = 1; k < gap; ++k) into[(size_t) ((last + k) % kBins)] = fresh;
    }
    into[(size_t) bin] = fresh;
    last = bin;
}

void TranzitScope::add(const tranzit::ScopeFrame& f) {
    bpm = f.bpm;
    double pos = std::fmod(f.ppq, beats);
    if (pos < 0.0) pos += beats;
    store(bins, lastBin, jlimit(0, kBins - 1, (int) (pos / beats * kBins)), f);
    if (f.curvePhase >= 0.0f && f.curvePhase < 1.0f)
        store(fold, lastFold, jlimit(0, kBins - 1, (int) (f.curvePhase * kBins)), f);
    addToHistory(f);
}

namespace {
float levelDb(float lo, float hi) { return 20.0f * std::log10(jmax(1e-6f, jmax(-lo, hi))); }
} // namespace

void TranzitScope::addToHistory(const tranzit::ScopeFrame& f) {
    cur.in = jmax(cur.in, levelDb(f.inMin, f.inMax));
    cur.out = jmax(cur.out, levelDb(f.outMin, f.outMax));
    cur.kick = jmax(cur.kick, f.kickDetDb);
    cur.cut = jmin(cur.cut, f.cutDb);
    curSamples += tranzit::Ducker::kScopeStride;
    if (curSamples >= (int) (proc.currentSampleRate() * 0.005)) {
        cur.set = true;
        hist[(size_t) histPos] = cur;
        histPos = (histPos + 1) % kHist;
        cur = {};
        curSamples = 0;
    }
}

void TranzitScope::setView(View v) {
    view = v;
    grab = hover = Grab::None;
    repaint();
}

void TranzitScope::tick() {
    float inPk = -120, outPk = -120, kickPk = -120, cutPk = 0;
    for (int n; (n = proc.popScope(scratch.data(), (int) scratch.size())) > 0;) {
        for (int i = 0; i < n; ++i) {
            const auto& f = scratch[(size_t) i];
            add(f);
            inPk = jmax(inPk, levelDb(f.inMin, f.inMax));
            outPk = jmax(outPk, levelDb(f.outMin, f.outMax));
            kickPk = jmax(kickPk, f.kickDetDb);
            cutPk = jmin(cutPk, f.cutDb);
        }
        if (n < (int) scratch.size()) break;
    }
    // meters: jump up at once, fall 24 dB/s; peaks hold for 1.5 s
    {
        const double now = Time::getMillisecondCounterHiRes() / 1000.0;
        const float fall = lastMeterTime > 0.0 ? (float) jlimit(0.0, 0.1, now - lastMeterTime) * 24.0f : 0.0f;
        lastMeterTime = now;
        auto meter = [&](Meter& m, float v) {
            m.level = jmax(v, m.level - fall);
            if (v >= m.peak || now - m.peakAt > 1.5) { m.peak = v; m.peakAt = now; }
        };
        meter(mIn, inPk); meter(mOut, outPk); meter(mKick, kickPk); meter(mCut, -cutPk);
    }
    if (grab == Grab::None) shape = proc.shapeForDisplay();
    if (view == View::Spectrum) spectrum.update();

    // lane zoom: the loudest peak in view fills most of its lane; grows at once, shrinks slowly
    float kickPeak = 0.0f, bassPeak = 0.0f;
    for (const auto& b : view == View::Curve ? fold : bins)
        if (b.set) {
            kickPeak = jmax(kickPeak, -b.kickMin, b.kickMax);
            bassPeak = jmax(jmax(bassPeak, -b.inMin, b.inMax), jmax(-b.outMin, b.outMax));
        }
    // shrink-back eases by elapsed time (tau 0.8 s), so it's the same speed at 60, 120 or 180 Hz
    const double nowZ = Time::getMillisecondCounterHiRes() / 1000.0;
    const float dtZ = lastZoomTime > 0.0 ? (float) jlimit(0.0, 0.1, nowZ - lastZoomTime) : 0.0f;
    lastZoomTime = nowZ;
    const float grow = 1.0f - std::exp(-dtZ / 0.8f);
    auto zoom = [grow](float& scale, float peak, float fill) {
        const float want = fill / jmax(peak, 0.01f);
        scale = (scale <= 0.0f || want < scale) ? want : scale + (want - scale) * grow; // 0 = not set yet
    };
    zoom(kickScale, kickPeak, 0.95f);
    zoom(bassScale, bassPeak, 0.8f); // a little smaller than the kick, so the kick reads around it
    repaint();
}

namespace {
// Bass colour by pitch: deep pink for low notes, light pink for higher ones (30..160 Hz, log,
// where bass fundamentals live).
Colour bassColour(float hz) {
    if (hz <= 0.0f) return Cua::alt;
    const float t = jlimit(0.0f, 1.0f, std::log(hz / 30.0f) / std::log(160.0f / 30.0f));
    return Cua::alt.interpolatedWith(Cua::purpleLo, 0.45f).interpolatedWith(Cua::alt.interpolatedWith(Cua::ink, 0.55f), t);
}
const Colour& kBassIn = Cua::altPale;
} // namespace

// bassColour, quantised: shades 0..kShades-1 by pitch, kShades for "no pitch"
int TranzitScope::shadeIndex(float hz) {
    if (hz <= 0.0f) return kShades;
    const float t = jlimit(0.0f, 1.0f, std::log(hz / 30.0f) / std::log(160.0f / 30.0f));
    return jlimit(0, kShades - 1, (int) (t * (float) kShades));
}

Colour TranzitScope::shadeColour(int index) {
    if (index >= kShades) return bassColour(0.0f);
    const float t = ((float) index + 0.5f) / (float) kShades;
    return Cua::alt.interpolatedWith(Cua::purpleLo, 0.45f).interpolatedWith(Cua::alt.interpolatedWith(Cua::ink, 0.55f), t);
}

void TranzitScope::paint(Graphics& g) {
    if (view == View::Curve) paintCurve(g);
    else if (view == View::Meter) paintMeter(g);
    else if (view == View::Spectrum) paintSpectrum(g);
    else paintTimeline(g);
}

void TranzitScope::paintTimeline(Graphics& g) {
    const auto p = plot();
    const float gap = 10.0f;
    const auto cutLane = p.withHeight(p.getHeight() * 0.2f);
    const auto lane = Rectangle<float>(p.getX(), cutLane.getBottom() + gap, p.getWidth(), p.getBottom() - cutLane.getBottom() - gap);
    auto xOf = [&](int i) { return p.getX() + p.getWidth() * ((float) i + 0.5f) / (float) kBins; };

    // ---- beat grid: a line per beat, faint 16ths, numbers underneath
    const int sixteenths = roundToInt(beats * 4.0);
    for (int k = 0; k <= sixteenths; ++k) {
        const float x = p.getX() + p.getWidth() * (float) k / (float) sixteenths;
        const bool beat = k % 4 == 0;
        g.setColour(beat ? Cua::gridMaj : Cua::grid);
        g.drawVerticalLine(roundToInt(x), p.getY(), p.getBottom());
        if (beat && k < sixteenths) {
            g.setColour(Cua::dim);
            g.setFont(ChainedUpLookAndFeel::font(11.0f));
            const int beatNo = k / 4;
            const String label = beats > 4.0 ? String(beatNo / 4 + 1) + "." + String(beatNo % 4 + 1) : String(beatNo + 1);
            g.drawText(label, Rectangle<float>(x + 4, p.getBottom() + 6, 40, 14), Justification::centredLeft);
        }
    }
    g.setColour(Cua::gridMaj);
    g.drawHorizontalLine(roundToInt(lane.getCentreY()), p.getX(), p.getRight());
    g.setColour(Cua::line);
    g.drawHorizontalLine(roundToInt(cutLane.getBottom() + gap * 0.5f), p.getX(), p.getRight());

    // runs of filled bins; a run is split at the write head so new and old data never join
    auto forRuns = [&](auto&& fn) {
        int i = 0;
        while (i < kBins) {
            while (i < kBins && !bins[(size_t) i].set) ++i;
            const int start = i;
            while (i < kBins && bins[(size_t) i].set && !(i > start && i - 1 == lastBin)) ++i;
            if (i > start) fn(start, i);
        }
    };
    // kick and bass: the same painter as the curve view
    paintWaves(g, bins, lastBin, lane, 1.0f, (float) (beats * 60000.0 / jmax(20.0f, bpm)) / (float) kBins);
    forRuns([&](int a, int b) {
        // cut, hanging from the top of its lane
        Path cut, line;
        cut.startNewSubPath(xOf(a), cutLane.getY());
        for (int i = a; i < b; ++i) {
            const float y = cutLane.getY() + cutLane.getHeight() * (float) (jlimit(0.0, kCutMaxDb, (double) -bins[(size_t) i].cut) / kCutMaxDb);
            cut.lineTo(xOf(i), y);
            if (i == a) line.startNewSubPath(xOf(i), y); else line.lineTo(xOf(i), y);
        }
        cut.lineTo(xOf(b - 1), cutLane.getY());
        cut.closeSubPath();
        g.setColour(Cua::shade.withAlpha(0.18f));
        g.fillPath(cut);
        if (cua::spec::atmosphere()) cua::spec::neon(g, line, Cua::shade, 1.8f);
        else {
            g.setColour(Cua::shade);
            g.strokePath(line, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    });

    // ---- write head
    if (lastBin >= 0) {
        g.setColour(Cua::purpleLo.withAlpha(0.6f));
        g.fillRect(Rectangle<float>(xOf(lastBin) + 0.5f, p.getY(), 1.5f, p.getHeight()));
    }

    // ---- lane labels, cut scale, legend
    g.setFont(ChainedUpLookAndFeel::font(11.5f, true));
    auto tag = [&](const String& t, float x, float y) {
        const auto r = Rectangle<float>(x, y, GlyphArrangement::getStringWidth(g.getCurrentFont(), t) + 14.0f, 18.0f);
        g.setColour(Cua::well.withAlpha(0.9f));
        g.fillRoundedRectangle(r, Cua::kR);
        g.setColour(Cua::dim);
        g.drawText(t, r, Justification::centred);
    };
    tag("cut", p.getX() + 6, cutLane.getBottom() - 22);
    tag("kick + bass", p.getX() + 6, lane.getY() + 4);
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.setColour(Cua::shade);
    for (int db : { 0, -12, -24 })
        g.drawText(String(db), Rectangle<float>(p.getRight() + 6, cutLane.getY() + cutLane.getHeight() * (float) (-db / kCutMaxDb) - 7, 36, 14),
                   Justification::centredLeft);
    {
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        float x = p.getRight() - 392.0f;
        auto item = [&](const String& name, auto swatch, float w) {
            swatch(Rectangle<float>(x, p.getY() - 19, 14, 4));
            g.setColour(Cua::dim);
            g.drawText(name, Rectangle<float>(x + 19, p.getY() - 26, w, 18), Justification::centredLeft);
            x += w + 24.0f;
        };
        item("kick", [&](Rectangle<float> r) { g.setColour(Cua::purple.withAlpha(0.7f)); g.fillRoundedRectangle(r, 2.0f); }, 32);
        item("bass in", [&](Rectangle<float> r) { g.setColour(kBassIn.darker(0.15f)); g.fillRoundedRectangle(r, 2.0f); }, 48);
        item("bass out (low to high)", [&](Rectangle<float> r) {
            g.setGradientFill(ColourGradient(bassColour(30), r.getX(), 0, bassColour(160), r.getRight(), 0, false));
            g.fillRoundedRectangle(r, 2.0f); }, 134);
        item("cut", [&](Rectangle<float> r) { g.setColour(Cua::shade); g.fillRoundedRectangle(r, 2.0f); }, 24);
    }

    // ---- sidechain hint (Audio mode only: Sync needs no sidechain)
    const bool audioMode = proc.apvts.getRawParameterValue(TzIds::trigger)->load() < 0.5f;
    if (audioMode && (!proc.sidechainConnected() || !proc.engine().sidechainActive())) {
        const bool connected = proc.sidechainConnected();
        auto box = Rectangle<float>(0, 0, 460, connected ? 46.0f : 64.0f).withCentre(lane.getCentre());
        g.setColour(Cua::raised.withAlpha(0.96f));
        g.fillRoundedRectangle(box, Cua::kR);
        g.setColour(Cua::line);
        g.drawRoundedRectangle(box, Cua::kR, 1.0f);
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(14.0f, true));
        g.drawText(connected ? "Waiting for the kick" : "No kick on the sidechain", box.reduced(14, 8).removeFromTop(20),
                   Justification::centred);
        if (!connected) {
            g.setFont(ChainedUpLookAndFeel::font(12.0f));
            g.setColour(Cua::dim);
            g.drawText("Choose your kick in the sidechain input, or switch trigger to Sync.", box.reduced(14, 8).withTrimmedTop(24),
                       Justification::centred);
        }
    }
}

// ------------------------------------------------------------------------------------ curve editor

bool TranzitScope::editable() const {
    const bool sync = proc.apvts.getRawParameterValue(TzIds::trigger)->load() > 0.5f;
    return sync || proc.selectedCurve() != tranzit::Curve::Follow;
}

float TranzitScope::xOfT(float t) const { const auto p = plot(); return p.getX() + p.getWidth() * t; }
float TranzitScope::tAt(float x) const { const auto p = plot(); return jlimit(0.0f, 1.0f, (x - p.getX()) / p.getWidth()); }
// v = 0 (untouched) at the top, v = 1 (full depth) at the bottom, with a small inset so the end
// points stay easy to grab
float TranzitScope::yOfV(float v) const { const auto p = plot().reduced(0, 8); return p.getY() + p.getHeight() * v; }
float TranzitScope::vAt(float y) const { const auto p = plot().reduced(0, 8); return jlimit(0.0f, 1.0f, (y - p.getY()) / p.getHeight()); }

std::pair<TranzitScope::Grab, int> TranzitScope::grabAt(Point<float> m) const {
    if (view == View::Meter) {
        const bool audio = proc.apvts.getRawParameterValue(TzIds::trigger)->load() < 0.5f;
        const float ty = yOfDb(proc.apvts.getRawParameterValue(TzIds::threshold)->load());
        if (audio && meterPlot().contains(m) && std::abs(m.y - ty) < 7.0f) return { Grab::Threshold, 0 };
        return { Grab::None, -1 };
    }
    if (view != View::Curve || !editable()) return { Grab::None, -1 };
    for (int i = 0; i < shape.count; ++i)
        if (m.getDistanceFrom({ xOfT(shape.pts[(size_t) i].t), yOfV(shape.pts[(size_t) i].v) }) < 10.0f) return { Grab::Point, i };
    for (int i = 0; i + 1 < shape.count; ++i) {
        const auto& a = shape.pts[(size_t) i];
        const auto& b = shape.pts[(size_t) i + 1];
        if (std::abs(b.v - a.v) < 0.01f) continue; // a flat segment has nothing to bend
        const float tm = 0.5f * (a.t + b.t);
        if (m.getDistanceFrom({ xOfT(tm), yOfV(shape.eval(tm)) }) < 9.0f) return { Grab::Bend, i };
    }
    return { Grab::None, -1 };
}

void TranzitScope::commit() { proc.editCurve(shape); repaint(); }

void TranzitScope::mouseMove(const MouseEvent& e) {
    hoverPos = e.position;
    if (view == View::Spectrum) { setMouseCursor(MouseCursor::CrosshairCursor); return; } // repainted every frame
    const auto [g, i] = grabAt(e.position);
    if (g != hover || i != hoverIndex) { hover = g; hoverIndex = i; repaint(); }
    setMouseCursor(g == Grab::Point ? MouseCursor::DraggingHandCursor
                   : (g == Grab::Bend || g == Grab::Threshold) ? MouseCursor::UpDownResizeCursor
                   : (view == View::Curve && editable()) ? MouseCursor::CrosshairCursor : MouseCursor::NormalCursor);
}

void TranzitScope::mouseExit(const MouseEvent&) { hover = Grab::None; hoverIndex = -1; hoverPos = { -1.0f, -1.0f }; repaint(); }

void TranzitScope::mouseDown(const MouseEvent& e) {
    std::tie(grab, grabIndex) = grabAt(e.position);
    if (grab == Grab::Threshold) proc.apvts.getParameter(TzIds::threshold)->beginChangeGesture();
    else if (grab != Grab::None) proc.apvts.getParameter(TzIds::curve)->beginChangeGesture();
}

void TranzitScope::mouseDrag(const MouseEvent& e) {
    if (grab == Grab::Threshold) {
        auto* prm = proc.apvts.getParameter(TzIds::threshold);
        prm->setValueNotifyingHost(prm->convertTo0to1(jlimit(-60.0f, 0.0f, dbAt(e.position.y))));
        repaint();
        return;
    }
    if (grab == Grab::Point) {
        shape.move(grabIndex, tAt(e.position.x), vAt(e.position.y));
    } else if (grab == Grab::Bend) {
        const auto& a = shape.pts[(size_t) grabIndex];
        const auto& b = shape.pts[(size_t) grabIndex + 1];
        shape.setTension(grabIndex, tranzit::CurveShape::tensionThrough(a.v, b.v, vAt(e.position.y)));
    } else {
        return;
    }
    commit();
}

void TranzitScope::mouseUp(const MouseEvent&) {
    if (grab == Grab::Threshold) proc.apvts.getParameter(TzIds::threshold)->endChangeGesture();
    else if (grab != Grab::None) proc.apvts.getParameter(TzIds::curve)->endChangeGesture();
    grab = Grab::None;
    grabIndex = -1;
}

void TranzitScope::mouseDoubleClick(const MouseEvent& e) {
    if (view != View::Curve || !editable()) return;
    const auto [g, i] = grabAt(e.position);
    auto* prm = proc.apvts.getParameter(TzIds::curve);
    prm->beginChangeGesture();
    if (g == Grab::Point) shape.remove(i);                       // the end points stay
    else if (g == Grab::None) shape.add(tAt(e.position.x), vAt(e.position.y));
    commit();
    prm->endChangeGesture();
}

void TranzitScope::paintWaves(Graphics& g, const std::vector<Bin>& from, int last, Rectangle<float> lane, float alpha, float msPerBin) {
    const auto p = plot();
    const float binW = p.getWidth() / (float) kBins;
    auto xOf = [&](int i) { return p.getX() + p.getWidth() * ((float) i + 0.5f) / (float) kBins; };
    const float mid = lane.getCentreY(), half = lane.getHeight() * 0.5f;
    auto yv = [&](float v, float scale) { return mid - half * jlimit(-1.0f, 1.0f, v * scale); };
    auto wave = [&](int a, int b, float scale, auto lo, auto hi) {
        Path path;
        path.startNewSubPath(xOf(a), yv(hi(from[(size_t) a]), scale));
        for (int i = a + 1; i < b; ++i) path.lineTo(xOf(i), yv(hi(from[(size_t) i]), scale));
        for (int i = b - 1; i >= a; --i) path.lineTo(xOf(i), yv(lo(from[(size_t) i]), scale) + 0.6f);
        path.closeSubPath();
        return path;
    };
    // Atmosphere look: the raw cycles sit back as a faint texture and a smoothed, glowing envelope
    // carries each signal, as the spectrum traces do in the other plug-ins.
    const bool atmos = cua::spec::atmosphere();
    const float raw = atmos ? 0.3f : 1.0f;
    // envelope: the loudest point within a half cycle of the lowest bass (~15 ms each side, 33 Hz),
    // sampled every 2 px and eased, so it follows the level rather than each cycle
    const int reach = jlimit(1, 96, roundToInt(15.0f / jmax(0.01f, msPerBin)));
    const int step = jmax(1, roundToInt(2.0f / jmax(1e-3f, binW)));
    std::vector<float> env;
    std::vector<int> at;
    auto envelope = [&](int a, int b, float scale, Path& outline, Path* band, auto lo, auto hi) {
        env.clear(); at.clear();
        for (int i = a; i < b; i += step) {
            float m = 0.0f;
            for (int k = jmax(a, i - reach), e = jmin(b - 1, i + reach); k <= e; ++k)
                m = jmax(m, -lo(from[(size_t) k]), hi(from[(size_t) k]));
            env.push_back(jmin(1.0f, m * scale));
            at.push_back(i);
        }
        if (at.empty() || at.back() != b - 1) { env.push_back(env.empty() ? 0.0f : env.back()); at.push_back(b - 1); }
        for (int pass = 0; pass < 3; ++pass) // [1 2 1] three times
            for (size_t k = 1; k + 1 < env.size(); ++k) env[k] = 0.25f * env[k - 1] + 0.5f * env[k] + 0.25f * env[k + 1];
        // top and bottom edges as separate runs, broken where the signal is silent so quiet
        // stretches don't leave a glowing line along the centre
        for (int side : { 1, -1 }) {
            bool on = false;
            for (size_t k = 0; k < env.size(); ++k) {
                const bool loud = env[k] > 0.015f;
                const float x = xOf(at[k]), y = mid - half * env[k] * (float) side;
                if (loud && !on) { outline.startNewSubPath(x, y); on = true; }
                else if (loud) outline.lineTo(x, y);
                else on = false;
            }
        }
        if (band != nullptr && !env.empty()) {
            band->startNewSubPath(xOf(at[0]), mid - half * env[0]);
            for (size_t k = 1; k < env.size(); ++k) band->lineTo(xOf(at[k]), mid - half * env[k]);
            for (size_t k = env.size(); k-- > 0;) band->lineTo(xOf(at[k]), mid + half * env[k]);
            band->closeSubPath();
        }
    };
    auto inLo = [](const Bin& x) { return x.inMin; };   auto inHi = [](const Bin& x) { return x.inMax; };
    auto outLo = [](const Bin& x) { return x.outMin; }; auto outHi = [](const Bin& x) { return x.outMax; };
    auto kLo = [](const Bin& x) { return x.kickMin; };  auto kHi = [](const Bin& x) { return x.kickMax; };
    Path inEdge, outEdge, outBand;
    int i = 0;
    while (i < kBins) {
        while (i < kBins && !from[(size_t) i].set) ++i;
        const int a = i;
        while (i < kBins && from[(size_t) i].set && !(i > a && i - 1 == last)) ++i;
        if (i <= a) continue;
        const int b = i;
        if (!atmos) {
            g.setColour(kBassIn.withMultipliedAlpha(alpha));
            g.fillPath(wave(a, b, bassScale, inLo, inHi));
        }
        // the bass, shaded by pitch: bars grouped into kShades colours, one fill per colour
        // (a colour change and a fill per bar was most of the frame's cost)
        for (auto& l : shadeLists) l.restart(binW * 0.5f);
        int prevShade = -1;
        for (int k = a; k < b; ++k) {
            const auto& x = from[(size_t) k];
            const int s = shadeIndex(x.hz);
            if (prevShade >= 0 && s != prevShade) shadeLists[(size_t) prevShade].gap();
            prevShade = s;
            shadeLists[(size_t) s].add(xOf(k), yv(x.outMax, bassScale), yv(x.outMin, bassScale) + 0.6f);
        }
        for (int c = 0; c <= kShades; ++c) {
            const auto& shape = shadeLists[(size_t) c].done();
            if (shape.isEmpty()) continue;
            g.setColour(shadeColour(c).withMultipliedAlpha(alpha * raw));
            g.fillPath(shape);
        }
        // the kick keeps its real waveform (every cycle visible); the atmosphere look adds a neon
        // halo around that shape and a bright rim, rather than replacing it with an envelope
        const Path kick = wave(a, b, kickScale, kLo, kHi);
        if (atmos) {
            for (const auto& gl : { std::pair<float, float> { 7.0f, 0.06f }, { 3.5f, 0.12f } }) {
                g.setColour(Cua::purple.withAlpha(gl.second * alpha));
                g.strokePath(kick, PathStrokeType(gl.first, PathStrokeType::curved, PathStrokeType::rounded));
            }
        }
        g.setColour(Cua::purple.withAlpha(0.5f * alpha));
        g.fillPath(kick);
        if (atmos) {
            g.setColour(Cua::purple.interpolatedWith(Colours::white, 0.35f).withAlpha(0.55f * alpha));
            g.strokePath(kick, PathStrokeType(0.8f, PathStrokeType::curved, PathStrokeType::rounded));
            envelope(a, b, bassScale, inEdge, nullptr, inLo, inHi);
            envelope(a, b, bassScale, outEdge, &outBand, outLo, outHi);
        }
    }
    if (atmos) {
        // bass before ducking: a thin pale outline, so each dip under a kick reads as the gap
        g.setColour(kBassIn.withMultipliedAlpha(0.75f * alpha));
        g.strokePath(inEdge, PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour(Cua::alt.withAlpha(cua::spec::fillAlpha(0.22f) * alpha));
        g.fillPath(outBand);
        cua::spec::neon(g, outEdge, Cua::alt.withAlpha(0.9f * alpha), 1.3f);
    }
}

void TranzitScope::paintCurve(Graphics& g) {
    const auto p = plot();
    const bool canEdit = editable();
    const float depth = proc.apvts.getRawParameterValue(TzIds::depth)->load();
    const float lenBeats = TranzitAudioProcessor::kLengths[jlimit(0, 4, roundToInt(proc.apvts.getRawParameterValue(TzIds::length)->load()))];
    const double lenMs = lenBeats * 60000.0 / jmax(20.0f, bpm);

    // ---- grid: 16 steps across the curve length, quarters stronger; depth lines across
    for (int k = 0; k <= 16; ++k) {
        g.setColour(k % 4 == 0 ? Cua::gridMaj : Cua::grid);
        g.drawVerticalLine(roundToInt(xOfT((float) k / 16.0f)), p.getY(), p.getBottom());
    }
    for (int k = 0; k <= 4; ++k) {
        g.setColour(k == 0 ? Cua::gridMaj : Cua::grid);
        g.drawHorizontalLine(roundToInt(yOfV((float) k / 4.0f)), p.getX(), p.getRight());
    }

    // ---- the kick and bass of the last few triggers, behind the curve
    paintWaves(g, fold, lastFold, p.reduced(0, 10), 0.75f, (float) lenMs / (float) kBins);

    // ---- the curve: the shaded area is how much is taken out at each moment
    Path line, area;
    auto vAtT = [&](float t) {
        if (canEdit) return shape.eval(t);
        // Follow kick: preview of attack / hold / release over the curve length
        const float ms = t * (float) lenMs;
        const float att = proc.apvts.getRawParameterValue(TzIds::attack)->load();
        const float hold = proc.apvts.getRawParameterValue(TzIds::hold)->load();
        const float rel = proc.apvts.getRawParameterValue(TzIds::release)->load();
        if (ms < att) return 1.0f - std::exp(-3.0f * ms / jmax(0.1f, att));
        if (ms < att + hold) return 1.0f;
        return std::exp(-(ms - att - hold) / jmax(1.0f, rel));
    };
    bool first = true;
    for (float x = p.getX(); x <= p.getRight() + 0.5f; x += 1.5f) {
        const float y = yOfV(vAtT(tAt(x)));
        if (first) { line.startNewSubPath(x, y); first = false; } else line.lineTo(x, y);
    }
    area = line;
    area.lineTo(p.getRight(), yOfV(0));
    area.lineTo(p.getX(), yOfV(0));
    area.closeSubPath();
    g.setGradientFill(ColourGradient(Cua::shade.withAlpha(0.06f), 0, yOfV(0), Cua::shade.withAlpha(0.22f), 0, yOfV(1), false));
    g.fillPath(area);
    g.setColour(Cua::shade);
    if (canEdit) {
        if (cua::spec::atmosphere()) cua::spec::neon(g, line, Cua::shade, 2.4f);
        else g.strokePath(line, PathStrokeType(2.8f, PathStrokeType::curved, PathStrokeType::rounded));
    } else {
        Path dashed;
        const float dash[] = { 7.0f, 5.0f };
        PathStrokeType(2.4f).createDashedStroke(dashed, line, dash, 2);
        g.fillPath(dashed);
    }

    // ---- where the curve is right now
    if (lastFold >= 0) {
        const float t = ((float) lastFold + 0.5f) / (float) kBins;
        g.setColour(Cua::purpleLo.withAlpha(0.5f));
        g.fillRect(Rectangle<float>(xOfT(t), p.getY(), 1.5f, p.getHeight()));
        g.setColour(Cua::purple);
        g.fillEllipse(Rectangle<float>(0, 0, 9, 9).withCentre({ xOfT(t), yOfV(vAtT(t)) }));
    }

    // ---- handles: points (drag), bend dots between them (drag up / down)
    if (canEdit) {
        for (int i = 0; i + 1 < shape.count; ++i) {
            const auto& a = shape.pts[(size_t) i];
            const auto& b = shape.pts[(size_t) i + 1];
            if (std::abs(b.v - a.v) < 0.01f) continue;
            const float tm = 0.5f * (a.t + b.t);
            const bool hot = (hover == Grab::Bend && hoverIndex == i) || (grab == Grab::Bend && grabIndex == i);
            const auto r = Rectangle<float>(0, 0, hot ? 11.0f : 8.0f, hot ? 11.0f : 8.0f).withCentre({ xOfT(tm), yOfV(shape.eval(tm)) });
            g.setColour(Cua::well);
            g.fillEllipse(r);
            g.setColour(Cua::purple);
            g.drawEllipse(r, 1.8f);
        }
        for (int i = 0; i < shape.count; ++i) {
            const auto& pt = shape.pts[(size_t) i];
            const bool hot = (hover == Grab::Point && hoverIndex == i) || (grab == Grab::Point && grabIndex == i);
            const auto r = Rectangle<float>(0, 0, hot ? 15.0f : 12.0f, hot ? 15.0f : 12.0f).withCentre({ xOfT(pt.t), yOfV(pt.v) });
            g.setColour(hot ? Cua::purple : Cua::well);
            g.fillEllipse(r);
            g.setColour(Cua::shade);
            g.drawEllipse(r, 2.0f);
        }
    }

    // ---- labels: position along the curve under it, cut depth on the right
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.setColour(Cua::dim);
    const char* frac[] = { "0", "1/4", "1/2", "3/4" };
    for (int k = 0; k < 4; ++k)
        g.drawText(frac[k], Rectangle<float>(xOfT((float) k / 4.0f) + 4, p.getBottom() + 6, 40, 14), Justification::centredLeft);
    const String lenName = proc.apvts.getParameter(TzIds::length)->getCurrentValueAsText();
    g.drawText(lenName + " note  " + String(CharPointer_UTF8("\xc2\xb7  ")) + String(roundToInt(lenMs)) + " ms",
               Rectangle<float>(p.getRight() - 200, p.getBottom() + 6, 200, 14), Justification::centredRight);
    g.setColour(Cua::shade);
    for (int k = 0; k <= 2; ++k)
        g.drawText(k == 0 ? String("0") : String(-depth * (float) k / 2.0f, 1), Rectangle<float>(p.getRight() + 12, yOfV((float) k / 2.0f) - 7, 34, 14),
                   Justification::centredLeft);

    // ---- header: what this view is, how to use it
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.setColour(Cua::dim);
    const String help = canEdit
        ? String(CharPointer_UTF8("drag points  \xc2\xb7  drag the small dots to bend a segment  \xc2\xb7  double-click to add or remove a point"))
        : String("Follow kick: attack, hold and release shape this. Pick a curve to draw your own.");
    g.drawText(help, Rectangle<float>(p.getX(), p.getY() - 28, p.getWidth(), 18), Justification::centredLeft);

    // ---- sidechain hint (Audio mode only)
    const bool audioMode = proc.apvts.getRawParameterValue(TzIds::trigger)->load() < 0.5f;
    if (audioMode && !proc.sidechainConnected()) {
        auto box = Rectangle<float>(0, 0, 460, 64).withCentre(p.getCentre().translated(0, p.getHeight() * 0.25f));
        g.setColour(Cua::raised.withAlpha(0.96f));
        g.fillRoundedRectangle(box, Cua::kR);
        g.setColour(Cua::line);
        g.drawRoundedRectangle(box, Cua::kR, 1.0f);
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(14.0f, true));
        g.drawText("No kick on the sidechain", box.reduced(14, 8).removeFromTop(20), Justification::centred);
        g.setFont(ChainedUpLookAndFeel::font(12.0f));
        g.setColour(Cua::dim);
        g.drawText("Choose your kick in the sidechain input, or switch trigger to Sync.", box.reduced(14, 8).withTrimmedTop(24),
                   Justification::centred);
    }
}

// ------------------------------------------------------------------------------------ meter view

Rectangle<float> TranzitScope::meterPlot() const { return plot().withTrimmedRight(170); }
float TranzitScope::yOfDb(float db) const {
    const auto p = meterPlot();
    return p.getY() + p.getHeight() * jlimit(0.0f, 1.0f, -db / 60.0f);
}
float TranzitScope::dbAt(float y) const {
    const auto p = meterPlot();
    return -60.0f * jlimit(0.0f, 1.0f, (y - p.getY()) / p.getHeight());
}

void TranzitScope::paintMeter(Graphics& g) {
    const auto p = meterPlot();
    const bool audio = proc.apvts.getRawParameterValue(TzIds::trigger)->load() < 0.5f;
    const float thr = proc.apvts.getRawParameterValue(TzIds::threshold)->load();
    const float rng = proc.apvts.getRawParameterValue(TzIds::range)->load();
    const float cutLane = p.getHeight() * 0.35f;
    auto yCut = [&](float db) { return p.getY() + cutLane * jlimit(0.0f, 1.0f, -db / 24.0f); };

    // ---- grid: dB lines, half-second lines
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    for (int db = 0; db >= -60; db -= 12) {
        g.setColour(db == 0 ? Cua::gridMaj : Cua::grid);
        g.drawHorizontalLine(roundToInt(yOfDb((float) db)), p.getX(), p.getRight());
        g.setColour(Cua::dim);
        g.drawText(String(db), Rectangle<float>(p.getRight() + 6, yOfDb((float) db) - 7, 34, 14), Justification::centredLeft);
    }
    for (int k = 1; k < 6; ++k) {
        g.setColour(Cua::grid);
        g.drawVerticalLine(roundToInt(p.getRight() - p.getWidth() * (float) k / 6.0f), p.getY(), p.getBottom());
    }
    g.setColour(Cua::dim);
    g.drawText("3 s", Rectangle<float>(p.getX() + 4, p.getBottom() + 6, 40, 14), Justification::centredLeft);
    g.drawText("now", Rectangle<float>(p.getRight() - 44, p.getBottom() + 6, 40, 14), Justification::centredRight);
    cua::spec::atmosGrid(g, p);
    const bool atmos = cua::spec::atmosphere();

    // ---- threshold and range (Audio mode): ducking starts in the shaded range, full at the line
    if (audio) {
        const float y0 = yOfDb(thr), y1 = yOfDb(thr - rng);
        g.setGradientFill(ColourGradient(Cua::purple.withAlpha(0.12f), 0, y0, Cua::purple.withAlpha(0.0f), 0, y1, false));
        g.fillRect(Rectangle<float>(p.getX(), y0, p.getWidth(), y1 - y0));
    }

    // ---- history: bass in and out as filled levels, kick (after the sidechain filter) as a line,
    //      the cut hanging from the top
    auto xOf = [&](int k) { return p.getX() + p.getWidth() * ((float) k + 0.5f) / (float) kHist; };
    Path inArea, outArea, inLine, outLine, kickLine, cutLine, cutArea;
    bool started = false, kickStarted = false;
    int firstK = -1, lastK = -1;
    for (int k = 0; k < kHist; ++k) {
        const auto& h = hist[(size_t) ((histPos + k) % kHist)];
        if (!h.set) continue;
        const float x = xOf(k);
        if (!started) {
            inArea.startNewSubPath(x, p.getBottom()); outArea.startNewSubPath(x, p.getBottom());
            cutArea.startNewSubPath(x, p.getY());
            cutLine.startNewSubPath(x, yCut(h.cut));
            inLine.startNewSubPath(x, yOfDb(h.in)); outLine.startNewSubPath(x, yOfDb(h.out));
            started = true;
            firstK = k;
        }
        inArea.lineTo(x, yOfDb(h.in));
        outArea.lineTo(x, yOfDb(h.out));
        inLine.lineTo(x, yOfDb(h.in));
        outLine.lineTo(x, yOfDb(h.out));
        cutArea.lineTo(x, yCut(h.cut));
        cutLine.lineTo(x, yCut(h.cut));
        if (h.kick > -100.0f) {
            if (!kickStarted) { kickLine.startNewSubPath(x, yOfDb(h.kick)); kickStarted = true; }
            else kickLine.lineTo(x, yOfDb(h.kick));
        }
        lastK = k;
    }
    if (started) {
        inArea.lineTo(xOf(lastK), p.getBottom()); inArea.closeSubPath();
        outArea.lineTo(xOf(lastK), p.getBottom()); outArea.closeSubPath();
        cutArea.lineTo(xOf(lastK), p.getY()); cutArea.closeSubPath();
        if (atmos) {
            // same treatment as the other views: faint fills fading down, neon edges on top
            g.setColour(kBassIn.withAlpha(0.35f));
            g.fillPath(inArea);
            g.setGradientFill(ColourGradient(Cua::alt.withAlpha(cua::spec::fillAlpha(0.6f)), 0, p.getY(), Cua::alt.withAlpha(0.02f), 0, p.getBottom(), false));
            g.fillPath(outArea);
            cua::spec::fadeDown(g, outArea, p.getY() + p.getHeight() * 0.3f, p.getBottom());
            g.setColour(Cua::shade.withAlpha(0.08f));
            g.fillPath(cutArea);
            cua::spec::neon(g, inLine, Cua::dim.withAlpha(0.55f), 1.0f);
            cua::spec::neon(g, outLine, Cua::alt.withAlpha(0.9f), 1.3f);
            if (audio) cua::spec::neon(g, kickLine, Cua::purple.withAlpha(0.95f), 1.3f);
            cua::spec::neon(g, cutLine, Cua::shade, 1.6f);
        } else {
            g.setColour(kBassIn);
            g.fillPath(inArea);
            g.setColour(Cua::alt.withAlpha(0.85f));
            g.fillPath(outArea);
            if (audio) {
                g.setColour(Cua::purple);
                g.strokePath(kickLine, PathStrokeType(1.6f, PathStrokeType::curved, PathStrokeType::rounded));
            }
            g.setColour(Cua::shade.withAlpha(0.16f));
            g.fillPath(cutArea);
            g.setColour(Cua::shade);
            g.strokePath(cutLine, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }
    ignoreUnused(firstK);

    // ---- threshold line, draggable
    if (audio) {
        const float y = yOfDb(thr);
        Path base, dashed;
        base.startNewSubPath(p.getX(), y);
        base.lineTo(p.getRight(), y);
        const float dash[] = { 6.0f, 4.0f };
        const bool hot = hover == Grab::Threshold || grab == Grab::Threshold;
        PathStrokeType(hot ? 2.2f : 1.4f).createDashedStroke(dashed, base, dash, 2);
        g.setColour(atmos ? Cua::purpleHi : Cua::purpleLo);
        g.fillPath(dashed);
        g.setFont(ChainedUpLookAndFeel::font(11.5f, true));
        g.drawText("threshold " + String(thr, 1) + " dB  (drag)", Rectangle<float>(p.getX() + 6, y - 18, 220, 14), Justification::centredLeft);
    }

    // ---- meters: in, kick, out, cut
    {
        struct M { const char* name; const Meter* m; Colour c; bool cut; } ms[] = {
            { "in", &mIn, atmos ? Cua::dim : kBassIn.darker(0.2f), false }, { "kick", &mKick, Cua::purple, false },
            { "out", &mOut, Cua::alt, false }, { "cut", &mCut, Cua::shade, true } };
        const float x0 = p.getRight() + 44.0f, w = 22.0f, gap = 10.0f;
        for (int i = 0; i < 4; ++i) {
            const auto& it = ms[i];
            if (i == 1 && !audio) continue;
            const auto bar = Rectangle<float>(x0 + (float) i * (w + gap), p.getY(), w, p.getHeight());
            g.setColour(Cua::well);
            g.fillRoundedRectangle(bar, Cua::kR);
            // level: a glowing gradient bar (faint at its base); peak: a bright tick with a soft halo
            Rectangle<float> lvl;
            float py;
            if (it.cut) {
                lvl = bar.withHeight(jmax(0.0f, bar.getHeight() * jlimit(0.0f, 1.0f, it.m->level / 24.0f)));
                py = bar.getY() + bar.getHeight() * jlimit(0.0f, 1.0f, it.m->peak / 24.0f);
            } else {
                const float top = yOfDb(it.m->level);
                lvl = top < bar.getBottom() ? bar.withTop(top) : Rectangle<float>();
                py = yOfDb(it.m->peak);
            }
            if (atmos) {
                if (!lvl.isEmpty()) {
                    const float lead = it.cut ? lvl.getBottom() : lvl.getY(), tail = it.cut ? lvl.getY() : lvl.getBottom();
                    g.setGradientFill(ColourGradient(it.c.withAlpha(0.75f), 0, lead, it.c.withAlpha(0.12f), 0, tail, false));
                    g.fillRoundedRectangle(lvl, Cua::kR);
                    g.setColour(it.c.withAlpha(0.18f));
                    g.fillRoundedRectangle(Rectangle<float>(bar.getX() - 3, lead - 4, w + 6, 8), 4.0f);
                }
                g.setColour(it.c.withAlpha(0.3f));
                g.fillRoundedRectangle(Rectangle<float>(bar.getX() - 2, py - 3, w + 4, 6), 3.0f);
                g.setColour(it.c.interpolatedWith(Colours::white, 0.45f));
                g.fillRect(Rectangle<float>(bar.getX(), py - 1.0f, w, 2.0f));
            } else {
                g.setColour(it.c);
                if (!lvl.isEmpty()) g.fillRoundedRectangle(lvl, Cua::kR);
                g.fillRect(Rectangle<float>(bar.getX(), py - 1.0f, w, 2.0f));
            }
            g.setColour(Cua::dim);
            g.setFont(ChainedUpLookAndFeel::font(11.0f));
            g.drawText(it.name, Rectangle<float>(bar.getX() - 8, p.getBottom() + 6, w + 16, 14), Justification::centred);
            const float v = it.cut ? -it.m->peak : it.m->peak;
            g.setFont(ChainedUpLookAndFeel::font(10.5f, true));
            g.drawText(v <= -100.0f ? String("-inf") : String(v, 1), Rectangle<float>(bar.getX() - 10, p.getY() - 20, w + 20, 14), Justification::centred);
        }
    }

    // ---- legend
    {
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        float x = p.getX() + 4.0f;
        auto item = [&](const String& name, Colour c, float wText) {
            g.setColour(c);
            g.fillRoundedRectangle(Rectangle<float>(x, p.getY() - 19, 14, 4), 2.0f);
            g.setColour(Cua::dim);
            g.drawText(name, Rectangle<float>(x + 19, p.getY() - 26, wText, 18), Justification::centredLeft);
            x += wText + 26.0f;
        };
        item("bass in", atmos ? Cua::dim : kBassIn.darker(0.15f), 46);
        item("bass out", Cua::alt, 54);
        if (audio) item("kick (what the threshold sees)", Cua::purple, 176);
        item("cut", Cua::shade, 24);
    }
}


// ------------------------------------------------------------------------------------ spectrum view

TzSpectrum::TzSpectrum(const TranzitAudioProcessor& p) : proc(p) {
    double sum = 0.0;
    for (int i = 0; i < kWin; ++i) {
        window[(size_t) i] = 0.5f - 0.5f * std::cos(MathConstants<float>::twoPi * (float) i / (float) kWin);
        sum += window[(size_t) i];
    }
    norm = (float) (2.0 / sum); // a full-scale sine reads 0 dB
    for (int i = 0; i < kPoints; ++i) in[i] = out[i] = kick[i] = peak[i] = tIn[i] = tOut[i] = tKick[i] = -120.0f;
}

void TzSpectrum::mapPoints(double fs) {
    mappedFs = fs;
    const double binHz = fs / kFft;
    for (int i = 0; i < kPoints; ++i) {
        // each point covers the band halfway to its neighbours; where that holds less than two
        // bins, interpolate between the two nearest bins instead (the low end at this FFT size)
        const double f = pointHz(i), ratio = std::pow((double) kMaxHz / kMinHz, 0.5 / (kPoints - 1));
        const double lo = f / ratio / binHz, hi = f * ratio / binHz;
        auto& m = map[(size_t) i];
        if (hi - lo < 2.0) {
            const double b = f / binHz;
            m.interp = true;
            m.k0 = jlimit(0, kFft / 2 - 1, (int) b);
            m.k1 = jmin(kFft / 2, m.k0 + 1);
            m.frac = (float) (b - (double) m.k0);
        } else {
            m.interp = false;
            m.k0 = jlimit(0, kFft / 2, (int) std::ceil(lo));
            m.k1 = jlimit(m.k0, kFft / 2, (int) std::floor(hi));
        }
    }
}

void TzSpectrum::analyse(const std::vector<float>& ring, long long endPos, float* db) {
    using Tap = TranzitAudioProcessor::SpectrumTap;
    std::fill(work.begin(), work.end(), 0.0f);
    const long long start = endPos - kWin;
    for (int i = 0; i < kWin; ++i)
        work[(size_t) i] = ring[(size_t) ((start + i) & Tap::kMask)] * window[(size_t) i];
    fft.performFrequencyOnlyForwardTransform(work.data(), true);
    for (int i = 0; i < kPoints; ++i) {
        const auto& m = map[(size_t) i];
        float mag;
        if (m.interp) mag = work[(size_t) m.k0] * (1.0f - m.frac) + work[(size_t) m.k1] * m.frac;
        else {
            mag = 0.0f;
            for (int k = m.k0; k <= m.k1; ++k) mag = jmax(mag, work[(size_t) k]);
        }
        db[i] = 20.0f * std::log10(mag * norm + 1e-7f);
    }
}

void TzSpectrum::update() {
    using Tap = TranzitAudioProcessor::SpectrumTap;
    const auto& tap = proc.spectrumTap();
    const double fs = proc.currentSampleRate();
    if (std::abs(fs - mappedFs) > 1e-6) mapPoints(fs);
    const long long now = tap.written.load(std::memory_order_acquire);
    const int lat = jmax(0, proc.getLatencySamples());
    const long long oldest = now - Tap::kSize + kWin + lat + kHop;
    if (now < kWin + lat) return;
    // first time, or fell far behind: start a spectrogram's worth back (seeds it from the ring)
    if (lastPos < 0 || lastPos < oldest || lastPos > now) lastPos = jmax(oldest, now - (long long) kRows * kHop);

    // spectrogram rows: the bass out, once per hop
    float row[kPoints];
    int added = 0;
    while (lastPos + kHop <= now) {
        lastPos += kHop;
        if (now - lastPos >= (long long) kRows * kHop) continue; // would scroll off at once
        analyse(tap.out, lastPos, row);
        rowHead = (rowHead + 1) % kRows;
        auto* dst = rows.data() + (size_t) rowHead * kPoints;
        for (int i = 0; i < kPoints; ++i) {
            const float v = jlimit(0.0f, 1.0f, (row[i] + 92.0f) / 82.0f);
            dst[i] = (uint8) (std::pow(v, 1.55f) * 255.0f); // a little more contrast for the six-stop map
        }
        ++added;
    }
    if (added > 0) rowsDirty = true;

    // the current spectra: in and kick lined up with the (delayed) out
    analyse(tap.out, lastPos, tOut);
    analyse(tap.in, lastPos - lat, tIn);
    analyse(tap.kick, lastPos - lat, tKick);

    // ballistics by elapsed time: fast attack, slower release; peak hold hangs 0.7 s, then falls 14 dB/s
    const double t = Time::getMillisecondCounterHiRes() / 1000.0;
    const float dt = lastTime > 0.0 ? (float) jlimit(0.0, 0.1, t - lastTime) : 0.0f;
    lastTime = t;
    const float att = 1.0f - std::exp(-dt / 0.012f), rel = 1.0f - std::exp(-dt / 0.16f);
    kickLevel = -120.0f;
    const float maxCut = proc.apvts.getRawParameterValue(TzIds::depth)->load(); // TRANZIT never cuts deeper
    for (int i = 0; i < kPoints; ++i) {
        auto ease = [&](float& v, float target) { v = !haveFrame ? target : v + (target - v) * (target > v ? att : rel); };
        ease(in[i], tIn[i]);
        ease(out[i], tOut[i]);
        ease(kick[i], tKick[i]);
        if (!haveFrame || in[i] >= peak[i]) { peak[i] = in[i]; peakHold[i] = 0.7f; }
        else if (peakHold[i] > 0.0f) peakHold[i] -= dt;
        else peak[i] = jmax(peak[i] - 14.0f * dt, in[i]);
        // the cut: how far the out sits under the in, where there is bass to cut (not the noise floor)
        const float c = in[i] > -80.0f ? jlimit(0.0f, maxCut, in[i] - jmax(out[i], -100.0f)) : 0.0f;
        cut[i] = !haveFrame ? c : cut[i] + (c - cut[i]) * (c > cut[i] ? att : rel);
        kickLevel = jmax(kickLevel, kick[i]);
    }
    haveFrame = true;
}

const Image& TzSpectrum::spectrogram() {
    if (image.isNull()) image = Image(Image::ARGB, kPoints, kRows, true);
    if (imageGen != Cua::generation()) {
        // well -> deep accent -> accent -> bone, opening up with level (as the 2027 waterfall)
        imageGen = Cua::generation();
        rowsDirty = true;
        cua::spec::buildHeatLut(lut);
    }
    if (rowsDirty) {
        rowsDirty = false;
        Image::BitmapData bd(image, Image::BitmapData::writeOnly);
        for (int r = 0; r < kRows; ++r) { // r = 0 is the newest
            const auto* src = rows.data() + (size_t) ((rowHead - r + kRows) % kRows) * kPoints;
            auto* line = reinterpret_cast<PixelARGB*>(bd.getLinePointer(r));
            for (int i = 0; i < kPoints; ++i) line[i] = lut[src[i]];
        }
    }
    return image;
}

void TranzitScope::paintSpectrum(Graphics& g) {
    const auto p = plot();
    const auto& sp = spectrum;
    constexpr float kTop = -6.0f, kBottom = -96.0f, kGrMax = 24.0f;
    const Colour cutCol = Cua::ink.interpolatedWith(Cua::purpleHi, 0.25f); // what's removed: bone, apart from the accent
    const float lmin = std::log(TzSpectrum::kMinHz), lspan = std::log(TzSpectrum::kMaxHz) - lmin;
    auto xOf = [&](float hz) { return p.getX() + (std::log(hz) - lmin) / lspan * p.getWidth(); };
    auto hzAt = [&](float x) { return std::exp(lmin + jlimit(0.0f, 1.0f, (x - p.getX()) / p.getWidth()) * lspan); };
    auto yOf = [&](float db) { return p.getY() + (kTop - jlimit(kBottom, kTop, db)) / (kTop - kBottom) * p.getHeight(); };
    const float grH = p.getHeight() * 0.3f;
    auto yGr = [&](float c) { return p.getY() + jlimit(0.0f, kGrMax, c) / kGrMax * grH; };
    auto xPt = [&](int i) { return p.getX() + (float) i / (float) (TzSpectrum::kPoints - 1) * p.getWidth(); };

    // ---- well, spectrogram behind everything (a faint texture in the atmosphere look)
    const bool atmos = cua::spec::atmosphere();
    if (atmos) g.setColour(Cua::well);
    else g.setGradientFill(ColourGradient(Cua::well.interpolatedWith(Cua::raised, 0.3f), 0, p.getY(), Cua::well, 0, p.getBottom(), false));
    g.fillRect(p);
    g.saveState();
    g.reduceClipRegion(p.toNearestInt());
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.setOpacity(atmos ? 0.12f : 0.5f);
    g.drawImage(spectrum.spectrogram(), p);
    g.setOpacity(1.0f);

    // ---- grid: labelled frequencies and dB lines, then the shared fine ticks and square grid
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
        g.setColour(f == 100.0f || f == 1000.0f || f == 10000.0f ? Cua::gridMaj : Cua::grid);
        g.fillRect(Rectangle<float>(std::round(xOf(f)), p.getY(), 1.0f, p.getHeight()));
    }
    for (float db : { -12.0f, -24.0f, -36.0f, -48.0f, -60.0f, -72.0f, -84.0f }) {
        g.setColour(Cua::grid);
        g.fillRect(Rectangle<float>(p.getX(), std::round(yOf(db)), p.getWidth(), 1.0f));
    }
    cua::spec::freqTicks(g, xOf, p.getBottom(), TzSpectrum::kMinHz, TzSpectrum::kMaxHz);
    cua::spec::atmosGrid(g, p);

    // ---- the duck-below split: what TRANZIT may cut lies to its left
    const bool splitOn = proc.apvts.getRawParameterValue(TzIds::split)->load() > 0.5f;
    const float splitHz = proc.apvts.getRawParameterValue(TzIds::splitFreq)->load();
    const float sx = splitOn ? xOf(jlimit(TzSpectrum::kMinHz, TzSpectrum::kMaxHz, splitHz)) : p.getRight();
    g.setGradientFill(ColourGradient(Cua::purple.withAlpha(0.0f), p.getX(), 0, Cua::purple.withAlpha(0.07f), sx, 0, false));
    g.fillRect(p.withRight(sx));

    if (sp.ready()) {
        Path inLine, inFill, outLine, outFill, kickLine, kickFill, peakLine, cutFill, cutLine, removed;
        // smooth curves through every analysis point, as the other analyzers draw them
        auto smooth = [&](Path& path, auto yAt) {
            Point<float> pts[TzSpectrum::kPoints];
            for (int i = 0; i < TzSpectrum::kPoints; ++i) pts[i] = { xPt(i), yAt(i) };
            cua::spec::addSmooth(path, pts, TzSpectrum::kPoints);
        };
        smooth(inLine, [&](int i) { return yOf(sp.in[i]); });
        smooth(outLine, [&](int i) { return yOf(sp.out[i]); });
        smooth(kickLine, [&](int i) { return yOf(sp.kick[i]); });
        smooth(peakLine, [&](int i) { return yOf(sp.peak[i]); });
        smooth(cutLine, [&](int i) { return yGr(sp.cut[i]); });
        auto closeDown = [&](const Path& line, Path& fill) {
            fill = line;
            fill.lineTo(p.getRight(), p.getBottom());
            fill.lineTo(p.getX(), p.getBottom());
            fill.closeSubPath();
        };
        closeDown(inLine, inFill);
        closeDown(outLine, outFill);
        closeDown(kickLine, kickFill);
        // the removed area: between bass in (above) and bass out (below)
        removed = inLine;
        for (int i = TzSpectrum::kPoints - 1; i >= 0; --i) removed.lineTo(xPt(i), yOf(jmin(sp.out[i], sp.in[i])));
        removed.closeSubPath();
        cutFill = cutLine;
        cutFill.lineTo(p.getRight(), p.getY());
        cutFill.lineTo(p.getX(), p.getY());
        cutFill.closeSubPath();

        if (atmos) {
            // what the ducking takes away, then bass in as a thin pale line above it
            g.setColour(Cua::shade.withAlpha(0.07f));
            g.fillPath(removed);
            g.setColour(Cua::alt.withAlpha(cua::spec::fillAlpha(0.42f)));
            g.fillPath(outFill);
            cua::spec::fadeDown(g, outFill, p.getY() + p.getHeight() * 0.3f, p.getBottom(), 0.5f);
            cua::spec::neon(g, inLine, Cua::dim.withAlpha(0.55f), 1.0f);
        } else {
            g.setGradientFill(ColourGradient(Cua::dim.withAlpha(0.16f), 0, p.getY(), Cua::dim.withAlpha(0.02f), 0, p.getBottom(), false));
            g.fillPath(inFill);
            g.setColour(cutCol.withAlpha(0.16f));
            g.fillPath(removed);
            g.setGradientFill(ColourGradient(Cua::alt.withAlpha(0.42f), 0, p.getY() + p.getHeight() * 0.2f, Cua::alt.withAlpha(0.03f), 0,
                                             p.getBottom(), false));
            g.fillPath(outFill);
            cua::spec::fadeDown(g, outFill, p.getY() + p.getHeight() * 0.3f, p.getBottom(), 0.35f);
            g.setColour(Cua::dim.withAlpha(0.6f));
            g.strokePath(inLine, PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
        Path dashed;
        const float dashes[] = { 2.0f, 3.0f };
        PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded).createDashedStroke(dashed, peakLine, dashes, 2);
        g.setColour(Cua::ink.withAlpha(0.26f));
        g.fillPath(dashed);
        // kick on the sidechain: filled like the bass, fading down from its curve
        if (sp.kickLevel > -90.0f) {
            g.setGradientFill(ColourGradient(Cua::purple.withAlpha(atmos ? 0.26f : 0.3f), 0, p.getY() + p.getHeight() * 0.2f, Cua::purple.withAlpha(0.02f), 0,
                                             p.getBottom(), false));
            g.fillPath(kickFill);
            cua::spec::fadeDown(g, kickFill, p.getY() + p.getHeight() * 0.3f, p.getBottom(), 0.35f);
        }
        cua::spec::trace(g, outLine, Cua::alt, 1.5f);
        if (sp.kickLevel > -90.0f) {
            if (atmos) {
                cua::spec::neon(g, kickLine, Cua::purple.withAlpha(0.95f), 1.3f);
            } else {
                g.setColour(Cua::purple.withAlpha(0.9f));
                g.strokePath(kickLine, PathStrokeType(1.4f, PathStrokeType::curved, PathStrokeType::rounded));
            }
        }
        // cut per frequency, hanging from the top as UMBRA's resonance cut does
        g.setGradientFill(ColourGradient(cutCol.withAlpha(atmos ? 0.2f : 0.32f), 0, p.getY(), cutCol.withAlpha(atmos ? 0.04f : 0.08f), 0, p.getY() + grH, false));
        g.fillPath(cutFill);
        if (atmos) cua::spec::neon(g, cutLine, cutCol, 1.4f);
        else {
            g.setColour(cutCol);
            g.strokePath(cutLine, PathStrokeType(1.4f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    }

    // split marker over the curves
    if (splitOn) {
        Path l;
        l.startNewSubPath(sx, p.getY());
        l.lineTo(sx, p.getBottom());
        Path d;
        const float dashes[] = { 4.0f, 3.0f };
        PathStrokeType(1.2f).createDashedStroke(d, l, dashes, 2);
        g.setColour(Cua::purple.withAlpha(0.8f));
        g.fillPath(d);
    }
    g.restoreState();

    // ---- labels outside the plot
    g.setFont(Cua::mono(10.0f));
    g.setColour(Cua::dim);
    for (float f : { 20.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
        const String t = f >= 1000.0f ? String((int) (f / 1000.0f)) + "k" : String((int) f);
        g.drawText(t, f <= 20.0f ? Rectangle<float>(xOf(f), p.getBottom() + 6, 40, 14) : Rectangle<float>(xOf(f) - 20, p.getBottom() + 6, 40, 14),
                   f <= 20.0f ? Justification::centredLeft : Justification::centred);
    }
    for (float db : { -12.0f, -24.0f, -36.0f, -48.0f, -60.0f, -72.0f, -84.0f })
        g.drawText(String((int) db), Rectangle<float>(p.getRight() + 6, yOf(db) - 7, 36, 14), Justification::centredLeft);
    g.setColour(cutCol);
    g.drawText("CUT", Rectangle<float>(p.getX() + 4, p.getY() + 3, 40, 12), Justification::centredLeft);
    for (float c : { 6.0f, 12.0f, 18.0f })
        g.drawText("-" + String((int) c), Rectangle<float>(p.getX() + 4, yGr(c) - 6, 30, 12), Justification::centredLeft);
    if (splitOn) {
        g.setColour(Cua::purple);
        g.setFont(Cua::mono(10.0f).withExtraKerningFactor(0.06f));
        const String t = "DUCK < " + String(roundToInt(splitHz)) + " HZ";
        g.drawText(t, Rectangle<float>(jmin(sx + 6, p.getRight() - 110), p.getY() + grH + 6, 110, 12), Justification::centredLeft);
    }

    // ---- header: what this is, the deepest cut right now, the legend
    {
        auto head = Rectangle<float>(p.getX(), p.getY() - 28, p.getWidth(), 18);
        float worst = 0.0f, worstHz = 0.0f;
        for (int i = 0; i < TzSpectrum::kPoints; ++i)
            if (sp.cut[i] > worst) { worst = sp.cut[i]; worstHz = TzSpectrum::pointHz(i); }
        g.setFont(Cua::mono(10.5f));
        g.setColour(Cua::ink);
        const String hz = worstHz >= 1000.0f ? String(worstHz / 1000.0f, 1) + " kHz" : String(roundToInt(worstHz)) + " Hz";
        g.drawText(worst > 0.5f ? "SPECTRUM  " + String(CharPointer_UTF8("\xc2\xb7")) + "  CUT -" + String(worst, 1) + " dB @ " + hz
                                : String("SPECTRUM  ") + String(CharPointer_UTF8("\xc2\xb7")) + "  no cut right now",
                   head, Justification::centredLeft);
        float x = head.getRight();
        auto item = [&](const String& name, Colour c) {
            const float w = GlyphArrangement::getStringWidth(g.getCurrentFont(), name) + 22.0f;
            x -= w + 12.0f;
            g.setColour(c);
            g.fillRect(Rectangle<float>(x, head.getCentreY() - 1.5f, 14, 3));
            g.setColour(Cua::dim);
            g.drawText(name, Rectangle<float>(x + 19, head.getY(), w, head.getHeight()), Justification::centredLeft);
        };
        item("CUT", cutCol);
        if (proc.sidechainConnected()) item("KICK", Cua::purple);
        item("BASS OUT", Cua::alt);
        item("BASS IN", Cua::dim);
    }

    // ---- hover: frequency, note and the three levels there
    if (sp.ready() && p.contains(hoverPos)) {
        const float hz = hzAt(hoverPos.x);
        const int i = jlimit(0, TzSpectrum::kPoints - 1, roundToInt((hoverPos.x - p.getX()) / p.getWidth() * (TzSpectrum::kPoints - 1)));
        Path cross;
        cross.startNewSubPath(hoverPos.x, p.getY());
        cross.lineTo(hoverPos.x, p.getBottom());
        Path d;
        const float dashes[] = { 2.0f, 3.0f };
        PathStrokeType(1.0f).createDashedStroke(d, cross, dashes, 2);
        g.setColour(Cua::ink.withAlpha(0.35f));
        g.fillPath(d);
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const float midi = 69.0f + 12.0f * std::log2(hz / 440.0f);
        const int note = roundToInt(midi), cents = roundToInt((midi - (float) note) * 100.0f);
        const String t = (hz >= 1000.0f ? String(hz / 1000.0f, 2) + " kHz" : String(roundToInt(hz)) + " Hz") + "  " + names[((note % 12) + 12) % 12]
                         + String(note / 12 - 1) + (cents >= 0 ? " +" : " ") + String(cents) + "ct" + "   in " + String(sp.in[i], 1) + "  out "
                         + String(sp.out[i], 1) + (sp.kickLevel > -90.0f ? "  kick " + String(sp.kick[i], 1) : String()) + " dB";
        g.setFont(Cua::mono(10.5f));
        const float tw = GlyphArrangement::getStringWidth(g.getCurrentFont(), t) + 16.0f;
        const auto box = Rectangle<float>(jlimit(p.getX() + 4, p.getRight() - tw - 4, hoverPos.x + 10), jmax(p.getY() + grH + 4, hoverPos.y - 26), tw, 20);
        g.setColour(Cua::raised.withAlpha(0.95f));
        g.fillRect(box);
        g.setColour(Cua::lineHi);
        g.drawRect(box, 1.0f);
        g.setColour(Cua::ink);
        g.drawText(t, box, Justification::centred);
    }
}

// ------------------------------------------------------------------------------------ panel

TranzitPanel::TranzitPanel(TranzitAudioProcessor& p)
    : proc(p),
      depth("depth", p.apvts, TzIds::depth, "The deepest cut, reached where the kick is at or above the threshold"),
      threshold("threshold", p.apvts, TzIds::threshold, "Kick level that gives the full depth"),
      range("range", p.apvts, TzIds::range, "How far below the threshold the cut starts. Lower is more on/off"),
      precision("precision", p.apvts, TzIds::precision, "How strictly the cut follows the kick's own spectrum. Higher spares more of the bass"),
      attack("attack", p.apvts, TzIds::attack, "How fast the cut closes in"),
      hold("hold", p.apvts, TzIds::hold, "How long the cut stays after the kick drops"),
      release("release", p.apvts, TzIds::release, "How fast the bass comes back"),
      trigger("trigger", p.apvts, TzIds::trigger, "Audio: duck on each kick from the sidechain input. Sync: duck on the beat from the host tempo, no sidechain needed"),
      curve("curve", p.apvts, TzIds::curve, "Follow kick tracks the kick band by band. The others play a fixed ducking shape on each trigger"),
      length("length", p.apvts, TzIds::length, "How long the curve lasts (a quarter is one beat). In Sync mode it also sets how often it repeats"),
      split("duck below", p.apvts, TzIds::split, "On: only frequencies below this are ducked; everything above passes untouched. Off: the whole signal is ducked"),
      splitFreq("", p.apvts, TzIds::splitFreq, "Frequencies below this are ducked, above it they pass (Kickstart's default is 320 Hz)", 0),
      scope(p),
      bypass("bypass", p.apvts, TzIds::bypass, "Bypass, keeping the lookahead delay so timing doesn't jump"),
      delta("delta", p.apvts, TzIds::delta, "Hear only what is being removed"),
      listen("listen to kick", p.apvts, TzIds::listen, "Hear the sidechain, to check the routing"),
      mix("mix", p.apvts, TzIds::mix, "Blend of ducked and dry"),
      output("out", p.apvts, TzIds::output, "Output gain") {
    addAndMakeVisible(finishPicker);
    setLookAndFeel(&lnf);
    for (auto* c : std::initializer_list<Component*> { &depth, &threshold, &range, &precision, &attack, &hold, &release, &trigger, &curve, &length, &split, &splitFreq, &scope,
                                                       &bypass, &delta, &listen, &mix, &output })
        addAndMakeVisible(c);

    lookahead.addItemList(p.apvts.getParameter(TzIds::lookahead)->getAllValueStrings(), 1);
    lookahead.setTooltip("Starts the cut before the kick lands. Adds this much latency; Live compensates it");
    lookaheadAttachment = std::make_unique<TzAPVTS::ComboBoxAttachment>(p.apvts, TzIds::lookahead, lookahead);
    addAndMakeVisible(lookahead);
    lookaheadLabel.setText("lookahead", dontSendNotification);
    lookaheadLabel.setFont(ChainedUpLookAndFeel::caption());
    lookaheadLabel.setColour(Label::textColourId, Cua::dim);
    lookaheadLabel.setJustificationType(Justification::centredRight);
    addAndMakeVisible(lookaheadLabel);

    // view length (a UI setting, saved with the plug-in state)
    view.addItemList({ "curve", "1 bar", "2 bars", "meter", "spectrum" }, 1);
    view.setTooltip("curve: the curve you can drag over the kick and bass. 1 bar / 2 bars: a timeline locked to the beat. "
                    "meter: levels, the threshold and the cut over the last 3 seconds. "
                    "spectrum: the bass in and out and the kick by frequency, with the cut and a spectrogram");
    const int saved = jlimit(0, 4, (int) p.apvts.state.getProperty(kViewProp, 0));
    view.setSelectedItemIndex(saved, dontSendNotification);
    auto applyView = [this](int i) {
        scope.setView(i == 0 ? TranzitScope::View::Curve : i == 3 ? TranzitScope::View::Meter : i == 4 ? TranzitScope::View::Spectrum
                                                                                          : TranzitScope::View::Timeline);
        scope.setBeats(i == 2 ? 8.0 : 4.0);
    };
    applyView(saved);
    view.onChange = [this, applyView] {
        const int i = jlimit(0, 4, view.getSelectedItemIndex());
        proc.apvts.state.setProperty(kViewProp, i, nullptr);
        applyView(i);
    };
    addAndMakeVisible(view);
    viewLabel.setText("view", dontSendNotification);
    viewLabel.setFont(ChainedUpLookAndFeel::caption());
    viewLabel.setColour(Label::textColourId, Cua::dim);
    viewLabel.setJustificationType(Justification::centredRight);
    addAndMakeVisible(viewLabel);
    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(10);
}

TranzitPanel::~TranzitPanel() { setLookAndFeel(nullptr); }

void TranzitPanel::timerCallback() {
    const bool sync = proc.apvts.getRawParameterValue(TzIds::trigger)->load() > 0.5f;
    const bool follow = !sync && juce::roundToInt(proc.apvts.getRawParameterValue(TzIds::curve)->load()) == 0;
    // Sync needs no detection: threshold, range, precision, lookahead and listen don't apply.
    for (Component* c : std::initializer_list<Component*> { &threshold, &range, &precision, &lookahead, &listen }) c->setEnabled(!sync);
    splitFreq.setEnabled(proc.apvts.getRawParameterValue(TzIds::split)->load() > 0.5f);
    for (Component* c : std::initializer_list<Component*> { &attack, &hold, &release }) c->setEnabled(follow);
    length.setEnabled(!follow);
    repaint(268, 16, 168, 28); // status pill
}

void TranzitPanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), 250);
    Cua::paintBrand(g, "TRANZIT", "kick / bass spectral ducker", 20.0f, 250);
    // maker mark at the bottom of the sidebar
    Cua::paintMakerMark(g, Rectangle<float>(16.0f, (float) getHeight() - 46.0f, 250.0f - 32.0f, 30.0f));

    // sidechain status pill
    const bool connected = proc.sidechainConnected(), active = connected && proc.engine().sidechainActive();
    const bool syncMode = proc.apvts.getRawParameterValue(TzIds::trigger)->load() > 0.5f;
    const auto pill = Rectangle<float>(268, 16, 168, 28);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(pill, Cua::kR);
    g.setColour(syncMode || active ? Cua::ok : connected ? Cua::faint : Cua::warn);
    g.fillEllipse(Rectangle<float>(0, 0, 8, 8).withCentre({ pill.getX() + 16, pill.getCentreY() }));
    g.setColour(Cua::ink);
    g.setFont(ChainedUpLookAndFeel::font(12.5f));
    g.drawText(syncMode ? "synced to tempo" : active ? "kick detected" : connected ? "sidechain silent" : "no sidechain", pill.withTrimmedLeft(28),
               Justification::centredLeft);

    // waveform card
    g.setColour(Cua::line);
    g.drawRoundedRectangle(scope.getBounds().toFloat().expanded(1.0f), Cua::kR, 1.0f);
}

void TranzitPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(250));
    // The sidebar keeps its design size; the main column and the view take the spare room.
    const int W = getWidth(), H = getHeight();
    depth.setBounds(55, 72, 140, 156);
    const int kw = 72, kh = 100;
    const int xs[3] = { 16, 89, 162 };
    threshold.setBounds(xs[0], 236, kw, kh);
    range.setBounds(xs[1], 236, kw, kh);
    precision.setBounds(xs[2], 236, kw, kh);
    trigger.setBounds(20, 344, 210, 28);
    curve.setBounds(20, 376, 210, 28);
    length.setBounds(20, 408, 210, 28);
    split.setBounds(20, 440, 112, 28);
    splitFreq.setBounds(138, 440, 92, 28);
    attack.setBounds(xs[0], 478, kw, kh);
    hold.setBounds(xs[1], 478, kw, kh);
    release.setBounds(xs[2], 478, kw, kh);

    listen.setBounds(W - 16 - 128, 16, 128, 28);
    lookahead.setBounds(listen.getX() - 12 - 96, 16, 96, 28);
    lookaheadLabel.setBounds(lookahead.getX() - 84, 16, 80, 28);
    view.setBounds(lookaheadLabel.getX() - 8 - 96, 16, 96, 28);
    viewLabel.setBounds(view.getX() - 50, 16, 46, 28);

    const int by = H - 16 - 30;
    scope.setBounds(268, 58, W - 268 - 16, by - 14 - 58);
    bypass.setBounds(268, by, 86, 30);
    delta.setBounds(362, by, 76, 30);
    output.setBounds(W - 16 - 116, by, 116, 30);
    mix.setBounds(output.getX() - 10 - 116, by, 116, 30);
}

// ------------------------------------------------------------------------------------ editor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800; // the height follows the design proportions
} // namespace

// Same rules as UMBRA: the window takes any shape; the panel scales uniformly by the tighter
// axis and its layout absorbs the spare room on the other axis. The size is saved with the
// plug-in state and restored next time.
TranzitEditor::TranzitEditor(TranzitAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    // Read the saved size before setResizeLimits: that call resizes the empty editor, which would overwrite it.
    int w = TranzitPanel::kWidth, h = TranzitPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) { w = savedW; h = cua::heightFor(savedW, TranzitPanel::kWidth, TranzitPanel::kHeight); }
    cua::lockAspect(*this, TranzitPanel::kWidth, TranzitPanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void TranzitEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) TranzitPanel::kWidth, (float) getHeight() / (float) TranzitPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
