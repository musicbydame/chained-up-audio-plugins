#include "ImplozionEditor.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpWindow.h"

using namespace juce;

namespace {
const String kDot = String::fromUTF8("  \xc2\xb7  ");
const StringArray kAudioExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf" };
constexpr int kDeckY = 488;
} // namespace

// ------------------------------------------------------------------------------------ drag handle (.drag-pad)

void DragHandle::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool on = isEnabled();

    // recessed dark pad
    g.setColour(on && dragging ? Cua::purpleLo.withAlpha(0.35f) : Colour(0xd6030305));
    g.fillRoundedRectangle(r, 4.0f);

    // dashed border
    Path border, dashed;
    border.addRoundedRectangle(r, 4.0f);
    const float dash[] = { 4.0f, 3.0f };
    PathStrokeType(1.0f).createDashedStroke(dashed, border, dash, 2);
    g.setColour(!on ? Cua::seam : (dragging ? Cua::purple : hovered ? Cua::purple.withAlpha(0.75f) : Cua::edge));
    g.fillPath(dashed);

    // centered 6-dot grip + label
    const auto f = Cua::css(9.5f, 600, 0.08f);
    const String text = "DRAG RISER TO DAW";
    const float tw = GlyphArrangement::getStringWidth(f, text);
    const float iconW = 8.0f, gap = 8.0f;
    const float totalW = iconW + gap + tw;
    const float x0 = r.getCentreX() - totalW * 0.5f;
    const auto col = !on ? Cua::faint.withAlpha(0.5f) : (dragging || hovered ? Cua::ink : Cua::dim);

    g.setColour(col);
    for (int row = 0; row < 3; ++row)
        for (int colIdx = 0; colIdx < 2; ++colIdx)
            g.fillEllipse(x0 + (float) colIdx * 4.5f, r.getCentreY() - 5.0f + (float) row * 4.0f, 2.0f, 2.0f);

    g.setFont(f);
    g.drawText(text, Rectangle<float>(x0 + iconW + gap, r.getY(), tw + 4.0f, r.getHeight()), Justification::centredLeft, false);
}

void DragHandle::mouseDrag(const MouseEvent& e) {
    if (dragging || !isEnabled() || e.getDistanceFromDragStart() < 5) return;
    dragging = true;
    repaint();
    const auto file = proc.exportRiser(withHit ? withHit() : false);
    if (file.existsAsFile()) DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
}

// ------------------------------------------------------------------------------------ riser view

RiserView::RiserView(ImplozionAudioProcessor& p) : proc(p) {}

Rectangle<float> RiserView::content() const { return getLocalBounds().toFloat().reduced(16.0f, 10.0f).withTrimmedTop(24.0f); }
Rectangle<float> RiserView::plot() const { const auto c = content(); return c.withHeight(c.getHeight() * 0.46f - 10.0f); }
Rectangle<float> RiserView::spectrumLane() const { const auto c = content(); return c.withTrimmedTop(c.getHeight() * 0.46f + 12.0f); }

void RiserView::mouseDown(const MouseEvent&) {
    if (!proc.sampleMode()) return;
    if (!proc.hasSample()) {
        if (onEmptyClick) onEmptyClick();
    } else if (!proc.sampleBusy()) {
        proc.previewSample();
    }
}

void RiserView::tick() {
    bool changed = false;
    auto& ui = proc.ui();
    const bool sm = proc.sampleMode();

    if (sm) {
        if (proc.sampleView().serial != sampleSerial) { sampleSerial = proc.sampleView().serial; changed = true; }
    } else {
        if (proc.liveShownSerial() != liveSerial) { // copy the display data only when a new riser arrives
            auto s = proc.liveShown();
            liveSerial = s.serial;
            shownLive = std::move(s);
            changed = true;
        }
    }

    const float pr = ui.progress.load(), hp = ui.hitProgress.load();
    if (std::abs(pr - lastProgress) > 1e-5f || std::abs(hp - lastHitProgress) > 1e-5f) {
        lastProgress = pr;
        lastHitProgress = hp;
        changed = true;
    }

    // repaint when display-annotated parameters change (mode, length, space, fx, low cut, decay)
    uint64_t h = (uint64_t) (sm ? 1 : 0);
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::length)->load());
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::space)->load());
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::fx)->load());
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::lowCut)->load());
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::decay)->load() * 100.0f);
    if (h != lastParamHash) { lastParamHash = h; changed = true; }

    if (changed) repaint();
}

void RiserView::paint(Graphics& g) {
    const auto a = plot();
    const bool sampleMode = proc.sampleMode();
    auto& ui = proc.ui();

    // top-left HUD legend pill (RISER / HIT)
    Cua::paintLegend(g, 12.0f, 8.0f, { { Cua::purple, "RISER" }, { IzColours::hit, "HIT" } });

    // the data to draw
    const std::vector<float>* rLo, * rHi, * hLo, * hHi;
    double riserSec, hitSec;
    if (sampleMode) {
        const auto& v = proc.sampleView();
        rLo = &v.riserLo; rHi = &v.riserHi; hLo = &v.hitLo; hHi = &v.hitHi;
        riserSec = v.riserSec; hitSec = v.hitSec;
    } else {
        rLo = &shownLive.riserLo; rHi = &shownLive.riserHi; hLo = &shownLive.hitLo; hHi = &shownLive.hitHi;
        riserSec = shownLive.riserSec; hitSec = shownLive.hitSec;
    }
    const bool empty = rLo->empty() || (sampleMode && !proc.hasSample());
    const std::vector<float>& specDb = sampleMode ? proc.sampleView().specDb : shownLive.specDb;
    const std::vector<uint8_t>& specCells = sampleMode ? proc.sampleView().spectro : shownLive.spectro;
    const int specSerial = sampleMode ? proc.sampleView().serial : shownLive.serial;

    if (empty || hover) {
        auto zone = content().reduced(4.0f);
        if (sampleMode || hover) {
            g.setColour(hover ? Cua::purple.withAlpha(0.08f) : Colours::black.withAlpha(0.22f));
            g.fillRoundedRectangle(zone, 6.0f);
            Path border, dashed;
            border.addRoundedRectangle(zone.reduced(0.5f), 6.0f);
            const float dash[] = { 6.0f, 5.0f };
            PathStrokeType(1.2f).createDashedStroke(dashed, border, dash, 2);
            g.setColour(hover ? Cua::purple : Cua::edge);
            g.fillPath(dashed);
            g.setColour(Cua::ink);
            g.setFont(Cua::css(11.0f, 600, 0.14f));
            g.drawText("DROP SAMPLE OR CLICK TO LOAD", zone.withTrimmedBottom(28.0f), Justification::centred);
            if (proc.lastError().isNotEmpty()) {
                g.setFont(Cua::css(11.0f, 400));
                g.setColour(Cua::warn);
                g.drawText(proc.lastError(), zone.withTrimmedTop(28.0f), Justification::centred);
            }
        }
        if (empty) return;
    }

    // time axis: the riser, then (some of) the hit
    const double hitShow = jmin(hitSec, jmax(0.25, riserSec * 0.6));
    const double total = riserSec + hitShow;
    const float xHit = a.getX() + (float) (riserSec / total) * a.getWidth();
    const float pxPerSec = (float) (a.getWidth() / total);

    // beat grid back from the hit (16ths faint, beats stronger)
    const int lenIdx = roundToInt(proc.apvts.getRawParameterValue(IzIds::length)->load());
    if (lenIdx < 6) {
        const double beat = 60.0 / jmax(20.0, proc.bpmNow());
        for (int k = 1; xHit - (float) (k * beat / 4.0) * pxPerSec >= a.getX() - 0.5f && k < 400; ++k) {
            const float x = xHit - (float) (k * beat / 4.0) * pxPerSec;
            g.setColour(k % 4 == 0 ? Cua::gridMaj : Cua::grid);
            g.drawVerticalLine(roundToInt(x), a.getY(), a.getBottom());
        }
    }
    const float mid = a.getCentreY(), half = a.getHeight() * 0.46f;
    g.setColour(Cua::ink.withAlpha(0.16f));
    g.drawHorizontalLine(roundToInt(mid), a.getX(), a.getRight());

    float peak = 1e-6f;
    for (size_t i = 0; i < rLo->size(); ++i) peak = jmax(peak, -(*rLo)[i], (*rHi)[i]);
    const size_t hitCols = (size_t) jmin((double) hLo->size(), std::ceil((double) hLo->size() * hitShow / jmax(1e-9, hitSec)));
    for (size_t i = 0; i < hitCols; ++i) peak = jmax(peak, -(*hLo)[i], (*hHi)[i]);
    const float scale = half / peak;

    auto columns = [&](const std::vector<float>& lo, const std::vector<float>& hi, size_t count, float x0, float w) {
        const float cw = w / (float) jmax<size_t>(1, count);
        cua::spec::Envelope env(cw * 0.5f);
        for (size_t i = 0; i < count; ++i) env.add(x0 + cw * ((float) i + 0.5f), mid - hi[i] * scale, mid - lo[i] * scale);
        return env.done();
    };
    // the riser: lighter where it starts, full accent where it lands
    g.setGradientFill(ColourGradient(Cua::purpleHi.withAlpha(0.25f), a.getX(), 0.0f, Cua::purple, xHit, 0.0f, false));
    g.fillPath(columns(*rLo, *rHi, rLo->size(), a.getX(), xHit - a.getX()));
    // the hit: full where the riser lands, fading as it decays
    g.setGradientFill(ColourGradient(IzColours::hit, xHit, 0.0f, IzColours::hit.withAlpha(0.45f), xHit + (float) hitShow * pxPerSec, 0.0f, false));
    g.fillPath(columns(*hLo, *hHi, hitCols, xHit, (float) hitShow * pxPerSec));

    // the implosion point
    g.setColour(Cua::ink.withAlpha(0.9f));
    g.fillRect(xHit - 0.75f, a.getY() - 4.0f, 1.5f, a.getHeight() + 4.0f);
    g.setColour(IzColours::hit);
    g.setFont(Cua::css(9.5f, 600, 0.08f));
    const bool labelLeft = xHit > a.getRight() - 80.0f;
    g.drawText("HIT", Rectangle<float>(labelLeft ? xHit - 46.0f : xHit + 6.0f, a.getY() + 2.0f, 40.0f, 14.0f),
               labelLeft ? Justification::centredRight : Justification::centredLeft, false);

    // play head
    const float pr = ui.progress.load(), hp = ui.hitProgress.load();
    float px = -1.0f;
    if (pr >= 0.0f) px = a.getX() + pr * (xHit - a.getX());
    else if (hp >= 0.0f && hp * hitSec <= hitShow) px = xHit + (float) (hp * hitSec) * pxPerSec;
    if (px >= 0.0f) {
        g.setColour(Colours::white.withAlpha(0.85f));
        g.fillRect(px - 0.75f, a.getY() - 4.0f, 1.5f, a.getHeight() + 4.0f);
    }

    // waveform caption row
    g.setFont(Cua::css(10.0f, 500));
    g.setColour(Cua::faint);
    const auto len = proc.apvts.getParameter(IzIds::length)->getCurrentValueAsText();
    g.drawText((lenIdx < 6 ? len + kDot : String()) + String(riserSec, 2) + " s riser",
               Rectangle<float>(a.getX(), a.getBottom() + 4.0f, 260.0f, 14.0f), Justification::centredLeft, false);
    const auto spaceName = proc.apvts.getParameter(IzIds::space)->getCurrentValueAsText();
    g.drawText(spaceName + kDot + "decay " + proc.apvts.getParameter(IzIds::decay)->getCurrentValueAsText(),
               Rectangle<float>(a.getRight() - 260.0f, a.getBottom() + 4.0f, 260.0f, 14.0f), Justification::centredRight, false);

    if (spectroSample != sampleMode) { spectroSample = sampleMode; spectroSerial = -1; }
    paintSpectrum(g, specDb, specCells, specSerial);
}

void RiserView::paintSpectrum(Graphics& g, const std::vector<float>& db, const std::vector<uint8_t>& cells, int serial) {
    using implozion::kSpecCols;
    using implozion::kSpecPoints;
    const auto lane = spectrumLane();
    const auto p = lane.withTrimmedTop(16.0f).withTrimmedBottom(14.0f);
    if (p.getHeight() < 30.0f || (int) db.size() != kSpecPoints) return;
    const float lmin = std::log(20.0f), lspan = std::log(20000.0f) - lmin;
    auto xOf = [&](float hz) { return p.getX() + (std::log(jmax(hz, 1.0f)) - lmin) / lspan * p.getWidth(); };
    float top = -120.0f;
    for (float v : db) top = jmax(top, v);
    top = std::ceil((top + 4.0f) / 6.0f) * 6.0f;
    const float bottom = top - 84.0f;
    auto yOf = [&](float v) { return p.getY() + (top - jlimit(bottom, top, v)) / (top - bottom) * p.getHeight(); };
    auto xPt = [&](int i) { return p.getX() + (float) i / (float) (kSpecPoints - 1) * p.getWidth(); };

    // caption: what made this sound
    const auto spaceName = proc.apvts.getParameter(IzIds::space)->getCurrentValueAsText();
    const auto fxName = proc.apvts.getParameter(IzIds::fx)->getCurrentValueAsText();
    const bool fxOn = proc.apvts.getRawParameterValue(IzIds::fx)->load() > 0.5f;
    g.setFont(Cua::css(9.5f, 600, 0.08f));
    g.setColour(Cua::faint);
    g.drawText(String("RISER SPECTRUM" + kDot + spaceName + (fxOn ? " + " + fxName : String())).toUpperCase(),
               lane.withHeight(14.0f), Justification::centredLeft, false);

    // spectrogram image, rebuilt when the riser or finish changes
    if (serial != spectroSerial || spectroGen != Cua::generation() || spectroImage.isNull()) {
        spectroSerial = serial;
        spectroGen = Cua::generation();
        PixelARGB lut[256];
        cua::spec::buildHeatLut(lut);
        spectroImage = Image(Image::ARGB, kSpecPoints, kSpecCols, true);
        if ((int) cells.size() == kSpecCols * kSpecPoints) {
            Image::BitmapData bd(spectroImage, Image::BitmapData::writeOnly);
            for (int r = 0; r < kSpecCols; ++r) {
                auto* line = reinterpret_cast<PixelARGB*>(bd.getLinePointer(r));
                for (int i = 0; i < kSpecPoints; ++i) line[i] = lut[cells[(size_t) r * kSpecPoints + (size_t) i]];
            }
        }
    }

    g.saveState();
    g.reduceClipRegion(p.toNearestInt());
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.setOpacity(0.45f);
    g.drawImage(spectroImage, p);
    g.setOpacity(1.0f);
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
        g.setColour(Cua::ink.withAlpha(0.07f));
        g.fillRect(Rectangle<float>(xOf(f), p.getY(), 1.0f, p.getHeight()));
    }
    for (float v = top - 24.0f; v > bottom; v -= 24.0f) {
        g.setColour(Cua::ink.withAlpha(0.05f));
        g.fillRect(Rectangle<float>(p.getX(), yOf(v), p.getWidth(), 1.0f));
    }
    cua::spec::freqTicks(g, xOf, p.getBottom());
    cua::spec::atmosGrid(g, p);

    // low cut marker
    const float lc = proc.apvts.getRawParameterValue(IzIds::lowCut)->load();
    if (lc > 21.0f) {
        const float x = xOf(lc);
        g.setColour(Cua::ink.withAlpha(0.03f));
        g.fillRect(Rectangle<float>(p.getX(), p.getY(), x - p.getX(), p.getHeight()));
        Path l, d;
        l.startNewSubPath(x, p.getY());
        l.lineTo(x, p.getBottom());
        const float dashes[] = { 4.0f, 3.0f };
        PathStrokeType(1.1f).createDashedStroke(d, l, dashes, 2);
        g.setColour(Cua::dim);
        g.fillPath(d);
        g.setFont(Cua::css(9.5f, 500));
        g.drawText("LC " + String(roundToInt(lc)) + " Hz", Rectangle<float>(x + 5, p.getBottom() - 16, 80, 12), Justification::centredLeft, false);
    }

    Point<float> pts[kSpecPoints];
    for (int i = 0; i < kSpecPoints; ++i) pts[i] = { xPt(i), yOf(db[(size_t) i]) };
    Path line;
    cua::spec::addSmooth(line, pts, kSpecPoints);
    Path fill = line;
    fill.lineTo(p.getRight(), p.getBottom());
    fill.lineTo(p.getX(), p.getBottom());
    fill.closeSubPath();
    g.setGradientFill(ColourGradient(Cua::purple.withAlpha(cua::spec::fillAlpha(0.32f)), 0, p.getY(), Cua::purple.withAlpha(0.04f), 0, p.getBottom(), false));
    g.fillPath(fill);
    cua::spec::fadeDown(g, fill, p.getY() + p.getHeight() * 0.35f, p.getBottom(), 0.4f);
    cua::spec::trace(g, line, Cua::purple, 1.5f);
    g.restoreState();

    g.setFont(Cua::css(9.5f, 500));
    g.setColour(Cua::faint);
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        g.drawText(f >= 1000.0f ? String((int) (f / 1000.0f)) + "k" : String((int) f),
                   Rectangle<float>(xOf(f) - 20, p.getBottom() + 2, 40, 12), Justification::centred, false);
}

// ------------------------------------------------------------------------------------ panel

ImplozionPanel::ImplozionPanel(ImplozionAudioProcessor& p)
    : proc(p),
      presets(p.presetManager(), &p.undo),
      triggerSeg(p.apvts, IzIds::trigger, { "Audio", "MIDI" }),
      view(p),
      spaceBox("space", p.apvts.getParameter(IzIds::space)->getAllValueStrings()),
      lengthBox("length", p.apvts.getParameter(IzIds::length)->getAllValueStrings()),
      fxBox("fx", p.apvts.getParameter(IzIds::fx)->getAllValueStrings()),
      tremShape(p.apvts, IzIds::tremShape, { "Smooth", "Gate", "Ramp" }, true),
      tremRate("rate", p.apvts.getParameter(IzIds::tremRate)->getAllValueStrings()),
      drag(p),
      leds(p.outLevel) {
    auto& s = proc.apvts;

    // header
    triggerSeg.setTooltip("What marks a hit: the audio crossing the threshold, or MIDI notes (route a MIDI clip to IMPLOZION)");
    liveListen.attach(s, IzIds::liveListen);
    liveListen.setTooltip("Off (default): drop a sample to build its riser; play it from MIDI so it lands on the note, or drag it into Live as audio.\n"
                          "On: IMPLOZION listens to the track ahead (it adds latency, which Live compensates) and puts a riser before every hit");

    // visual stage
    view.setComponentID("display");
    view.onEmptyClick = [this] { browse(); };

    // SPACE
    spaceBox.attach(s, IzIds::space);
    spaceBox.box.setTooltip("The reverb: hall, plate, cathedral, room, dark, shimmer (an octave up) or air (bright and open)");
    decay.attach(s, IzIds::decay);
    decay.slider.setTooltip("How long the reverb is. Longer tails make a smoother, slower swell");
    tone.attach(s, IzIds::tone);
    tone.slider.setTooltip("Dark: the highs fade first, like a big room. Bright: an airy, glassy swell");
    width.attach(s, IzIds::width);
    width.slider.setTooltip("Stereo width of the riser");
    lowCut.attach(s, IzIds::lowCut);
    lowCut.slider.setTooltip("Keeps the lows out of the riser so it doesn't muddy the drop");

    // RISER
    lengthBox.attach(s, IzIds::length);
    lengthBox.box.setTooltip("Riser length, in time with the song (or free, in seconds)");
    freeTime.attach(s, IzIds::freeTime);
    freeTime.slider.setTooltip("Riser length in seconds (with length set to free)");
    tension.attach(s, IzIds::tension);
    tension.slider.setTooltip("Holds the swell back so it shoots up at the end");
    sweep.attach(s, IzIds::sweep);
    sweep.slider.setTooltip("A low pass that opens across the riser, from muffled to wide open on the hit");
    gap.attach(s, IzIds::gap);
    gap.slider.setTooltip("Ends the riser this long before the hit, for a breath of silence");

    // FX & TREMOLO
    fxBox.attach(s, IzIds::fx);
    fxBox.box.setTooltip("An effect on the riser: chorus, flanger, telephone, lo-fi, underwater, pitch rise (glides up an octave into the hit) or ping-pong (bounces left and right on 1/8 notes)");
    tremShape.setTooltip("Smooth: a sine. Gate: on and off (a stutter). Ramp: swells into each pulse");
    fxAmount.attach(s, IzIds::fxAmount);
    fxAmount.slider.setTooltip("How much of the effect");
    tremDepth.attach(s, IzIds::tremDepth);
    tremDepth.slider.setTooltip("How deep the tremolo cuts (0 is off). It's locked so a pulse lands on the hit");
    tremAccel.attach(s, IzIds::tremAccel);
    tremAccel.slider.setTooltip("Starts slower (down to a quarter of the rate) and speeds up into the hit, like a snare roll");
    rateLabel.setText("RATE", dontSendNotification);
    rateLabel.setFont(Cua::css(9.5f, 500, 0.08f));
    rateLabel.setColour(Label::textColourId, Cua::faint);
    rateLabel.setJustificationType(Justification::centred);
    rateLabel.setBorderSize({});
    rateLabel.setInterceptsMouseClicks(false, false);
    tremRate.attach(s, IzIds::tremRate);
    tremRate.box.setTooltip("Tremolo rate at the hit, in time with the song (T = triplet)");

    // SAMPLE
    withHit.setTooltip("Exports include the sample after the riser (otherwise just the riser, ending where the hit starts)");
    withHit.setToggleState((bool) s.state.getProperty("exportHit", false), dontSendNotification);
    withHit.onClick = [this] { proc.apvts.state.setProperty("exportHit", withHit.getToggleState(), nullptr); };
    load.setTooltip("Load a sample (or drop one anywhere on IMPLOZION)");
    load.onClick = [this] { browse(); };
    save.setTooltip("Save the riser as a WAV in Music / Chained Up Audio / IMPLOZION");
    save.onClick = [this] {
        const auto f = proc.exportRiser(withHit.getToggleState());
        note = f.existsAsFile() ? "SAVED " + f.getFileName().toUpperCase() : String("SAVE FAILED");
        noteAt = Time::getMillisecondCounterHiRes();
        timerCallback();
    };
    drag.setTooltip("Drag into a DAW track: a WAV of the riser (the end of the riser is where the hit goes)");
    drag.withHit = [this] { return withHit.getToggleState(); };

    // footer
    bypass.attach(s, IzIds::bypass);
    bypass.setTooltip("Bypass (the delay stays, so timing doesn't jump)");
    hits.attach(s, IzIds::hit);
    hits.setTooltip("Let the track itself through. Off: only the risers come out (to bounce them to their own track)");
    level.attach(s, IzIds::level);
    level.slider.setTooltip("Riser level. 0 dB puts the riser's peak a little under the hit, whatever the space or length");
    output.attach(s, IzIds::output);
    output.slider.setTooltip("Output gain");

    for (Component* c : std::initializer_list<Component*> {
             &presets, &triggerSeg, &liveListen, &finishPicker, &view,
             &spaceBox, &decay, &tone, &width, &lowCut,
             &lengthBox, &freeTime, &tension, &sweep, &gap,
             &fxBox, &tremShape, &fxAmount, &tremDepth, &tremAccel, &rateLabel, &tremRate,
             &withHit, &load, &save, &drag,
             &bypass, &hits, &level, &output, &leds })
        addAndMakeVisible(c);

    setLookAndFeel(&lnf); // after the children exist, so they all pick it up
    proc.sampleChanged.addChangeListener(this);
    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(10);
}

ImplozionPanel::~ImplozionPanel() {
    stopTimer();
    proc.sampleChanged.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void ImplozionPanel::browse() {
    chooser = std::make_unique<FileChooser>("Load a sample", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg;*.caf");
    chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& fc) {
        const auto f = fc.getResult();
        if (f.existsAsFile()) proc.loadSample(f);
    });
}

bool ImplozionPanel::isInterestedInFileDrag(const StringArray& files) {
    for (const auto& f : files)
        for (const auto& ext : kAudioExts)
            if (f.endsWithIgnoreCase(ext)) return true;
    return false;
}

void ImplozionPanel::filesDropped(const StringArray& files, int, int) {
    view.setDragHover(false);
    for (const auto& f : files)
        for (const auto& ext : kAudioExts)
            if (f.endsWithIgnoreCase(ext)) { proc.loadSample(File(f)); return; }
}

void ImplozionPanel::timerCallback() {
    const bool sampleMode = proc.sampleMode();
    triggerSeg.setAlpha(sampleMode ? 0.55f : 1.0f);

    const bool ready = proc.hasSample() && !proc.sampleBusy();
    for (Component* c : std::initializer_list<Component*> { &save, &drag, &withHit }) c->setEnabled(ready);
    freeTime.setEnabled(roundToInt(proc.apvts.getRawParameterValue(IzIds::length)->load()) == 6);

    // header status telemetry (only repaint telemetryArea when text or live state changes)
    String nextText;
    bool nextLive = false;
    const bool freshNote = note.isNotEmpty() && Time::getMillisecondCounterHiRes() - noteAt < 4000.0;
    if (freshNote) {
        nextText = note;
        nextLive = true;
    } else if (!sampleMode) {
        const int n = proc.ui().risers.load();
        nextText = n > 0 ? String(n) + " LOCKED" : String("LISTENING");
        nextLive = n > 0;
    } else if (proc.lastError().isNotEmpty()) {
        nextText = proc.lastError().toUpperCase();
        nextLive = false;
    } else if (proc.sampleBusy()) {
        nextText = "RENDERING";
        nextLive = false;
    } else if (proc.hasSample()) {
        nextText = proc.sampleName().toUpperCase();
        nextLive = true;
    } else {
        nextText = "SAMPLE MODE";
        nextLive = false;
    }
    if (nextText != telemetryText || nextLive != telemetryLive) {
        telemetryText = nextText;
        telemetryLive = nextLive;
        repaint(telemetryArea);
    }

    // group parameter moves into one undo step once they settle
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 4) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

void ImplozionPanel::paint(Graphics& g) {
    chrome.paint(g, getLocalBounds(), [this](Graphics& g) {
        Cua::studio::paintChassis(g, getLocalBounds(), kDeckY);
        Cua::studio::paintBrand(g, "IMPLOZION");
        Cua::paintDisplayWell(g, aperture.toFloat());

        Cua::studio::paintModuleTitle(g, "Space", 16.0f, 501.0f);
        Cua::studio::paintModuleTitle(g, "Riser", 326.0f, 501.0f);
        Cua::studio::paintModuleTitle(g, "FX & Tremolo", 636.0f, 501.0f);
        Cua::studio::paintModuleTitle(g, "Sample", 974.0f, 501.0f);

        Cua::studio::paintSeam(g, Rectangle<float>(308.0f, 505.0f, 2.0f, 175.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(618.0f, 505.0f, 2.0f, 175.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(956.0f, 505.0f, 2.0f, 175.0f));

        Cua::studio::paintFooterBrand(g, getLocalBounds());
    });

    if (telemetryText.isNotEmpty())
        Cua::studio::paintTelemetry(g, telemetryText, telemetryArea.toFloat(), Justification::centredRight, telemetryLive);
}

void ImplozionPanel::resized() {
    // header (48 px)
    presets.setBounds(286, 10, presets.preferredWidth(), 28);
    telemetryArea = { 604, 10, 200, 28 };
    triggerSeg.setBounds(812, 10, 115, 28);
    liveListen.setBounds(935, 10, 92, 28);
    finishPicker.setBounds(cua::FinishPicker::headerBounds(getWidth()));

    // visual stage (48..488)
    aperture = { 16, 60, 1128, 416 };
    view.setBounds(aperture.reduced(1));

    // control deck — SPACE (16..292)
    spaceBox.setBounds(204, 501, 88, 24);
    decay.setBounds(16, 572, 65, 78);
    tone.setBounds(86, 572, 65, 78);
    width.setBounds(157, 572, 65, 78);
    lowCut.setBounds(227, 572, 65, 78);

    // control deck — RISER (326..602)
    lengthBox.setBounds(518, 501, 84, 24);
    freeTime.setBounds(326, 572, 65, 78);
    tension.setBounds(396, 572, 65, 78);
    sweep.setBounds(467, 572, 65, 78);
    gap.setBounds(537, 572, 65, 78);

    // control deck — FX & TREMOLO (636..946, cleanly inside seam at 956)
    fxBox.setBounds(726, 501, 76, 24);
    tremShape.setBounds(806, 501, 140, 24);
    fxAmount.setBounds(636, 572, 72, 78);
    tremDepth.setBounds(714, 572, 72, 78);
    tremAccel.setBounds(792, 572, 72, 78);
    rateLabel.setBounds(870, 590, 70, 12);
    tremRate.setBounds(873, 607, 64, 24);

    // control deck — SAMPLE (974..1144)
    withHit.setBounds(1069, 501, 75, 24);
    load.setBounds(974, 576, 82, 24);
    save.setBounds(1062, 576, 82, 24);
    drag.setBounds(974, 608, 170, 36);

    // footer (700..740)
    cua::ui::layoutFooter(*this, { &bypass, &hits }, { &level, &output }, &leds);
}

// ------------------------------------------------------------------------------------ editor (scaling shell)

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960; // the height follows the design proportions
} // namespace

ImplozionEditor::ImplozionEditor(ImplozionAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = ImplozionPanel::kWidth, h = ImplozionPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) { w = savedW; h = cua::heightFor(savedW, ImplozionPanel::kWidth, ImplozionPanel::kHeight); }
    cua::lockAspect(*this, ImplozionPanel::kWidth, ImplozionPanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void ImplozionEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) ImplozionPanel::kWidth, (float) getHeight() / (float) ImplozionPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
