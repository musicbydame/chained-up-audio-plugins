#include "GyzeEditor.h"
#include "ChainedUpWindow.h"

#include <algorithm>
#include <cmath>

// ------------------------------------------------------------------------------------ shared widgets

GzKnob::GzKnob(const juce::String& caption, GzAPVTS& state, const char* id, const juce::String& tip)
    : attachment(state, id, slider) {
    slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 64, 18);
    slider.setTooltip(tip);
    addAndMakeVisible(slider);

    label.setText(caption, juce::dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(juce::Label::textColourId, Cua::dim);
    label.setJustificationType(juce::Justification::centred);
    addAndMakeVisible(label);
}

void GzKnob::setCaption(const juce::String& text) {
    if (label.getText() != text)
        label.setText(text, juce::dontSendNotification);
}

void GzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(16));
    r.removeFromTop(2);
    slider.setBounds(r);
}

GzCombo::GzCombo(GzAPVTS& state, const char* id, const juce::String& tip)
    : attachment(state, id, box) {
    if (auto* ch = dynamic_cast<juce::AudioParameterChoice*>(state.getParameter(id))) {
        box.addItemList(ch->choices, 1);
        box.setSelectedId(ch->getIndex() + 1, juce::dontSendNotification);
    }
    box.setTooltip(tip);
    addAndMakeVisible(box);
}

GzToggle::GzToggle(const juce::String& text, GzAPVTS& state, const char* id, const juce::String& tip)
    : juce::TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

GzCard::GzCard(const juce::String& t) : title(t) {
    setInterceptsMouseClicks(false, true);
}

void GzCard::paint(juce::Graphics& g) {
    Cua::paintCard(g, getLocalBounds().toFloat(), title.isNotEmpty());
    if (title.isNotEmpty())
        Cua::paintHeading(g, title, juce::Rectangle<float>(12.0f, 6.0f, (float) getWidth() - 24.0f, 22.0f),
                          juce::Justification::centredLeft, 15.5f);
}

// ------------------------------------------------------------------------------------ PatternView

PatternView::PatternView(GyzeAudioProcessor& processor) : proc(processor) {
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
}

PatternView::GridMetrics PatternView::computeMetrics() const {
    GridMetrics m;
    m.well = getLocalBounds().toFloat();
    m.header = m.well.withHeight(24.0f);
    m.rail = juce::Rectangle<float>(m.well.getX(), m.header.getBottom(), 44.0f, m.well.getHeight() - m.header.getHeight());
    m.grid = juce::Rectangle<float>(m.rail.getRight(), m.header.getBottom(),
                                    m.well.getRight() - m.rail.getRight() - 6.0f,
                                    m.well.getHeight() - m.header.getHeight() - 16.0f);

    const auto& pat = proc.pattern();
    const auto gp = proc.currentGenParams();
    m.totalSteps = std::max(16, pat.bars * 16);

    const int baseOct = gp.baseOctaveMidi();
    int lo = baseOct + gp.key - 2;
    int hi = baseOct + gp.key + gp.rangeOctaves * 12 + 2;
    for (const auto& n : pat.notes) {
        lo = std::min(lo, n.midi - 2);
        hi = std::max(hi, n.midi + 2);
    }
    if (dragKind == DragKind::PitchDrag) {
        lo = std::min(lo, dragPreviewMidi - 2);
        hi = std::max(hi, dragPreviewMidi + 2);
    }
    lo = std::clamp(lo, 24, 72);
    hi = std::clamp(hi, lo + 14, 96);
    m.loMidi = lo;
    m.hiMidi = hi;
    m.stepW = m.grid.getWidth() / (float) m.totalSteps;
    m.rowH = m.grid.getHeight() / (float) (m.hiMidi - m.loMidi + 1);
    return m;
}

float PatternView::GridMetrics::xForBeat(double beat) const {
    return grid.getX() + (float) (beat * 4.0) * stepW;
}

float PatternView::GridMetrics::yForMidi(int midi) const {
    return grid.getBottom() - (float) (midi - loMidi + 1) * rowH;
}

int PatternView::GridMetrics::stepAtX(float x) const {
    return juce::jlimit(0, totalSteps - 1, (int) std::floor((x - grid.getX()) / std::max(1.0f, stepW)));
}

int PatternView::GridMetrics::midiAtY(float y) const {
    const int offset = (int) std::floor((grid.getBottom() - y) / std::max(1.0f, rowH));
    return juce::jlimit(loMidi, hiMidi, loMidi + offset);
}

juce::Rectangle<float> PatternView::GridMetrics::rectForNote(const gyze::BassNote& n) const {
    const float x = xForBeat(n.startBeat);
    const float w = std::max(8.0f, (float) (n.lengthBeats * 4.0) * stepW);
    const float y = yForMidi(n.midi);
    const float h = std::max(6.0f, rowH - 1.5f);
    return { x + 0.5f, y + 0.75f, w - 1.0f, h };
}

int PatternView::findNoteAt(juce::Point<float> pt, bool* onRightEdge) const {
    const auto m = computeMetrics();
    const auto& notes = proc.pattern().notes;
    for (int i = (int) notes.size() - 1; i >= 0; --i) {
        const auto r = m.rectForNote(notes[(size_t) i]).expanded(1.0f, 2.0f);
        if (r.contains(pt)) {
            if (onRightEdge != nullptr)
                *onRightEdge = (pt.x >= r.getRight() - 9.0f && r.getWidth() >= 14.0f);
            return i;
        }
    }
    if (onRightEdge != nullptr) *onRightEdge = false;
    return -1;
}

int PatternView::findSuppressedStepAt(juce::Point<float> pt) const {
    const auto m = computeMetrics();
    if (!m.grid.contains(pt)) return -1;
    const int step = m.stepAtX(pt.x);
    for (const auto& k : proc.keptNotesCopy())
        if (k.suppressed && k.step == step) return step;
    return -1;
}

void PatternView::tick() {
    const int ser = proc.serial();
    const double beat = proc.playBeat();
    if (ser != lastSerial || std::abs(beat - lastBeat) > 0.01) {
        lastSerial = ser;
        lastBeat = beat;
        repaint();
    }
}

void PatternView::paint(juce::Graphics& g) {
    const auto m = computeMetrics();
    const auto& pat = proc.pattern();
    const auto gp = proc.currentGenParams();

    // Recessed well backdrop
    Cua::paintWell(g, m.well);

    // Header strip (bar labels + interaction legend)
    g.setColour(Cua::raised.withAlpha(0.75f));
    g.fillRect(m.header.reduced(1.0f, 1.0f));
    g.setColour(Cua::line);
    g.drawHorizontalLine((int) m.header.getBottom(), m.well.getX() + 1.0f, m.well.getRight() - 1.0f);

    // Left pitch rail background
    g.setColour(Cua::side.withAlpha(0.75f));
    g.fillRect(juce::Rectangle<float>(m.rail.getX() + 1.0f, m.header.getBottom(), m.rail.getWidth() - 1.0f, m.well.getBottom() - m.header.getBottom() - 1.0f));
    g.setColour(Cua::line);
    g.drawVerticalLine((int) m.rail.getRight(), m.header.getY() + 1.0f, m.well.getBottom() - 1.0f);

    // Scale row shading + pitch rail labels
    const int keyPc = gp.key;
    g.setFont(Cua::mono(10.0f));
    for (int midi = m.loMidi; midi <= m.hiMidi; ++midi) {
        const float y = m.yForMidi(midi);
        const bool isRoot = (gyze::pcOf(midi) == keyPc);
        const bool inScale = gyze::isInScale(midi, keyPc, gp.scale);

        if (isRoot) {
            g.setColour(Cua::purple.withAlpha(0.11f));
            g.fillRect(m.grid.getX(), y, m.grid.getWidth(), m.rowH);
        } else if (inScale) {
            g.setColour(Cua::ink.withAlpha(0.025f));
            g.fillRect(m.grid.getX(), y, m.grid.getWidth(), m.rowH);
        }

        // Horizontal subtle octave/root dividers
        if (gyze::pcOf(midi) == 0 || isRoot) {
            g.setColour(isRoot ? Cua::purple.withAlpha(0.28f) : Cua::grid.withAlpha(0.6f));
            g.drawHorizontalLine((int) (y + m.rowH), m.grid.getX(), m.grid.getRight());
        }

        // Left rail label for roots and C octaves (or hovered note)
        const bool showLabel = isRoot || gyze::pcOf(midi) == 0 || (midi == hoverCellMidi && hoverNoteIdx >= 0);
        if (showLabel && m.rowH >= 5.0f) {
            g.setColour(isRoot ? Cua::purpleHi : Cua::dim);
            const auto noteName = juce::String(gyze::midiNoteName(midi));
            g.drawText(noteName, juce::Rectangle<float>(m.rail.getX() + 3.0f, y - 2.0f, m.rail.getWidth() - 6.0f, std::max(11.0f, m.rowH + 4.0f)),
                       juce::Justification::centredRight, false);
        }
    }

    // Vertical step / beat / bar grid lines + kick pocket markers
    for (int s = 0; s <= m.totalSteps; ++s) {
        const float x = m.grid.getX() + (float) s * m.stepW;
        const bool isBar = (s % 16 == 0);
        const bool isBeat = (s % 4 == 0);

        if (isBar && s < m.totalSteps) {
            const int barNum = s / 16 + 1;
            g.setColour(Cua::dim);
            g.setFont(Cua::mono(10.5f));
            g.drawText("BAR " + juce::String(barNum),
                       juce::Rectangle<float>(x + 5.0f, m.header.getY(), 54.0f, m.header.getHeight()),
                       juce::Justification::centredLeft, false);
        }

        // Kick-pocket highlight lane on beats 1, 2, 3, 4 (step % 4 == 0)
        if (isBeat && s < m.totalSteps) {
            g.setColour(Cua::alt.withAlpha(isBar ? 0.06f : 0.035f));
            g.fillRect(x, m.grid.getY(), m.stepW, m.grid.getHeight());
            // Small "K" kick marker on bottom rail
            g.setColour(Cua::alt.withAlpha(0.55f));
            g.fillRect(x + 1.0f, m.grid.getBottom() + 3.0f, std::max(3.0f, m.stepW * 0.45f), 3.0f);
        }

        g.setColour(isBar ? Cua::lineHi : (isBeat ? Cua::gridMaj : Cua::grid.withAlpha(0.65f)));
        g.drawVerticalLine((int) std::round(x), isBar ? m.header.getY() + 1.0f : m.grid.getY(), m.grid.getBottom());
    }

    // Top-right subtle editing legend inside header
    g.setFont(Cua::mono(9.5f));
    g.setColour(Cua::faint);
    const auto dot = juce::String::fromUTF8("  \xc2\xb7  ");
    g.drawText("CLICK: LOCK" + dot + "DBL-CLICK: ADD" + dot + "DRAG: PITCH/LEN" + dot + "ALT: SLIDE" + dot + "R-CLICK: DEL",
               juce::Rectangle<float>(m.grid.getX() + 60.0f, m.header.getY(), m.grid.getWidth() - 64.0f, m.header.getHeight()),
               juce::Justification::centredRight, false);

    // Draw suppressed steps as subtle X markers on bottom rail
    const auto kept = proc.keptNotesCopy();
    for (const auto& k : kept) {
        if (!k.suppressed || k.step < 0 || k.step >= m.totalSteps) continue;
        const float cx = m.grid.getX() + ((float) k.step + 0.5f) * m.stepW;
        const float cy = m.grid.getBottom() + 8.0f;
        g.setColour(Cua::warn.withAlpha(0.75f));
        g.drawLine(cx - 3.0f, cy - 3.0f, cx + 3.0f, cy + 3.0f, 1.3f);
        g.drawLine(cx - 3.0f, cy + 3.0f, cx + 3.0f, cy - 3.0f, 1.3f);
    }

    // Draw notes + leading-edge slide stubs
    for (int i = 0; i < (int) pat.notes.size(); ++i) {
        gyze::BassNote n = pat.notes[(size_t) i];
        const bool isDragged = (dragKind == DragKind::PitchDrag || dragKind == DragKind::LengthDrag)
                            && n.step == dragOriginalNote.step;
        if (isDragged) {
            if (dragKind == DragKind::PitchDrag) n.midi = dragPreviewMidi;
            if (dragKind == DragKind::LengthDrag) n.lengthBeats = dragPreviewLen;
        }

        const auto nr = m.rectForNote(n);

        // Slide connector curve from previous note into this note
        if (n.slide && i > 0) {
            const auto& prev = pat.notes[(size_t) (i - 1)];
            const auto pr = m.rectForNote(prev);
            const float x0 = pr.getRight() - 2.0f;
            const float y0 = pr.getCentreY();
            const float x1 = nr.getX() + 1.0f;
            const float y1 = nr.getCentreY();
            const float mx = (x0 + x1) * 0.5f;
            juce::Path ramp;
            ramp.startNewSubPath(x0, y0);
            ramp.cubicTo(mx, y0, mx, y1, x1, y1);
            g.setColour(Cua::alt.withAlpha(0.28f));
            g.strokePath(ramp, juce::PathStrokeType(5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(Cua::alt.withAlpha(0.92f));
            g.strokePath(ramp, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const bool hovered = (i == hoverNoteIdx) || isDragged;
        const float velAlpha = 0.72f + 0.28f * juce::jlimit(0.0f, 1.0f, n.velocity);

        if (n.locked || isDragged) {
            // Kept / user-edited note: crisp bone white fill + glowing accent rim
            g.setColour(Cua::ink.withAlpha(hovered ? 1.0f : 0.94f));
            g.fillRoundedRectangle(nr, 2.5f);
            g.setColour(Cua::purpleHi);
            g.drawRoundedRectangle(nr, 2.5f, 1.5f);
            // Tiny lock pip on left edge
            g.setColour(Cua::purple);
            g.fillRect(nr.getX() + 2.0f, nr.getY() + 2.0f, 3.0f, std::max(2.0f, nr.getHeight() - 4.0f));
        } else {
            // Generated note: finish accent gradient
            juce::ColourGradient grad(Cua::purpleHi.withAlpha(velAlpha), nr.getTopLeft(),
                                      Cua::purpleLo.withAlpha(velAlpha), nr.getBottomLeft(), false);
            g.setGradientFill(grad);
            g.fillRoundedRectangle(nr, 2.5f);
            g.setColour(hovered ? Cua::ink.withAlpha(0.9f) : Cua::purpleHi.withAlpha(0.75f));
            g.drawRoundedRectangle(nr, 2.5f, hovered ? 1.4f : 0.8f);
        }

        // Slide badge tick on leading edge
        if (n.slide) {
            g.setColour(Cua::alt);
            g.fillRoundedRectangle(nr.getX() - 2.0f, nr.getY() + 1.0f, 4.0f, std::max(3.0f, nr.getHeight() - 2.0f), 1.0f);
        }

        // Right-edge resize handle affordance on hover
        if (hovered && nr.getWidth() >= 14.0f) {
            g.setColour((hoverEdge || dragKind == DragKind::LengthDrag) ? Cua::alt : Cua::ink.withAlpha(0.55f));
            g.fillRect(nr.getRight() - 3.5f, nr.getY() + 2.0f, 2.0f, std::max(2.0f, nr.getHeight() - 4.0f));
        }

        // Note pitch text inside wide-enough notes
        if (nr.getWidth() >= 28.0f && nr.getHeight() >= 10.0f) {
            g.setFont(Cua::mono(9.0f));
            g.setColour((n.locked || isDragged) ? Cua::well : Cua::onAccent);
            g.drawText(gyze::midiNoteName(n.midi), nr.reduced(5.0f, 0.0f), juce::Justification::centredLeft, false);
        }
    }

    // Floating pitch/length pill during active drag edit
    if (dragKind == DragKind::PitchDrag || dragKind == DragKind::LengthDrag) {
        juce::String pill;
        if (dragKind == DragKind::PitchDrag)
            pill = "PITCH  " + juce::String(gyze::midiNoteName(dragPreviewMidi)) + "  (MIDI " + juce::String(dragPreviewMidi) + ")";
        else
            pill = "GATE  " + juce::String(dragPreviewLen * 4.0, 2) + " STEPS";

        const auto pr = juce::Rectangle<float>(m.grid.getX() + 10.0f, m.grid.getY() + 8.0f, 168.0f, 22.0f);
        g.setColour(Cua::side.withAlpha(0.95f));
        g.fillRoundedRectangle(pr, 3.0f);
        g.setColour(Cua::purpleHi);
        g.drawRoundedRectangle(pr, 3.0f, 1.0f);
        g.setFont(Cua::mono(10.5f));
        g.setColour(Cua::ink);
        g.drawText(pill, pr, juce::Justification::centred, false);
    }

    // Live playhead cursor
    const double beat = proc.playBeat();
    if (beat >= 0.0 && pat.loopBeats > 0.0) {
        const double wrapped = std::fmod(beat, pat.loopBeats);
        const float px = m.xForBeat(wrapped);
        if (px >= m.grid.getX() && px <= m.grid.getRight()) {
            g.setColour(Cua::purpleHi.withAlpha(0.28f));
            g.fillRect(px - 3.0f, m.grid.getY(), 6.0f, m.grid.getHeight());
            g.setColour(Cua::ink);
            g.drawVerticalLine((int) std::round(px), m.header.getBottom(), m.grid.getBottom());
            // Playhead top triangle
            juce::Path tri;
            tri.addTriangle(px - 4.5f, m.header.getBottom(), px + 4.5f, m.header.getBottom(), px, m.header.getBottom() + 6.0f);
            g.fillPath(tri);
        }
    }

    // External MIDI file drop overlay
    if (dropHover) {
        g.setColour(Cua::purple.withAlpha(0.22f));
        g.fillRoundedRectangle(m.well.reduced(2.0f), Cua::kR);
        g.setColour(Cua::purpleHi);
        g.drawRoundedRectangle(m.well.reduced(2.0f), Cua::kR, 2.0f);
        g.setFont(Cua::display(24.0f));
        g.setColour(Cua::ink);
        g.drawText("DROP .MID FOR FROM MIDI MODE", m.grid, juce::Justification::centred, false);
    }
}

void PatternView::mouseMove(const juce::MouseEvent& e) {
    const auto pt = e.position;
    bool edge = false;
    const int idx = findNoteAt(pt, &edge);
    const auto m = computeMetrics();
    const int cStep = m.grid.contains(pt) ? m.stepAtX(pt.x) : -1;
    const int cMidi = m.grid.contains(pt) ? m.midiAtY(pt.y) : -1;

    if (idx != hoverNoteIdx || edge != hoverEdge || cStep != hoverCellStep || cMidi != hoverCellMidi) {
        hoverNoteIdx = idx;
        hoverEdge = edge;
        hoverCellStep = cStep;
        hoverCellMidi = cMidi;
        if (idx >= 0 && edge) setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        else if (idx >= 0) setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        else setMouseCursor(juce::MouseCursor::PointingHandCursor);
        repaint();
    }
}

void PatternView::mouseExit(const juce::MouseEvent&) {
    hoverNoteIdx = -1;
    hoverEdge = false;
    hoverCellStep = -1;
    hoverCellMidi = -1;
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    repaint();
}

void PatternView::mouseDown(const juce::MouseEvent& e) {
    dragKind = DragKind::None;
    dragStartPt = e.position;
    dragDidExternalExport = false;

    bool onEdge = false;
    const int idx = findNoteAt(e.position, &onEdge);

    // Right-click: delete/suppress step (or restore if clicking a suppressed step)
    if (e.mods.isRightButtonDown()) {
        if (idx >= 0) {
            proc.suppressStep(proc.pattern().notes[(size_t) idx].step);
        } else {
            const int supStep = findSuppressedStepAt(e.position);
            if (supStep >= 0) proc.suppressStep(supStep); // toggles suppression off
        }
        return;
    }

    if (idx >= 0) {
        const auto& n = proc.pattern().notes[(size_t) idx];
        // Alt/Option + Click: toggle slide stub immediately
        if (e.mods.isAltDown()) {
            proc.toggleSlideStep(n.step);
            return;
        }
        dragOriginalNote = n;
        dragPreviewMidi = n.midi;
        dragPreviewLen = n.lengthBeats;
        dragKind = onEdge ? DragKind::LengthDrag : DragKind::PendingNote;
    } else {
        dragKind = DragKind::BackgroundDrag;
    }
}

void PatternView::mouseDrag(const juce::MouseEvent& e) {
    if (dragKind == DragKind::None) return;
    const auto delta = e.position - dragStartPt;
    const auto m = computeMetrics();

    if (dragKind == DragKind::PendingNote) {
        if (std::abs(delta.y) > 4.0f) {
            dragKind = DragKind::PitchDrag;
        } else if (std::abs(delta.x) > 8.0f) {
            dragKind = DragKind::LengthDrag;
        }
    }

    if (dragKind == DragKind::PitchDrag) {
        const auto gp = proc.currentGenParams();
        const int rawMidi = m.midiAtY(e.position.y);
        const int snapped = e.mods.isShiftDown()
                          ? juce::jlimit(24, 96, rawMidi)
                          : gyze::snapToScale(rawMidi, gp.key, gp.scale, 24, 96);
        if (snapped != dragPreviewMidi) {
            dragPreviewMidi = snapped;
            repaint();
        }
    } else if (dragKind == DragKind::LengthDrag) {
        const double rawBeats = (double) (e.position.x - m.xForBeat(dragOriginalNote.startBeat)) / std::max(1.0f, m.stepW) * 0.25;
        // Snap to 1/32-note (0.125 beat) increments for tight house bass gate control
        const double snapped = std::clamp(std::round(rawBeats / 0.125) * 0.125, 0.125, 4.0);
        if (std::abs(snapped - dragPreviewLen) > 1e-4) {
            dragPreviewLen = snapped;
            repaint();
        }
    } else if (dragKind == DragKind::BackgroundDrag && !dragDidExternalExport) {
        if (delta.getDistanceFromOrigin() > 7.0f && onRequestExternalMidiDrag) {
            dragDidExternalExport = true;
            dragKind = DragKind::None;
            onRequestExternalMidiDrag();
        }
    }
}

void PatternView::mouseUp(const juce::MouseEvent&) {
    if (dragKind == DragKind::PendingNote) {
        // Pure click without drag -> toggle lock/keep on this note
        proc.toggleLockStep(dragOriginalNote.step);
    } else if (dragKind == DragKind::PitchDrag) {
        if (dragPreviewMidi != dragOriginalNote.midi) {
            proc.addOrEditNote(dragOriginalNote.step, dragPreviewMidi, dragOriginalNote.lengthBeats,
                               dragOriginalNote.slide, false, "Transpose Note");
        }
    } else if (dragKind == DragKind::LengthDrag) {
        if (std::abs(dragPreviewLen - dragOriginalNote.lengthBeats) > 1e-3) {
            proc.addOrEditNote(dragOriginalNote.step, dragOriginalNote.midi, dragPreviewLen,
                               dragOriginalNote.slide, true, "Resize Note Length");
        }
    }
    dragKind = DragKind::None;
    repaint();
}

void PatternView::mouseDoubleClick(const juce::MouseEvent& e) {
    if (e.mods.isRightButtonDown()) return;
    const auto m = computeMetrics();
    if (!m.grid.contains(e.position)) return;
    if (findNoteAt(e.position) >= 0) return;

    const int step = m.stepAtX(e.position.x);
    const int rawMidi = m.midiAtY(e.position.y);
    const auto gp = proc.currentGenParams();
    const int midi = e.mods.isShiftDown() ? juce::jlimit(24, 96, rawMidi)
                                          : gyze::snapToScale(rawMidi, gp.key, gp.scale, 24, 96);
    proc.addOrEditNote(step, midi, 0.20, false, false, "Add Note");
}

juce::String PatternView::getTooltip() {
    if (hoverNoteIdx >= 0 && hoverNoteIdx < (int) proc.pattern().notes.size()) {
        const auto& n = proc.pattern().notes[(size_t) hoverNoteIdx];
        juce::String t = juce::String(gyze::midiNoteName(n.midi))
                       + "  (Step " + juce::String(n.step + 1)
                       + ", Gate " + juce::String(n.lengthBeats * 4.0, 1) + " steps";
        if (n.slide) t << ", Slide";
        if (n.locked) t << ", LOCKED";
        t << ") — Click to lock, drag vertically for pitch (Shift=chromatic), drag right edge for gate, Alt+Click for slide, Right-Click to delete.";
        return t;
    }
    return "Double-click empty grid to add a locked note. Drag background to export .mid to your DAW, or drop any .mid file here for FROM MIDI mode.";
}

// ------------------------------------------------------------------------------------ GyzePanel

GyzePanel::GyzePanel(GyzeAudioProcessor& processor)
    : proc(processor),
      presets(proc.presetManager(), &proc.undo),
      styleBox(proc.apvts, GzIds::style, "Bassline genre style engine (changes rhythm, pitch pool, and phrasing)."),
      keyBox(proc.apvts, GzIds::key, "Musical key root."),
      scaleBox(proc.apvts, GzIds::scale, "Musical scale (Minor, Phrygian, Dorian, Harmonic Minor, Pentatonic, Major)."),
      octaveBox(proc.apvts, GzIds::octave, "Base generation octave (Ableton/Yamaha standard: C3 = MIDI 60)."),
      rangeBox(proc.apvts, GzIds::range, "Pitch range above the base octave (1, 2, or 3 octaves)."),
      dragOctaveBox(proc.apvts, GzIds::dragOctave, "Output octave applied when exporting or dragging .mid clips (Ableton C3 = MIDI 60)."),
      bypassBtn("BYPASS", proc.apvts, GzIds::bypass, "Bypass GYZE output."),
      patternView(proc),
      densityKnob("DENSITY", proc.apvts, GzIds::density, "Notes per bar — smoothly adds/removes notes without changing existing placements."),
      lengthKnob("LENGTH", proc.apvts, GzIds::length, "Note gate duration from punchy staccato plucks to full legato holds."),
      slideKnob("SLIDE", proc.apvts, GzIds::slide, "Probability of overlapping mono-legato slides between consecutive notes."),
      swingKnob("SWING", proc.apvts, GzIds::swing, "16th-note swing shuffle applied to odd 16th slots (up to 66.7% triplet)."),
      varyKnob("VARY", proc.apvts, GzIds::vary, "FROM MIDI variation intensity: 0% = original clip, 100% = bold re-interpretation."),
      drumsBtn("DRUMS", proc.apvts, GzIds::drums, "Toggle built-in 909-style house drum reference groove during preview."),
      soundBox(proc.apvts, GzIds::sound, "Internal preview bass voice (mono legato with true portamento glide)."),
      bassLevelKnob("BASS", proc.apvts, GzIds::bassLevel, "Internal preview bass synth volume."),
      drumsLevelKnob("DRUMS", proc.apvts, GzIds::drumsLevel, "Internal preview reference drum groove volume.") {

    setLookAndFeel(&lnf);
    setWantsKeyboardFocus(proc.wantsSpacebar());

    addAndMakeVisible(finishPicker);
    addAndMakeVisible(presets);

    // Sidebar cards
    addAndMakeVisible(styleCard);
    addAndMakeVisible(pitchCard);
    addAndMakeVisible(exportCard);

    styleCard.addAndMakeVisible(styleBox);
    styleCard.addAndMakeVisible(rollBtn);
    styleCard.addAndMakeVisible(importClearBtn);

    rollBtn.setClickingTogglesState(false);
    rollBtn.setToggleState(true, juce::dontSendNotification);
    rollBtn.setTooltip("Roll a fresh bassline seed (locked notes stay pinned).");
    rollBtn.onClick = [this] { proc.rollNewSeed(); };

    importClearBtn.setTooltip("Import a .mid bassline clip for FROM MIDI mode (or clear active import).");
    importClearBtn.onClick = [this] {
        if (proc.isFromMidi()) proc.clearImportedMidi();
        else browseImportMidi();
    };

    pitchCard.addAndMakeVisible(keyBox);
    pitchCard.addAndMakeVisible(scaleBox);
    pitchCard.addAndMakeVisible(octaveBox);
    pitchCard.addAndMakeVisible(rangeBox);
    pitchCard.addAndMakeVisible(dragOctaveBox);

    auto setupBarBtn = [this](juce::TextButton& b, int choiceIdx, const char* tip) {
        b.setClickingTogglesState(false);
        b.setTooltip(tip);
        b.onClick = [this, choiceIdx] {
            if (auto* p = proc.apvts.getParameter(GzIds::bars))
                p->setValueNotifyingHost(p->convertTo0to1((float) choiceIdx));
        };
        pitchCard.addAndMakeVisible(b);
    };
    setupBarBtn(bars1Btn, 0, "1-bar bassline loop (16 steps).");
    setupBarBtn(bars2Btn, 1, "2-bar bassline loop with A-B turnaround (32 steps).");
    setupBarBtn(bars4Btn, 2, "4-bar bassline loop with A-A-A-B phrasing (64 steps).");

    exportCard.addAndMakeVisible(dragMidiBtn);
    exportCard.addAndMakeVisible(saveMidiBtn);
    exportCard.addAndMakeVisible(bypassBtn);

    dragMidiBtn.setTooltip("Drag this button directly onto an Ableton / DAW MIDI track to drop the clip.");
    dragMidiBtn.addMouseListener(this, false);

    saveMidiBtn.setTooltip("Save the current bassline to ~/Music/Chained Up Audio/GYZE/.");
    saveMidiBtn.onClick = [this] {
        const auto f = proc.exportMidi(false);
        if (f.existsAsFile()) showToast("SAVED  " + f.getFileName());
        else showToast("MIDI EXPORT FAILED");
    };

    // Seed toolbar strip
    addAndMakeVisible(seedCard);
    seedEditor.setMultiLine(false);
    seedEditor.setReturnKeyStartsNewLine(false);
    seedEditor.setInputRestrictions(6, "0123456789");
    seedEditor.setJustification(juce::Justification::centred);
    seedEditor.setFont(Cua::mono(13.0f));
    seedEditor.setColour(juce::TextEditor::backgroundColourId, Cua::well);
    seedEditor.setColour(juce::TextEditor::textColourId, Cua::ink);
    seedEditor.setColour(juce::TextEditor::outlineColourId, Cua::lineHi);
    seedEditor.setColour(juce::TextEditor::focusedOutlineColourId, Cua::purpleHi);
    seedEditor.setTooltip("Deterministic pattern seed (1..999999). Type any number and press Enter.");
    seedEditor.onReturnKey = [this] { commitSeedText(); unfocusAllComponents(); };
    seedEditor.onFocusLost = [this] { commitSeedText(); };
    seedEditor.onEscapeKey = [this] {
        seedEditor.setText(juce::String(proc.currentSeed()), juce::dontSendNotification);
        unfocusAllComponents();
    };
    seedCard.addAndMakeVisible(seedEditor);

    histBackBtn.setTooltip("Previous rolled bassline in this session.");
    histBackBtn.onClick = [this] { proc.historyBack(); };
    histFwdBtn.setTooltip("Next rolled bassline in this session.");
    histFwdBtn.onClick = [this] { proc.historyForward(); };
    seedCard.addAndMakeVisible(histBackBtn);
    seedCard.addAndMakeVisible(histFwdBtn);

    starBtn.setTooltip("Save or remove current bassline from per-machine Favorites.");
    starBtn.onClick = [this] {
        const bool on = proc.toggleStarCurrent();
        showToast(on ? "SAVED TO FAVORITES" : "REMOVED FROM FAVORITES");
    };
    seedCard.addAndMakeVisible(starBtn);

    savedBtn.setTooltip("Open your per-machine saved favorite basslines.");
    savedBtn.onClick = [this] { showFavoritesMenu(); };
    seedCard.addAndMakeVisible(savedBtn);

    clearLocksBtn.setTooltip("Clear all locked/edited/deleted notes on the grid.");
    clearLocksBtn.onClick = [this] { proc.clearAllLocks(); };
    seedCard.addAndMakeVisible(clearLocksBtn);

    if (!proc.isFxMode()) {
        muteBtn.setClickingTogglesState(false);
        muteBtn.setTooltip("Mute preview audio without resetting the preview clock.");
        muteBtn.onClick = [this] { proc.togglePreviewMuted(); };
        seedCard.addAndMakeVisible(muteBtn);
    }

    // Center interactive piano roll
    patternView.onRequestExternalMidiDrag = [this] { startExternalMidiDrag(); };
    addAndMakeVisible(patternView);

    // Bottom Groove Card
    addAndMakeVisible(grooveCard);
    grooveCard.addAndMakeVisible(densityKnob);
    grooveCard.addAndMakeVisible(varyKnob);
    grooveCard.addAndMakeVisible(lengthKnob);
    grooveCard.addAndMakeVisible(slideKnob);
    grooveCard.addAndMakeVisible(swingKnob);

    if (!proc.isFxMode()) {
        addAndMakeVisible(previewCard);
        previewBtn.setTooltip("Toggle built-in preview playback (Spacebar). Restarts at Bar 1 Beat 1.");
        previewBtn.onClick = [this] { proc.togglePreviewPlaying(); };
        previewCard.addAndMakeVisible(previewBtn);
        previewCard.addAndMakeVisible(drumsBtn);
        previewCard.addAndMakeVisible(soundBox);

        addAndMakeVisible(levelsCard);
        levelsCard.addAndMakeVisible(bassLevelKnob);
        levelsCard.addAndMakeVisible(drumsLevelKnob);
    } else {
        addAndMakeVisible(fxInfoCard);
    }

    proc.changed.addChangeListener(this);
    syncUiFromProcessor();
    startTimerHz(15);
}

GyzePanel::~GyzePanel() {
    stopTimer();
    proc.changed.removeChangeListener(this);
    dragMidiBtn.removeMouseListener(this);
    chooser.reset();
    setLookAndFeel(nullptr);
}

void GyzePanel::paintSidebarCaption(juce::Graphics& g, const juce::String& text, int x, int y, int w) const {
    g.setFont(ChainedUpLookAndFeel::caption());
    g.setColour(Cua::dim);
    g.drawText(text, x, y, w, 14, juce::Justification::centredLeft, false);
}

void GyzePanel::paint(juce::Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), kSideW);
    Cua::paintBrand(g, proc.isFxMode() ? "GYZE FX" : "GYZE", "HOUSE BASSLINE GENERATOR", 20.0f, kSideW);

    // Top bar status summary left of PresetBar
    const auto dot = juce::String::fromUTF8("  \xc2\xb7  ");
    const auto gp = proc.currentGenParams();
    const auto& pat = proc.pattern();
    juce::String topLine;
    if (proc.isFromMidi()) {
        topLine << "FROM MIDI" << dot << proc.importedMidiName().toUpperCase();
    } else {
        topLine << gyze::styleInfo(gp.style).name << dot
                << gyze::keyName(gp.key) << " " << gyze::scaleName(gp.scale)
                << dot << (int) pat.notes.size() << " NOTES";
    }
    g.setFont(Cua::mono(11.5f));
    g.setColour(proc.isFromMidi() ? Cua::refTone : Cua::dim);
    g.drawText(topLine, juce::Rectangle<int>(268, 16, 380, 28), juce::Justification::centredLeft, true);

    // Bottom maker mark & optional toast message
    if (toastMsg.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() < toastUntilMs) {
        g.setFont(Cua::mono(11.0f));
        g.setColour(Cua::purpleHi);
        g.drawText(toastMsg, juce::Rectangle<int>(268, 638, 300, 22), juce::Justification::centredLeft, true);
        Cua::paintMakerMark(g, juce::Rectangle<float>(580.0f, 636.0f, 522.0f, 26.0f));
    } else {
        Cua::paintMakerMark(g, juce::Rectangle<float>(268.0f, 636.0f, 834.0f, 26.0f));
    }
}

void GyzePanel::paintOverChildren(juce::Graphics& g) {
    const auto dot = juce::String::fromUTF8("  \xc2\xb7  ");
    const auto sdot = juce::String::fromUTF8(" \xc2\xb7 ");

    // Sidebar card micro-captions (painted crisply above combos)
    const auto pc = pitchCard.getBounds();
    paintSidebarCaption(g, "KEY", pc.getX() + 12, pc.getY() + 32, 68);
    paintSidebarCaption(g, "SCALE", pc.getX() + 86, pc.getY() + 32, 116);
    paintSidebarCaption(g, "OCTAVE", pc.getX() + 12, pc.getY() + 86, 92);
    paintSidebarCaption(g, "RANGE", pc.getX() + 110, pc.getY() + 86, 92);
    paintSidebarCaption(g, "BARS", pc.getX() + 12, pc.getY() + 140, 190);
    paintSidebarCaption(g, "DRAG OCTAVE", pc.getX() + 12, pc.getY() + 194, 190);

    const auto ec = exportCard.getBounds();
    g.setFont(Cua::mono(9.5f));
    g.setColour(Cua::faint);
    g.drawText("DRAG TO DAW" + sdot + "DROP .MID ON GRID",
               juce::Rectangle<int>(ec.getX() + 10, ec.getY() + 102, ec.getWidth() - 20, 16),
               juce::Justification::centred, false);

    // Seed card left label & middle info / FX host lamp
    const auto sc = seedCard.getBounds();
    g.setFont(ChainedUpLookAndFeel::caption());
    g.setColour(Cua::dim);
    g.drawText("SEED", sc.getX() + 12, sc.getY() + 10, 42, 28, juce::Justification::centredLeft, false);

    const int histTotal = proc.historySize();
    const int histPos = proc.historyPosition();
    const juce::String histText = "HIST " + juce::String(histPos) + "/" + juce::String(histTotal)
                                + dot + juce::String(juce::roundToInt(proc.bpmNow())) + " BPM";
    g.setFont(Cua::mono(10.5f));
    g.setColour(Cua::faint);
    g.drawText(histText, juce::Rectangle<int>(sc.getX() + 332, sc.getY() + 10, 220, 28), juce::Justification::centredLeft, false);

    if (proc.isFxMode()) {
        const bool playing = proc.isHostPlaying();
        Cua::paintChip(g, juce::Rectangle<float>((float) (sc.getRight() - 148), (float) (sc.getY() + 10), 136.0f, 28.0f),
                       playing ? Cua::ok : Cua::dim,
                       playing ? "HOST PLAYING" : "HOST STOPPED");

        // FX routing info card contents
        const auto fx = fxInfoCard.getBounds();
        Cua::paintChip(g, juce::Rectangle<float>((float) (fx.getX() + 14), (float) (fx.getY() + 36), (float) (fx.getWidth() - 28), 28.0f),
                       playing ? Cua::ok : Cua::purple,
                       playing ? ("SYNCED TO DAW TRANSPORT" + dot + juce::String(proc.bpmNow(), 1) + " BPM")
                               : "READY - PRESS PLAY IN DAW TO STREAM MIDI");

        g.setFont(Cua::mono(11.0f));
        g.setColour(Cua::ink);
        g.drawText("ABLETON LIVE:  Track 2 MIDI From -> GYZE FX (Post FX)",
                   juce::Rectangle<int>(fx.getX() + 14, fx.getY() + 74, fx.getWidth() - 28, 18),
                   juce::Justification::centredLeft, true);
        g.setColour(Cua::dim);
        g.drawText("LOGIC PRO:     Insert GYZE FX in MIDI FX slot above synth",
                   juce::Rectangle<int>(fx.getX() + 14, fx.getY() + 96, fx.getWidth() - 28, 18),
                   juce::Justification::centredLeft, true);
        g.setFont(Cua::mono(10.0f));
        g.setColour(Cua::faint);
        g.drawText("MANUAL MIDI PASS-THROUGH ACTIVE" + dot + "OUT CH 1" + dot + "SPACEBAR UNCAPTURED",
                   juce::Rectangle<int>(fx.getX() + 14, fx.getY() + 124, fx.getWidth() - 28, 18),
                   juce::Justification::centredLeft, true);
    }
}

void GyzePanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(kSideW, 20));
    presets.setBounds(1102 - presets.preferredWidth(), 16, presets.preferredWidth(), 28);

    // ---- Sidebar (x = 18..232, w = 214)
    styleCard.setBounds(18, 78, 214, 112);
    styleBox.setBounds(12, 34, 190, 28);
    rollBtn.setBounds(12, 70, 110, 28);
    importClearBtn.setBounds(128, 70, 74, 28);

    pitchCard.setBounds(18, 202, 214, 260);
    keyBox.setBounds(12, 48, 68, 28);
    scaleBox.setBounds(86, 48, 116, 28);
    octaveBox.setBounds(12, 102, 92, 28);
    rangeBox.setBounds(110, 102, 92, 28);
    bars1Btn.setBounds(12, 156, 60, 28);
    bars2Btn.setBounds(77, 156, 60, 28);
    bars4Btn.setBounds(142, 156, 60, 28);
    dragOctaveBox.setBounds(12, 210, 190, 28);

    exportCard.setBounds(18, 474, 214, 128);
    dragMidiBtn.setBounds(12, 34, 190, 28);
    saveMidiBtn.setBounds(12, 68, 112, 28);
    bypassBtn.setBounds(130, 68, 72, 28);

    // ---- Seed strip (x = 268..1102, w = 834, h = 48)
    seedCard.setBounds(268, 56, 834, 48);
    seedEditor.setBounds(56, 10, 86, 28);
    histBackBtn.setBounds(148, 10, 28, 28);
    histFwdBtn.setBounds(180, 10, 28, 28);
    starBtn.setBounds(214, 10, 48, 28);
    savedBtn.setBounds(268, 10, 58, 28);

    const int rightEdge = proc.isFxMode() ? (834 - 156) : (834 - 84);
    clearLocksBtn.setBounds(rightEdge - 116, 10, 110, 28);
    if (!proc.isFxMode())
        muteBtn.setBounds(834 - 78, 10, 66, 28);

    // ---- Interactive 16th-Grid Piano Roll
    patternView.setBounds(268, 116, 834, 336);

    // ---- Bottom Row (y = 464..622, h = 158)
    grooveCard.setBounds(268, 464, 420, 158);
    // 4 uniform 86x106 knobs symmetrically centered in 420px (left=20, right=20, gap=12)
    const int kW = 86, kH = 106, kGap = 12, kY = 38;
    densityKnob.setBounds(20, kY, kW, kH);
    varyKnob.setBounds(20, kY, kW, kH);
    lengthKnob.setBounds(20 + (kW + kGap) * 1, kY, kW, kH);
    slideKnob.setBounds(20 + (kW + kGap) * 2, kY, kW, kH);
    swingKnob.setBounds(20 + (kW + kGap) * 3, kY, kW, kH);

    if (!proc.isFxMode()) {
        previewCard.setBounds(700, 464, 186, 158);
        previewBtn.setBounds(12, 36, 162, 28);
        drumsBtn.setBounds(12, 74, 162, 28);
        soundBox.setBounds(12, 112, 162, 28);

        levelsCard.setBounds(898, 464, 204, 158);
        // 2 uniform 86x106 knobs symmetrically centered in 204px (left=10, right=10, gap=12)
        bassLevelKnob.setBounds(10, kY, kW, kH);
        drumsLevelKnob.setBounds(10 + kW + kGap, kY, kW, kH);
    } else {
        fxInfoCard.setBounds(700, 464, 402, 158);
    }
}

void GyzePanel::syncUiFromProcessor() {
    const bool fromMidi = proc.isFromMidi();
    densityKnob.setVisible(!fromMidi);
    varyKnob.setVisible(fromMidi);

    styleBox.setEnabled(!fromMidi);
    importClearBtn.setButtonText(fromMidi ? "CLEAR" : "IMPORT");
    importClearBtn.setToggleState(fromMidi, juce::dontSendNotification);
    if (fromMidi) importClearBtn.setColour(juce::TextButton::buttonOnColourId, Cua::warn);
    else importClearBtn.removeColour(juce::TextButton::buttonOnColourId);

    // Seed box (only update when user is not actively typing)
    if (!seedEditor.hasKeyboardFocus(true)) {
        const auto sText = juce::String(proc.currentSeed());
        if (seedEditor.getText() != sText)
            seedEditor.setText(sText, juce::dontSendNotification);
    }

    histBackBtn.setEnabled(proc.canHistoryBack());
    histFwdBtn.setEnabled(proc.canHistoryForward());

    const bool starred = proc.isCurrentStarred();
    starBtn.setButtonText(starred ? "STAR*" : "STAR");
    starBtn.setToggleState(starred, juce::dontSendNotification);

    const int nLocked = proc.lockedCount();
    clearLocksBtn.setVisible(nLocked > 0);
    if (nLocked > 0)
        clearLocksBtn.setButtonText(juce::String(nLocked) + " LOCKED X");

    // Bars segmented buttons use Chained Up finish accent via toggle state
    const int barsChoice = juce::roundToInt(proc.apvts.getRawParameterValue(GzIds::bars)->load());
    bars1Btn.setToggleState(barsChoice == 0, juce::dontSendNotification);
    bars2Btn.setToggleState(barsChoice == 1, juce::dontSendNotification);
    bars4Btn.setToggleState(barsChoice == 2, juce::dontSendNotification);

    if (!proc.isFxMode()) {
        const bool playing = proc.isPreviewPlaying();
        previewBtn.setButtonText(playing ? "STOP" : "PREVIEW");
        previewBtn.setToggleState(playing, juce::dontSendNotification);

        const bool muted = proc.isPreviewMuted();
        muteBtn.setButtonText(muted ? "MUTED" : "MUTE");
        muteBtn.setToggleState(muted, juce::dontSendNotification);
        if (muted) muteBtn.setColour(juce::TextButton::buttonOnColourId, Cua::warn);
        else muteBtn.removeColour(juce::TextButton::buttonOnColourId);
    }

    // Primary ROLL call-to-action always wears the active finish accent
    rollBtn.setToggleState(true, juce::dontSendNotification);

    if (proc.lastError().isNotEmpty())
        showToast(proc.lastError().toUpperCase());
}

void GyzePanel::changeListenerCallback(juce::ChangeBroadcaster*) {
    syncUiFromProcessor();
    patternView.tick();
    repaint();
}

void GyzePanel::timerCallback() {
    syncUiFromProcessor();
    if (toastMsg.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() >= toastUntilMs) {
        toastMsg.clear();
        repaint();
    }
    if (proc.isFxMode())
        repaint();
}

void GyzePanel::refresh() {
    syncUiFromProcessor();
    patternView.tick();
    repaint();
}

bool GyzePanel::keyPressed(const juce::KeyPress& key) {
    if (seedEditor.hasKeyboardFocus(true)) return false;

    if (key == juce::KeyPress::spaceKey && proc.wantsSpacebar()) {
        proc.togglePreviewPlaying();
        return true;
    }
    if (key.getModifiers().isCommandDown() && (key.getKeyCode() == 'z' || key.getKeyCode() == 'Z')) {
        if (key.getModifiers().isShiftDown()) proc.undo.redo();
        else proc.undo.undo();
        return true;
    }
    return false;
}

void GyzePanel::commitSeedText() {
    const int val = seedEditor.getText().trim().getIntValue();
    if (val >= 1 && val <= 999999) {
        proc.setSeed((uint32_t) val, true);
    } else {
        seedEditor.setText(juce::String(proc.currentSeed()), juce::dontSendNotification);
    }
}

void GyzePanel::showToast(const juce::String& text) {
    toastMsg = text;
    toastUntilMs = juce::Time::getMillisecondCounterHiRes() + 3000.0;
    repaint();
}

void GyzePanel::startExternalMidiDrag() {
    const auto f = proc.exportMidi(true);
    if (!f.existsAsFile()) {
        showToast("MIDI EXPORT FAILED");
        return;
    }
    isDraggingOut = true;
    showToast("DRAGGING  " + f.getFileName());
    performExternalDragDropOfFiles(
        juce::StringArray { f.getFullPathName() }, false, this,
        [safe = juce::Component::SafePointer<GyzePanel>(this)] {
            if (safe != nullptr) safe->isDraggingOut = false;
        });
}

void GyzePanel::browseImportMidi() {
    chooser = std::make_unique<juce::FileChooser>("Import MIDI Bassline (.mid)", juce::File(), "*.mid;*.midi");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe = juce::Component::SafePointer<GyzePanel>(this)](const juce::FileChooser& fc) {
                             if (safe == nullptr) return;
                             const auto res = fc.getResult();
                             if (res.existsAsFile()) {
                                 if (safe->proc.importMidiFile(res))
                                     safe->showToast("LOADED  " + res.getFileName());
                             }
                         });
}

void GyzePanel::showFavoritesMenu() {
    proc.favorites().reload();
    const auto& items = proc.favorites().entries();
    juce::PopupMenu menu;
    if (items.empty()) {
        menu.addItem(9999, "No saved favorites yet — click STAR to save", false, false);
    } else {
        for (int i = 0; i < (int) items.size(); ++i)
            menu.addItem(i + 1, items[(size_t) i].name);
        menu.addSeparator();
        juce::PopupMenu delMenu;
        for (int i = 0; i < (int) items.size(); ++i)
            delMenu.addItem(1000 + i + 1, "Remove: " + items[(size_t) i].name);
        menu.addSubMenu("Remove Favorite", delMenu);
    }

    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(savedBtn),
                       [safe = juce::Component::SafePointer<GyzePanel>(this)](int choice) {
                           if (safe == nullptr || choice <= 0 || choice == 9999) return;
                           if (choice >= 1001) {
                               safe->proc.favorites().removeAt(choice - 1001);
                               safe->syncUiFromProcessor();
                           } else {
                               safe->proc.loadFavorite(choice - 1);
                               safe->showToast("LOADED FAVORITE");
                           }
                       });
}

// Mouse listener forwarding for DRAG MIDI OUT button
void GyzePanel::mouseDown(const juce::MouseEvent& e) {
    if (e.eventComponent == &dragMidiBtn) {
        dragBtnStarted = false;
        dragBtnDownPos = e.getScreenPosition();
    }
}

void GyzePanel::mouseDrag(const juce::MouseEvent& e) {
    if (e.eventComponent == &dragMidiBtn && !dragBtnStarted) {
        if (e.getScreenPosition().getDistanceFrom(dragBtnDownPos) > 5) {
            dragBtnStarted = true;
            startExternalMidiDrag();
        }
    }
}

void GyzePanel::mouseUp(const juce::MouseEvent& e) {
    if (e.eventComponent == &dragMidiBtn && !dragBtnStarted) {
        showToast("DRAG BUTTON ONTO A DAW MIDI TRACK");
    }
    dragBtnStarted = false;
}

bool GyzePanel::isInterestedInFileDrag(const juce::StringArray& files) {
    // Double-layered self-drop guard (prevents SPIT v1.2 bug where dragging MIDI out re-imports into FROM MIDI)
    if (isDraggingOut) return false;
    for (const auto& path : files) {
        const juce::File f(path);
        const auto ext = f.getFileExtension().toLowerCase();
        if (ext != ".mid" && ext != ".midi") continue;
        if (GyzeAudioProcessor::isOwnExportFile(f)) return false;
        return true;
    }
    return false;
}

void GyzePanel::filesDropped(const juce::StringArray& files, int, int) {
    patternView.setDropHover(false);
    if (isDraggingOut) return;
    for (const auto& path : files) {
        const juce::File f(path);
        const auto ext = f.getFileExtension().toLowerCase();
        if ((ext == ".mid" || ext == ".midi") && !GyzeAudioProcessor::isOwnExportFile(f)) {
            if (proc.importMidiFile(f))
                showToast("LOADED  " + f.getFileName());
            return;
        }
    }
}

// ------------------------------------------------------------------------------------ GyzeEditor

GyzeEditor::GyzeEditor(GyzeAudioProcessor& processor)
    : AudioProcessorEditor(&processor), proc(processor), panel(processor) {
    addAndMakeVisible(panel);
    panel.setBounds(0, 0, GyzePanel::kWidth, GyzePanel::kHeight);
    cua::lockAspect(*this, GyzePanel::kWidth, GyzePanel::kHeight, 760);
    setSize(GyzePanel::kWidth, GyzePanel::kHeight);
    constructed = true;
}

void GyzeEditor::resized() {
    if (!constructed) return;
    const float scale = (float) getWidth() / (float) GyzePanel::kWidth;
    panel.setTransform(juce::AffineTransform::scale(scale));
}
