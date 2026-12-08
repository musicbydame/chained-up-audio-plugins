#include "ChronozEditor.h"
#include "ChainedUpWindow.h"

#include <algorithm>
#include <cmath>

using namespace juce;

namespace {
const String kDot = String::fromUTF8(" \xc2\xb7 ");
const String kArrow = String::fromUTF8(" \xe2\x86\x92 ");
const StringArray kAudioExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf" };
constexpr int kDeckY = 492;
} // namespace

// ------------------------------------------------------------------------------------ drag pad

void CzDragHandle::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool ready = isEnabled() && proc.hasVocal() && !proc.isBusy();

    g.setColour(dragging ? Cua::purpleLo.withAlpha(0.45f)
                         : (hovered && ready ? Cua::keyTop.withAlpha(0.65f) : Cua::well.withAlpha(0.85f)));
    g.fillRoundedRectangle(r, 4.0f);

    Path border;
    border.addRoundedRectangle(r, 4.0f);
    Path dashed;
    const float dashes[] = { 3.5f, 3.0f };
    PathStrokeType(1.0f).createDashedStroke(dashed, border, dashes, 2);
    g.setColour(dragging ? Cua::purpleHi
                         : (ready ? (hovered ? Cua::edge : Cua::seam) : Cua::seam.withAlpha(0.55f)));
    g.fillPath(dashed);

    const String text = proc.isBusy() ? "WARPING" : "DRAG WAV";
    const auto font = Cua::css(9.5f, 600, 0.08f);
    const float textW = GlyphArrangement::getStringWidth(font, text);
    const float iconW = 7.0f;
    const float gap = 8.0f;
    const float totalW = iconW + gap + textW;
    const float startX = r.getCentreX() - totalW * 0.5f;

    // 6-dot grip icon (2 cols x 3 rows)
    g.setColour(ready ? (dragging ? Cua::purpleHi : (hovered ? Cua::ink : Cua::dim)) : Cua::faint.withAlpha(0.5f));
    const float gy = r.getCentreY() - 5.0f;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse(startX + (float) col * 4.5f, gy + (float) row * 4.0f, 2.0f, 2.0f);

    g.setColour(ready ? (hovered || dragging ? Cua::ink : Cua::dim) : Cua::faint.withAlpha(0.5f));
    g.setFont(font);
    g.drawText(text, Rectangle<float>(startX + iconW + gap, r.getY(), textW + 4.0f, r.getHeight()),
               Justification::centredLeft, false);
}

void CzDragHandle::mouseDrag(const MouseEvent& e) {
    if (!isEnabled() || !proc.hasVocal() || proc.isBusy() || dragging || e.getDistanceFromDragStart() < 5) return;
    dragging = true;
    repaint();
    const auto f = proc.exportWarpedWav();
    if (f.existsAsFile()) {
        DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, this);
    }
    dragging = false;
    repaint();
}

// ------------------------------------------------------------------------------------ WarpView

WarpView::WarpView(ChronozAudioProcessor& p) : proc(p) {
    setComponentID("display");
}

Rectangle<float> WarpView::hudArea() const { return { 12.0f, 8.0f, (float) getWidth() - 24.0f, 24.0f }; }
Rectangle<float> WarpView::rulerArea() const { return { 18.0f, 38.0f, (float) getWidth() - 36.0f, 20.0f }; }
Rectangle<float> WarpView::overviewArea() const {
    return totalBeats() > 32.0 ? Rectangle<float>(18.0f, (float) getHeight() - 26.0f, (float) getWidth() - 36.0f, 16.0f)
                               : Rectangle<float>();
}
Rectangle<float> WarpView::waveArea() const {
    const float top = 60.0f;
    const float bot = totalBeats() > 32.0 ? (float) getHeight() - 34.0f : (float) getHeight() - 14.0f;
    return { 18.0f, top, (float) getWidth() - 36.0f, jmax(40.0f, bot - top) };
}

double WarpView::totalBeats() const {
    return proc.hasVocal() ? jmax(4.0, proc.displayData().totalBeats) : 16.0;
}

double WarpView::viewBeats() const {
    return jmin(32.0, totalBeats()); // show up to 8 bars at a time
}

double WarpView::viewStartBeat() const {
    const double tb = totalBeats();
    const double vb = viewBeats();
    if (tb <= vb) return 0.0;
    const int maxPage = jmax(0, (int) std::ceil(tb / 32.0) - 1);
    const int p = jlimit(0, maxPage, page);
    return jmin(tb - vb, (double) p * 32.0);
}

float WarpView::xForBeat(double beat) const {
    const auto w = waveArea();
    const double frac = (beat - viewStartBeat()) / jmax(1.0, viewBeats());
    return w.getX() + (float) frac * w.getWidth();
}

double WarpView::beatForX(float x) const {
    const auto w = waveArea();
    const double frac = (double) (x - w.getX()) / jmax(1.0f, w.getWidth());
    return viewStartBeat() + frac * viewBeats();
}

int WarpView::hitTestMarker(Point<float> pt) const {
    const auto& d = proc.displayData();
    const auto r = rulerArea().getUnion(waveArea());
    if (!r.contains(pt)) return -1;
    int best = -1;
    float bestDist = 9.0f;
    for (int i = 0; i < (int) d.markers.size(); ++i) {
        const float mx = xForBeat(d.markers[(size_t) i].targetBeat);
        const float dist = std::abs(pt.x - mx);
        const float lim = rulerArea().contains(pt) ? 10.0f : 6.0f;
        if (dist < lim && dist < bestDist) {
            bestDist = dist;
            best = i;
        }
    }
    return best;
}

void WarpView::tick() {
    const int ser = proc.displayData().serial;
    const bool busy = proc.isBusy();
    const double pb = proc.uiState().playing.load(std::memory_order_relaxed)
        ? proc.uiState().playheadBeat.load(std::memory_order_relaxed) : -1.0;
    if (ser != lastSerial || busy != lastBusy || std::abs(pb - lastPlayBeat) > 0.005) {
        lastSerial = ser;
        lastBusy = busy;
        lastPlayBeat = pb;
        if (pb >= 0.0 && totalBeats() > 32.0) {
            const int targetPage = (int) (pb / 32.0);
            if (targetPage != page) page = targetPage;
        }
        repaint();
    }
}

void WarpView::paint(Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    const auto hud = hudArea();
    const auto ruler = rulerArea();
    const auto wave = waveArea();
    const auto& d = proc.displayData();

    // ---- Beat & bar grid lines (drawn first, behind waveform and HUD) ----
    const double startB = viewStartBeat();
    const double visB = viewBeats();
    const double endB = startB + visB;
    const int firstBeat = (int) std::floor(startB);
    const int lastBeat = (int) std::ceil(endB);

    for (int b = firstBeat; b <= lastBeat; ++b) {
        const float x = xForBeat((double) b);
        if (x < wave.getX() - 1.0f || x > wave.getRight() + 1.0f) continue;
        const bool isBar = (b % 4) == 0;
        g.setColour(isBar ? Colours::white.withAlpha(0.11f) : Colours::white.withAlpha(0.035f));
        g.drawVerticalLine(roundToInt(x), ruler.getBottom(), wave.getBottom());

        if (isBar && x + 16.0f <= ruler.getRight()) {
            g.setColour(Cua::dim);
            g.setFont(Cua::css(9.5f, 500));
            g.drawText(String(b / 4 + 1), Rectangle<float>(x + 7.0f, ruler.getY(), 24.0f, ruler.getHeight()),
                       Justification::centredLeft, false);
        }
    }

    // Center zero line
    const float midY = wave.getCentreY();
    g.setColour(Colours::white.withAlpha(0.14f));
    g.drawHorizontalLine(roundToInt(midY), wave.getX(), wave.getRight());

    // ---- HUD pills (top-left info pill + top-right lock telemetry pill) ----
    {
        const auto infoFont = Cua::css(9.5f, 600, 0.07f);
        const auto statusFont = Cua::css(9.5f, 500);

        // Right pill: lock telemetry (or status note / error / warping)
        String rightText;
        Colour rightCol = Cua::ok;
        if (statusNote.isNotEmpty()) {
            rightText = statusNote;
            rightCol = Cua::ink;
        } else if (proc.lastError().isNotEmpty()) {
            rightText = proc.lastError();
            rightCol = Cua::warn;
        } else if (proc.isBusy()) {
            rightText = "WARPING...";
            rightCol = Cua::warn;
        } else if (proc.hasVocal()) {
            rightText = "LOCKED" + kDot + String(d.postErrMs, 1) + " ms";
            rightCol = Cua::ok;
        } else {
            rightText = "READY";
            rightCol = Cua::faint;
        }

        const float rightW = jmax(84.0f, GlyphArrangement::getStringWidth(statusFont, rightText) + 18.0f);
        const Rectangle<float> rightPill(hud.getRight() - rightW, hud.getY(), rightW, hud.getHeight());
        g.setColour(Colour(0xd6040407));
        g.fillRoundedRectangle(rightPill, 4.0f);
        g.setColour(rightCol == Cua::ok ? Cua::ok.withAlpha(0.24f) : Cua::seam);
        g.drawRoundedRectangle(rightPill.reduced(0.5f), 4.0f, 1.0f);
        g.setFont(statusFont);
        g.setColour(rightCol);
        g.drawText(rightText, rightPill, Justification::centred, false);

        // Left pill: file & tempo info
        const String leftText = proc.hasVocal()
            ? (proc.vocalName().toUpperCase() + kDot + String(d.effectiveSourceBpm, 1) + kArrow
               + String(d.targetBpm, 1) + " BPM" + kDot + String(roundToInt(d.totalBeats / 4.0)) + " BARS")
            : String("NO VOCAL LOADED");
        const float maxLeftW = jmax(120.0f, rightPill.getX() - hud.getX() - 12.0f);
        const float leftW = jmin(maxLeftW, GlyphArrangement::getStringWidth(infoFont, leftText) + 18.0f);
        const Rectangle<float> leftPill(hud.getX(), hud.getY(), leftW, hud.getHeight());
        g.setColour(Colour(0xd6040407));
        g.fillRoundedRectangle(leftPill, 4.0f);
        g.setColour(Cua::seam);
        g.drawRoundedRectangle(leftPill.reduced(0.5f), 4.0f, 1.0f);
        g.setFont(infoFont);
        g.setColour(proc.hasVocal() ? Cua::ink : Cua::dim);
        g.drawText(leftText, leftPill.reduced(9.0f, 0.0f), Justification::centredLeft, true);
    }

    // ---- Empty state ----
    if (!proc.hasVocal()) {
        g.setColour(dropHover ? Cua::purple : Cua::dim);
        g.setFont(Cua::css(11.0f, 600, 0.12f));
        g.drawText("DROP ACAPELLA OR CLICK TO LOAD", wave, Justification::centred, false);
        if (dropHover) {
            g.setColour(Cua::purple);
            g.drawRoundedRectangle(bounds.reduced(2.0f), 7.0f, 2.0f);
        }
        return;
    }

    // ---- Warped stereo waveform ----
    const int nBins = (int) d.waveLo.size();
    if (nBins > 0) {
        const double tb = totalBeats();
        const float halfH = wave.getHeight() * 0.42f;
        const int x0 = roundToInt(wave.getX());
        const int x1 = roundToInt(wave.getRight());
        const int wPx = jmax(1, x1 - x0);

        std::vector<float> topY((size_t) wPx, midY), botY((size_t) wPx, midY);
        std::vector<float> innerTop((size_t) wPx, midY), innerBot((size_t) wPx, midY);
        for (int px = 0; px < wPx; ++px) {
            const double b = beatForX((float) (x0 + px));
            const double norm = b / jmax(1.0, tb);
            if (norm < 0.0 || norm >= 1.0) continue;
            const int bi = jlimit(0, nBins - 1, (int) (norm * nBins));
            const float hi = d.waveHi[(size_t) bi] * halfH;
            const float lo = d.waveLo[(size_t) bi] * halfH;
            topY[(size_t) px] = midY - hi;
            botY[(size_t) px] = midY - lo;
            innerTop[(size_t) px] = midY - hi * 0.76f;
            innerBot[(size_t) px] = midY - lo * 0.76f;
        }

        Path outerPath, innerPath;
        outerPath.startNewSubPath((float) x0, topY[0]);
        for (int px = 1; px < wPx; ++px) outerPath.lineTo((float) (x0 + px), topY[(size_t) px]);
        for (int px = wPx - 1; px >= 0; --px) outerPath.lineTo((float) (x0 + px), botY[(size_t) px]);
        outerPath.closeSubPath();

        innerPath.startNewSubPath((float) x0, innerTop[0]);
        for (int px = 1; px < wPx; ++px) innerPath.lineTo((float) (x0 + px), innerTop[(size_t) px]);
        for (int px = wPx - 1; px >= 0; --px) innerPath.lineTo((float) (x0 + px), innerBot[(size_t) px]);
        innerPath.closeSubPath();

        g.setColour(Cua::purple.withAlpha(0.36f));
        g.fillPath(outerPath);
        g.setColour(Cua::purpleHi.withAlpha(0.58f));
        g.fillPath(innerPath);
        g.setColour(Cua::purpleHi.withAlpha(0.45f));
        g.strokePath(outerPath, PathStrokeType(0.8f));
    }

    // ---- Detected P-center onset stems + dots along bottom of wave ----
    for (double ob : d.onsetBeats) {
        if (ob < startB || ob > endB) continue;
        const float ox = xForBeat(ob);
        g.setColour(Cua::alt.withAlpha(0.30f));
        g.drawVerticalLine(roundToInt(ox), wave.getBottom() - 22.0f, wave.getBottom() - 8.0f);
        g.setColour(Cua::alt.withAlpha(0.90f));
        g.fillEllipse(ox - 2.0f, wave.getBottom() - 9.0f, 4.0f, 4.0f);
    }

    // ---- Interactive Warp Markers ----
    for (int i = 0; i < (int) d.markers.size(); ++i) {
        const auto& m = d.markers[(size_t) i];
        const double b = (i == draggingMarker) ? dragBeatPreview : m.targetBeat;
        if (b < startB - 0.05 || b > endB + 0.05) continue;
        const float mx = xForBeat(b);
        const bool active = (i == hoveredMarker || i == draggingMarker);
        const bool isFirst = (i == 0);
        const bool pinned = m.userEdited || m.locked;

        const Colour pinCol = active ? Cua::ink
                            : isFirst ? Cua::refTone
                            : pinned ? Cua::ink.withAlpha(0.88f)
                                     : Cua::purpleHi.withAlpha(0.65f);
        if (active || pinned) {
            g.setColour(pinCol.withAlpha(active ? 0.85f : 0.22f));
            g.drawVerticalLine(roundToInt(mx), ruler.getBottom(), wave.getBottom());
        }

        // Diamond marker head in ruler
        const float cy = ruler.getCentreY();
        const float sz = active ? 5.0f : (pinned || isFirst ? 4.0f : 3.2f);
        Path diamond;
        diamond.startNewSubPath(mx, cy - sz);
        diamond.lineTo(mx + sz, cy);
        diamond.lineTo(mx, cy + sz);
        diamond.lineTo(mx - sz, cy);
        diamond.closeSubPath();
        g.setColour(pinCol);
        g.fillPath(diamond);
    }

    // ---- Playhead ----
    if (lastPlayBeat >= startB && lastPlayBeat <= endB) {
        const float px = xForBeat(lastPlayBeat);
        g.setColour(Cua::ink.withAlpha(0.18f));
        g.fillRect(px - 2.5f, ruler.getBottom(), 5.0f, wave.getBottom() - ruler.getBottom());
        g.setColour(Cua::ink);
        g.drawVerticalLine(roundToInt(px), ruler.getBottom(), wave.getBottom());
    }

    // ---- Overview strip for long acapellas (> 8 bars) ----
    const auto ov = overviewArea();
    if (!ov.isEmpty()) {
        g.setColour(Colour(0xd6040407));
        g.fillRoundedRectangle(ov, 3.0f);
        g.setColour(Cua::seam);
        g.drawRoundedRectangle(ov.reduced(0.5f), 3.0f, 1.0f);
        const double tb = totalBeats();
        const float rx0 = ov.getX() + (float) (startB / tb) * ov.getWidth();
        const float rw = (float) (visB / tb) * ov.getWidth();
        g.setColour(Cua::purple.withAlpha(0.45f));
        g.fillRoundedRectangle(rx0, ov.getY() + 2.0f, rw, ov.getHeight() - 4.0f, 2.0f);
        g.setColour(Cua::purpleHi);
        g.drawRoundedRectangle(rx0, ov.getY() + 2.0f, rw, ov.getHeight() - 4.0f, 2.0f, 1.0f);
    }

    if (dropHover) {
        g.setColour(Cua::purple);
        g.drawRoundedRectangle(bounds.reduced(2.0f), 7.0f, 2.0f);
    }
}

void WarpView::mouseDown(const MouseEvent& e) {
    if (!proc.hasVocal()) {
        if (onEmptyClick) onEmptyClick();
        return;
    }

    const auto pt = e.position;
    const auto ov = overviewArea();
    if (!ov.isEmpty() && ov.contains(pt)) {
        const double frac = (double) (pt.x - ov.getX()) / jmax(1.0f, ov.getWidth());
        const double clickedBeat = frac * totalBeats();
        page = jmax(0, (int) (clickedBeat / 32.0));
        repaint();
        return;
    }

    const int mIdx = hitTestMarker(pt);
    if (e.mods.isRightButtonDown()) {
        if (mIdx > 0) proc.removeMarker(mIdx);
        return;
    }

    if (mIdx >= 0) {
        draggingMarker = mIdx;
        dragBeatPreview = proc.displayData().markers[(size_t) mIdx].targetBeat;
        repaint();
        return;
    }

    // Click waveform or ruler to seek playhead
    if (waveArea().contains(pt) || rulerArea().contains(pt)) {
        const double b = jlimit(0.0, totalBeats(), beatForX(pt.x));
        proc.seekBeat(b);
        repaint();
    }
}

void WarpView::mouseDrag(const MouseEvent& e) {
    if (draggingMarker < 0) return;
    double b = jlimit(0.0, totalBeats(), beatForX(e.position.x));
    if (!e.mods.isAltDown()) b = std::round(b * 4.0) / 4.0;
    dragBeatPreview = b;
    repaint();
}

void WarpView::mouseUp(const MouseEvent&) {
    if (draggingMarker >= 0) {
        proc.moveMarker(draggingMarker, dragBeatPreview);
        draggingMarker = -1;
        repaint();
    }
}

void WarpView::mouseDoubleClick(const MouseEvent& e) {
    if (!proc.hasVocal()) return;
    if (rulerArea().contains(e.position) || waveArea().contains(e.position)) {
        double b = jlimit(0.0, totalBeats(), beatForX(e.position.x));
        b = std::round(b * 4.0) / 4.0;
        proc.addMarkerAtBeat(b);
    }
}

void WarpView::mouseMove(const MouseEvent& e) {
    const int m = hitTestMarker(e.position);
    if (m != hoveredMarker) {
        hoveredMarker = m;
        setMouseCursor(m >= 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
        repaint();
    }
}

String WarpView::getTooltip() {
    if (!proc.hasVocal()) return "Drop any acapella (WAV/AIFF/FLAC/MP3) or click to load";
    if (hoveredMarker >= 0) return "Drag marker to adjust timing (Alt for free, right-click to remove)";
    return "Click to seek · Double-click to add a warp marker · Drag diamond pins to fine-tune";
}

// ------------------------------------------------------------------------------------ ChronozPanel

ChronozPanel::ChronozPanel(ChronozAudioProcessor& p)
    : proc(p),
      presets(p.presetManager(), &p.undo),
      view(p),
      bpmMultTabs(p.apvts, CzIds::bpmMult,
                  StringArray { String::fromUTF8("\xc2\xbd\xc3\x97"), String::fromUTF8("1\xc3\x97"), String::fromUTF8("2\xc3\x97") }),
      gridSnapCombo("grid", p.apvts.getParameter(CzIds::gridSnap)->getAllValueStrings()),
      engineCombo("engine", p.apvts.getParameter(CzIds::engine)->getAllValueStrings()),
      dragHandle(p),
      leds(p.outLevel) {
    auto& s = proc.apvts;

    // Header
    addAndMakeVisible(presets);
    loopBtn.attach(s, CzIds::loop);
    loopBtn.setTooltip("Loop warped vocal cleanly on bar boundaries");
    clickBtn.attach(s, CzIds::metronome);
    clickBtn.setTooltip("Built-in metronome click to verify vocal lock");
    playBtn.getProperties().set("primary", true);
    playBtn.setToggleState(true, dontSendNotification);
    playBtn.setTooltip("Preview warped vocal at target BPM");
    playBtn.onClick = [this] { proc.togglePreview(); syncControls(); };
    addAndMakeVisible(loopBtn);
    addAndMakeVisible(clickBtn);
    addAndMakeVisible(playBtn);
    addAndMakeVisible(finishPicker);

    // Visual stage
    view.onEmptyClick = [this] { openFileChooser(); };
    addAndMakeVisible(view);

    // Deck Module 1: TEMPO
    dawSyncBtn.attach(s, CzIds::dawSync);
    dawSyncBtn.setTooltip("Lock target BPM and playback to your DAW transport");
    targetBpmField.attach(s, CzIds::targetBpm);
    targetBpmField.slider.setTooltip("Target BPM (used when DAW Sync is off)");
    bpmMultTabs.setTooltip("Half-time, normal, or double-time tempo interpretation");
    gridSnapCombo.attach(s, CzIds::gridSnap);
    gridSnapCombo.box.setTooltip("Rhythmic grid lock mode for vocal P-centers");

    // Deck Module 2: WARP ENGINE
    engineCombo.attach(s, CzIds::engine);
    engineCombo.box.setTooltip("Vocal Pro (phase-locked + crisp consonants), Solo (WSOLA), Complex (stacks/reverb)");
    tightenKnob.attach(s, CzIds::tighten);
    tightenKnob.slider.setTooltip("100% locks every phrase dead-on the metronome; lower keeps human pocket");
    transientsKnob.attach(s, CzIds::transients);
    transientsKnob.slider.setTooltip("Preserves crisp consonants and plosive attacks without smearing");
    swingKnob.attach(s, CzIds::swing);
    swingKnob.slider.setTooltip("Adds 16th-note house/MPC swing to snapped off-beats");
    phaseKnob.attach(s, CzIds::phaseNudge);
    phaseKnob.slider.setTooltip("Shifts Bar 1.1.1 alignment in beats");

    // Deck Module 3: PHASE NUDGE
    resetMarkersBtn.setTooltip("Reset all user-edited warp markers");
    resetMarkersBtn.onClick = [this] { proc.resetUserMarkers(); };
    nudgeBack16.setTooltip("Nudge phase backward by 1/16 note");
    nudgeBack16.onClick = [this] { proc.nudgePhase(-0.25); };
    nudgeFwd16.setTooltip("Nudge phase forward by 1/16 note");
    nudgeFwd16.onClick = [this] { proc.nudgePhase(0.25); };
    nudgeBackBeat.setTooltip("Nudge phase backward by 1 beat");
    nudgeBackBeat.onClick = [this] { proc.nudgePhase(-1.0); };
    nudgeFwdBeat.setTooltip("Nudge phase forward by 1 beat");
    nudgeFwdBeat.onClick = [this] { proc.nudgePhase(1.0); };

    // Deck Module 4: PITCH
    formantLockBtn.attach(s, CzIds::preserveFormant);
    formantLockBtn.setTooltip("Preserve natural vocal formants when shifting pitch");
    pitchEnableBtn.attach(s, CzIds::pitchEnable);
    pitchEnableBtn.setTooltip("Enable optional pitch & formant shifting (off = pure time-warp only)");
    pitchKnob.attach(s, CzIds::pitch);
    pitchKnob.slider.setTooltip("Optional pitch shift in semitones (0 st leaves key untouched)");
    formantKnob.attach(s, CzIds::formant);
    formantKnob.slider.setTooltip("Optional vocal formant shift in semitones");

    // Deck Module 5: EXPORT
    loadBtn.setTooltip("Load an acapella audio file");
    loadBtn.onClick = [this] { openFileChooser(); };
    saveBtn.setTooltip("Save warped vocal as 24-bit WAV");
    saveBtn.onClick = [this] { saveWavDialog(); };
    dragHandle.setTooltip("Drag warped bar-aligned WAV directly onto a DAW audio track");

    // Footer
    bypassBtn.attach(s, CzIds::bypass);
    bypassBtn.setTooltip("Bypass CHRONOZ playback");
    clickLevelField.attach(s, CzIds::clickLevel);
    clickLevelField.slider.setTooltip("Metronome click level");
    outputField.attach(s, CzIds::output);
    outputField.slider.setTooltip("Warped vocal output gain");

    for (Component* c : std::initializer_list<Component*> {
             &dawSyncBtn, &targetBpmField, &bpmMultTabs, &gridSnapCombo,
             &engineCombo, &tightenKnob, &transientsKnob, &swingKnob, &phaseKnob,
             &resetMarkersBtn, &nudgeBack16, &nudgeFwd16, &nudgeBackBeat, &nudgeFwdBeat,
             &formantLockBtn, &pitchEnableBtn, &pitchKnob, &formantKnob,
             &loadBtn, &saveBtn, &dragHandle,
             &bypassBtn, &clickLevelField, &outputField, &leds })
        addAndMakeVisible(c);

    Cua::addListener(this);
    proc.stateChanged.addChangeListener(this);
    setLookAndFeel(&laf); // after children exist so all pick it up
    setSize(kWidth, kHeight);
    syncControls();
    startTimerHz(15);
}

ChronozPanel::~ChronozPanel() {
    stopTimer();
    proc.stateChanged.removeChangeListener(this);
    Cua::removeListener(this);
    setLookAndFeel(nullptr);
}

void ChronozPanel::openFileChooser() {
    chooser = std::make_unique<FileChooser>("Load an acapella", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg;*.caf");
    chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& fc) {
        const auto f = fc.getResult();
        if (f.existsAsFile()) proc.loadVocalFile(f);
    });
}

void ChronozPanel::saveWavDialog() {
    if (!proc.hasVocal() || proc.isBusy()) return;
    const String defName = (proc.vocalName().isNotEmpty() ? proc.vocalName() : "vocal")
                         + "_" + String(roundToInt(proc.activeTargetBpm())) + "bpm.wav";
    chooser = std::make_unique<FileChooser>("Save warped vocal WAV",
                                            File::getSpecialLocation(File::userMusicDirectory).getChildFile(defName), "*.wav");
    chooser->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser& fc) {
        const auto f = fc.getResult();
        if (f != File()) {
            if (proc.saveWarpedWavTo(f)) {
                transientNote = "SAVED " + f.getFileName().toUpperCase();
                transientNoteAt = Time::getMillisecondCounterHiRes();
                view.setStatusNote(transientNote);
            }
        }
    });
}

bool ChronozPanel::isInterestedInFileDrag(const StringArray& files) {
    for (const auto& f : files)
        for (const auto& ext : kAudioExts)
            if (f.endsWithIgnoreCase(ext)) return true;
    return false;
}

void ChronozPanel::filesDropped(const StringArray& files, int, int) {
    view.setDragHover(false);
    for (const auto& f : files)
        for (const auto& ext : kAudioExts)
            if (f.endsWithIgnoreCase(ext)) {
                proc.loadVocalFile(File(f));
                return;
            }
}

void ChronozPanel::syncControls() {
    const bool ready = proc.hasVocal() && !proc.isBusy();
    const bool playing = proc.isPreviewPlaying();
    playBtn.setEnabled(ready);
    playBtn.setButtonText(playing ? "STOP" : "PLAY");
    saveBtn.setEnabled(ready);
    dragHandle.setEnabled(ready);

    const bool dawSync = proc.apvts.getRawParameterValue(CzIds::dawSync)->load() > 0.5f;
    targetBpmField.setEnabled(!dawSync);

    const bool pitchOn = proc.apvts.getRawParameterValue(CzIds::pitchEnable)->load() > 0.5f;
    pitchKnob.setEnabled(pitchOn);
    formantKnob.setEnabled(pitchOn);

    const bool fresh = transientNote.isNotEmpty() && Time::getMillisecondCounterHiRes() - transientNoteAt < 4000.0;
    view.setStatusNote(fresh ? transientNote : String());
}

void ChronozPanel::timerCallback() {
    syncControls();

    // Group slider drags into single undo transactions
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 4) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

// Studio V5 layout (docs/mockups/studio-v5, CHRONOZ): every rectangle below matches the mock-up.
void ChronozPanel::paint(Graphics& g) {
    chrome.paint(g, getLocalBounds(), [this](Graphics& g) {
        Cua::studio::paintChassis(g, getLocalBounds(), kDeckY);
        Cua::studio::paintBrand(g, "CHRONOZ");
        Cua::paintDisplayWell(g, aperture.toFloat());

        // Control deck module titles
        Cua::studio::paintModuleTitle(g, "Tempo", 16.0f, 505.0f);
        Cua::studio::paintModuleTitle(g, "Warp Engine", 260.0f, 505.0f);
        Cua::studio::paintModuleTitle(g, "Phase Nudge", 602.0f, 505.0f);
        Cua::studio::paintModuleTitle(g, "Pitch", 812.0f, 505.0f);
        Cua::studio::paintModuleTitle(g, "Export", 1002.0f, 505.0f);

        // TEMPO param-row captions
        g.setColour(Cua::faint);
        g.setFont(Cua::css(9.5f, 500, 0.08f));
        g.drawText("TARGET", Rectangle<float>(16.0f, 567.0f, 86.0f, 24.0f), Justification::centredLeft, false);
        g.drawText("GRID", Rectangle<float>(16.0f, 635.0f, 86.0f, 24.0f), Justification::centredLeft, false);

        // Control deck vertical seams
        Cua::studio::paintSeam(g, Rectangle<float>(242.0f, 509.0f, 2.0f, 171.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(584.0f, 509.0f, 2.0f, 171.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(794.0f, 509.0f, 2.0f, 171.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(984.0f, 509.0f, 2.0f, 171.0f));

        Cua::studio::paintFooterBrand(g, getLocalBounds());
    });
}

void ChronozPanel::resized() {
    // Header (48 px)
    presets.setBounds(327, 10, presets.preferredWidth(), 28);
    loopBtn.setBounds(845, 10, 55, 28);
    clickBtn.setBounds(907, 10, 58, 28);
    playBtn.setBounds(973, 10, 54, 28);
    finishPicker.setBounds(cua::FinishPicker::headerBounds(getWidth()));

    // Visual stage
    aperture = { 16, 60, 1128, 420 };
    view.setBounds(aperture.reduced(1));

    // Deck Module 1: TEMPO (16, 505, 210x179)
    dawSyncBtn.setBounds(141, 505, 85, 24);
    targetBpmField.setBounds(110, 567, 116, 24);
    bpmMultTabs.setBounds(16, 601, 210, 24);
    gridSnapCombo.setBounds(130, 635, 96, 24);

    // Deck Module 2: WARP ENGINE (260, 505, 308x179)
    engineCombo.setBounds(468, 505, 100, 24);
    tightenKnob.setBounds(260, 574, 73, 78);
    transientsKnob.setBounds(339, 574, 73, 78);
    swingKnob.setBounds(417, 574, 73, 78);
    phaseKnob.setBounds(496, 574, 73, 78);

    // Deck Module 3: PHASE NUDGE (602, 505, 176x179)
    resetMarkersBtn.setBounds(721, 505, 57, 24);
    nudgeBack16.setBounds(602, 585, 84, 24);
    nudgeFwd16.setBounds(694, 585, 84, 24);
    nudgeBackBeat.setBounds(602, 617, 84, 24);
    nudgeFwdBeat.setBounds(694, 617, 84, 24);

    // Deck Module 4: PITCH (812, 505, 156x179)
    formantLockBtn.setBounds(874, 505, 54, 24);
    pitchEnableBtn.setBounds(932, 505, 36, 24);
    pitchKnob.setBounds(812, 574, 75, 78);
    formantKnob.setBounds(893, 574, 75, 78);

    // Deck Module 5: EXPORT (1002, 505, 142x179)
    loadBtn.setBounds(1002, 579, 68, 24);
    saveBtn.setBounds(1076, 579, 68, 24);
    dragHandle.setBounds(1002, 611, 142, 36);

    // Footer (40 px)
    cua::ui::layoutFooter(*this, { &bypassBtn }, { &clickLevelField, &outputField }, &leds);
}

// ------------------------------------------------------------------------------------ ChronozEditor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960;

Rectangle<int> defaultEditorSize() {
    const double aspect = (double) ChronozPanel::kWidth / ChronozPanel::kHeight;
    auto area = Rectangle<int>(0, 0, 1600, 1000);
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (d->userBounds.getWidth() > 0 && d->userBounds.getHeight() > 0) area = d->userBounds.toNearestInt();
    int h = roundToInt(area.getHeight() * 0.93), w = roundToInt(h * aspect);
    if (w > area.getWidth() * 0.94) { w = roundToInt(area.getWidth() * 0.94); h = roundToInt(w / aspect); }
    if (w < ChronozPanel::kWidth && ChronozPanel::kWidth <= area.getWidth() && ChronozPanel::kHeight <= area.getHeight())
        { w = ChronozPanel::kWidth; h = ChronozPanel::kHeight; }
    w = jmax(kMinW, w);
    return { w, cua::heightFor(w, ChronozPanel::kWidth, ChronozPanel::kHeight) };
}
} // namespace

ChronozEditor::ChronozEditor(ChronozAudioProcessor& p)
    : AudioProcessorEditor(p), proc(p), panel(p), licenseOverlay("chronoz", "CHRONOZ") {
    addAndMakeVisible(panel);
#if !defined(CHRONOZ_SNAPSHOT_BUILD)
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
#endif

    auto size = defaultEditorSize();
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0);
    const int savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) {
        size = { savedW, cua::heightFor(savedW, ChronozPanel::kWidth, ChronozPanel::kHeight) };
    }
    cua::lockAspect(*this, ChronozPanel::kWidth, ChronozPanel::kHeight, kMinW);
    setSize(size.getWidth(), size.getHeight());
    constructed = true;
}

void ChronozEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) ChronozPanel::kWidth,
                             (float) getHeight() / (float) ChronozPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
