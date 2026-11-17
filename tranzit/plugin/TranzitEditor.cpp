#include "TranzitEditor.h"
#include "DameLogo.h"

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
const Identifier kViewProp { "scopeView2" }; // 0 curve editor, 1 one bar, 2 two bars
constexpr double kCutMaxDb = 24.0;
} // namespace

TranzitScope::TranzitScope(TranzitAudioProcessor& p) : proc(p) { setOpaque(false); }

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
    const int n = proc.popScope(scratch.data(), (int) scratch.size());
    float inPk = -120, outPk = -120, kickPk = -120, cutPk = 0;
    for (int i = 0; i < n; ++i) {
        const auto& f = scratch[(size_t) i];
        add(f);
        inPk = jmax(inPk, levelDb(f.inMin, f.inMax));
        outPk = jmax(outPk, levelDb(f.outMin, f.outMax));
        kickPk = jmax(kickPk, f.kickDetDb);
        cutPk = jmin(cutPk, f.cutDb);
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
    if (hz <= 0.0f) return Colour(0xffe0457b);
    const float t = jlimit(0.0f, 1.0f, std::log(hz / 30.0f) / std::log(160.0f / 30.0f));
    return Colour(0xff831843).interpolatedWith(Colour(0xfff9a8d4), t);
}
const Colour kBassIn { 0xfffbcfe8 };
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
    return Colour(0xff831843).interpolatedWith(Colour(0xfff9a8d4), t);
}

void TranzitScope::paint(Graphics& g) {
    if (view == View::Curve) paintCurve(g);
    else if (view == View::Meter) paintMeter(g);
    else paintTimeline(g);
}

void TranzitScope::paintTimeline(Graphics& g) {
    const auto p = plot();
    const float gap = 10.0f;
    const auto cutLane = p.withHeight(p.getHeight() * 0.2f);
    const auto lane = Rectangle<float>(p.getX(), cutLane.getBottom() + gap, p.getWidth(), p.getBottom() - cutLane.getBottom() - gap);
    const float binW = p.getWidth() / (float) kBins;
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
    const float mid = lane.getCentreY(), half = lane.getHeight() * 0.5f;
    auto yv = [&](float v, float scale) { return mid - half * jlimit(-1.0f, 1.0f, v * scale); };
    // each bin's min..max joined into one filled shape
    auto wave = [&](int a, int b, float scale, auto lo, auto hi) {
        Path path;
        path.startNewSubPath(xOf(a), yv(hi(bins[(size_t) a]), scale));
        for (int i = a + 1; i < b; ++i) path.lineTo(xOf(i), yv(hi(bins[(size_t) i]), scale));
        for (int i = b - 1; i >= a; --i) path.lineTo(xOf(i), yv(lo(bins[(size_t) i]), scale) + 0.6f);
        path.closeSubPath();
        return path;
    };

    forRuns([&](int a, int b) {
        // bass before ducking: a pale pink ghost, so the dip under each kick shows as the gap
        g.setColour(kBassIn);
        g.fillPath(wave(a, b, bassScale, [](const Bin& x) { return x.inMin; }, [](const Bin& x) { return x.inMax; }));
        // bass after ducking, coloured by pitch, column by column
        for (int i = a; i < b; ++i) {
            const auto& x = bins[(size_t) i];
            const float y0 = yv(x.outMax, bassScale), y1 = yv(x.outMin, bassScale) + 0.6f;
            g.setColour(bassColour(x.hz));
            g.fillRect(Rectangle<float>(xOf(i) - binW * 0.5f, y0, binW + 0.6f, y1 - y0));
        }
        // the kick on top, see-through so the bass under it stays visible
        g.setColour(Cua::purple.withAlpha(0.5f));
        g.fillPath(wave(a, b, kickScale, [](const Bin& x) { return x.kickMin; }, [](const Bin& x) { return x.kickMax; }));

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
        g.setColour(Cua::shade);
        g.strokePath(line, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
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
        g.setColour(Colours::white.withAlpha(0.9f));
        g.fillRoundedRectangle(r, 9.0f);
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
        g.setColour(Colours::white.withAlpha(0.94f));
        g.fillRoundedRectangle(box, 12.0f);
        g.setColour(Cua::line);
        g.drawRoundedRectangle(box, 12.0f, 1.0f);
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
    const auto [g, i] = grabAt(e.position);
    if (g != hover || i != hoverIndex) { hover = g; hoverIndex = i; repaint(); }
    setMouseCursor(g == Grab::Point ? MouseCursor::DraggingHandCursor
                   : (g == Grab::Bend || g == Grab::Threshold) ? MouseCursor::UpDownResizeCursor
                   : (view == View::Curve && editable()) ? MouseCursor::CrosshairCursor : MouseCursor::NormalCursor);
}

void TranzitScope::mouseExit(const MouseEvent&) { hover = Grab::None; hoverIndex = -1; repaint(); }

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

void TranzitScope::paintWaves(Graphics& g, const std::vector<Bin>& from, int last, Rectangle<float> lane, float alpha) {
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
    int i = 0;
    while (i < kBins) {
        while (i < kBins && !from[(size_t) i].set) ++i;
        const int a = i;
        while (i < kBins && from[(size_t) i].set && !(i > a && i - 1 == last)) ++i;
        if (i <= a) continue;
        const int b = i;
        g.setColour(kBassIn.withMultipliedAlpha(alpha));
        g.fillPath(wave(a, b, bassScale, [](const Bin& x) { return x.inMin; }, [](const Bin& x) { return x.inMax; }));
        // the bass, shaded by pitch: bars grouped into kShades colours, one fill per colour
        // (a colour change and a fill per bar was most of the frame's cost)
        for (auto& l : shadeLists) l.clear(); // keeps its storage
        for (int k = a; k < b; ++k) {
            const auto& x = from[(size_t) k];
            const float y0 = yv(x.outMax, bassScale), y1 = yv(x.outMin, bassScale) + 0.6f;
            shadeLists[(size_t) shadeIndex(x.hz)].addWithoutMerging(Rectangle<float>(xOf(k) - binW * 0.5f, y0, binW + 0.6f, y1 - y0));
        }
        for (int c = 0; c <= kShades; ++c)
            if (!shadeLists[(size_t) c].isEmpty()) {
                g.setColour(shadeColour(c).withMultipliedAlpha(alpha));
                g.fillRectList(shadeLists[(size_t) c]);
            }
        g.setColour(Cua::purple.withAlpha(0.5f * alpha));
        g.fillPath(wave(a, b, kickScale, [](const Bin& x) { return x.kickMin; }, [](const Bin& x) { return x.kickMax; }));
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
    paintWaves(g, fold, lastFold, p.reduced(0, 10), 0.75f);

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
        g.strokePath(line, PathStrokeType(2.8f, PathStrokeType::curved, PathStrokeType::rounded));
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
            g.setColour(Colours::white);
            g.fillEllipse(r);
            g.setColour(Cua::purple);
            g.drawEllipse(r, 1.8f);
        }
        for (int i = 0; i < shape.count; ++i) {
            const auto& pt = shape.pts[(size_t) i];
            const bool hot = (hover == Grab::Point && hoverIndex == i) || (grab == Grab::Point && grabIndex == i);
            const auto r = Rectangle<float>(0, 0, hot ? 15.0f : 12.0f, hot ? 15.0f : 12.0f).withCentre({ xOfT(pt.t), yOfV(pt.v) });
            g.setColour(hot ? Cua::purple : Colours::white);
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
        g.setColour(Colours::white.withAlpha(0.94f));
        g.fillRoundedRectangle(box, 12.0f);
        g.setColour(Cua::line);
        g.drawRoundedRectangle(box, 12.0f, 1.0f);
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

    // ---- threshold and range (Audio mode): ducking starts in the shaded range, full at the line
    if (audio) {
        const float y0 = yOfDb(thr), y1 = yOfDb(thr - rng);
        g.setGradientFill(ColourGradient(Cua::purple.withAlpha(0.12f), 0, y0, Cua::purple.withAlpha(0.0f), 0, y1, false));
        g.fillRect(Rectangle<float>(p.getX(), y0, p.getWidth(), y1 - y0));
    }

    // ---- history: bass in and out as filled levels, kick (after the sidechain filter) as a line,
    //      the cut hanging from the top
    auto xOf = [&](int k) { return p.getX() + p.getWidth() * ((float) k + 0.5f) / (float) kHist; };
    Path inArea, outArea, kickLine, cutLine, cutArea;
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
            started = true;
            firstK = k;
        }
        inArea.lineTo(x, yOfDb(h.in));
        outArea.lineTo(x, yOfDb(h.out));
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
        g.setColour(kBassIn);
        g.fillPath(inArea);
        g.setColour(Colour(0xffec4899).withAlpha(0.85f));
        g.fillPath(outArea);
        if (audio) {
            g.setColour(Cua::purple);
            g.strokePath(kickLine, PathStrokeType(1.6f));
        }
        g.setColour(Cua::shade.withAlpha(0.16f));
        g.fillPath(cutArea);
        g.setColour(Cua::shade);
        g.strokePath(cutLine, PathStrokeType(2.0f));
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
        g.setColour(Cua::purpleLo);
        g.fillPath(dashed);
        g.setFont(ChainedUpLookAndFeel::font(11.5f, true));
        g.drawText("threshold " + String(thr, 1) + " dB  (drag)", Rectangle<float>(p.getX() + 6, y - 18, 220, 14), Justification::centredLeft);
    }

    // ---- meters: in, kick, out, cut
    {
        struct M { const char* name; const Meter* m; Colour c; bool cut; } ms[] = {
            { "in", &mIn, kBassIn.darker(0.2f), false }, { "kick", &mKick, Cua::purple, false },
            { "out", &mOut, Colour(0xffec4899), false }, { "cut", &mCut, Cua::shade, true } };
        const float x0 = p.getRight() + 44.0f, w = 22.0f, gap = 10.0f;
        for (int i = 0; i < 4; ++i) {
            const auto& it = ms[i];
            if (i == 1 && !audio) continue;
            const auto bar = Rectangle<float>(x0 + (float) i * (w + gap), p.getY(), w, p.getHeight());
            g.setColour(Cua::well);
            g.fillRoundedRectangle(bar, 6.0f);
            g.setColour(it.c);
            if (it.cut) {
                const float h = bar.getHeight() * jlimit(0.0f, 1.0f, it.m->level / 24.0f);
                g.fillRoundedRectangle(bar.withHeight(jmax(0.0f, h)), 6.0f);
                const float py = bar.getY() + bar.getHeight() * jlimit(0.0f, 1.0f, it.m->peak / 24.0f);
                g.fillRect(Rectangle<float>(bar.getX(), py - 1.0f, w, 2.0f));
            } else {
                const float top = yOfDb(it.m->level);
                if (top < bar.getBottom()) g.fillRoundedRectangle(bar.withTop(top), 6.0f);
                g.fillRect(Rectangle<float>(bar.getX(), yOfDb(it.m->peak) - 1.0f, w, 2.0f));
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
        item("bass in", kBassIn.darker(0.15f), 46);
        item("bass out", Colour(0xffec4899), 54);
        if (audio) item("kick (what the threshold sees)", Cua::purple, 176);
        item("cut", Cua::shade, 24);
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
    view.addItemList({ "curve", "1 bar", "2 bars", "meter" }, 1);
    view.setTooltip("curve: the curve you can drag over the kick and bass. 1 bar / 2 bars: a timeline locked to the beat. "
                    "meter: levels, the threshold and the cut over the last 3 seconds");
    const int saved = jlimit(0, 3, (int) p.apvts.state.getProperty(kViewProp, 0));
    view.setSelectedItemIndex(saved, dontSendNotification);
    auto applyView = [this](int i) {
        scope.setView(i == 0 ? TranzitScope::View::Curve : i == 3 ? TranzitScope::View::Meter : TranzitScope::View::Timeline);
        scope.setBeats(i == 2 ? 8.0 : 4.0);
    };
    applyView(saved);
    view.onChange = [this, applyView] {
        const int i = jlimit(0, 3, view.getSelectedItemIndex());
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
    g.fillAll(Cua::bg);
    // sidebar
    g.setColour(Cua::side);
    g.fillRect(0, 0, 250, getHeight());
    g.setColour(Cua::line);
    g.drawVerticalLine(250, 0.0f, (float) getHeight());

    // logo and name
    static const Path logo = Drawable::parseSVGPath(umbra_brand::kDameLogoPath);
    const float lh = 38.0f, lw = lh * umbra_brand::kDameLogoWidth / umbra_brand::kDameLogoHeight;
    const auto lr = Rectangle<float>(22, 22, lw, lh);
    g.setColour(Cua::ink);
    g.fillPath(logo, logo.getTransformToScaleToFit(lr, true));
    g.setFont(ChainedUpLookAndFeel::font(23.0f, true).withExtraKerningFactor(0.06f));
    g.drawText("TRANZIT", Rectangle<float>(lr.getRight() + 12, 20, 160, 26), Justification::centredLeft);
    g.setFont(ChainedUpLookAndFeel::font(12.0f));
    g.setColour(Cua::dim);
    g.drawText("kick / bass spectral ducker", Rectangle<float>(lr.getRight() + 12, 44, 170, 16), Justification::centredLeft);

    // sidechain status pill
    const bool connected = proc.sidechainConnected(), active = connected && proc.engine().sidechainActive();
    const bool syncMode = proc.apvts.getRawParameterValue(TzIds::trigger)->load() > 0.5f;
    const auto pill = Rectangle<float>(268, 16, 168, 28);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(pill, 14.0f);
    g.setColour(syncMode || active ? Cua::ok : connected ? Cua::faint : Cua::warn);
    g.fillEllipse(Rectangle<float>(0, 0, 8, 8).withCentre({ pill.getX() + 16, pill.getCentreY() }));
    g.setColour(Cua::ink);
    g.setFont(ChainedUpLookAndFeel::font(12.5f));
    g.drawText(syncMode ? "synced to tempo" : active ? "kick detected" : connected ? "sidechain silent" : "no sidechain", pill.withTrimmedLeft(28),
               Justification::centredLeft);

    // waveform card
    g.setColour(Cua::line);
    g.drawRoundedRectangle(scope.getBounds().toFloat().expanded(1.0f), 12.0f, 1.0f);
}

void TranzitPanel::resized() {
    // The sidebar keeps its design size; the main column and the view take the spare room.
    const int W = getWidth(), H = getHeight();
    depth.setBounds(55, 76, 140, 166);
    const int kw = 72, kh = 104;
    const int xs[3] = { 16, 89, 162 };
    threshold.setBounds(xs[0], 252, kw, kh);
    range.setBounds(xs[1], 252, kw, kh);
    precision.setBounds(xs[2], 252, kw, kh);
    trigger.setBounds(20, 368, 210, 28);
    curve.setBounds(20, 402, 210, 28);
    length.setBounds(20, 436, 210, 28);
    split.setBounds(20, 470, 112, 28);
    splitFreq.setBounds(138, 470, 92, 28);
    attack.setBounds(xs[0], 512, kw, kh);
    hold.setBounds(xs[1], 512, kw, kh);
    release.setBounds(xs[2], 512, kw, kh);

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
constexpr int kMinW = 800, kMinH = 512;
} // namespace

// Same rules as UMBRA: the window takes any shape; the panel scales uniformly by the tighter
// axis and its layout absorbs the spare room on the other axis. The size is saved with the
// plug-in state and restored next time.
TranzitEditor::TranzitEditor(TranzitAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    // Read the saved size before setResizeLimits: that call resizes the empty editor, which would overwrite it.
    int w = TranzitPanel::kWidth, h = TranzitPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH >= kMinH) { w = savedW; h = savedH; }
    setResizable(true, true);
    setResizeLimits(kMinW, kMinH, 5120, 3200);
    setSize(w, h);
    constructed = true;
}

void TranzitEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) TranzitPanel::kWidth, (float) getHeight() / (float) TranzitPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
