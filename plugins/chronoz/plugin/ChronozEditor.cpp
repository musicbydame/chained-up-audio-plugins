#include "ChronozEditor.h"
#include "ChainedUpWindow.h"

#include <algorithm>
#include <cmath>

using namespace juce;

namespace {
const String kDot = String::fromUTF8("  \xc2\xb7  ");
const StringArray kAudioExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf" };
} // namespace

// ------------------------------------------------------------------------------------ widgets

CzKnob::CzKnob(const String& caption, CzAPVTS& state, const char* id, const String& tip)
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
    label.setBorderSize({});
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void CzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(16));
    slider.setBounds(r);
}

CzField::CzField(const String& caption, CzAPVTS& state, const char* id, const String& tip, int captionWidth)
    : captionW(captionWidth), slider(Slider::LinearBar, Slider::TextBoxLeft), attachment(state, id, slider) {
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setJustificationType(Justification::centredLeft);
    label.setBorderSize({});
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void CzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    slider.setBounds(r);
}

CzToggle::CzToggle(const String& text, CzAPVTS& state, const char* id, const String& tip)
    : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

CzTabs::CzTabs(CzAPVTS& state, const char* id, const StringArray& labels, const String& tip)
    : attachment(*state.getParameter(id), [this](float v) {
          const int sel = roundToInt(v);
          for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState(i == sel, dontSendNotification);
      }, state.undoManager) {
    for (int i = 0; i < labels.size(); ++i) {
        auto* b = tabs.add(new TextButton(labels[i]));
        b->getProperties().set("tab", true);
        b->setColour(TextButton::buttonOnColourId, Cua::purple);
        b->setTooltip(tip);
        b->onClick = [this, i] { attachment.setValueAsCompleteGesture((float) i); };
        addAndMakeVisible(b);
    }
    attachment.sendInitialUpdate();
}

void CzTabs::resized() {
    const int n = tabs.size(), gap = 4;
    const int w = (getWidth() - gap * (n - 1)) / jmax(1, n);
    for (int i = 0; i < n; ++i)
        tabs[i]->setBounds(i * (w + gap), 0, i == n - 1 ? getWidth() - i * (w + gap) : w, getHeight());
}

CzCombo::CzCombo(CzAPVTS& state, const char* id, const String& tip) : attachment(state, id, box) {
    box.addItemList(state.getParameter(id)->getAllValueStrings(), 1);
    box.setSelectedItemIndex(roundToInt(state.getRawParameterValue(id)->load()), dontSendNotification);
    box.setTooltip(tip);
    addAndMakeVisible(box);
}

CzCard::CzCard(const String& t) : title(t) {}

void CzCard::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    Cua::paintCard(g, r);
    Cua::paintHeading(g, title, Rectangle<float>(12.0f, 7.0f, (float) jmax(120, getWidth() - headerW - 24), 22.0f),
                      Justification::centredLeft, 17.5f);
}

void CzCard::resized() {
    if (header != nullptr) header->setBounds(getWidth() - 10 - headerW, 7, headerW, 22);
}

// ------------------------------------------------------------------------------------ drag handle

void CzDragHandle::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool ready = isEnabled() && proc.hasVocal() && !proc.isBusy();
    g.setColour(dragging ? Cua::purpleLo : Cua::well);
    g.fillRoundedRectangle(r, Cua::kR);
    g.setColour(ready ? (dragging ? Cua::purpleHi : Cua::lineHi) : Cua::line);
    g.drawRoundedRectangle(r, Cua::kR, 1.0f);

    // 6-dot grip icon
    g.setColour(ready ? Cua::purple : Cua::faint);
    const float gx = 16.0f, gy = r.getCentreY() - 5.5f;
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col)
            g.fillEllipse(gx + (float) col * 5.0f, gy + (float) row * 4.5f, 2.6f, 2.6f);

    g.setColour(ready ? Cua::ink : Cua::faint);
    g.setFont(ChainedUpLookAndFeel::font(12.5f));
    const String text = proc.isBusy() ? "warping..."
                      : ready ? "drag warped vocal into Live"
                              : "drop an acapella to warp";
    g.drawText(text, r.withTrimmedLeft(30.0f).withTrimmedRight(10.0f), Justification::centred);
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

WarpView::WarpView(ChronozAudioProcessor& p) : proc(p) {}

Rectangle<float> WarpView::headerArea() const { return { 10.0f, 8.0f, (float) getWidth() - 20.0f, 24.0f }; }
Rectangle<float> WarpView::rulerArea() const  { return { 10.0f, 36.0f, (float) getWidth() - 20.0f, 22.0f }; }
Rectangle<float> WarpView::overviewArea() const {
    return totalBeats() > 32.0 ? Rectangle<float>(10.0f, (float) getHeight() - 28.0f, (float) getWidth() - 20.0f, 20.0f)
                               : Rectangle<float>();
}
Rectangle<float> WarpView::waveArea() const {
    const float top = 58.0f;
    const float bot = totalBeats() > 32.0 ? (float) getHeight() - 34.0f : (float) getHeight() - 10.0f;
    return { 10.0f, top, (float) getWidth() - 20.0f, jmax(40.0f, bot - top) };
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
        // Easier to grab in the ruler; near pin line in waveform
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
    const double pb = proc.uiState().playing.load(std::memory_order_relaxed)
        ? proc.uiState().playheadBeat.load(std::memory_order_relaxed) : -1.0;
    if (ser != lastSerial || std::abs(pb - lastPlayBeat) > 0.005) {
        lastSerial = ser;
        lastPlayBeat = pb;
        // Auto-follow page during playback
        if (pb >= 0.0 && totalBeats() > 32.0) {
            const int targetPage = (int) (pb / 32.0);
            if (targetPage != page) page = targetPage;
        }
        repaint();
    }
}

void WarpView::paint(Graphics& g) {
    const auto bounds = getLocalBounds().toFloat();
    Cua::paintWell(g, bounds);

    const auto hdr = headerArea();
    const auto ruler = rulerArea();
    const auto wave = waveArea();
    const auto& d = proc.displayData();

    // Header info strip
    if (proc.hasVocal()) {
        g.setFont(ChainedUpLookAndFeel::font(13.0f, true));
        g.setColour(Cua::ink);
        const String title = proc.vocalName() + kDot + String(d.effectiveSourceBpm, 1) + " -> " + String(d.targetBpm, 1) + " BPM"
                           + kDot + String(roundToInt(d.totalBeats / 4.0)) + " bars";
        g.drawText(title, hdr.withTrimmedRight(170.0f), Justification::centredLeft, true);

        // Lock badge chip on right
        const Rectangle<float> chip(hdr.getRight() - 160.0f, hdr.getY() + 2.0f, 160.0f, 20.0f);
        if (proc.isBusy()) {
            Cua::paintChip(g, chip, Cua::warn, "WARPING...");
        } else {
            const String badge = "LOCKED" + kDot + String(d.postErrMs, 1) + " ms";
            Cua::paintChip(g, chip, Cua::ok, badge);
        }
    } else {
        g.setFont(ChainedUpLookAndFeel::font(12.5f));
        g.setColour(Cua::dim);
        g.drawText("NO VOCAL LOADED", hdr, Justification::centredLeft);
    }

    // Ruler background
    g.setColour(Cua::side.withAlpha(0.75f));
    g.fillRect(ruler);
    g.setColour(Cua::line);
    g.drawHorizontalLine(roundToInt(ruler.getBottom()), ruler.getX(), ruler.getRight());

    // Beat & bar grid lines
    const double startB = viewStartBeat();
    const double visB = viewBeats();
    const double endB = startB + visB;
    const int firstBeat = (int) std::floor(startB);
    const int lastBeat = (int) std::ceil(endB);

    for (int b = firstBeat; b <= lastBeat; ++b) {
        const float x = xForBeat((double) b);
        if (x < wave.getX() - 1.0f || x > wave.getRight() + 1.0f) continue;
        const bool isBar = (b % 4) == 0;
        g.setColour(isBar ? Cua::gridMaj : Cua::grid);
        g.drawVerticalLine(roundToInt(x), wave.getY(), wave.getBottom());

        // Subdivision ticks (8th notes)
        if (visB <= 16.0 && b < lastBeat) {
            const float xHalf = xForBeat((double) b + 0.5);
            g.setColour(Cua::grid.withAlpha(0.45f));
            g.drawVerticalLine(roundToInt(xHalf), wave.getY(), wave.getBottom());
        }

        if (isBar && x + 16.0f <= ruler.getRight()) {
            g.setColour(Cua::dim);
            g.setFont(Cua::mono(11.0f));
            g.drawText(String(b / 4 + 1), Rectangle<float>(x + 4.0f, ruler.getY(), 28.0f, ruler.getHeight()),
                       Justification::centredLeft);
        }
    }

    // Center zero line
    const float midY = wave.getCentreY();
    g.setColour(Cua::grid);
    g.drawHorizontalLine(roundToInt(midY), wave.getX(), wave.getRight());

    // Empty state
    if (!proc.hasVocal()) {
        g.setColour(dropHover ? Cua::purple : Cua::dim);
        g.setFont(Cua::display(22.0f));
        g.drawText("DROP ANY ACAPELLA HERE", wave.withTrimmedBottom(24.0f), Justification::centred);
        g.setColour(Cua::faint);
        g.setFont(ChainedUpLookAndFeel::font(12.5f));
        g.drawText("WAV · AIFF · FLAC · MP3 · M4A  —  auto-detects BPM, locks P-centers to the metronome, drag straight into Live",
                   wave.withTrimmedTop(30.0f), Justification::centred);
        if (dropHover) {
            g.setColour(Cua::purple);
            g.drawRoundedRectangle(bounds.reduced(2.0f), Cua::kR, 2.0f);
        }
        return;
    }

    // Warped stereo waveform
    const int nBins = (int) d.waveLo.size();
    if (nBins > 0) {
        const double tb = totalBeats();
        const float halfH = wave.getHeight() * 0.44f;
        Path fillPath;
        const int x0 = roundToInt(wave.getX());
        const int x1 = roundToInt(wave.getRight());
        const int wPx = jmax(1, x1 - x0);

        std::vector<float> topY((size_t) wPx, midY), botY((size_t) wPx, midY);
        for (int px = 0; px < wPx; ++px) {
            const double b = beatForX((float) (x0 + px));
            const double norm = b / jmax(1.0, tb);
            if (norm < 0.0 || norm >= 1.0) continue;
            const int bi = jlimit(0, nBins - 1, (int) (norm * nBins));
            topY[(size_t) px] = midY - d.waveHi[(size_t) bi] * halfH;
            botY[(size_t) px] = midY - d.waveLo[(size_t) bi] * halfH;
        }

        fillPath.startNewSubPath((float) x0, topY[0]);
        for (int px = 1; px < wPx; ++px) fillPath.lineTo((float) (x0 + px), topY[(size_t) px]);
        for (int px = wPx - 1; px >= 0; --px) fillPath.lineTo((float) (x0 + px), botY[(size_t) px]);
        fillPath.closeSubPath();

        g.setColour(Cua::purple.withAlpha(0.72f));
        g.fillPath(fillPath);
        g.setColour(Cua::purpleHi.withAlpha(0.85f));
        g.strokePath(fillPath, PathStrokeType(1.0f));
    }

    // Detected P-center dots along bottom of wave
    g.setColour(Cua::alt.withAlpha(0.75f));
    for (double ob : d.onsetBeats) {
        if (ob < startB || ob > endB) continue;
        const float ox = xForBeat(ob);
        g.fillEllipse(ox - 2.0f, wave.getBottom() - 6.0f, 4.0f, 4.0f);
    }

    // Interactive Warp Markers
    for (int i = 0; i < (int) d.markers.size(); ++i) {
        const auto& m = d.markers[(size_t) i];
        const double b = (i == draggingMarker) ? dragBeatPreview : m.targetBeat;
        if (b < startB - 0.05 || b > endB + 0.05) continue;
        const float mx = xForBeat(b);
        const bool active = (i == hoveredMarker || i == draggingMarker);
        const bool pinned = m.userEdited || m.locked;

        const Colour pinCol = active ? Cua::ink : (pinned ? Cua::refTone : Cua::purpleHi.withAlpha(0.55f));
        g.setColour(pinCol.withAlpha(active ? 0.95f : (pinned ? 0.72f : 0.35f)));
        g.drawVerticalLine(roundToInt(mx), ruler.getBottom(), wave.getBottom());

        // Diamond marker head in ruler
        const float cy = ruler.getCentreY();
        const float sz = active ? 5.5f : (pinned ? 4.5f : 3.2f);
        Path diamond;
        diamond.startNewSubPath(mx, cy - sz);
        diamond.lineTo(mx + sz, cy);
        diamond.lineTo(mx, cy + sz);
        diamond.lineTo(mx - sz, cy);
        diamond.closeSubPath();
        g.setColour(pinCol);
        g.fillPath(diamond);
    }

    // Playhead
    if (lastPlayBeat >= startB && lastPlayBeat <= endB) {
        const float px = xForBeat(lastPlayBeat);
        g.setColour(Cua::ink.withAlpha(0.22f));
        g.fillRect(px - 3.0f, ruler.getY(), 6.0f, wave.getBottom() - ruler.getY());
        g.setColour(Cua::ink);
        g.drawVerticalLine(roundToInt(px), ruler.getY(), wave.getBottom());
    }

    // Overview strip for long acapellas (> 8 bars)
    const auto ov = overviewArea();
    if (!ov.isEmpty()) {
        g.setColour(Cua::side);
        g.fillRoundedRectangle(ov, Cua::kR);
        const double tb = totalBeats();
        const float rx0 = ov.getX() + (float) (startB / tb) * ov.getWidth();
        const float rw = (float) (visB / tb) * ov.getWidth();
        g.setColour(Cua::purple.withAlpha(0.45f));
        g.fillRoundedRectangle(rx0, ov.getY() + 2.0f, rw, ov.getHeight() - 4.0f, Cua::kR);
        g.setColour(Cua::purpleHi);
        g.drawRoundedRectangle(rx0, ov.getY() + 2.0f, rw, ov.getHeight() - 4.0f, Cua::kR, 1.0f);
    }

    if (dropHover) {
        g.setColour(Cua::purple);
        g.drawRoundedRectangle(bounds.reduced(2.0f), Cua::kR, 2.0f);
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

    // Click waveform to seek playhead!
    if (waveArea().contains(pt) || rulerArea().contains(pt)) {
        const double b = jlimit(0.0, totalBeats(), beatForX(pt.x));
        proc.seekBeat(b);
        repaint();
    }
}

void WarpView::mouseDrag(const MouseEvent& e) {
    if (draggingMarker < 0) return;
    double b = jlimit(0.0, totalBeats(), beatForX(e.position.x));
    // Snap to 1/16 grid unless Alt/Option is held for free micro-timing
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
      clickBtn("CLICK", p.apvts, CzIds::metronome, "Built-in metronome click to verify vocal lock"),
      loopBtn("LOOP", p.apvts, CzIds::loop, "Loop warped vocal cleanly on bar boundaries"),
      dawSyncBtn("SYNC", p.apvts, CzIds::dawSync, "Lock target BPM and playback to your DAW transport"),
      targetBpmField("TARGET", p.apvts, CzIds::targetBpm, "Target BPM (used when DAW Sync is off)", 56),
      bpmModeCombo(p.apvts, CzIds::bpmMode, "Auto-detect source BPM or enter it manually"),
      sourceBpmField("", p.apvts, CzIds::sourceBpm, "Manual source BPM override", 0),
      bpmMultTabs(p.apvts, CzIds::bpmMult,
                  StringArray { String::fromUTF8("\xc2\xbd\xc3\x97"), String::fromUTF8("1\xc3\x97"), String::fromUTF8("2\xc3\x97") },
                  "Half-time, normal, or double-time tempo interpretation"),
      engineCombo(p.apvts, CzIds::engine, "Vocal Pro (phase-locked + crisp consonants), Solo (WSOLA), Complex (stacks/reverb)"),
      gridSnapCombo(p.apvts, CzIds::gridSnap, "Rhythmic grid lock mode for vocal P-centers"),
      tightenKnob("TIGHTEN", p.apvts, CzIds::tighten, "100% locks every phrase dead-on the metronome; lower keeps human pocket"),
      transientsKnob("TRANSIENTS", p.apvts, CzIds::transients, "Preserves crisp consonants and plosive attacks without smearing"),
      swingKnob("SWING", p.apvts, CzIds::swing, "Adds 16th-note house/MPC swing to snapped off-beats"),
      phaseKnob("PHASE", p.apvts, CzIds::phaseNudge, "Shifts Bar 1.1.1 alignment in beats"),
      view(p),
      pitchEnableBtn("ON", p.apvts, CzIds::pitchEnable, "Enable optional pitch & formant shifting (off = pure time-warp only)"),
      formantLockBtn("LOCK", p.apvts, CzIds::preserveFormant, "Preserve natural vocal formants when shifting pitch"),
      pitchKnob("PITCH", p.apvts, CzIds::pitch, "Optional pitch shift in semitones (0 st leaves key untouched)"),
      formantKnob("FORMANT", p.apvts, CzIds::formant, "Optional vocal formant shift in semitones"),
      dragHandle(p),
      bypassBtn("BYPASS", p.apvts, CzIds::bypass, "Bypass CHRONOZ playback"),
      clickLevelField("CLICK", p.apvts, CzIds::clickLevel, "Metronome click level", 44),
      outputField("OUT", p.apvts, CzIds::output, "Warped vocal output gain", 34) {
    setLookAndFeel(&laf);
    Cua::addListener(this);
    proc.stateChanged.addChangeListener(this);

    addAndMakeVisible(finishPicker);
    addAndMakeVisible(presets);

    playBtn.setTooltip("Preview warped vocal at target BPM");
    playBtn.onClick = [this] { proc.togglePreview(); };
    addAndMakeVisible(playBtn);
    addAndMakeVisible(clickBtn);
    addAndMakeVisible(loopBtn);

    // Sidebar cards
    tempoCard.setHeader(&dawSyncBtn, 58);
    addAndMakeVisible(tempoCard);
    addAndMakeVisible(targetBpmField);
    addAndMakeVisible(bpmModeCombo);
    addAndMakeVisible(sourceBpmField);
    addAndMakeVisible(bpmMultTabs);

    tempoReadout.setFont(Cua::mono(11.5f));
    tempoReadout.setColour(Label::textColourId, Cua::dim);
    tempoReadout.setColour(Label::backgroundColourId, Cua::well);
    tempoReadout.setJustificationType(Justification::centred);
    addAndMakeVisible(tempoReadout);

    warpCard.setHeader(&engineCombo, 108);
    addAndMakeVisible(warpCard);
    gridLabel.setText("GRID", dontSendNotification);
    gridLabel.setFont(ChainedUpLookAndFeel::caption());
    gridLabel.setColour(Label::textColourId, Cua::dim);
    gridLabel.setBorderSize({});
    addAndMakeVisible(gridLabel);
    addAndMakeVisible(gridSnapCombo);
    addAndMakeVisible(tightenKnob);
    addAndMakeVisible(transientsKnob);
    addAndMakeVisible(swingKnob);
    addAndMakeVisible(phaseKnob);

    // Display
    view.onEmptyClick = [this] { openFileChooser(); };
    addAndMakeVisible(view);

    // Bottom cards
    addAndMakeVisible(nudgeCard);
    nudgeBack16.onClick = [this] { proc.nudgePhase(-0.25); };
    nudgeFwd16.onClick = [this] { proc.nudgePhase(0.25); };
    nudgeBackBeat.onClick = [this] { proc.nudgePhase(-1.0); };
    nudgeFwdBeat.onClick = [this] { proc.nudgePhase(1.0); };
    resetMarkersBtn.onClick = [this] { proc.resetUserMarkers(); };
    for (auto* b : { &nudgeBack16, &nudgeFwd16, &nudgeBackBeat, &nudgeFwdBeat, &resetMarkersBtn }) {
        addAndMakeVisible(*b);
    }

    pitchCard.setHeader(&pitchEnableBtn, 44);
    addAndMakeVisible(pitchCard);
    addAndMakeVisible(formantLockBtn);
    addAndMakeVisible(pitchKnob);
    addAndMakeVisible(formantKnob);

    addAndMakeVisible(exportCard);
    loadBtn.onClick = [this] { openFileChooser(); };
    saveBtn.onClick = [this] { saveWavDialog(); };
    addAndMakeVisible(loadBtn);
    addAndMakeVisible(saveBtn);
    addAndMakeVisible(dragHandle);

    // Bottom bar
    addAndMakeVisible(bypassBtn);
    statusLabel.setFont(ChainedUpLookAndFeel::font(12.0f));
    statusLabel.setColour(Label::textColourId, Cua::dim);
    statusLabel.setJustificationType(Justification::centredLeft);
    addAndMakeVisible(statusLabel);
    addAndMakeVisible(clickLevelField);
    addAndMakeVisible(outputField);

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
                transientNote = "Saved " + f.getFileName();
                transientNoteAt = Time::getMillisecondCounterHiRes();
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

void ChronozPanel::timerCallback() {
    const bool ready = proc.hasVocal() && !proc.isBusy();
    const bool playing = proc.isPreviewPlaying();
    playBtn.setEnabled(ready);
    playBtn.setButtonText(playing ? "STOP" : "PLAY");
    playBtn.setToggleState(playing, dontSendNotification);
    saveBtn.setEnabled(ready);
    dragHandle.setEnabled(ready);

    const bool dawSync = proc.apvts.getRawParameterValue(CzIds::dawSync)->load() > 0.5f;
    targetBpmField.setEnabled(!dawSync);
    const bool manualSrc = roundToInt(proc.apvts.getRawParameterValue(CzIds::bpmMode)->load()) == 1;
    sourceBpmField.setEnabled(manualSrc);

    const bool pitchOn = proc.apvts.getRawParameterValue(CzIds::pitchEnable)->load() > 0.5f;
    pitchKnob.setEnabled(pitchOn);
    formantKnob.setEnabled(pitchOn);
    formantLockBtn.setEnabled(pitchOn);

    const auto& d = proc.displayData();
    if (proc.hasVocal()) {
        const String srcStr = String(d.effectiveSourceBpm, 1);
        const String tgtStr = String(proc.activeTargetBpm(), 1);
        tempoReadout.setText(srcStr + " -> " + tgtStr + " BPM" + (dawSync ? "  (DAW)" : ""), dontSendNotification);
    } else {
        tempoReadout.setText("Target " + String(proc.activeTargetBpm(), 1) + " BPM" + (dawSync ? "  (DAW)" : ""), dontSendNotification);
    }

    const bool fresh = transientNote.isNotEmpty() && Time::getMillisecondCounterHiRes() - transientNoteAt < 4000.0;
    const String st = fresh ? transientNote
                    : proc.lastError().isNotEmpty() ? proc.lastError()
                    : proc.isBusy() ? String("Analyzing P-centers & warping vocal...")
                    : proc.hasVocal() ? (proc.vocalName() + kDot + String(d.markers.size()) + " warp pins" + kDot + "drag handle to drop in Live")
                                      : String("Drop any acapella anywhere on CHRONOZ");
    statusLabel.setText(st, dontSendNotification);
    statusLabel.setColour(Label::textColourId, proc.lastError().isNotEmpty() && !fresh ? Cua::warn : Cua::dim);

    // Group slider drags into single undo transactions
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 4) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

void ChronozPanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), kSide);
    Cua::paintBrand(g, "CHRONOZ", "auto vocal warper", 20.0f, kSide);
    Cua::paintMakerMark(g, Rectangle<float>(16.0f, (float) getHeight() - 46.0f, (float) kSide - 32.0f, 30.0f));

    g.setColour(Cua::line);
    g.drawRoundedRectangle(view.getBounds().toFloat().expanded(1.0f), Cua::kR, 1.0f);
}

void ChronozPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(kSide));
    const int W = getWidth(), H = getHeight();

    // ---- Left sidebar ----
    tempoCard.setBounds(14, 72, 222, 224);
    targetBpmField.setBounds(26, 108, 198, 26);
    bpmModeCombo.setBounds(26, 142, 74, 26);
    sourceBpmField.setBounds(106, 142, 118, 26);
    bpmMultTabs.setBounds(26, 176, 198, 24);
    tempoReadout.setBounds(26, 210, 198, 30);
    // Keep extra breathing room inside tempoCard (210+30=240 inside 72+224=296)
    // Actually center the controls cleanly in tempoCard:
    targetBpmField.setBounds(26, 110, 198, 28);
    bpmModeCombo.setBounds(26, 148, 72, 26);
    sourceBpmField.setBounds(104, 148, 120, 26);
    bpmMultTabs.setBounds(26, 184, 198, 26);
    tempoReadout.setBounds(26, 220, 198, 30);

    warpCard.setBounds(14, 304, 222, 276);
    gridLabel.setBounds(26, 338, 42, 24);
    gridSnapCombo.setBounds(70, 338, 154, 24);
    tightenKnob.setBounds(26, 368, 92, 92);
    transientsKnob.setBounds(132, 368, 92, 92);
    swingKnob.setBounds(26, 464, 92, 92);
    phaseKnob.setBounds(132, 464, 92, 92);

    // ---- Top bar ----
    presets.setBounds(266, 16, presets.preferredWidth(), 30);
    playBtn.setBounds(W - 16 - 88, 16, 88, 28);
    clickBtn.setBounds(playBtn.getX() - 8 - 72, 16, 72, 28);
    loopBtn.setBounds(clickBtn.getX() - 8 - 64, 16, 64, 28);

    // ---- Central WarpView ----
    const int mainW = W - 16 - 266;
    const int by = H - 16 - 30;
    const int cardsH = 140;
    const int cardsY = by - 14 - cardsH;
    view.setBounds(266, 60, mainW, cardsY - 10 - 60);

    // ---- Bottom cards row ----
    const int nudgeW = 220;
    const int pitchW = 258;
    const int exportW = mainW - nudgeW - pitchW - 16;

    nudgeCard.setBounds(266, cardsY, nudgeW, cardsH);
    const int nx = nudgeCard.getX() + 12;
    const int nw = (nudgeW - 24 - 8) / 2;
    nudgeBack16.setBounds(nx, cardsY + 38, nw, 26);
    nudgeFwd16.setBounds(nx + nw + 8, cardsY + 38, nw, 26);
    nudgeBackBeat.setBounds(nx, cardsY + 70, nw, 26);
    nudgeFwdBeat.setBounds(nx + nw + 8, cardsY + 70, nw, 26);
    resetMarkersBtn.setBounds(nx, cardsY + 102, nudgeW - 24, 26);

    pitchCard.setBounds(nudgeCard.getRight() + 8, cardsY, pitchW, cardsH);
    formantLockBtn.setBounds(pitchCard.getRight() - 10 - 44 - 6 - 50, cardsY + 7, 50, 22);
    pitchKnob.setBounds(pitchCard.getX() + 26, cardsY + 42, 92, 92);
    formantKnob.setBounds(pitchCard.getX() + 140, cardsY + 42, 92, 92);

    exportCard.setBounds(pitchCard.getRight() + 8, cardsY, exportW, cardsH);
    const int ex = exportCard.getX() + 12;
    const int ew = (exportW - 24 - 8) / 2;
    loadBtn.setBounds(ex, cardsY + 38, ew, 28);
    saveBtn.setBounds(ex + ew + 8, cardsY + 38, ew, 28);
    dragHandle.setBounds(ex, cardsY + 76, exportW - 24, 50);

    // ---- Bottom strip ----
    bypassBtn.setBounds(266, by, 84, 30);
    outputField.setBounds(W - 16 - 138, by, 138, 30);
    clickLevelField.setBounds(outputField.getX() - 10 - 136, by, 136, 30);
    statusLabel.setBounds(bypassBtn.getRight() + 12, by, clickLevelField.getX() - bypassBtn.getRight() - 22, 30);
}

// ------------------------------------------------------------------------------------ ChronozEditor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800;
} // namespace

ChronozEditor::ChronozEditor(ChronozAudioProcessor& p)
    : AudioProcessorEditor(p), proc(p), panel(p), licenseOverlay("chronoz", "CHRONOZ") {
    addAndMakeVisible(panel);
#if !defined(CHRONOZ_SNAPSHOT_BUILD)
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
#endif

    int w = ChronozPanel::kWidth, h = ChronozPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0);
    const int savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) {
        w = savedW;
        h = cua::heightFor(savedW, ChronozPanel::kWidth, ChronozPanel::kHeight);
    }
    cua::lockAspect(*this, ChronozPanel::kWidth, ChronozPanel::kHeight, kMinW);
    setSize(w, h);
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
