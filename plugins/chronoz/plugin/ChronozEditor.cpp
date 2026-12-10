#include "ChronozEditor.h"
#include "ChainedUpWindow.h"
#include "CuaV6Data.h"

#include <algorithm>
#include <cmath>

using namespace juce;
namespace v6 = cua::v6;

namespace {
const String kDot = String::fromUTF8(" \xc2\xb7 ");
const String kArrow = String::fromUTF8(" \xe2\x86\x92 ");
const StringArray kAudioExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf" };

} // namespace

// ------------------------------------------------------------------------------------ drag pad

void CzDragHandle::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool ready = isEnabled() && proc.hasVocal() && !proc.isBusy();

    g.setColour(dragging ? v6::col::cryo.withAlpha(0.45f)
                         : (hovered && ready ? v6::col::deck.withAlpha(0.65f) : v6::col::well.withAlpha(0.85f)));
    g.fillRoundedRectangle(r, 4.0f);

    Path border;
    border.addRoundedRectangle(r, 4.0f);
    Path dashed;
    const float dashes[] = { 3.5f, 3.0f };
    PathStrokeType(1.0f).createDashedStroke(dashed, border, dashes, 2);
    g.setColour(dragging ? v6::col::cryoHi
                         : (ready ? (hovered ? v6::col::lineHi : v6::col::line) : v6::col::line.withAlpha(0.55f)));
    g.fillPath(dashed);

    const String text = proc.isBusy() ? "WARPING" : "DRAG WAV";
    const auto font = v6::sans(11, 600, 0.08f);
    const float textW = GlyphArrangement::getStringWidth(font, text);
    const float iconW = 7.0f;
    const float gap = 8.0f;
    const float totalW = iconW + gap + textW;
    const float startX = r.getCentreX() - totalW * 0.5f;

    // 6-dot grip icon (2 cols x 3 rows)
    g.setColour(ready ? (dragging ? v6::col::cryoHi : (hovered ? v6::col::ink1 : v6::col::ink2)) : v6::col::ink3.withAlpha(0.5f));
    const float gy = r.getCentreY() - 5.0f;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse(startX + (float) col * 4.5f, gy + (float) row * 4.0f, 2.0f, 2.0f);

    g.setColour(ready ? (hovered || dragging ? v6::col::ink1 : v6::col::ink2) : v6::col::ink3.withAlpha(0.5f));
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

Rectangle<int> WarpView::playheadStrip(double beat) const {
    if (beat < viewStartBeat() || beat > viewStartBeat() + viewBeats()) return {};
    return Rectangle<float>(xForBeat(beat) - 4, rulerArea().getBottom(), 8,
                            waveArea().getBottom() - rulerArea().getBottom()).getSmallestIntegerContainer();
}

void WarpView::tick() {
    const int serial = proc.displayData().serial;
    const bool busy = proc.isBusy();
    const double beat = proc.uiState().playing.load(std::memory_order_relaxed)
        ? proc.uiState().playheadBeat.load(std::memory_order_relaxed) : -1.0;
    const bool moved = std::abs(beat - lastPlayBeat) > 0.005;
    if (serial == lastSerial && busy == lastBusy && !moved) return;

    const auto oldStrip = playheadStrip(lastPlayBeat);
    const int oldPage = page;
    if (moved && beat >= 0.0 && totalBeats() > 32.0) page = (int) (beat / 32.0);
    const bool full = serial != lastSerial || busy != lastBusy || page != oldPage;
    lastSerial = serial;
    lastBusy = busy;
    lastPlayBeat = beat;
    if (full) {
        repaint();
    } else {
        if (!oldStrip.isEmpty()) repaint(oldStrip);
        const auto newStrip = playheadStrip(beat);
        if (!newStrip.isEmpty()) repaint(newStrip);
    }
}

void WarpView::paintBackdrop(Graphics& g) {
    g.fillAll(v6::col::well);
    g.setColour(v6::col::line);
    g.fillRect(0, getHeight() - 1, getWidth(), 1);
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
        g.setColour(isBar ? v6::col::white(0.058f) : v6::col::white(0.026f));
        g.drawVerticalLine(roundToInt(x), ruler.getBottom(), wave.getBottom());

        if (isBar && x + 16.0f <= ruler.getRight()) {
            g.setColour(v6::col::ink2);
            g.setFont(v6::mono(10.5f, 500));
            g.drawText(String(b / 4 + 1), Rectangle<float>(x + 7.0f, ruler.getY(), 24.0f, ruler.getHeight()),
                       Justification::centredLeft, false);
        }
    }

    // Center zero line
    const float midY = wave.getCentreY();
    g.setColour(v6::col::white(0.085f));
    g.drawHorizontalLine(roundToInt(midY), wave.getX(), wave.getRight());

    if (!proc.hasVocal()) return;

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

        g.setColour(v6::col::cryoA(0.35f));
        g.fillPath(outerPath);
        g.setColour(v6::col::cryoHi.withAlpha(0.7f));
        g.fillPath(innerPath);
        g.setColour(v6::col::cryoHi.withAlpha(0.5f));
        g.strokePath(outerPath, PathStrokeType(0.8f));
    }

    // ---- Detected P-center onset stems + dots along bottom of wave ----
    for (double ob : d.onsetBeats) {
        if (ob < startB || ob > endB) continue;
        const float ox = xForBeat(ob);
        g.setColour(v6::col::cryo.withAlpha(0.30f));
        g.drawVerticalLine(roundToInt(ox), wave.getBottom() - 22.0f, wave.getBottom() - 8.0f);
        g.setColour(v6::col::cryo.withAlpha(0.90f));
        g.fillEllipse(ox - 2.0f, wave.getBottom() - 9.0f, 4.0f, 4.0f);
    }

    // ---- Overview strip for long acapellas (> 8 bars) ----
    const auto ov = overviewArea();
    if (!ov.isEmpty()) {
        g.setColour(v6::col::well);
        g.fillRoundedRectangle(ov, 3.0f);
        g.setColour(v6::col::line);
        g.drawRoundedRectangle(ov.reduced(0.5f), 3.0f, 1.0f);
        const double tb = totalBeats();
        const float rx0 = ov.getX() + (float) (startB / tb) * ov.getWidth();
        const float rw = (float) (visB / tb) * ov.getWidth();
        g.setColour(v6::col::cryo.withAlpha(0.45f));
        g.fillRoundedRectangle(rx0, ov.getY() + 2.0f, rw, ov.getHeight() - 4.0f, 2.0f);
        g.setColour(v6::col::cryoHi);
        g.drawRoundedRectangle(rx0, ov.getY() + 2.0f, rw, ov.getHeight() - 4.0f, 2.0f, 1.0f);
    }
}

void WarpView::paintHud(Graphics& g) {
    const auto hud = hudArea();
    if (!g.clipRegionIntersects(hud.getSmallestIntegerContainer())) return;
    const auto& d = proc.displayData();
    // ---- HUD pills (top-left info pill + top-right lock telemetry pill) ----
    const auto infoFont = v6::mono(11, 500);
    const auto statusFont = v6::mono(10.5f, 500);

    // Right pill: lock telemetry (or status note / error / warping)
    String rightText;
    Colour rightCol = v6::col::cryoHi;
    if (statusNote.isNotEmpty()) {
        rightText = statusNote;
        rightCol = v6::col::ink1;
    } else if (proc.lastError().isNotEmpty()) {
        rightText = proc.lastError();
        rightCol = v6::col::ink1;
    } else if (proc.isBusy()) {
        rightText = "WARPING...";
        rightCol = v6::col::ink1;
    } else if (proc.hasVocal()) {
        rightText = "LOCKED" + kDot + String(d.postErrMs, 1) + " ms";
        rightCol = v6::col::cryoHi;
    } else {
        rightText = "READY";
        rightCol = v6::col::ink3;
    }

    const float rightW = jlimit(84.0f, hud.getWidth() * 0.65f, v6::textWidth(statusFont, rightText) + 18.0f);
    const Rectangle<float> rightPill(hud.getRight() - rightW, hud.getY(), rightW, hud.getHeight());
    g.setColour(v6::col::well);
    g.fillRoundedRectangle(rightPill, 4.0f);
    g.setColour(rightCol == v6::col::cryoHi ? v6::col::cryoA(0.24f) : v6::col::line);
    g.drawRoundedRectangle(rightPill.reduced(0.5f), 4.0f, 1.0f);
    g.setFont(statusFont);
    g.setColour(rightCol);
    g.drawText(rightText, rightPill.reduced(9.0f, 0.0f), Justification::centred, true);

    // Left pill: file & tempo info
    const String leftText = proc.hasVocal()
        ? (proc.vocalName().toUpperCase() + kDot + String(d.effectiveSourceBpm, 1) + kArrow
           + String(d.targetBpm, 1) + " BPM" + kDot + String(roundToInt(d.totalBeats / 4.0)) + " BARS")
        : String("NO VOCAL LOADED");
    const float maxLeftW = jmax(120.0f, rightPill.getX() - hud.getX() - 12.0f);
    const float leftW = jmin(maxLeftW, GlyphArrangement::getStringWidth(infoFont, leftText) + 18.0f);
    const Rectangle<float> leftPill(hud.getX(), hud.getY(), leftW, hud.getHeight());
    g.setColour(v6::col::well);
    g.fillRoundedRectangle(leftPill, 4.0f);
    g.setColour(v6::col::line);
    g.drawRoundedRectangle(leftPill.reduced(0.5f), 4.0f, 1.0f);
    g.setFont(infoFont);
    g.setColour(proc.hasVocal() ? v6::col::ink1 : v6::col::ink2);
    g.drawText(leftText, leftPill.reduced(9.0f, 0.0f), Justification::centredLeft, true);
}

void WarpView::paint(Graphics& g) {
    const float scale = jlimit(0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto pixels = getLocalBounds().toFloat().transformedBy(AffineTransform::scale(scale)).toNearestInt();
    const auto& d = proc.displayData();
    if (backdrop.getBounds() != pixels || std::abs(backdropScale - scale) > 1.0e-3f || backdropSerial != d.serial
        || backdropPage != page || backdropHasVocal != proc.hasVocal()) {
        backdrop = Image(Image::RGB, pixels.getWidth(), pixels.getHeight(), false);
        Graphics cached(backdrop);
        cached.addTransform(AffineTransform::scale(scale));
        paintBackdrop(cached);
        backdropScale = scale;
        backdropSerial = d.serial;
        backdropPage = page;
        backdropHasVocal = proc.hasVocal();
    }
    g.drawImageTransformed(backdrop, AffineTransform::scale(1.0f / backdropScale));
    paintHud(g);

    const auto ruler = rulerArea();
    const auto wave = waveArea();
    const double startB = viewStartBeat();
    const double endB = startB + viewBeats();
    // ---- Empty state ----
    if (!proc.hasVocal()) {
        g.setColour(dropHover ? v6::col::cryo : v6::col::ink2);
        g.setFont(v6::sans(12, 600, 0.08f));
        g.drawText("DROP ACAPELLA OR CLICK TO LOAD", wave, Justification::centred, false);
    } else {
        // ---- Interactive Warp Markers ----
        for (int i = 0; i < (int) d.markers.size(); ++i) {
            const auto& m = d.markers[(size_t) i];
            const double b = (i == draggingMarker) ? dragBeatPreview : m.targetBeat;
            if (b < startB - 0.05 || b > endB + 0.05) continue;
            const float mx = xForBeat(b);
            const bool active = (i == hoveredMarker || i == draggingMarker);
            const bool isFirst = (i == 0);
            const bool pinned = m.userEdited || m.locked;

            const Colour pinCol = active ? v6::col::ink1
                                : isFirst ? v6::col::cryo
                                : pinned ? v6::col::ink1.withAlpha(0.88f)
                                         : v6::col::cryoHi.withAlpha(0.65f);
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
            g.setColour(v6::col::ink1.withAlpha(0.18f));
            g.fillRect(px - 2.5f, ruler.getBottom(), 5.0f, wave.getBottom() - ruler.getBottom());
            g.setColour(v6::col::ink1);
            g.drawVerticalLine(roundToInt(px), ruler.getBottom(), wave.getBottom());
        }

    }

    if (dropHover) {
        g.setColour(v6::col::cryo);
        g.drawRoundedRectangle(getLocalBounds().toFloat().reduced(2.0f), 7.0f, 2.0f);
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
      header("CHRONOZ", v6::loadImage(CuaV6Data::chronoz96_png, CuaV6Data::chronoz96_pngSize),
             p.presetManager(), p.apvts, p.undo),
      view(p),
      bpmMultTabs(p.apvts.getParameter(CzIds::bpmMult)->getAllValueStrings(), deckSeg),
      gridSnapCombo(p.apvts.getParameter(CzIds::gridSnap)->getAllValueStrings(), deckSeg),
      engineCombo(p.apvts.getParameter(CzIds::engine)->getAllValueStrings(), deckSeg),
      dragHandle(p),
      leds(p.outLevel) {
    auto& s = proc.apvts;
    auto attach = [&](auto& control, const char* id) {
        control.attach(s, id, proc.presetManager().excludes(id) ? nullptr : &proc.undo);
    };

    // Header
    header.logoGlow = false;
    addAndMakeVisible(header);
    attach(loopBtn, CzIds::loop);
    loopBtn.setTooltip("Loop warped vocal cleanly on bar boundaries");
    attach(clickBtn, CzIds::metronome);
    clickBtn.setTooltip("Built-in metronome click to verify vocal lock");
    playBtn.setTooltip("Preview warped vocal at target BPM");
    stopBtn.setTooltip(playBtn.getTooltip());
    playBtn.onClick = [this] { proc.togglePreview(); syncControls(); };
    stopBtn.onClick = playBtn.onClick;
    stopBtn.isOn = [] { return true; };
    for (auto* button : { &loopBtn, &clickBtn, &playBtn, &stopBtn })
        button->setSize(roundToInt(button->naturalWidth()), 28);
    const int transportWidth = jmax(playBtn.getWidth(), stopBtn.getWidth());
    playBtn.setSize(transportWidth, 28);
    stopBtn.setSize(transportWidth, 28);
    header.right = { &loopBtn, &clickBtn, &playBtn };

    // Visual stage
    view.onEmptyClick = [this] { openFileChooser(); };
    addAndMakeVisible(view);

    // Deck Module 1: TEMPO
    attach(dawSyncBtn, CzIds::dawSync);
    dawSyncBtn.setTooltip("Lock target BPM and playback to your DAW transport");
    attach(targetBpmField, CzIds::targetBpm);
    targetBpmField.setTooltip("Target BPM (used when DAW Sync is off)");
    targetBpmField.valueText = [this] {
        return String(proc.apvts.getRawParameterValue(CzIds::targetBpm)->load(), 1);
    };
    attach(bpmMultTabs, CzIds::bpmMult);
    bpmMultTabs.setFixedWidth(272);
    gridSnapCombo.setFixedWidth(272);
    engineCombo.setFixedWidth(298);
    bpmMultTabs.setTooltip("Half-time, normal, or double-time tempo interpretation");
    attach(gridSnapCombo, CzIds::gridSnap);
    gridSnapCombo.setTooltip("Rhythmic grid lock mode for vocal P-centers");

    // Deck Module 2: WARP ENGINE
    attach(engineCombo, CzIds::engine);
    engineCombo.setTooltip("Vocal Pro (phase-locked + crisp consonants), Solo (WSOLA), Complex (stacks/reverb)");
    attach(tightenKnob, CzIds::tighten);
    tightenKnob.setTooltip("100% locks every phrase dead-on the metronome; lower keeps human pocket");
    attach(transientsKnob, CzIds::transients);
    transientsKnob.setTooltip("Preserves crisp consonants and plosive attacks without smearing");
    attach(swingKnob, CzIds::swing);
    swingKnob.setTooltip("Adds 16th-note house/MPC swing to snapped off-beats");
    attach(phaseKnob, CzIds::phaseNudge);
    phaseKnob.setTooltip("Shifts Bar 1.1.1 alignment in beats");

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
    attach(formantLockBtn, CzIds::preserveFormant);
    formantLockBtn.setTooltip("Preserve natural vocal formants when shifting pitch");
    attach(pitchEnableBtn, CzIds::pitchEnable);
    pitchEnableBtn.setTooltip("Enable optional pitch & formant shifting (off = pure time-warp only)");
    attach(pitchKnob, CzIds::pitch);
    pitchKnob.setTooltip("Optional pitch shift in semitones (0 st leaves key untouched)");
    attach(formantKnob, CzIds::formant);
    formantKnob.setTooltip("Optional vocal formant shift in semitones");

    // Deck Module 5: EXPORT
    loadBtn.setTooltip("Load an acapella audio file");
    loadBtn.onClick = [this] { openFileChooser(); };
    saveBtn.setTooltip("Save warped vocal as 24-bit WAV");
    saveBtn.onClick = [this] { saveWavDialog(); };
    dragHandle.setTooltip("Drag warped bar-aligned WAV directly onto a DAW audio track");

    // Footer
    attach(bypassBtn, CzIds::bypass);
    bypassBtn.setTooltip("Bypass CHRONOZ playback");
    attach(clickLevelField, CzIds::clickLevel);
    clickLevelField.setTooltip("Metronome click level");
    attach(outputField, CzIds::output);
    outputField.setTooltip("Warped vocal output gain");

    bypassBtn.setSize(roundToInt(bypassBtn.naturalWidth()), 24);
    for (auto* bar : { &clickLevelField, &outputField })
        bar->setSize(roundToInt(bar->naturalWidth()), 15);
    leds.setSize(70, 9);
    footer.left = { &bypassBtn };
    footer.right = { &clickLevelField, &outputField, &leds };

    for (Component* c : std::initializer_list<Component*> {
             &dawSyncBtn, &targetBpmField, &bpmMultTabs, &gridSnapCombo,
             &engineCombo, &tightenKnob, &transientsKnob, &swingKnob, &phaseKnob,
             &resetMarkersBtn, &nudgeBack16, &nudgeFwd16, &nudgeBackBeat, &nudgeFwdBeat,
             &formantLockBtn, &pitchEnableBtn, &pitchKnob, &formantKnob,
             &loadBtn, &saveBtn, &dragHandle,
             &footer })
        addAndMakeVisible(c);

    Cua::addListener(this);
    proc.stateChanged.addChangeListener(this);
    meterClock.setFps(30.0);
    setSize(kWidth, kHeight);
    syncControls();
    startTimerHz(15);
}

ChronozPanel::~ChronozPanel() {
    stopTimer();
    proc.stateChanged.removeChangeListener(this);
    Cua::removeListener(this);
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
    auto* transport = playing ? &stopBtn : &playBtn;
    if (header.right.back() != transport) {
        auto* oldTransport = header.right.back();
        header.removeChildComponent(oldTransport);
        oldTransport->setVisible(false);
        header.right.back() = transport;
        header.resized();
    }
    stopBtn.setEnabled(ready);
    transport->setAlpha(ready ? 1.0f : 0.45f);
    saveBtn.setAlpha(ready ? 1.0f : 0.45f);
    saveBtn.setEnabled(ready);
    dragHandle.setEnabled(ready);

    const bool dawSync = proc.apvts.getRawParameterValue(CzIds::dawSync)->load() > 0.5f;
    targetBpmField.setEnabled(!dawSync);
    targetBpmField.setAlpha(dawSync ? 0.45f : 1.0f);

    const bool pitchOn = proc.apvts.getRawParameterValue(CzIds::pitchEnable)->load() > 0.5f;
    pitchKnob.setEnabled(pitchOn);
    formantKnob.setEnabled(pitchOn);
    pitchKnob.setAlpha(pitchOn ? 1.0f : 0.45f);
    formantKnob.setAlpha(pitchOn ? 1.0f : 0.45f);

    const bool fresh = transientNote.isNotEmpty() && Time::getMillisecondCounterHiRes() - transientNoteAt < 4000.0;
    view.setStatusNote(fresh ? transientNote : String());
}

void ChronozPanel::timerCallback() {
    syncControls();

    // End transactions for changes outside a bound gesture, such as the phase nudge buttons.
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n == 0 || n != lastUndoCount) quietTicks = 0;
    else if (++quietTicks > 4) {
        proc.undo.beginNewTransaction();
        quietTicks = 0;
    }
    lastUndoCount = n;
}

void ChronozPanel::paint(Graphics& g) {
    v6::chassis(g, getLocalBounds().toFloat());
    v6::deckBg(g, { 314, 844 });
    const auto caption = [&](const char* title, float x, float y, float width) {
        v6::text(g, title, { x, y, width, 16 }, v6::sans(11, 600, 0.08f), v6::col::ink2,
                 Justification::centredLeft);
    };
    caption("TEMPO SCALE", 21, 566, 272);
    caption("GRID SNAP", 21, 627, 272);
    caption("WARP ENGINE", 335, 507, 298);
    caption("PHASE NUDGE", 655, 507, 169);
    caption("EXPORT WAV", 1019, 507, 120);
}

void ChronozPanel::paintOverChildren(Graphics& g) {
    v6::panelBorder(g, getLocalBounds().toFloat());
}

void ChronozPanel::resized() {
    header.setBounds(1, 1, 1158, 56);
    view.setBounds(1, 57, 1158, 434);
    footer.setBounds(1, 701, 1158, 39);

    dawSyncBtn.setBounds(21, 523, 91, 26);
    targetBpmField.setBounds(117, 529, 176, 15);
    bpmMultTabs.setBounds(21, 585, 272, 30);
    gridSnapCombo.setBounds(21, 646, 272, 30);

    engineCombo.setBounds(335, 526, 298, 30);
    tightenKnob.setBounds(335, 567, 76, 116);
    transientsKnob.setBounds(418, 573, 64, 103);
    swingKnob.setBounds(494, 573, 64, 103);
    phaseKnob.setBounds(569, 573, 64, 103);
    nudgeBack16.setBounds(655, 526, 82, 26);
    nudgeFwd16.setBounds(743, 526, 82, 26);
    nudgeBackBeat.setBounds(655, 560, 82, 26);
    nudgeFwdBeat.setBounds(743, 560, 82, 26);
    resetMarkersBtn.setBounds(655, 604, 170, 26);

    pitchEnableBtn.setBounds(865, 526, 85, 26);
    formantLockBtn.setBounds(955, 526, 60, 26);
    pitchKnob.setBounds(867, 573, 64, 103);
    formantKnob.setBounds(940, 573, 64, 103);
    loadBtn.setBounds(1019, 526, 57, 26);
    saveBtn.setBounds(1082, 526, 57, 26);
    dragHandle.setBounds(1019, 560, 120, 66);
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
    panel.setBounds(0, 0, ChronozPanel::kWidth, ChronozPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
