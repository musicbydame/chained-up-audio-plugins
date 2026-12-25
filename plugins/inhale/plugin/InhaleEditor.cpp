#include "InhaleEditor.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpWaveform.h"
#include "ChainedUpWindow.h"
#include "CuaV6Data.h"

using namespace juce;
namespace v6 = cua::v6;

namespace {
const String kDot = String::fromUTF8("  \xc2\xb7  ");
const StringArray kAudioExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf" };
const Colour kHit { 0xff9aa3b2 };
const Colour kWarning { 0xfff2c14e };
} // namespace

void InhaleChoice::attach(v6::APVTS& state, const char* id, UndoManager* undo) {
    binding.bind(state, id, [this] { repaint(); }, undo);
    setMouseCursor(MouseCursor::PointingHandCursor);
    setBufferedToImage(true);
}

void InhaleChoice::paint(Graphics& g) {
    auto bounds = getLocalBounds().toFloat();
    v6::segFrame(g, bounds);
    const auto ink = v6::col::ink2.interpolatedWith(v6::col::ink1, hover.amount());
    bounds = bounds.reduced(10.0f, 0.0f);
    auto arrow = bounds.removeFromRight(8.0f).withSizeKeepingCentre(8.0f, 4.0f);
    Path chevron;
    chevron.startNewSubPath(arrow.getTopLeft());
    chevron.lineTo(arrow.getCentreX(), arrow.getBottom());
    chevron.lineTo(arrow.getTopRight());
    g.setColour(ink);
    g.strokePath(chevron, PathStrokeType(1.2f));
    v6::text(g, binding.param->getCurrentValueAsText(), bounds.withTrimmedRight(4.0f),
             v6::sans(11.5f, 500), ink, Justification::centredLeft);
}

void InhaleChoice::mouseUp(const MouseEvent& e) {
    if (!getLocalBounds().contains(e.getPosition())) return;
    const auto items = binding.param->getAllValueStrings();
    PopupMenu menu;
    for (int i = 0; i < items.size(); ++i)
        menu.addItem(i + 1, items[i], true, i == roundToInt(binding.value()));
    v6::animateMenuItems(menu);
    menu.showMenuAsync(PopupMenu::Options().withTargetComponent(this), [safe = SafePointer<InhaleChoice>(this)](int result) {
        if (safe != nullptr && result > 0) safe->binding.setValue((float) (result - 1));
    });
}

// ------------------------------------------------------------------------------------ drag handle (.drag-pad)

void DragHandle::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool on = isEnabled();

    // recessed dark pad
    g.setColour(on && dragging ? v6::col::cryoA(0.15f) : v6::col::well);
    g.fillRoundedRectangle(r, 4.0f);

    // dashed border
    Path border, dashed;
    border.addRoundedRectangle(r, 4.0f);
    const float dash[] = { 4.0f, 3.0f };
    PathStrokeType(1.0f).createDashedStroke(dashed, border, dash, 2);
    g.setColour(!on ? v6::col::line : (dragging ? v6::col::cryo : hovered ? v6::col::cryoA(0.75f) : v6::col::lineHi));
    g.fillPath(dashed);

    // centered 6-dot grip + label
    const auto f = v6::sans(11, 500, 0.06f);
    const String text = "DRAG RISER TO DAW";
    const float tw = v6::textWidth(f, text);
    const float iconW = 8.0f, gap = 8.0f;
    const float totalW = iconW + gap + tw;
    const float x0 = r.getCentreX() - totalW * 0.5f;
    const auto col = !on ? v6::col::ink3 : (dragging || hovered ? v6::col::ink1 : v6::col::ink2);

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

void PlayButton::paintButton(Graphics& g, bool highlighted, bool down) {
    const auto r = getLocalBounds().toFloat();
    const auto fill = v6::col::cryo.interpolatedWith(v6::col::cryoHi, down ? 0.7f : highlighted ? 0.4f : 0.0f);
    g.setColour(fill.withMultipliedAlpha(isEnabled() ? 1.0f : 0.4f));
    g.fillRoundedRectangle(r, 5.0f);

    const auto f = v6::sans(12, 600, 0.06f);
    const String text = getToggleState() ? "STOP" : "PLAY SWELL";
    const float tw = v6::textWidth(f, text), x = r.getCentreX() - (18.0f + tw) * 0.5f, y = r.getCentreY();
    g.setColour(v6::col::page);
    if (getToggleState()) {
        g.fillRect(x, y - 5.0f, 10.0f, 10.0f);
    } else {
        Path triangle;
        triangle.addTriangle(x, y - 6.0f, x, y + 6.0f, x + 10.0f, y);
        g.fillPath(triangle);
    }
    v6::text(g, text, { x + 18.0f, r.getY(), tw + 4.0f, r.getHeight() }, f, v6::col::page, Justification::centredLeft);
}

// ------------------------------------------------------------------------------------ riser view

RiserView::RiserView(InhaleAudioProcessor& p) : proc(p) { setOpaque(true); }

Rectangle<float> RiserView::content() const { return getLocalBounds().toFloat().reduced(16.0f, 10.0f).withTrimmedTop(24.0f); }
Rectangle<float> RiserView::plot() const { const auto c = content(); return c.withHeight(c.getHeight() * 0.46f - 10.0f); }
Rectangle<float> RiserView::spectrumLane() const { const auto c = content(); return c.withTrimmedTop(c.getHeight() * 0.46f + 12.0f); }

void RiserView::mouseDown(const MouseEvent&) {
    if (!proc.sampleMode()) return;
    if (!proc.hasSample()) {
        if (onEmptyClick) onEmptyClick();
    } else if (!proc.sampleBusy()) {
        proc.togglePreview();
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

    // repaint when display-annotated parameters change (mode, length, space, fx, low cut, decay)
    uint64_t h = (uint64_t) (sm ? 1 : 0);
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::length)->load());
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::space)->load());
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::fx)->load());
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::lowCut)->load());
    h = h * 31u + (uint64_t) roundToInt(proc.apvts.getRawParameterValue(IzIds::decay)->load() * 100.0f);
    h = h * 31u + (uint64_t) roundToInt(proc.bpmNow() * 10.0);
    if (h != lastParamHash) { lastParamHash = h; changed = true; }

    const float pr = ui.progress.load(), hp = ui.hitProgress.load();
    vblank.setFps(pr >= 0 || hp >= 0 ? 60.0 : 30.0);
    if (changed) {
        backdropDirty = true;
        repaint();
    } else if (!empty) {
        const auto oldHead = playheadArea(lastProgress, lastHitProgress);
        const auto nextHead = playheadArea(pr, hp);
        if (oldHead != nextHead) {
            repaint(oldHead);
            repaint(nextHead);
        }
    }
    lastProgress = pr;
    lastHitProgress = hp;
}

Rectangle<int> RiserView::playheadArea(float progress, float hitProgress) const {
    const auto a = plot();
    float x = -1.0f;
    if (progress >= 0.0f)
        x = a.getX() + progress * (hitX - a.getX());
    else if (hitProgress >= 0.0f && hitProgress * fullHitSecs <= shownHitSecs)
        x = hitX + hitProgress * (float) (fullHitSecs / jmax(1e-9, shownHitSecs)) * hitWidth;
    return x < 0.0f ? Rectangle<int>() : Rectangle<int>(roundToInt(x) - 3, roundToInt(a.getY()) - 4, 7, roundToInt(a.getHeight()) + 5);
}

void RiserView::paint(Graphics& g) {
    const auto scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto w = jmax(1, roundToInt((float) getWidth() * scale));
    const auto h = jmax(1, roundToInt((float) getHeight() * scale));
    if (backdropDirty || backdrop.getWidth() != w || backdrop.getHeight() != h || !approximatelyEqual(backdropScale, scale)) {
        backdrop = Image(Image::RGB, w, h, false);
        Graphics cached(backdrop);
        cached.addTransform(AffineTransform::scale(scale));
        paintBackdrop(cached);
        backdropScale = scale;
        backdropDirty = false;
    }
    g.drawImageTransformed(backdrop, AffineTransform::scale(1.0f / backdropScale));

    if (!empty) {
        const auto head = playheadArea(lastProgress, lastHitProgress);
        if (!head.isEmpty())
            v6::playhead(g, head.toFloat().getCentreX(), (float) head.getY(), (float) head.getBottom());
    }

    if (hover || (empty && proc.sampleMode())) {
        const auto zone = content().reduced(4.0f);
        g.setColour(hover ? v6::col::cryoA(0.08f) : v6::col::black(0.22f));
        g.fillRoundedRectangle(zone, 6.0f);
        Path border, dashed;
        border.addRoundedRectangle(zone.reduced(0.5f), 6.0f);
        const float dash[] = { 6.0f, 5.0f };
        PathStrokeType(1.2f).createDashedStroke(dashed, border, dash, 2);
        g.setColour(hover ? v6::col::cryo : v6::col::lineHi);
        g.fillPath(dashed);
        v6::text(g, "DROP SAMPLE OR CLICK TO LOAD", zone.withTrimmedBottom(28.0f), v6::sans(11, 600, 0.08f), v6::col::ink1);
        if (const auto error = proc.lastError(); error.isNotEmpty())
            v6::text(g, error, zone.withTrimmedTop(28.0f), v6::sans(11), kWarning);
    }
}

void RiserView::paintBackdrop(Graphics& g) {
    const auto a = plot();
    const bool sampleMode = proc.sampleMode();
    g.fillAll(v6::col::well);
    g.setColour(v6::col::line);
    g.fillRect(0, getHeight() - 1, getWidth(), 1);
    v6::legend(g, 18, 13, { { v6::col::cryo, v6::LegendIcon::riser, "RISER" }, { kHit, v6::LegendIcon::hit, "HIT" } });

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
    empty = rLo->empty() || (sampleMode && !proc.hasSample());
    if (empty) return;
    const auto& specDb = sampleMode ? proc.sampleView().specDb : shownLive.specDb;
    const auto& specCells = sampleMode ? proc.sampleView().spectro : shownLive.spectro;

    // time axis: the riser, then (some of) the hit
    const double hitShow = jmin(hitSec, jmax(0.25, riserSec * 0.6));
    const double total = riserSec + hitShow;
    const float xHit = a.getX() + (float) (riserSec / total) * a.getWidth();
    const float pxPerSec = (float) (a.getWidth() / total);
    hitX = xHit;
    hitWidth = (float) hitShow * pxPerSec;
    shownHitSecs = hitShow;
    fullHitSecs = hitSec;

    // beat grid back from the hit (16ths faint, beats stronger)
    const int lenIdx = roundToInt(proc.apvts.getRawParameterValue(IzIds::length)->load());
    if (lenIdx < 6) {
        const double beat = 60.0 / jmax(20.0, proc.bpmNow());
        for (int k = 1; xHit - (float) (k * beat / 4.0) * pxPerSec >= a.getX() - 0.5f && k < 400; ++k) {
            const float x = xHit - (float) (k * beat / 4.0) * pxPerSec;
            v6::timeGridLine(g, x, a.getY(), a.getBottom(), k % 4 == 0);
        }
    }
    const float mid = a.getCentreY(), half = a.getHeight() * 0.46f;
    v6::stageLine(g, a, mid, true);

    float peak = 1e-6f;
    for (size_t i = 0; i < rLo->size(); ++i) peak = jmax(peak, -(*rLo)[i], (*rHi)[i]);
    const size_t hitCols = (size_t) jmin((double) hLo->size(), std::ceil((double) hLo->size() * hitShow / jmax(1e-9, hitSec)));
    for (size_t i = 0; i < hitCols; ++i) peak = jmax(peak, -(*hLo)[i], (*hHi)[i]);
    const float scale = half / peak;

    v6::WaveTrace trace;
    auto columns = [&](const std::vector<float>& lo, const std::vector<float>& hi, size_t count,
                       float x0, float w, v6::WaveRole role) {
        if (count == 0) return;
        trace.clear();
        const float cw = w / (float) count;
        for (size_t k = 0; k < count; ++k)
            trace.add(x0 + cw * ((float) k + 0.5f), mid - hi[k] * scale, mid - lo[k] * scale);
        trace.paint(g, a, role);
    };
    columns(*rLo, *rHi, rLo->size(), a.getX(), xHit - a.getX(), v6::WaveRole::active);
    columns(*hLo, *hHi, hitCols, xHit, hitWidth, v6::WaveRole::output);

    // the implosion point
    g.setColour(v6::col::ink1.withAlpha(0.9f));
    g.fillRect(xHit - 0.75f, a.getY() - 4.0f, 1.5f, a.getHeight() + 4.0f);
    g.setColour(kHit);
    g.setFont(v6::sans(11, 500, 0.06f));
    const bool labelLeft = xHit > a.getRight() - 80.0f;
    g.drawText("HIT", Rectangle<float>(labelLeft ? xHit - 46.0f : xHit + 6.0f, a.getY() + 2.0f, 40.0f, 14.0f),
               labelLeft ? Justification::centredRight : Justification::centredLeft, false);

    // waveform caption row
    g.setFont(v6::mono(10.5f, 500));
    g.setColour(v6::col::ink3);
    const auto len = proc.apvts.getParameter(IzIds::length)->getCurrentValueAsText();
    g.drawText((lenIdx < 6 ? len + kDot : String()) + String(riserSec, 2) + " s riser",
               Rectangle<float>(a.getX(), a.getBottom() + 4.0f, 260.0f, 14.0f), Justification::centredLeft, false);
    const auto spaceName = proc.apvts.getParameter(IzIds::space)->getCurrentValueAsText();
    g.drawText(spaceName + kDot + "decay " + proc.apvts.getParameter(IzIds::decay)->getCurrentValueAsText(),
               Rectangle<float>(a.getRight() - 260.0f, a.getBottom() + 4.0f, 260.0f, 14.0f), Justification::centredRight, false);

    paintSpectrum(g, specDb, specCells);
}

void RiserView::paintSpectrum(Graphics& g, const std::vector<float>& db, const std::vector<uint8_t>& cells) {
    using inhale::kSpecCols;
    using inhale::kSpecPoints;
    const auto lane = spectrumLane();
    const auto p = v6::stagePlot(lane.getY() + 16.0f, lane.getHeight() - 36.0f);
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
    g.setFont(v6::sans(11, 500, 0.06f));
    g.setColour(v6::col::ink3);
    g.drawText(String("RISER SPECTRUM" + kDot + spaceName + (fxOn ? " + " + fxName : String())).toUpperCase(),
               lane.withHeight(14.0f), Justification::centredLeft, false);

    Image spectrogram(Image::ARGB, kSpecPoints, kSpecCols, true);
    if ((int) cells.size() == kSpecCols * kSpecPoints) {
        const auto& lut = cua::spec::heatLut();
        Image::BitmapData pixels(spectrogram, Image::BitmapData::writeOnly);
        for (int r = 0; r < kSpecCols; ++r) {
            auto* line = reinterpret_cast<PixelARGB*>(pixels.getLinePointer(r));
            for (int i = 0; i < kSpecPoints; ++i) line[i] = lut[cells[(size_t) r * kSpecPoints + (size_t) i]];
        }
    }

    v6::stageFreqGrid(g, p, xOf);
    for (float v = top - 24.0f; v > bottom; v -= 24.0f) {
        v6::stageLine(g, p, yOf(v), false);
        v6::stageScale(g, String(roundToInt(v)), p.getRight() + 6, yOf(v), Justification::centredLeft, true);
    }
    g.saveState();
    g.reduceClipRegion(p.toNearestInt());
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.setOpacity(cua::spec::heatOpacity);
    g.drawImage(spectrogram, p);
    g.setOpacity(1.0f);

    // low cut marker
    const float lc = proc.apvts.getRawParameterValue(IzIds::lowCut)->load();
    if (lc > 21.0f) {
        const float x = xOf(lc);
        g.setColour(v6::col::ink1.withAlpha(0.03f));
        g.fillRect(Rectangle<float>(p.getX(), p.getY(), x - p.getX(), p.getHeight()));
        Path l, d;
        l.startNewSubPath(x, p.getY());
        l.lineTo(x, p.getBottom());
        const float dashes[] = { 4.0f, 3.0f };
        PathStrokeType(1.1f).createDashedStroke(d, l, dashes, 2);
        g.setColour(v6::col::ink2);
        g.fillPath(d);
        g.setFont(v6::mono(10.5f));
        g.drawText("LC " + String(roundToInt(lc)) + " Hz", Rectangle<float>(x + 5, p.getBottom() - 16, 80, 12), Justification::centredLeft, false);
    }

    // Velvet's look: calm contour and body, lit where the riser carries its energy
    float xs[kSpecPoints], ys[kSpecPoints], sm[kSpecPoints], gain[kSpecPoints] {}, act[kSpecPoints];
    cua::spec::smoothDisplay(sm, db.data(), kSpecPoints); // Velvet's ERB smoothing
    float peak = -200.0f;
    for (int i = 0; i < kSpecPoints; ++i) peak = jmax(peak, sm[i]);
    for (int i = 0; i < kSpecPoints; ++i) {
        xs[i] = xPt(i);
        ys[i] = yOf(sm[i]);
        const float t = jlimit(0.0f, 1.0f, (sm[i] - (peak - 30.0f)) / 24.0f); // the top 30 dB lights up
        act[i] = t * t * (3 - 2 * t);
    }
    v6::litSpectrum(g, p, pocket, xs, ys, ys, gain, act, kSpecPoints, p.getX(), p.getRight());
    g.restoreState();
}

// ------------------------------------------------------------------------------------ panel

InhalePanel::InhalePanel(InhaleAudioProcessor& p)
    : proc(p),
      header(CuaV6Data::inhale_svg, CuaV6Data::inhale_svgSize,
             p.presetManager(), p.apvts, p.undo),
      view(p), drag(p), leds(p.outLevel) {
    auto& s = proc.apvts;
    const auto attach = [&](auto& control, const char* id) {
        control.attach(s, id, proc.presetManager().excludes(id) ? nullptr : &proc.undo);
    };

    attach(triggerSeg, IzIds::trigger);
    triggerSeg.setTooltip("What marks a hit: the audio crossing the threshold, or MIDI notes (route a MIDI clip to Inhale)");
    attach(liveListen, IzIds::liveListen);
    liveListen.setTooltip("Off (default): drop a sample to build its riser; a MIDI note plays it (the hit lands at the riser's end), or drag it into Live as audio. No latency.\n"
                          "On: Inhale listens to the track ahead (it adds latency, which Live compensates) and puts a riser before every hit");

    triggerSeg.setSize(roundToInt(triggerSeg.naturalWidth()), 28);
    liveListen.setSize(roundToInt(liveListen.naturalWidth()), 28);
    telemetry.setSize(117, 28);
    telemetry.setColour(Label::textColourId, v6::col::ink2);
    telemetry.setFont(v6::mono(10.5f, 500));
    telemetry.setJustificationType(Justification::centredRight);
    telemetry.setBorderSize({});
    telemetry.setInterceptsMouseClicks(false, false);
    header.right = { &telemetry, &triggerSeg, &liveListen };

    // visual stage
    view.setComponentID("display");
    view.onEmptyClick = [this] { browse(); };
    play.setTooltip("Hear the swell and its hit (space bar, or click the waveform)");
    play.setMouseCursor(MouseCursor::PointingHandCursor);
    play.setWantsKeyboardFocus(false); // SpaceKey handles the space bar
    play.setMouseClickGrabsKeyboardFocus(false);
    play.onClick = [this] { proc.togglePreview(); };

    // SPACE
    attach(spaceBox, IzIds::space);
    spaceBox.setTooltip("The reverb: hall, plate, cathedral, room, dark, shimmer (an octave up) or air (bright and open)");
    attach(decay, IzIds::decay);
    decay.setTooltip("How long the reverb is. Longer tails make a smoother, slower swell");
    attach(tone, IzIds::tone);
    tone.setTooltip("Dark: the highs fade first, like a big room. Bright: an airy, glassy swell");
    attach(width, IzIds::width);
    width.setTooltip("Stereo width of the riser");
    attach(lowCut, IzIds::lowCut);
    lowCut.setTooltip("Keeps the lows out of the riser so it doesn't muddy the drop");

    // RISER
    attach(lengthBox, IzIds::length);
    lengthBox.setTooltip("Riser length, in time with the song (or free, in seconds)");
    attach(freeTime, IzIds::freeTime);
    freeTime.setTooltip("Riser length in seconds (with length set to free)");
    attach(tension, IzIds::tension);
    tension.setTooltip("Holds the swell back so it shoots up at the end");
    attach(sweep, IzIds::sweep);
    sweep.setTooltip("A low pass that opens across the riser, from muffled to wide open on the hit");
    attach(gap, IzIds::gap);
    gap.setTooltip("Ends the riser this long before the hit, for a breath of silence");

    // FX & TREMOLO
    attach(fxBox, IzIds::fx);
    fxBox.setTooltip("An effect on the riser: chorus, flanger, telephone, lo-fi, underwater, pitch rise (glides up an octave into the hit) or ping-pong (bounces left and right on 1/8 notes)");
    attach(tremShape, IzIds::tremShape);
    tremShape.setFixedWidth(172);
    tremShape.setTooltip("Smooth: a sine. Gate: on and off (a stutter). Ramp: swells into each pulse");
    attach(fxAmount, IzIds::fxAmount);
    fxAmount.setTooltip("How much of the effect");
    attach(tremDepth, IzIds::tremDepth);
    tremDepth.setTooltip("How deep the tremolo cuts (0 is off). It's locked so a pulse lands on the hit");
    attach(tremAccel, IzIds::tremAccel);
    tremAccel.setTooltip("Starts slower (down to a quarter of the rate) and speeds up into the hit, like a snare roll");
    attach(tremRate, IzIds::tremRate);
    tremRate.setTooltip("Tremolo rate at the hit, in time with the song (T = triplet)");

    // SAMPLE
    withHit.setTooltip("Exports include the sample after the riser (otherwise just the riser, ending where the hit starts)");
    withHit.isOn = [this] { return (bool) proc.apvts.state.getProperty("exportHit", false); };
    withHit.onClick = [this] { proc.apvts.state.setProperty("exportHit", !withHit.isOn(), nullptr); };
    load.setTooltip("Load a sample (or drop one anywhere on Inhale)");
    load.onClick = [this] { browse(); };
    save.setTooltip("Save the riser as a WAV in Music / Chained Up Audio / Inhale");
    save.onClick = [this] {
        const auto f = proc.exportRiser(withHit.isOn());
        note = f.existsAsFile() ? "SAVED " + f.getFileName().toUpperCase() : String("SAVE FAILED");
        noteAt = Time::getMillisecondCounterHiRes();
        timerCallback();
    };
    drag.setTooltip("Drag into a DAW track: a WAV of the riser (the end of the riser is where the hit goes)");
    drag.withHit = [this] { return withHit.isOn(); };

    // footer
    attach(bypass, IzIds::bypass);
    bypass.setTooltip("Bypass (the delay stays, so timing doesn't jump)");
    attach(hits, IzIds::hit);
    hits.setTooltip("Let the track itself through. Off: only the risers come out (to bounce them to their own track)");
    attach(level, IzIds::level);
    level.setTooltip("Riser level. 0 dB puts the riser's peak a little under the hit, whatever the space or length");
    attach(output, IzIds::output);
    output.setTooltip("Output gain");

    for (auto* button : { &bypass, &hits }) button->setSize(roundToInt(button->naturalWidth()), 24);
    for (auto* bar : { &level, &output }) bar->setSize(roundToInt(bar->naturalWidth()), 15);
    leds.setSize(70, 9);
    footer.left = { &bypass, &hits };
    footer.right = { &level, &output, &leds };
    meterClock.setFps(30.0);

    for (Component* c : std::initializer_list<Component*> {
             &header, &view, &play, &spaceBox, &decay, &tone, &width, &lowCut,
             &lengthBox, &freeTime, &tension, &sweep, &gap,
             &fxBox, &tremShape, &fxAmount, &tremDepth, &tremAccel, &tremRate,
             &withHit, &load, &save, &drag, &footer })
        addAndMakeVisible(c);

    proc.sampleChanged.addChangeListener(this);
    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(10);
}

InhalePanel::~InhalePanel() {
    stopTimer();
    proc.sampleChanged.removeChangeListener(this);
}

void InhalePanel::browse() {
    chooser = std::make_unique<FileChooser>("Load a sample", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg;*.caf");
    chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& fc) {
        const auto f = fc.getResult();
        if (f.existsAsFile()) proc.loadSample(f);
    });
}

bool InhalePanel::isInterestedInFileDrag(const StringArray& files) {
    for (const auto& f : files)
        for (const auto& ext : kAudioExts)
            if (f.endsWithIgnoreCase(ext)) return true;
    return false;
}

void InhalePanel::filesDropped(const StringArray& files, int, int) {
    view.setDragHover(false);
    for (const auto& f : files)
        for (const auto& ext : kAudioExts)
            if (f.endsWithIgnoreCase(ext)) { proc.loadSample(File(f)); return; }
}

void InhalePanel::timerCallback() {
    const bool sampleMode = proc.sampleMode();
    triggerSeg.setAlpha(sampleMode ? 0.55f : 1.0f);

    const bool ready = proc.hasSample() && !proc.sampleBusy();
    for (Component* c : std::initializer_list<Component*> { &save, &drag, &withHit }) c->setEnabled(ready);
    play.setVisible(sampleMode && proc.hasSample());
    play.setEnabled(ready);
    play.setToggleState(proc.ui().samplePlaying.load(), dontSendNotification);
    const bool useFreeTime = roundToInt(proc.apvts.getRawParameterValue(IzIds::length)->load()) == 6;
    freeTime.setEnabled(useFreeTime);
    freeTime.setAlpha(useFreeTime ? 1.0f : 0.4f);

    // The label repaints only when its status changes.
    String nextText;
    bool nextLive = false;
    const bool freshNote = note.isNotEmpty() && Time::getMillisecondCounterHiRes() - noteAt < 4000.0;
    if (freshNote) {
        nextText = note;
        nextLive = true;
    } else if (!sampleMode) {
        const int n = proc.ui().risers.load(), dropped = proc.ui().dropped.load();
        nextText = n > 0 ? String(n) + " LOCKED" : String("LISTENING");
        if (dropped > 0) nextText << " / " << dropped << " DROPPED"; // renderer overloaded: hits too dense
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
    telemetry.setText(nextText, dontSendNotification);
    if (nextLive != telemetryLive) {
        telemetryLive = nextLive;
        telemetry.setColour(Label::textColourId, telemetryLive ? v6::col::cryoHi : v6::col::ink2);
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

void InhalePanel::paint(Graphics& g) {
    v6::chassis(g, getLocalBounds().toFloat());
    v6::deckBg(g, { 302, 600, 931 });
    const auto title = [&](const char* text, float x, float y, float w) {
        v6::text(g, text, { x, y, w, 16 }, v6::sans(11, 500, 0.08f), v6::col::ink2, Justification::centredLeft);
    };
    title("SPACE", 21, 522, 78);
    title("RISER LENGTH", 322, 522, 110);
    title("FX", 620, 522, 26);
    title("RATE", 844, 592, 66);
    title("SAMPLE EXPORT", 951, 522, 188);
}

void InhalePanel::paintOverChildren(Graphics& g) {
    v6::panelBorder(g, getLocalBounds().toFloat());
}

void InhalePanel::resized() {
    header.setBounds(1, 1, 1158, 56);
    view.setBounds(1, 57, 1158, 434);
    play.setBounds(1012, 61, 130, 28);
    footer.setBounds(1, 701, 1158, 39);

    spaceBox.setBounds(106, 515, 175, 30);
    decay.setBounds(21, 568, 64, 103);
    tone.setBounds(87, 568, 64, 103);
    width.setBounds(153, 568, 64, 103);
    lowCut.setBounds(219, 568, 64, 103);

    lengthBox.setBounds(441, 515, 144, 30);
    freeTime.setBounds(316, 568, 64, 103);
    tension.setBounds(382, 561, 76, 116);
    sweep.setBounds(459, 568, 64, 103);
    gap.setBounds(525, 568, 64, 103);

    fxBox.setBounds(649, 515, 90, 30);
    tremShape.setBounds(745, 515, 172, 30);
    fxAmount.setBounds(621, 568, 64, 103);
    tremDepth.setBounds(694, 568, 64, 103);
    tremAccel.setBounds(767, 568, 64, 103);
    tremRate.setBounds(844, 614, 67, 30);

    withHit.setBounds(951, 552, roundToInt(withHit.naturalWidth()), 26);
    load.setBounds(951, 587, 82, 26);
    save.setBounds(1041, 587, 98, 26);
    drag.setBounds(951, 622, 188, 43);
}

// ------------------------------------------------------------------------------------ editor (scaling shell)

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960; // the height follows the design proportions
} // namespace

InhaleEditor::InhaleEditor(InhaleAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = InhalePanel::kWidth, h = InhalePanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) { w = savedW; h = cua::heightFor(savedW, InhalePanel::kWidth, InhalePanel::kHeight); }
    cua::lockAspect(*this, InhalePanel::kWidth, InhalePanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void InhaleEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) InhalePanel::kWidth, (float) getHeight() / (float) InhalePanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, InhalePanel::kWidth, InhalePanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
