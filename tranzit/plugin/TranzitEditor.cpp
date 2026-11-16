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

TzField::TzField(const String& caption, TzAPVTS& state, const char* id, const String& tip)
    : slider(Slider::LinearBar, Slider::TextBoxLeft), attachment(state, id, slider) {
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
    label.setBounds(r.removeFromLeft(34));
    r.removeFromLeft(8);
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
}

void TranzitScope::setCurveMode(bool on) {
    curveMode = on;
    grab = hover = Grab::None;
    repaint();
}

void TranzitScope::tick() {
    const int n = proc.popScope(scratch.data(), (int) scratch.size());
    for (int i = 0; i < n; ++i) add(scratch[(size_t) i]);
    if (grab == Grab::None) shape = proc.shapeForDisplay();

    // lane zoom: the loudest peak in view fills most of its lane; grows at once, shrinks slowly
    float kickPeak = 0.0f, bassPeak = 0.0f;
    for (const auto& b : curveMode ? fold : bins)
        if (b.set) {
            kickPeak = jmax(kickPeak, -b.kickMin, b.kickMax);
            bassPeak = jmax(jmax(bassPeak, -b.inMin, b.inMax), jmax(-b.outMin, b.outMax));
        }
    auto zoom = [](float& scale, float peak, float fill) {
        const float want = fill / jmax(peak, 0.01f);
        scale = (scale <= 0.0f || want < scale) ? want : scale + (want - scale) * 0.02f; // 0 = not set yet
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

void TranzitScope::paint(Graphics& g) {
    if (curveMode) paintCurve(g); else paintTimeline(g);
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
    if (!curveMode || !editable()) return { Grab::None, -1 };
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
                   : g == Grab::Bend ? MouseCursor::UpDownResizeCursor
                   : (curveMode && editable()) ? MouseCursor::CrosshairCursor : MouseCursor::NormalCursor);
}

void TranzitScope::mouseExit(const MouseEvent&) { hover = Grab::None; hoverIndex = -1; repaint(); }

void TranzitScope::mouseDown(const MouseEvent& e) {
    std::tie(grab, grabIndex) = grabAt(e.position);
    if (grab != Grab::None) proc.apvts.getParameter(TzIds::curve)->beginChangeGesture();
}

void TranzitScope::mouseDrag(const MouseEvent& e) {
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
    if (grab != Grab::None) proc.apvts.getParameter(TzIds::curve)->endChangeGesture();
    grab = Grab::None;
    grabIndex = -1;
}

void TranzitScope::mouseDoubleClick(const MouseEvent& e) {
    if (!curveMode || !editable()) return;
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
        for (int k = a; k < b; ++k) {
            const auto& x = from[(size_t) k];
            const float y0 = yv(x.outMax, bassScale), y1 = yv(x.outMin, bassScale) + 0.6f;
            g.setColour(bassColour(x.hz).withMultipliedAlpha(alpha));
            g.fillRect(Rectangle<float>(xOf(k) - binW * 0.5f, y0, binW + 0.6f, y1 - y0));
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
      scope(p),
      bypass("bypass", p.apvts, TzIds::bypass, "Bypass, keeping the lookahead delay so timing doesn't jump"),
      delta("delta", p.apvts, TzIds::delta, "Hear only what is being removed"),
      listen("listen to kick", p.apvts, TzIds::listen, "Hear the sidechain, to check the routing"),
      focusLo("focus", p.apvts, TzIds::focusLo, "Lowest frequency TRANZIT ducks (fades out over half an octave)"),
      focusHi("to", p.apvts, TzIds::focusHi, "Highest frequency TRANZIT ducks (fades out over half an octave)"),
      mix("mix", p.apvts, TzIds::mix, "Blend of ducked and dry"),
      output("out", p.apvts, TzIds::output, "Output gain") {
    setLookAndFeel(&lnf);
    for (auto* c : std::initializer_list<Component*> { &depth, &threshold, &range, &precision, &attack, &hold, &release, &trigger, &curve, &length, &scope,
                                                       &bypass, &delta, &listen, &focusLo, &focusHi, &mix, &output })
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
    view.addItemList({ "curve", "1 bar", "2 bars" }, 1);
    view.setTooltip("curve: one curve length, with the curve you can drag over the kick and bass. 1 bar / 2 bars: a timeline locked to the beat");
    const int saved = jlimit(0, 2, (int) p.apvts.state.getProperty(kViewProp, 0));
    view.setSelectedItemIndex(saved, dontSendNotification);
    auto applyView = [this](int i) {
        scope.setCurveMode(i == 0);
        scope.setBeats(i == 2 ? 8.0 : 4.0);
    };
    applyView(saved);
    view.onChange = [this, applyView] {
        const int i = jlimit(0, 2, view.getSelectedItemIndex());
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
    for (Component* c : std::initializer_list<Component*> { &attack, &hold, &release }) c->setEnabled(follow);
    length.setEnabled(!follow);
    repaint(268, 16, 168, 28); // status pill
}

void TranzitPanel::paint(Graphics& g) {
    g.fillAll(Cua::bg);
    // sidebar
    g.setColour(Cua::side);
    g.fillRect(0, 0, 250, kHeight);
    g.setColour(Cua::line);
    g.drawVerticalLine(250, 0.0f, (float) kHeight);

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
    depth.setBounds(55, 76, 140, 166);
    const int kw = 72, kh = 104;
    const int xs[3] = { 16, 89, 162 };
    threshold.setBounds(xs[0], 252, kw, kh);
    range.setBounds(xs[1], 252, kw, kh);
    precision.setBounds(xs[2], 252, kw, kh);
    trigger.setBounds(20, 368, 210, 28);
    curve.setBounds(20, 402, 210, 28);
    length.setBounds(20, 436, 210, 28);
    attack.setBounds(xs[0], 476, kw, kh);
    hold.setBounds(xs[1], 476, kw, kh);
    release.setBounds(xs[2], 476, kw, kh);

    listen.setBounds(kWidth - 16 - 128, 16, 128, 28);
    lookahead.setBounds(listen.getX() - 12 - 96, 16, 96, 28);
    lookaheadLabel.setBounds(lookahead.getX() - 84, 16, 80, 28);
    view.setBounds(lookaheadLabel.getX() - 8 - 96, 16, 96, 28);
    viewLabel.setBounds(view.getX() - 50, 16, 46, 28);

    scope.setBounds(268, 58, kWidth - 268 - 16, 476);

    const int by = kHeight - 16 - 30;
    bypass.setBounds(268, by, 86, 30);
    delta.setBounds(362, by, 76, 30);
    output.setBounds(kWidth - 16 - 116, by, 116, 30);
    mix.setBounds(output.getX() - 10 - 116, by, 116, 30);
    focusLo.setBounds(452, by, 140, 30);
    focusHi.setBounds(focusLo.getRight() + 6, by, 112, 30);
}

// ------------------------------------------------------------------------------------ editor

TranzitEditor::TranzitEditor(TranzitAudioProcessor& p) : AudioProcessorEditor(p), panel(p) {
    addAndMakeVisible(panel);
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio((double) TranzitPanel::kWidth / TranzitPanel::kHeight);
    setResizeLimits(TranzitPanel::kWidth * 4 / 5, TranzitPanel::kHeight * 4 / 5, TranzitPanel::kWidth * 3, TranzitPanel::kHeight * 3);
    setSize(TranzitPanel::kWidth, TranzitPanel::kHeight);
}

void TranzitEditor::resized() {
    const float scale = (float) getWidth() / (float) TranzitPanel::kWidth;
    panel.setTransform({});
    panel.setBounds(0, 0, TranzitPanel::kWidth, TranzitPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
}
