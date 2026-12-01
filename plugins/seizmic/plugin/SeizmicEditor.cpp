#include "SeizmicEditor.h"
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

GzField::GzField(const juce::String& caption, GzAPVTS& state, const char* id, const juce::String& tip, int captionWidth)
    : captionW(captionWidth), slider(juce::Slider::LinearBar, juce::Slider::TextBoxLeft), attachment(state, id, slider) {
    slider.setTooltip(tip);
    if (auto* p = state.getParameter(id))
        slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
    slider.setColour(juce::Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    label.setText(caption, juce::dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(juce::Label::textColourId, Cua::dim);
    label.setJustificationType(juce::Justification::centredLeft);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void GzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    slider.setBounds(r);
}

void GzSource::setText(const juce::String& t) {
    if (text == t) return;
    text = t;
    setTooltip("Making variations of " + t);
    repaint();
}

void GzSource::paint(juce::Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    g.setColour(Cua::well);
    g.fillRect(r);
    g.setColour(Cua::refTone.withAlpha(0.6f));
    g.drawRect(r, 1.0f);
    g.setColour(Cua::refTone);
    g.setFont(ChainedUpLookAndFeel::font(13.0f));
    g.drawText(text, getLocalBounds().reduced(10, 0), juce::Justification::centredLeft, true);
}

void GzLookAndFeel::drawButtonBackground(juce::Graphics& g, juce::Button& b, const juce::Colour& c, bool hi, bool down) {
    const bool solid = b.getProperties().contains("primary") || b.getProperties().contains("grip");
    if (!solid && !b.getToggleState()) {
        ChainedUpLookAndFeel::drawButtonBackground(g, b, c, hi, down);
        return;
    }
    const auto r = b.getLocalBounds().toFloat().reduced(0.5f);
    const auto accent = b.findColour(juce::TextButton::buttonOnColourId).withMultipliedAlpha(b.isEnabled() ? 1.0f : 0.4f);
    if (solid) {
        g.setColour(down ? accent.darker(0.15f) : hi ? accent.brighter(0.08f) : accent);
        g.fillRect(r);
        g.setColour(juce::Colours::white.withAlpha(0.35f));
        g.fillRect(r.withHeight(1.0f));
        return;
    }
    g.setColour(down ? Cua::bg : Cua::well);
    g.fillRect(r);
    g.setColour(accent.withMultipliedAlpha(hi ? 0.24f : 0.14f));
    g.fillRect(r);
    g.setColour(accent);
    g.drawRect(r, 1.0f);
}

void GzLookAndFeel::drawButtonText(juce::Graphics& g, juce::TextButton& b, bool hi, bool down) {
    const auto area = b.getLocalBounds();
    const float alpha = b.isEnabled() ? 1.0f : 0.5f;
    if (b.getProperties().contains("primary")) {
        g.setColour(Cua::onAccent.withMultipliedAlpha(alpha));
        g.setFont(Cua::display(24.0f));
        g.drawText(b.getButtonText(), area, juce::Justification::centred, false);
    } else if (b.getProperties().contains("grip")) {
        g.setColour(Cua::onAccent.withMultipliedAlpha(alpha));
        for (int row = 0; row < 3; ++row)
            for (int col = 0; col < 2; ++col)
                g.fillEllipse(13.0f + (float) col * 6.0f, (float) area.getCentreY() - 7.5f + (float) row * 6.0f, 3.0f, 3.0f);
        g.setFont(ChainedUpLookAndFeel::font(13.0f, true));
        g.drawFittedText(b.getButtonText(), area.withTrimmedLeft(30).withTrimmedRight(6), juce::Justification::centredLeft, 1, 0.85f);
    } else if (b.getToggleState()) {
        const auto accent = b.findColour(juce::TextButton::buttonOnColourId);
        g.setColour(accent.interpolatedWith(juce::Colours::white, 0.35f).withMultipliedAlpha(alpha));
        g.setFont(Cua::mono(10.5f).withExtraKerningFactor(0.12f));
        g.drawFittedText(b.getButtonText().toUpperCase(), area.reduced(4, 0), juce::Justification::centred, 1, 0.8f);
    } else {
        ChainedUpLookAndFeel::drawButtonText(g, b, hi, down);
    }
}

GzCard::GzCard(const juce::String& t) : title(t) {
    setInterceptsMouseClicks(false, true);
}

void GzCard::setTitleText(const juce::String& text) {
    if (title == text) return;
    title = text;
    repaint();
}

void GzCard::paint(juce::Graphics& g) {
    Cua::paintCard(g, getLocalBounds().toFloat(), title.isNotEmpty());
    if (title.isNotEmpty())
        Cua::paintHeading(g, title, juce::Rectangle<float>(12.0f, 6.0f, (float) getWidth() - 24.0f, 22.0f),
                          juce::Justification::centredLeft, 15.5f);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.setColour(Cua::dim);
    for (const auto& [text, at] : captions)
        g.drawText(text, at.x, at.y, getWidth() - at.x, 14, juce::Justification::centredLeft, false);
}

// ------------------------------------------------------------------------------------ PatternView

PatternView::PatternView(SeizmicAudioProcessor& processor) : proc(processor) {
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

juce::Rectangle<float> PatternView::GridMetrics::rectForNote(const seizmic::BassNote& n) const {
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

bool PatternView::stepHasNote(int step) const {
    for (const auto& n : proc.pattern().notes)
        if (n.step == step) return true;
    return false;
}

juce::String PatternView::hint() const {
   #if JUCE_MAC
    const juce::String alt("Option");
   #else
    const juce::String alt("Alt");
   #endif
    if (dragKind == DragKind::PitchDrag) return "Hold Shift to use notes outside the scale";
    if (dragKind == DragKind::LengthDrag) return "Let go to set this note's length";
    const auto& notes = proc.pattern().notes;
    if (hoverNoteIdx >= 0 && hoverNoteIdx < (int) notes.size()) {
        if (hoverEdge) return "Drag to change this note's length";
        return juce::String(notes[(size_t) hoverNoteIdx].locked ? "Click: unlock" : "Click: lock")
             + ", drag: pitch, " + alt + "-click: slide, right-click: delete";
    }
    if (hoverSuppressed) return "Right-click to bring back the deleted note";
    if (hoverCellStep >= 0)
        return stepHasNote(hoverCellStep) ? "Double-click to replace this step's note"
                                          : "Double-click to add a note, or drag to export the MIDI";
    if (notes.empty()) return "No notes yet: roll, or double-click the grid to add one";
    return "Click a note to lock it, so it stays when you roll";
}

void PatternView::tick() {
    const int ser = proc.serial();
    const double beat = proc.playBeat();
    const int bpm = juce::roundToInt(proc.bpmNow());
    if (ser != lastSerial || bpm != lastBpm || std::abs(beat - lastBeat) > 0.01) {
        // a deleted or re-rolled note may have been the one under the mouse
        if (ser != lastSerial && dragKind == DragKind::None && (hoverNoteIdx >= 0 || hoverCellStep >= 0))
            updateHover(hoverPt);
        lastSerial = ser;
        lastBpm = bpm;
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
    g.setFont(Cua::mono(11.0f));
    for (int midi = m.loMidi; midi <= m.hiMidi; ++midi) {
        const float y = m.yForMidi(midi);
        const bool isRoot = (seizmic::pcOf(midi) == keyPc);
        const bool inScale = seizmic::isInScale(midi, keyPc, gp.scale);

        if (isRoot) {
            g.setColour(Cua::purple.withAlpha(0.11f));
            g.fillRect(m.grid.getX(), y, m.grid.getWidth(), m.rowH);
        } else if (inScale) {
            g.setColour(Cua::ink.withAlpha(0.04f));
            g.fillRect(m.grid.getX(), y, m.grid.getWidth(), m.rowH);
        }

        // Horizontal subtle octave/root dividers
        if (seizmic::pcOf(midi) == 0 || isRoot) {
            g.setColour(isRoot ? Cua::purple.withAlpha(0.28f) : Cua::grid.withAlpha(0.6f));
            g.drawHorizontalLine((int) (y + m.rowH), m.grid.getX(), m.grid.getRight());
        }

        // Left rail label for roots and C octaves (or hovered note)
        const bool showLabel = isRoot || seizmic::pcOf(midi) == 0 || (midi == hoverCellMidi && hoverNoteIdx >= 0);
        if (showLabel && m.rowH >= 5.0f) {
            g.setColour(isRoot ? Cua::purpleHi : Cua::dim);
            const auto noteName = juce::String(seizmic::midiNoteName(midi));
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
            g.setFont(ChainedUpLookAndFeel::font(12.0f));
            g.drawText("Bar " + juce::String(barNum),
                       juce::Rectangle<float>(x + 5.0f, m.header.getY(), 54.0f, m.header.getHeight()),
                       juce::Justification::centredLeft, false);
        }

        // Kick lane on every beat (step % 4 == 0). Neutral: pink is only for slides
        if (isBeat && s < m.totalSteps) {
            g.setColour(Cua::ink.withAlpha(isBar ? 0.05f : 0.03f));
            g.fillRect(x, m.grid.getY(), m.stepW, m.grid.getHeight());
            // Kick marker under the grid
            g.setColour(Cua::faint);
            g.fillRect(x + 1.0f, m.grid.getBottom() + 3.0f, std::max(3.0f, m.stepW * 0.45f), 3.0f);
        }

        g.setColour(isBar ? Cua::lineHi : (isBeat ? Cua::gridMaj : Cua::grid.withAlpha(0.65f)));
        g.drawVerticalLine((int) std::round(x), isBar ? m.header.getY() + 1.0f : m.grid.getY(), m.grid.getBottom());
    }

    // Note count (and the preview's tempo; SEIZMIC FX shows the host's in its status chip)
    juce::String info = juce::String((int) pat.notes.size()) + (pat.notes.size() == 1 ? " note" : " notes");
    if (!proc.isFxMode()) info << ", " << juce::roundToInt(proc.bpmNow()) << " BPM";
    g.setFont(Cua::mono(11.5f));
    g.setColour(Cua::dim);
    g.drawText(info, m.header.withTrimmedRight(12.0f), juce::Justification::centredRight, false);

    // Where a double-click would put a note (it snaps to the scale)
    if (dragKind == DragKind::None && hoverNoteIdx < 0 && hoverCellStep >= 0 && hoverCellMidi >= 0 && !hoverSuppressed) {
        const int ghostMidi = seizmic::snapToScale(hoverCellMidi, gp.key, gp.scale, 24, 96);
        if (ghostMidi >= m.loMidi && ghostMidi <= m.hiMidi) {
            const auto ghost = juce::Rectangle<float>(m.grid.getX() + (float) hoverCellStep * m.stepW, m.yForMidi(ghostMidi),
                                                      m.stepW, m.rowH).reduced(1.0f);
            g.setColour(Cua::ink.withAlpha(0.10f));
            g.fillRoundedRectangle(ghost, Cua::kR);
            g.setColour(Cua::ink.withAlpha(0.55f));
            g.drawRoundedRectangle(ghost, Cua::kR, 1.0f);
        }
    }

    const double playBeat = proc.playBeat();
    const double loopBeat = playBeat >= 0.0 && pat.loopBeats > 0.0 ? std::fmod(playBeat, pat.loopBeats) : -1.0;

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
        seizmic::BassNote n = pat.notes[(size_t) i];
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
        const bool sounding = loopBeat >= n.startBeat && loopBeat < n.startBeat + n.lengthBeats;
        // quieter notes are darker, but never too dark for the name on them
        const float velAlpha = 0.82f + 0.18f * juce::jlimit(0.0f, 1.0f, n.velocity);
        if (sounding) {
            g.setColour(Cua::purpleHi.withAlpha(0.3f));
            g.fillRoundedRectangle(nr.expanded(3.0f), Cua::kR + 3.0f);
        }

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
            // Generated note: flat accent, so its name stays readable
            g.setColour(sounding ? Cua::purpleHi : Cua::well.interpolatedWith(Cua::purple, velAlpha));
            g.fillRoundedRectangle(nr, Cua::kR);
            g.setColour(hovered ? Cua::ink : Cua::purpleHi.withAlpha(0.75f));
            g.drawRoundedRectangle(nr, Cua::kR, hovered ? 1.4f : 0.8f);
        }

        // Slide badge tick on leading edge
        if (n.slide) {
            g.setColour(Cua::alt);
            g.fillRoundedRectangle(nr.getX() - 2.0f, nr.getY() + 1.0f, 4.0f, std::max(3.0f, nr.getHeight() - 2.0f), 1.0f);
        }

        // Right-edge resize handle affordance on hover
        if (hovered && nr.getWidth() >= 14.0f) {
            g.setColour(Cua::onAccent.withAlpha(hoverEdge || dragKind == DragKind::LengthDrag ? 1.0f : 0.45f));
            g.fillRect(nr.getRight() - 3.5f, nr.getY() + 2.0f, 2.0f, std::max(2.0f, nr.getHeight() - 4.0f));
        }

        // Note pitch text inside wide-enough notes
        if (nr.getWidth() >= 26.0f && nr.getHeight() >= 11.0f) {
            g.setFont(Cua::captionFace(10.0f));
            g.setColour((n.locked || isDragged) ? Cua::well : Cua::onAccent);
            g.drawText(seizmic::midiNoteName(n.midi), nr.withTrimmedLeft(n.locked || isDragged ? 8.0f : 5.0f), juce::Justification::centredLeft, false);
        }
    }

    // Floating pitch/length pill during active drag edit
    if (dragKind == DragKind::PitchDrag || dragKind == DragKind::LengthDrag) {
        juce::String pill;
        if (dragKind == DragKind::PitchDrag)
            pill = "Pitch " + juce::String(seizmic::midiNoteName(dragPreviewMidi)) + " (MIDI " + juce::String(dragPreviewMidi) + ")";
        else
            pill = "Length " + juce::String(dragPreviewLen * 4.0, 2) + " steps";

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
        g.drawText("DROP TO MAKE VARIATIONS", m.grid, juce::Justification::centred, false);
    }
}

void PatternView::mouseMove(const juce::MouseEvent& e) { updateHover(e.position); }

void PatternView::updateHover(juce::Point<float> pt) {
    hoverPt = pt;
    bool edge = false;
    const int idx = findNoteAt(pt, &edge);
    const auto m = computeMetrics();
    const int cStep = m.grid.contains(pt) ? m.stepAtX(pt.x) : -1;
    const int cMidi = m.grid.contains(pt) ? m.midiAtY(pt.y) : -1;

    const bool suppressed = idx < 0 && findSuppressedStepAt(pt) >= 0;

    if (idx != hoverNoteIdx || edge != hoverEdge || cStep != hoverCellStep || cMidi != hoverCellMidi || suppressed != hoverSuppressed) {
        hoverNoteIdx = idx;
        hoverEdge = edge;
        hoverCellStep = cStep;
        hoverCellMidi = cMidi;
        hoverSuppressed = suppressed;
        if (idx >= 0 && edge) setMouseCursor(juce::MouseCursor::LeftRightResizeCursor);
        else if (idx >= 0) setMouseCursor(juce::MouseCursor::UpDownResizeCursor);
        else setMouseCursor(juce::MouseCursor::PointingHandCursor);
        repaint();
        hintMayHaveChanged();
    }
}

void PatternView::mouseExit(const juce::MouseEvent&) {
    hoverNoteIdx = -1;
    hoverEdge = false;
    hoverCellStep = -1;
    hoverCellMidi = -1;
    hoverSuppressed = false;
    setMouseCursor(juce::MouseCursor::PointingHandCursor);
    repaint();
    hintMayHaveChanged();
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
        hintMayHaveChanged();
    }

    if (dragKind == DragKind::PitchDrag) {
        const auto gp = proc.currentGenParams();
        const int rawMidi = m.midiAtY(e.position.y);
        const int snapped = e.mods.isShiftDown()
                          ? juce::jlimit(24, 96, rawMidi)
                          : seizmic::snapToScale(rawMidi, gp.key, gp.scale, 24, 96);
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
    hintMayHaveChanged();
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
                                          : seizmic::snapToScale(rawMidi, gp.key, gp.scale, 24, 96);
    proc.addOrEditNote(step, midi, 0.20, false, false, "Add Note");
}

juce::String PatternView::getTooltip() {
    if (hoverNoteIdx >= 0 && hoverNoteIdx < (int) proc.pattern().notes.size()) {
        const auto& n = proc.pattern().notes[(size_t) hoverNoteIdx];
        juce::String t = juce::String(seizmic::midiNoteName(n.midi))
                       + "  (Step " + juce::String(n.step + 1)
                               + ", length " + juce::String(n.lengthBeats * 4.0, 1) + " steps";
        if (n.slide) t << ", slide";
        if (n.locked) t << ", locked";
        t << "). Drag its right edge to change the length. Hold Shift while dragging up or down for notes outside the scale.";
        return t;
    }
    return "Double-click an empty spot to add a note. Drag an empty spot into your DAW to export the MIDI, or drop a .mid here to make variations of it.";
}

// ------------------------------------------------------------------------------------ SeizmicPanel

SeizmicPanel::SeizmicPanel(SeizmicAudioProcessor& processor)
    : proc(processor),
      presets(proc.presetManager(), &proc.undo),
      styleBox(proc.apvts, GzIds::style, "The kind of house bassline to write. Changes its rhythm, notes and phrasing."),
      densityKnob("DENSITY", proc.apvts, GzIds::density, "How many notes play. Adds or removes notes without moving the rest."),
      lengthKnob("LENGTH", proc.apvts, GzIds::length, "How long notes last, from short plucks to held notes."),
      slideKnob("SLIDE", proc.apvts, GzIds::slide, "How often one note glides into the next."),
      swingKnob("SWING", proc.apvts, GzIds::swing, "Delays every other 16th note, up to a full triplet shuffle (66.7%)."),
      varyKnob("VARY", proc.apvts, GzIds::vary, "How far to move from the imported clip: 0% keeps it, 100% reworks it."),
      dragOctaveBox(proc.apvts, GzIds::dragOctave, "Octave of the MIDI you drag out or save (C3 = MIDI 60). The preview doesn't change."),
      keyBox(proc.apvts, GzIds::key, "Root note of the bassline."),
      scaleBox(proc.apvts, GzIds::scale, "Scale the notes come from."),
      octaveBox(proc.apvts, GzIds::octave, "Lowest octave of the bassline (C3 = MIDI 60)."),
      rangeBox(proc.apvts, GzIds::range, "How many octaves the notes can cover."),
      patternView(proc),
      bypassBtn("BYPASS", proc.apvts, GzIds::bypass, "Bypass SEIZMIC output."),
      drumsBtn("DRUMS", proc.apvts, GzIds::drums, "Play a 909-style house beat with the preview."),
      soundBox(proc.apvts, GzIds::sound, "Bass sound for the preview."),
      bassLevel("BASS", proc.apvts, GzIds::bassLevel, "Preview bass volume. Double-click to reset.", 44),
      drumsLevel("DRUMS", proc.apvts, GzIds::drumsLevel, "Preview drum volume. Double-click to reset.", 54) {

    setLookAndFeel(&lnf);
    setWantsKeyboardFocus(proc.wantsSpacebar());

    addAndMakeVisible(finishPicker);
    addAndMakeVisible(presets);

    // ---- Style: pick, roll, step back through rolls
    addAndMakeVisible(styleCard);
    styleCard.addAndMakeVisible(styleBox);
    styleCard.addChildComponent(sourceName);
    styleCard.addAndMakeVisible(rollBtn);
    styleCard.addCaption("SEED", 12, 123);

    rollBtn.getProperties().set("primary", true);
    rollBtn.setTooltip("Write a new bassline. Locked notes stay.");
    rollBtn.onClick = [this] { proc.rollNewSeed(); };

    seedEditor.setMultiLine(false);
    seedEditor.setReturnKeyStartsNewLine(false);
    seedEditor.setInputRestrictions(6, "0123456789");
    seedEditor.setJustification(juce::Justification::centred);
    seedEditor.setFont(Cua::mono(13.0f));
    seedEditor.setIndents(4, 0); // the default top indent pushes centred text down
    seedEditor.setColour(juce::TextEditor::backgroundColourId, Cua::well);
    seedEditor.setColour(juce::TextEditor::textColourId, Cua::ink);
    seedEditor.setColour(juce::TextEditor::outlineColourId, Cua::lineHi);
    seedEditor.setColour(juce::TextEditor::focusedOutlineColourId, Cua::purpleHi);
    seedEditor.setTooltip("Each number makes its own bassline. Type one (1 to 999999) and press Enter to get it back.");
    seedEditor.onReturnKey = [this] { commitSeedText(); unfocusAllComponents(); };
    seedEditor.onFocusLost = [this] { commitSeedText(); };
    seedEditor.onEscapeKey = [this] {
        seedEditor.setText(juce::String(proc.currentSeed()), juce::dontSendNotification);
        unfocusAllComponents();
    };
    styleCard.addAndMakeVisible(seedEditor);

    histBackBtn.onClick = [this] { proc.historyBack(); };
    histFwdBtn.onClick = [this] { proc.historyForward(); };
    styleCard.addAndMakeVisible(histBackBtn);
    styleCard.addAndMakeVisible(histFwdBtn);

    // ---- Groove
    addAndMakeVisible(grooveCard);
    grooveCard.addAndMakeVisible(densityKnob);
    grooveCard.addAndMakeVisible(varyKnob);
    grooveCard.addAndMakeVisible(lengthKnob);
    grooveCard.addAndMakeVisible(slideKnob);
    grooveCard.addAndMakeVisible(swingKnob);

    // ---- Export
    addAndMakeVisible(exportCard);
    exportCard.addAndMakeVisible(dragMidiBtn);
    exportCard.addAndMakeVisible(saveMidiBtn);
    exportCard.addAndMakeVisible(dragOctaveBox);
    exportCard.addCaption("OCTAVE", 98, 83);

    dragMidiBtn.getProperties().set("grip", true);
    dragMidiBtn.getProperties().set("noCaps", true);
    dragMidiBtn.setMouseCursor(juce::MouseCursor::DraggingHandCursor);
    dragMidiBtn.setTooltip("Drag this onto a MIDI track in your DAW.");
    dragMidiBtn.addMouseListener(this, false);

    saveMidiBtn.setTooltip("Save the bassline to ~/Music/Chained Up Audio/SEIZMIC/.");
    saveMidiBtn.onClick = [this] {
        const auto f = proc.exportMidi(false);
        if (f.existsAsFile()) showToast("Saved " + f.getFileName());
        else showToast("Couldn't export the MIDI");
    };

    // ---- Top bar
    importClearBtn.onClick = [this] {
        if (proc.isFromMidi()) proc.clearImportedMidi();
        else browseImportMidi();
    };
    addAndMakeVisible(importClearBtn);

    starBtn.onClick = [this] {
        const bool on = proc.toggleStarCurrent();
        showToast(on ? "Added to your library" : "Removed from your library");
    };
    addAndMakeVisible(starBtn);

    savedBtn.setTooltip("Open your favorite basslines. They're saved on this computer.");
    savedBtn.onClick = [this] { showFavoritesMenu(); };
    addAndMakeVisible(savedBtn);

    // ---- Pitch and length strip (caption x matches the control under it in resized())
    addAndMakeVisible(pitchCard);
    pitchCard.addAndMakeVisible(keyBox);
    pitchCard.addAndMakeVisible(scaleBox);
    pitchCard.addAndMakeVisible(octaveBox);
    pitchCard.addAndMakeVisible(rangeBox);
    pitchCard.addCaption("KEY", 12, 8);
    pitchCard.addCaption("SCALE", 108, 8);
    pitchCard.addCaption("OCTAVE", 310, 8);
    pitchCard.addCaption("RANGE", 432, 8);
    pitchCard.addCaption("LOOP LENGTH", 564, 8);

    auto setupBarBtn = [this](juce::TextButton& b, int choiceIdx, const char* tip) {
        b.setClickingTogglesState(false);
        b.setTooltip(tip);
        b.onClick = [this, choiceIdx] {
            if (auto* p = proc.apvts.getParameter(GzIds::bars))
                p->setValueNotifyingHost(p->convertTo0to1((float) choiceIdx));
        };
        pitchCard.addAndMakeVisible(b);
    };
    setupBarBtn(bars1Btn, 0, "1-bar loop (16 steps).");
    setupBarBtn(bars2Btn, 1, "2-bar loop (32 steps) that changes in the second bar.");
    setupBarBtn(bars4Btn, 2, "4-bar loop (64 steps) that changes in the last bar.");

    // ---- Piano roll
    patternView.onRequestExternalMidiDrag = [this] { startExternalMidiDrag(); };
    patternView.onHintChanged = [this] { repaint(hintArea()); };
    addAndMakeVisible(patternView);

    clearLocksBtn.setTooltip("Undo every note you've locked, edited, added or deleted.");
    clearLocksBtn.onClick = [this] { proc.clearAllLocks(); };
    addChildComponent(clearLocksBtn);

    // ---- Bottom bar
    addAndMakeVisible(bypassBtn);
    if (!proc.isFxMode()) {
        previewBtn.setTooltip(proc.wantsSpacebar() ? "Play or stop the preview (Spacebar). Starts from bar 1."
                                                   : "Play or stop the preview. Starts from bar 1.");
        previewBtn.onClick = [this] { proc.togglePreviewPlaying(); };
        addAndMakeVisible(previewBtn);
        addAndMakeVisible(drumsBtn);

        muteBtn.setClickingTogglesState(false);
        muteBtn.setTooltip("Silence the preview while it keeps playing.");
        muteBtn.onClick = [this] { proc.togglePreviewMuted(); };
        addAndMakeVisible(muteBtn);

        addAndMakeVisible(soundBox);
        addAndMakeVisible(bassLevel);
        addAndMakeVisible(drumsLevel);
    }

    proc.changed.addChangeListener(this);
    syncUiFromProcessor();
    startTimerHz(15);
}

SeizmicPanel::~SeizmicPanel() {
    stopTimer();
    proc.changed.removeChangeListener(this);
    dragMidiBtn.removeMouseListener(this);
    chooser.reset();
    setLookAndFeel(nullptr);
}

void SeizmicPanel::paint(juce::Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), kSideW);
    Cua::paintBrand(g, proc.isFxMode() ? "SEIZMIC FX" : "SEIZMIC", "house bassline generator", 20.0f, kSideW);
    Cua::paintMakerMark(g, juce::Rectangle<float>(16.0f, (float) getHeight() - 46.0f, (float) kSideW - 32.0f, 30.0f));

    paintLegend(g);

    // One line of help for whatever the mouse is over; short-lived messages take its place
    const bool toast = toastMsg.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() < toastUntilMs;
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.setColour(toast ? Cua::purpleHi : Cua::dim);
    g.drawFittedText(toast ? toastMsg : patternView.hint(), hintArea(), juce::Justification::centredRight, 1, 0.85f);

    if (proc.isFxMode()) paintFxStatus(g);
}

// What the piano roll's colours mean.
void SeizmicPanel::paintLegend(juce::Graphics& g) const {
    const auto font = ChainedUpLookAndFeel::font(11.5f);
    const float cy = (float) legendY() + 14.0f;
    float x = 268.0f;
    g.setFont(font);
    auto item = [&](const char* text, auto&& drawSwatch) {
        drawSwatch(juce::Rectangle<float>(x, cy - 4.0f, 12.0f, 8.0f));
        const float w = juce::GlyphArrangement::getStringWidth(font, text) + 2.0f;
        g.setColour(Cua::dim);
        g.drawText(text, juce::Rectangle<float>(x + 18.0f, cy - 8.0f, w, 16.0f), juce::Justification::centredLeft, false);
        x += 18.0f + w + 12.0f;
    };
    auto block = [&g](juce::Colour col) {
        return [&g, col](juce::Rectangle<float> r) { g.setColour(col); g.fillRoundedRectangle(r, Cua::kR); };
    };
    item("Generated", block(Cua::purple));
    item("Locked", [&g](juce::Rectangle<float> r) { // with its stripe: in Frost the two colours are close
        g.setColour(Cua::ink);
        g.fillRoundedRectangle(r, Cua::kR);
        g.setColour(Cua::purple);
        g.fillRect(r.reduced(2.0f, 1.5f).withWidth(3.0f));
    });
    item("Slide", [&g](juce::Rectangle<float> r) { g.setColour(Cua::alt); g.drawLine({ r.getBottomLeft(), r.getTopRight() }, 2.0f); });
    item("Kick", [&g](juce::Rectangle<float> r) { g.setColour(Cua::faint); g.fillRect(r.withSizeKeepingCentre(12.0f, 3.0f)); });

    const auto kept = proc.keptNotesCopy();
    if (std::any_of(kept.begin(), kept.end(), [](const auto& k) { return k.suppressed; }))
        item("Deleted", [&g](juce::Rectangle<float> r) {
            const auto s = r.withSizeKeepingCentre(6.0f, 6.0f);
            g.setColour(Cua::warn);
            g.drawLine({ s.getTopLeft(), s.getBottomRight() }, 1.3f);
            g.drawLine({ s.getBottomLeft(), s.getTopRight() }, 1.3f);
        });
}

void SeizmicPanel::paintFxStatus(juce::Graphics& g) const {
    const bool playing = proc.isHostPlaying();
    Cua::paintChip(g, { 352.0f, 634.0f, 220.0f, 28.0f }, playing ? Cua::ok : Cua::dim,
                   playing ? "Synced to your DAW, " + juce::String(proc.bpmNow(), 1) + " BPM" : juce::String("Press play in your DAW"));

    const char* lines[] = { "Ableton Live: on your synth's track, set MIDI From to SEIZMIC FX (Post FX).",
                            "Logic Pro: put SEIZMIC FX in the MIDI FX slot above your synth.",
                            "Notes go out on channel 1, MIDI you play passes through, and the spacebar stays with your DAW." };
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.setColour(Cua::dim);
    for (int i = 0; i < 3; ++i)
        g.drawFittedText(lines[i], juce::Rectangle<int>(588, 610 + i * 18, 514, 16), juce::Justification::centredLeft, 1, 0.85f);
}

void SeizmicPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(kSideW, 20));

    // ---- Sidebar (x = 18..232)
    styleCard.setBounds(18, 76, 214, 156);
    styleBox.setBounds(12, 34, 190, 28);
    sourceName.setBounds(styleBox.getBounds());
    rollBtn.setBounds(12, 70, 190, 38);
    seedEditor.setBounds(54, 116, 80, 28);
    histBackBtn.setBounds(140, 116, 28, 28);
    histFwdBtn.setBounds(174, 116, 28, 28);

    grooveCard.setBounds(18, 240, 214, 262);
    const int kW = 86, kH = 106;
    densityKnob.setBounds(15, 34, kW, kH);
    varyKnob.setBounds(densityKnob.getBounds());
    lengthKnob.setBounds(113, 34, kW, kH);
    slideKnob.setBounds(15, 146, kW, kH);
    swingKnob.setBounds(113, 146, kW, kH);

    exportCard.setBounds(18, 510, 214, 116);
    dragMidiBtn.setBounds(12, 34, 190, 34);
    saveMidiBtn.setBounds(12, 76, 80, 28);
    dragOctaveBox.setBounds(144, 76, 58, 28);

    // ---- Main column (x = 268..1102)
    presets.setBounds(268, 16, presets.preferredWidth(), 28);
    importClearBtn.setBounds(792, 16, 114, 28);
    starBtn.setBounds(914, 16, 96, 28);
    savedBtn.setBounds(1018, 16, 84, 28);

    pitchCard.setBounds(268, 60, 834, 64);
    keyBox.setBounds(12, 26, 84, 28);
    scaleBox.setBounds(108, 26, 190, 28);
    octaveBox.setBounds(310, 26, 110, 28);
    rangeBox.setBounds(432, 26, 120, 28);
    bars1Btn.setBounds(564, 26, 82, 28);
    bars2Btn.setBounds(652, 26, 82, 28);
    bars4Btn.setBounds(740, 26, 82, 28);

    // SEIZMIC FX gives up a little height for its routing help
    patternView.setBounds(268, 132, 834, proc.isFxMode() ? 438 : 452);
    clearLocksBtn.setBounds(604, legendY(), 128, 28);

    bypassBtn.setBounds(268, 634, 76, 28);
    previewBtn.setBounds(352, 634, 84, 28);
    drumsBtn.setBounds(444, 634, 76, 28);
    muteBtn.setBounds(528, 634, 72, 28);
    soundBox.setBounds(608, 634, 130, 28);
    bassLevel.setBounds(752, 634, 160, 28);
    drumsLevel.setBounds(926, 634, 176, 28);
}

void SeizmicPanel::syncUiFromProcessor() {
    const bool fromMidi = proc.isFromMidi();
    densityKnob.setVisible(!fromMidi);
    varyKnob.setVisible(fromMidi);

    // an imported clip replaces the style, so show its name where the style was
    styleCard.setTitleText(fromMidi ? "FROM MIDI" : "STYLE");
    styleBox.setVisible(!fromMidi);
    sourceName.setVisible(fromMidi);
    if (fromMidi) sourceName.setText(proc.importedMidiName());
    importClearBtn.setButtonText(fromMidi ? "CLEAR IMPORT" : "IMPORT MIDI");
    importClearBtn.setTooltip(fromMidi ? "Stop using the imported clip and go back to the styles."
                                       : "Make variations of a .mid bassline. You can also drop one on the grid.");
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
    const auto place = " (now on " + juce::String(proc.historyPosition()) + " of " + juce::String(proc.historySize()) + ").";
    histBackBtn.setTooltip("Previous bassline" + place);
    histFwdBtn.setTooltip("Next bassline" + place);

    const bool starred = proc.isCurrentStarred();
    starBtn.setButtonText(starred ? "FAVORITED" : "FAVORITE");
    starBtn.setTooltip(starred ? "Remove this bassline from your library." : "Add this bassline to your library.");
    starBtn.setToggleState(starred, juce::dontSendNotification);

    const int nLocked = proc.lockedCount();
    clearLocksBtn.setVisible(nLocked > 0);
    if (nLocked > 0)
        clearLocksBtn.setButtonText("RESET " + juce::String(nLocked) + (nLocked == 1 ? " NOTE" : " NOTES"));

    // Bars segmented buttons use Chained Up finish accent via toggle state
    const int barsChoice = juce::roundToInt(proc.apvts.getRawParameterValue(GzIds::bars)->load());
    bars1Btn.setToggleState(barsChoice == 0, juce::dontSendNotification);
    bars2Btn.setToggleState(barsChoice == 1, juce::dontSendNotification);
    bars4Btn.setToggleState(barsChoice == 2, juce::dontSendNotification);

    if (!proc.isFxMode()) {
        const bool playing = proc.isPreviewPlaying();
        previewBtn.setButtonText(playing ? "STOP" : "PLAY");
        previewBtn.setToggleState(playing, juce::dontSendNotification);

        const bool muted = proc.isPreviewMuted();
        muteBtn.setButtonText(muted ? "MUTED" : "MUTE");
        muteBtn.setToggleState(muted, juce::dontSendNotification);
        if (muted) muteBtn.setColour(juce::TextButton::buttonOnColourId, Cua::warn);
        else muteBtn.removeColour(juce::TextButton::buttonOnColourId);
    }

    if (const auto error = proc.lastError(); error != shownError) {
        shownError = error;
        if (error.isNotEmpty()) showToast(error);
    }
}

void SeizmicPanel::changeListenerCallback(juce::ChangeBroadcaster*) {
    syncUiFromProcessor();
    patternView.tick();
    repaint();
}

void SeizmicPanel::timerCallback() {
    syncUiFromProcessor();
    if (toastMsg.isNotEmpty() && juce::Time::getMillisecondCounterHiRes() >= toastUntilMs) {
        toastMsg.clear();
        repaint();
    }
    if (proc.isFxMode())
        repaint(fxArea());
}

void SeizmicPanel::refresh() {
    syncUiFromProcessor();
    patternView.tick();
    repaint();
}

bool SeizmicPanel::keyPressed(const juce::KeyPress& key) {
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

void SeizmicPanel::commitSeedText() {
    const int val = seedEditor.getText().trim().getIntValue();
    if (val >= 1 && val <= 999999) {
        proc.setSeed((uint32_t) val, true);
    } else {
        seedEditor.setText(juce::String(proc.currentSeed()), juce::dontSendNotification);
    }
}

void SeizmicPanel::showToast(const juce::String& text) {
    toastMsg = text;
    toastUntilMs = juce::Time::getMillisecondCounterHiRes() + 3000.0;
    repaint();
}

void SeizmicPanel::startExternalMidiDrag() {
    const auto f = proc.exportMidi(true);
    if (!f.existsAsFile()) {
        showToast("Couldn't export the MIDI");
        return;
    }
    isDraggingOut = true;
    showToast("Dragging " + f.getFileName());
    performExternalDragDropOfFiles(
        juce::StringArray { f.getFullPathName() }, false, this,
        [safe = juce::Component::SafePointer<SeizmicPanel>(this)] {
            if (safe != nullptr) safe->isDraggingOut = false;
        });
}

void SeizmicPanel::browseImportMidi() {
    chooser = std::make_unique<juce::FileChooser>("Import MIDI Bassline (.mid)", juce::File(), "*.mid;*.midi");
    chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                         [safe = juce::Component::SafePointer<SeizmicPanel>(this)](const juce::FileChooser& fc) {
                             if (safe == nullptr) return;
                             const auto res = fc.getResult();
                             if (res.existsAsFile()) safe->importClip(res);
                         });
}

void SeizmicPanel::importClip(const juce::File& file) {
    shownError.clear(); // the same error twice in a row should show twice
    if (proc.importMidiFile(file)) showToast("Loaded " + file.getFileName());
}

void SeizmicPanel::showFavoritesMenu() {
    proc.favorites().reload();
    const auto& items = proc.favorites().entries();
    juce::PopupMenu menu;
    if (items.empty()) {
        menu.addItem(9999, "No favorites yet. Click Favorite to add this bassline.", false, false);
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
                       [safe = juce::Component::SafePointer<SeizmicPanel>(this)](int choice) {
                           if (safe == nullptr || choice <= 0 || choice == 9999) return;
                           if (choice >= 1001) {
                               safe->proc.favorites().removeAt(choice - 1001);
                               safe->syncUiFromProcessor();
                           } else {
                               safe->proc.loadFavorite(choice - 1);
                               safe->showToast("Loaded from your library");
                           }
                       });
}

// Mouse listener forwarding for the drag MIDI button
void SeizmicPanel::mouseDown(const juce::MouseEvent& e) {
    if (e.eventComponent == &dragMidiBtn) {
        dragBtnStarted = false;
        dragBtnDownPos = e.getScreenPosition();
    }
}

void SeizmicPanel::mouseDrag(const juce::MouseEvent& e) {
    if (e.eventComponent == &dragMidiBtn && !dragBtnStarted) {
        if (e.getScreenPosition().getDistanceFrom(dragBtnDownPos) > 5) {
            dragBtnStarted = true;
            startExternalMidiDrag();
        }
    }
}

void SeizmicPanel::mouseUp(const juce::MouseEvent& e) {
    if (e.eventComponent == &dragMidiBtn && !dragBtnStarted) {
        showToast("Drag this onto a MIDI track in your DAW");
    }
    dragBtnStarted = false;
}

bool SeizmicPanel::isInterestedInFileDrag(const juce::StringArray& files) {
    // Double-layered self-drop guard (prevents SPIT v1.2 bug where dragging MIDI out re-imports into FROM MIDI)
    if (isDraggingOut) return false;
    for (const auto& path : files) {
        const juce::File f(path);
        const auto ext = f.getFileExtension().toLowerCase();
        if (ext != ".mid" && ext != ".midi") continue;
        if (SeizmicAudioProcessor::isOwnExportFile(f)) return false;
        return true;
    }
    return false;
}

void SeizmicPanel::filesDropped(const juce::StringArray& files, int, int) {
    patternView.setDropHover(false);
    if (isDraggingOut) return;
    for (const auto& path : files) {
        const juce::File f(path);
        const auto ext = f.getFileExtension().toLowerCase();
        if ((ext == ".mid" || ext == ".midi") && !SeizmicAudioProcessor::isOwnExportFile(f)) {
            importClip(f);
            return;
        }
    }
}

// ------------------------------------------------------------------------------------ SeizmicEditor

SeizmicEditor::SeizmicEditor(SeizmicAudioProcessor& processor)
    : AudioProcessorEditor(&processor), proc(processor), panel(processor) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    panel.setBounds(0, 0, SeizmicPanel::kWidth, SeizmicPanel::kHeight);
    cua::lockAspect(*this, SeizmicPanel::kWidth, SeizmicPanel::kHeight, 760);
    setSize(SeizmicPanel::kWidth, SeizmicPanel::kHeight);
    constructed = true;
}

void SeizmicEditor::resized() {
    if (!constructed) return;
    const float scale = (float) getWidth() / (float) SeizmicPanel::kWidth;
    panel.setTransform(juce::AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
}
