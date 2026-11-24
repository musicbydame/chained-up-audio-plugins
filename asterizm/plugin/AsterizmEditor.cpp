#include "AsterizmEditor.h"
#include "ChainedUpWindow.h"

using namespace juce;
using namespace asterizm;

namespace {
const String kDot = String::fromUTF8("  \xc2\xb7  ");
const StringArray kExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf", ".mid", ".midi" };

String join(const std::vector<std::string>& v) {
    String s;
    for (const auto& x : v) s << (s.isEmpty() ? "" : " ") << String(x);
    return s;
}
} // namespace

// ------------------------------------------------------------------------------------ widgets

AzKnob::AzKnob(const String& caption, AzAPVTS& state, const char* id, const String& tip)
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

void AzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

AzField::AzField(const String& caption, AzAPVTS& state, const char* id, const String& tip, int captionWidth)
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
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void AzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    slider.setBounds(r);
}

AzToggle::AzToggle(const String& text, AzAPVTS& state, const char* id, const String& tip) : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

AzTabs::AzTabs(AzAPVTS& state, const char* id, const StringArray& labels, const String& tip)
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

void AzTabs::resized() {
    const int n = tabs.size(), gap = 4;
    const int w = (getWidth() - gap * (n - 1)) / jmax(1, n);
    for (int i = 0; i < n; ++i) tabs[i]->setBounds(i * (w + gap), 0, i == n - 1 ? getWidth() - i * (w + gap) : w, getHeight());
}

AzCombo::AzCombo(AzAPVTS& state, const char* id, const String& tip) : attachment(state, id, box) {
    box.addItemList(state.getParameter(id)->getAllValueStrings(), 1);
    box.setSelectedItemIndex(roundToInt(state.getRawParameterValue(id)->load()), dontSendNotification);
    box.setTooltip(tip);
    addAndMakeVisible(box);
}

AzCard::AzCard(const String& t) : title(t) { setInterceptsMouseClicks(false, true); }

void AzCard::paint(Graphics& g) {
    Cua::paintCard(g, getLocalBounds().toFloat().reduced(0.5f));
    Cua::paintHeading(g, title, Rectangle<float>(14, 8, 140, 24));
}

void AzCard::resized() {
    if (header != nullptr) header->setBounds(getWidth() - 10 - headerW, 8, headerW, 24);
}

// ------------------------------------------------------------------------------------ drag handle

void MidiDragHandle::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool on = isEnabled();
    g.setColour(on ? (dragging ? Cua::purpleLo : Cua::purple) : Cua::well);
    g.fillRoundedRectangle(r, Cua::kR);
    g.setColour(on ? Cua::onAccent.withAlpha(0.8f) : Cua::faint);
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col) g.fillEllipse(r.getX() + 16.0f + (float) col * 6.0f, r.getCentreY() - 7.0f + (float) row * 6.0f, 3.0f, 3.0f);
    g.setColour(on ? Cua::onAccent : Cua::faint);
    g.setFont(ChainedUpLookAndFeel::font(13.5f, true));
    g.drawText("drag chords into Live", r.withTrimmedLeft(34), Justification::centredLeft);
}

void MidiDragHandle::mouseDrag(const MouseEvent& e) {
    if (dragging || !isEnabled() || e.getDistanceFromDragStart() < 5) return;
    dragging = true;
    repaint();
    const auto file = proc.exportMidi();
    if (file.existsAsFile()) DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
}

// ------------------------------------------------------------------------------------ the progression

ProgressionView::ProgressionView(AsterizmAudioProcessor& p) : proc(p) {}

Rectangle<float> ProgressionView::strip() const { return { 16.0f, 74.0f, (float) getWidth() - 32.0f, 62.0f }; }

Rectangle<float> ProgressionView::roll() const {
    const float bottom = (float) getHeight() - (barsTotal() > barsShown() ? 46.0f : 26.0f);
    return { 16.0f, 146.0f, (float) getWidth() - 32.0f, jmax(40.0f, bottom - 146.0f) };
}

Rectangle<float> ProgressionView::overview() const { return { 16.0f, (float) getHeight() - 26.0f, (float) getWidth() - 32.0f, 14.0f }; }

int ProgressionView::barsTotal() const {
    if (const auto* p = proc.current()) return jmax(1, (int) std::ceil(p->lengthBeats / 4.0 - 1e-6));
    return 4;
}

int ProgressionView::barsShown() const {
    const int total = barsTotal();
    if (total <= 4) return total;
    const auto* p = proc.current();
    const double perBar = p != nullptr ? (double) p->chords.size() / total : 1.0;
    return jmin(total, perBar > 1.6 ? 4 : 8);
}

float ProgressionView::xOf(double beat) const {
    const auto s = strip();
    const double first = page * barsShown() * 4.0, span = barsShown() * 4.0;
    return s.getX() + (float) ((beat - first) / span) * s.getWidth();
}

int ProgressionView::chordAt(Point<float> pt) const {
    const auto* p = proc.current();
    if (p == nullptr) return -1;
    const auto s = strip();
    if (pt.y < s.getY() || pt.y > roll().getBottom()) return -1;
    for (int i = 0; i < (int) p->chords.size(); ++i) {
        const auto& c = p->chords[(size_t) i];
        if (pt.x >= xOf(c.start) && pt.x < xOf(c.start + c.length)) return i;
    }
    return -1;
}

void ProgressionView::tick() {
    bool dirty = false;
    if (proc.serial() != lastSerial) { lastSerial = proc.serial(); dirty = true; page = jmin(page, jmax(0, (barsTotal() - 1) / barsShown())); }
    const double b = proc.playBeat();
    if (std::abs(b - lastBeat) > 1e-4) {
        lastBeat = b;
        dirty = true;
        if (b >= 0.0 && barsTotal() > barsShown()) {
            const int pg = (int) (b / (barsShown() * 4.0));
            if (pg != page) page = pg;
        }
    }
    if (dirty) repaint();
}

void ProgressionView::mouseMove(const MouseEvent& e) {
    const int h = chordAt(e.position);
    if (h != hovered) { hovered = h; repaint(); }
    setMouseCursor(h >= 0 ? MouseCursor::PointingHandCursor : MouseCursor::NormalCursor);
}

void ProgressionView::mouseDown(const MouseEvent& e) {
    if (barsTotal() > barsShown() && overview().expanded(0, 6).contains(e.position)) {
        const float t = (e.position.x - overview().getX()) / overview().getWidth();
        page = jlimit(0, (barsTotal() - 1) / barsShown(), (int) (t * (float) barsTotal()) / barsShown());
        repaint();
        return;
    }
    const int i = chordAt(e.position);
    if (i >= 0) { showAlternatives(i); return; }
    if (!proc.hasMaterial() && roll().contains(e.position) && onEmptyClick) onEmptyClick();
}

void ProgressionView::showAlternatives(int index) {
    const auto* p = proc.current();
    if (p == nullptr || index >= (int) p->chords.size()) return;
    const auto& vc = p->chords[(size_t) index];
    const auto alts = proc.alternativesFor(index, 10);
    PopupMenu m;
    m.addSectionHeader(String(vc.symbol) + "   " + String(vc.roman) + "   " + join(vc.chord.spelledNotes()));
    if (alts.empty()) m.addItem(-1, "nothing else fits the melody here", false);
    for (size_t i = 0; i < alts.size(); ++i) {
        const auto& c = alts[i];
        String text = String(c.symbol()) + "     " + String(romanNumeral(c, p->key));
        if (c.source != Source::Diatonic) text << "     " << sourceName(c.source);
        m.addItem((int) i + 1, text);
    }
    juce::Component::SafePointer<ProgressionView> safe(this);
    const auto area = localAreaToGlobal(Rectangle<float>(xOf(vc.start), strip().getY(), xOf(vc.start + vc.length) - xOf(vc.start), strip().getHeight()).toNearestInt());
    m.showMenuAsync(PopupMenu::Options().withTargetScreenArea(area).withMinimumWidth(220), [safe, alts, index](int r) {
        if (safe == nullptr || r <= 0 || r > (int) alts.size()) return;
        safe->proc.replaceChord(index, alts[(size_t) r - 1]);
    });
}

String ProgressionView::getTooltip() {
    const auto* p = proc.current();
    if (p == nullptr || hovered < 0 || hovered >= (int) p->chords.size()) return {};
    const auto& c = p->chords[(size_t) hovered];
    String t = String(c.symbol) + " (" + String(c.roman) + "): " + join(c.chord.spelledNotes());
    if (c.chord.source != Source::Diatonic) t << ", " << sourceName(c.chord.source);
    if (c.passing) t << ", a passing chord";
    t << "\nClick for other chords that fit the melody here.";
    return t;
}

void ProgressionView::paint(Graphics& g) {
    g.setColour(Cua::bg);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), Cua::kR);
    const auto* p = proc.current();
    const auto* a = proc.material();
    const auto s = strip(), r = roll();
    const double first = page * barsShown() * 4.0, span = barsShown() * 4.0;

    // info line: the key and what this option does
    {
        auto line = Rectangle<float>(16.0f, (float) kHeaderH + 2.0f, (float) getWidth() - 32.0f, 22.0f);
        g.setFont(ChainedUpLookAndFeel::font(14.0f, true));
        g.setColour(Cua::ink);
        const String keyText = p != nullptr ? String(p->key.name()) : String(proc.keyInUse().name());
        g.drawText(keyText, line, Justification::centredLeft);
        const float kw = GlyphArrangement::getStringWidth(g.getCurrentFont(), keyText);
        g.setFont(ChainedUpLookAndFeel::font(12.0f));
        g.setColour(Cua::dim);
        String rest = proc.apvts.getParameter(AzIds::flavour)->getCurrentValueAsText();
        if (p != nullptr) rest << kDot << String(p->summary);
        if (proc.edited()) rest << kDot << "edited";
        if (proc.busy()) rest << kDot << "writing...";
        g.drawText(rest, line.withTrimmedLeft(kw + 10.0f), Justification::centredLeft);
    }

    // bar grid through strip and roll
    for (int b = 0; b <= barsShown() * 4; ++b) {
        const float x = xOf(first + b);
        g.setColour(b % 4 == 0 ? Cua::gridMaj : Cua::grid);
        g.fillRect(Rectangle<float>(x - 0.5f, s.getY(), 1.0f, r.getBottom() - s.getY()));
    }
    g.setFont(Cua::mono(9.5f));
    g.setColour(Cua::faint);
    for (int b = 0; b < barsShown(); ++b)
        g.drawText(String(page * barsShown() + b + 1), Rectangle<float>(xOf(first + b * 4.0) + 3.0f, r.getBottom() + 3.0f, 30.0f, 12.0f), Justification::centredLeft);

    // ---- piano roll
    g.setColour(Cua::well);
    g.fillRect(r);
    int lo = 127, hi = 0;
    auto widen = [&](int m) { lo = jmin(lo, m); hi = jmax(hi, m); };
    if (a != nullptr)
        for (const auto& n : a->notes)
            if (n.start < first + span && n.start + n.length > first) widen(n.midi);
    if (p != nullptr)
        for (const auto& c : p->chords) {
            if (c.start >= first + span || c.start + c.length <= first) continue;
            for (int m : c.notes) widen(m);
            if (c.bass >= 0) widen(c.bass);
        }
    if (lo > hi) { lo = 48; hi = 76; }
    lo -= 2; hi += 2;
    if (hi - lo < 28) { const int mid = (hi + lo) / 2; lo = mid - 14; hi = mid + 14; }
    const float rowH = r.getHeight() / (float) (hi - lo + 1);
    auto yOf = [&](int m) { return r.getBottom() - (float) (m - lo + 1) * rowH; };
    g.saveState();
    g.reduceClipRegion(r.toNearestInt());
    for (int m = lo; m <= hi; ++m) {
        const int pc = pcOf(m);
        if (pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10) {
            g.setColour(Cua::ink.withAlpha(0.025f));
            g.fillRect(Rectangle<float>(r.getX(), yOf(m), r.getWidth(), rowH));
        }
        if (pc == 0) {
            g.setColour(Cua::ink.withAlpha(0.07f));
            g.fillRect(Rectangle<float>(r.getX(), yOf(m) + rowH - 0.5f, r.getWidth(), 1.0f));
        }
    }
    for (int b = 0; b <= barsShown() * 4; ++b) {
        g.setColour(b % 4 == 0 ? Cua::gridMaj : Cua::grid);
        g.fillRect(Rectangle<float>(xOf(first + b) - 0.5f, r.getY(), 1.0f, r.getHeight()));
    }
    // the material's waveform, faint, behind
    if (a != nullptr && !a->overview.empty()) {
        RectangleList<float> wave;
        const int per = Analysis::kOverviewPerBeat;
        const int c0 = jmax(0, (int) (first * per)), c1 = jmin((int) a->overview.size(), (int) ((first + span) * per));
        const float cw = r.getWidth() / (float) (span * per), mid = r.getCentreY();
        for (int c = c0; c < c1; ++c) {
            const float h = a->overview[(size_t) c] * r.getHeight() * 0.42f;
            wave.addWithoutMerging({ r.getX() + (float) (c - first * per) * cw, mid - h, jmax(1.0f, cw), jmax(1.0f, 2.0f * h) });
        }
        g.setColour(AzColours::melody().withAlpha(0.07f));
        g.fillRectList(wave);
    }
    // the chords' notes
    if (p != nullptr)
        for (int i = 0; i < (int) p->chords.size(); ++i) {
            const auto& c = p->chords[(size_t) i];
            if (c.start >= first + span || c.start + c.length <= first) continue;
            const auto col = AzColours::forSource(c.chord.source);
            const float x0 = xOf(c.start) + 1.0f, x1 = xOf(c.start + c.length) - 1.0f;
            const float alpha = i == hovered ? 0.75f : 0.5f;
            for (int m : c.notes) {
                g.setColour(col.withAlpha(alpha));
                g.fillRoundedRectangle(Rectangle<float>(x0, yOf(m) + 0.5f, x1 - x0, jmax(2.0f, rowH - 1.0f)), 1.5f);
            }
            if (c.bass >= 0) {
                g.setColour(col.withAlpha(alpha * 0.55f));
                g.fillRoundedRectangle(Rectangle<float>(x0, yOf(c.bass) + 0.5f, x1 - x0, jmax(2.0f, rowH - 1.0f)), 1.5f);
            }
        }
    // the melody on top
    if (a != nullptr)
        for (const auto& n : a->notes) {
            if (n.start >= first + span || n.start + n.length <= first) continue;
            const auto rect = Rectangle<float>(xOf(n.start), yOf(n.midi) + 0.5f, jmax(2.0f, xOf(n.start + n.length) - xOf(n.start) - 1.0f), jmax(2.0f, rowH - 1.0f));
            g.setColour(AzColours::melody().withAlpha(0.55f + 0.4f * n.strength));
            g.fillRoundedRectangle(rect, 1.5f);
            g.setColour(Cua::bg.withAlpha(0.6f));
            g.drawRoundedRectangle(rect, 1.5f, 0.8f);
        }
    g.restoreState();

    // nothing to listen to yet: how to give it something
    if (a == nullptr || dropHover) {
        auto zone = r.reduced(10.0f);
        g.setColour(dropHover ? Cua::purple.withAlpha(0.1f) : Cua::side.withAlpha(0.82f));
        g.fillRoundedRectangle(zone, Cua::kR);
        Path border, dashed;
        border.addRoundedRectangle(zone.reduced(0.5f), 8.0f);
        const float dash[] = { 6.0f, 5.0f };
        PathStrokeType(1.2f).createDashedStroke(dashed, border, dash, 2);
        g.setColour(dropHover ? Cua::purple : Cua::faint);
        g.fillPath(dashed);
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(15.0f, true));
        g.drawText(dropHover ? String("Drop to write chords under it") : String("Drop a vocal, lead or sample here"), zone.withTrimmedBottom(34.0f), Justification::centred);
        g.setFont(ChainedUpLookAndFeel::font(12.0f));
        g.setColour(Cua::dim);
        g.drawText("or click to load, or capture the track while Live plays", zone.withTrimmedTop(6.0f), Justification::centred);
        g.drawText("WAV  AIFF  FLAC  MP3  MIDI" + kDot + "until then: free ideas in the key on the left", zone.withTrimmedTop(44.0f), Justification::centred);
    }

    // ---- chord blocks
    if (p != nullptr)
        for (int i = 0; i < (int) p->chords.size(); ++i) {
            const auto& c = p->chords[(size_t) i];
            if (c.start >= first + span || c.start + c.length <= first) continue;
            const auto col = AzColours::forSource(c.chord.source);
            auto box = Rectangle<float>(xOf(c.start) + 1.0f, s.getY(), xOf(c.start + c.length) - xOf(c.start) - 2.0f, s.getHeight());
            g.setColour(col.withAlpha(i == hovered ? 0.3f : (c.passing ? 0.1f : 0.18f)));
            g.fillRoundedRectangle(box, Cua::kR);
            g.setColour(col);
            g.fillRect(box.withHeight(2.0f));
            if (c.passing) {
                Path outline, dashed;
                outline.addRoundedRectangle(box.reduced(0.5f), Cua::kR);
                const float dash[] = { 3.0f, 3.0f };
                PathStrokeType(1.0f).createDashedStroke(dashed, outline, dash, 2);
                g.setColour(col.withAlpha(0.7f));
                g.fillPath(dashed);
            }
            const auto inner = box.reduced(6.0f, 6.0f);
            g.setColour(Cua::ink);
            g.setFont(ChainedUpLookAndFeel::font(box.getWidth() > 70.0f ? 16.0f : 13.0f, true));
            g.drawFittedText(String(c.symbol), inner.withHeight(22.0f).toNearestInt(), Justification::centredLeft, 1, 0.6f);
            if (inner.getWidth() > 14.0f) {
                g.setFont(Cua::mono(box.getWidth() > 70.0f ? 11.0f : 9.5f));
                g.setColour(col.interpolatedWith(Cua::ink, 0.35f));
                g.drawFittedText(String(c.roman), inner.withTrimmedTop(26.0f).withHeight(16.0f).toNearestInt(), Justification::centredLeft, 1, 0.5f);
            }
            if (proc.edited() && i == hovered) {
                g.setColour(Cua::dim);
                g.fillEllipse(box.getRight() - 9.0f, box.getY() + 7.0f, 4.0f, 4.0f);
            }
        }
    else {
        g.setFont(ChainedUpLookAndFeel::font(13.0f));
        g.setColour(Cua::dim);
        g.drawText(proc.busy() ? "writing..." : "no chords yet", s, Justification::centred);
    }

    // play head
    const double pb = proc.playBeat();
    if (pb >= first && pb < first + span) {
        const float x = xOf(pb);
        g.setColour(Cua::ink.withAlpha(0.85f));
        g.fillRect(Rectangle<float>(x - 1.0f, s.getY(), 2.0f, r.getBottom() - s.getY()));
    }

    // the page picker for long material
    if (barsTotal() > barsShown() && p != nullptr) {
        const auto o = overview();
        g.setColour(Cua::well);
        g.fillRoundedRectangle(o, Cua::kR);
        for (const auto& c : p->chords) {
            const float x0 = o.getX() + (float) (c.start / p->lengthBeats) * o.getWidth(), x1 = o.getX() + (float) ((c.start + c.length) / p->lengthBeats) * o.getWidth();
            g.setColour(AzColours::forSource(c.chord.source).withAlpha(0.55f));
            g.fillRect(Rectangle<float>(x0 + 0.5f, o.getY() + 3.0f, jmax(1.0f, x1 - x0 - 1.0f), o.getHeight() - 6.0f));
        }
        const float px0 = o.getX() + (float) (first / p->lengthBeats) * o.getWidth(), pw = (float) (span / p->lengthBeats) * o.getWidth();
        g.setColour(Cua::ink.withAlpha(0.8f));
        g.drawRoundedRectangle(Rectangle<float>(px0, o.getY(), pw, o.getHeight()).reduced(0.5f), Cua::kR, 1.2f);
        if (pb >= 0.0) {
            g.setColour(Cua::ink);
            g.fillRect(Rectangle<float>(o.getX() + (float) (pb / p->lengthBeats) * o.getWidth() - 0.5f, o.getY(), 1.0f, o.getHeight()));
        }
    }
}

// ------------------------------------------------------------------------------------ panel

AsterizmPanel::AsterizmPanel(AsterizmAudioProcessor& p)
    : proc(p),
      presets(p.presetManager(), &p.undo),
      keyCard("KEY"), shapeCard("SHAPE"), sourceCard("SOURCE"), midiCard("MIDI"), voiceCard("VOICING"),
      keyBox(p.apvts, AzIds::key, "The key's tonic. Auto: the one ASTERIZM hears in the material (or a file name like 'vox_Cm_124')"),
      scaleBox(p.apvts, AzIds::scale, "The scale. Auto: the one it hears. Modes (dorian, phrygian, lydian, mixolydian) only when the melody sings the note that sets them apart"),
      flavourBox(p.apvts, AzIds::flavour, "The harmonic language.\nDeep: minor 9ths, 11ths, sus (deep / tech house). Soul: 9ths, 13ths, ii-V turns.\n"
                                           "Cinematic: borrowed chords, sus and add9, mediant moves. Dark: minor, phrygian bII, minor-major 7ths.\n"
                                           "Dreamy: maj7, maj9, #11, 6/9. Pop Art: open triads, sus and add9, no stock loops"),
      rateBox(p.apvts, AzIds::rate, "How often the chord changes. Auto follows density and the melody"),
      phraseBox(p.apvts, AzIds::phrase, "Repeats the harmony every this many bars where the melody repeats, like a song does"),
      captureBars(p.apvts, AzIds::captureBars, "How much of the track to capture"),
      rhythmBox(p.apvts, AzIds::rhythm, "How the chords play, in the preview and the MIDI: held, off-beat stabs, 1/8 pulse, 3-3-2 syncopation or an arpeggio"),
      voicingBox(p.apvts, AzIds::voicing, "Close: within an octave. Open: spread like a keyboard player. Wide: big, cinematic spacing"),
      soundBox(p.apvts, AzIds::sound, "The preview sound (the MIDI plays whatever you put it on)"),
      density("density", p.apvts, AzIds::density, "Simple: triads and a chord a bar. Dense: 7ths, 9ths, 11ths and 13ths, more voices, faster changes and passing chords"),
      colour("colour", p.apvts, AzIds::colour, "0: strictly in the key. Higher: chords borrowed from the parallel modes, secondary dominants, "
                                               "tritone subs and chromatic mediants (always checked against the melody)"),
      materialTabs(p.apvts, AzIds::source, { "auto", "melody", "chords" },
                   "What the material is: a single line (vocal, lead) or chords (a loop or chord sample). Auto tells them apart. Applies to the next load or capture"),
      bassTabs(p.apvts, AzIds::bass, { "root", "glide", "pedal", "off" },
               "Root: the chord's root. Glide: inversions for a stepping bass line. Pedal: the tonic held under the changes. Off: no bass note"),
      registerField("register", p.apvts, AzIds::reg, "Moves the chords up or down (centred on C4 at 0)", 66),
      level("chords", p.apvts, AzIds::level, "Preview level of the chords", 52),
      output("out", p.apvts, AzIds::output, "Output gain", 40),
      view(p), drag(p),
      bypass("bypass", p.apvts, AzIds::bypass, "Bypass: the track passes through untouched"),
      preview("preview", p.apvts, AzIds::preview, "Play the chords along with Live's transport (in time with the captured bars, or from bar 1 for files)") {
    addAndMakeVisible(finishPicker);
    setLookAndFeel(&lnf);

    shapeCard.setHeader(&flavourBox, 112);
    midiCard.setHeader(&rhythmBox, 96);
    voiceCard.setHeader(&voicingBox, 96);

    for (int i = 0; i < AsterizmAudioProcessor::kOptions; ++i) {
        auto* b = optionTabs.add(new TextButton(String::charToString((juce_wchar) ('A' + i))));
        b->getProperties().set("tab", true);
        b->setColour(TextButton::buttonOnColourId, Cua::purple);
        b->onClick = [this, i] { proc.setOption(i); };
        addAndMakeVisible(b);
    }
    newIdeas.setTooltip("Four new progressions for the same material and settings");
    newIdeas.onClick = [this] { proc.newIdeas(); };
    load.setTooltip("Load a vocal, lead, sample or MIDI clip (or drop one anywhere on ASTERIZM)");
    load.onClick = [this] { browse(); };
    capture.setTooltip("Record this track from the next bar line while Live plays, then write chords under it");
    capture.onClick = [this] {
        if (proc.captureArmed() || proc.capturing()) proc.cancelCapture();
        else proc.armCapture();
    };
    save.setTooltip("Save the progression as a MIDI file in Music / Chained Up Audio / ASTERIZM");
    save.onClick = [this] {
        const auto f = proc.exportMidi();
        note = f.existsAsFile() ? "saved " + f.getFileName() : String("couldn't save");
        noteAt = Time::getMillisecondCounterHiRes();
        timerCallback();
    };
    play.setTooltip("Hear the chords with the material (when Live isn't playing)");
    play.onClick = [this] { proc.toggleAudition(); };
    drag.setTooltip("Drag into a MIDI track in Live: the chosen progression as a clip, in the rhythm you picked");
    view.onEmptyClick = [this] { browse(); };

    status.setFont(ChainedUpLookAndFeel::font(11.5f));
    status.setJustificationType(Justification::topLeft);
    status.setMinimumHorizontalScale(0.8f);
    for (auto* c : std::initializer_list<Component*> { &presets, &keyCard, &shapeCard, &sourceCard, &midiCard, &voiceCard, &keyBox, &scaleBox, &rateBox, &materialTabs,
                                                       &phraseBox, &captureBars, &soundBox, &density, &colour, &bassTabs, &registerField, &level, &output,
                                                       &view, &newIdeas, &load, &capture, &save, &play, &drag, &status, &bypass, &preview })
        addAndMakeVisible(c);
    for (auto* b : optionTabs) b->toFront(false);
    newIdeas.toFront(false);

    proc.changed.addChangeListener(this);
    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(10);
}

AsterizmPanel::~AsterizmPanel() {
    proc.changed.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void AsterizmPanel::browse() {
    chooser = std::make_unique<FileChooser>("Load a vocal, lead, sample or MIDI clip", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg;*.caf;*.mid;*.midi");
    Component::SafePointer<AsterizmPanel> safe(this);
    chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe](const FileChooser& fc) {
        const auto f = fc.getResult();
        if (safe != nullptr && f.existsAsFile()) safe->proc.loadFile(f);
    });
}

bool AsterizmPanel::isInterestedInFileDrag(const StringArray& files) {
    for (const auto& f : files)
        for (const auto& ext : kExts)
            if (f.endsWithIgnoreCase(ext)) return true;
    return false;
}

void AsterizmPanel::filesDropped(const StringArray& files, int, int) {
    view.setDragHover(false);
    for (const auto& f : files)
        for (const auto& ext : kExts)
            if (f.endsWithIgnoreCase(ext)) { proc.loadFile(File(f)); return; }
}

void AsterizmPanel::timerCallback() {
    const int n = (int) proc.options().size();
    for (int i = 0; i < optionTabs.size(); ++i) {
        auto* b = optionTabs[i];
        b->setEnabled(i < n);
        b->setToggleState(i == proc.optionIndex() && n > 0, dontSendNotification);
        if (i < n) {
            const auto& pr = proc.options()[(size_t) i];
            String t = "Option " + b->getButtonText() + ": ";
            for (size_t k = 0; k < pr.chords.size() && k < 6; ++k) t << (k ? "  " : "") << String(pr.chords[k].symbol);
            if (pr.chords.size() > 6) t << " ...";
            t << "\n" << String(pr.summary);
            b->setTooltip(t);
        }
    }
    const bool ready = proc.current() != nullptr && !proc.busy();
    drag.setEnabled(ready);
    save.setEnabled(ready);
    newIdeas.setEnabled(!proc.busy());
    capture.setButtonText(proc.capturing() ? "stop" : proc.captureArmed() ? "armed" : "capture");
    capture.setToggleState(proc.captureArmed() || proc.capturing(), dontSendNotification);
    capture.setColour(TextButton::buttonOnColourId, Cua::alt);
    play.setButtonText(proc.auditioning() ? "stop" : "play");
    play.setToggleState(proc.auditioning(), dontSendNotification);

    // what's going on with the material
    const bool fresh = note.isNotEmpty() && Time::getMillisecondCounterHiRes() - noteAt < 4000.0;
    String text;
    bool warn = false;
    if (fresh) text = note;
    else if (proc.lastError().isNotEmpty()) { text = proc.lastError(); warn = true; }
    else if (proc.capturing()) {
        const int bars = 2 << jlimit(0, 3, roundToInt(proc.apvts.getRawParameterValue(AzIds::captureBars)->load()));
        text = "recording bar " + String(jmin(bars, 1 + (int) (proc.captureProgress() * (float) bars))) + " of " + String(bars) + "...";
    } else if (proc.captureArmed()) text = "armed: recording starts on the next bar line when Live plays";
    else if (proc.busy() && !proc.hasMaterial()) text = "listening...";
    else if (const auto* a = proc.material()) {
        text = proc.materialName() + "\n" + String(roundToInt(a->bpm)) + " bpm" + kDot + String(a->bars()) + (a->bars() == 1 ? " bar" : " bars") + kDot +
               String((int) a->notes.size()) + " notes" + kDot + (a->polyphonic ? "chords" : "melody");
        if (a->bars() > 32) text << "\nchords for the first 32 bars";
    } else text = "Drop or load a vocal, lead, sample or MIDI clip, or capture the track.";
    status.setText(text, dontSendNotification);
    status.setColour(Label::textColourId, warn ? Cua::warn : Cua::dim);
    repaint(keyCard.getBounds());

    // group parameter moves into one undo step once they settle
    const int nUndo = proc.undo.getNumActionsInCurrentTransaction();
    if (nUndo > 0 && nUndo == lastUndoCount) {
        if (++quietTicks > 4) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = nUndo;
}

void AsterizmPanel::caption(Graphics& g, const String& text, int x, int y, int w) const {
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText(String(text).toUpperCase(), x, y, w, 16, Justification::centredLeft);
}

void AsterizmPanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), 250);
    Cua::paintBrand(g, "ASTERIZM", "chord progression writer", 20.0f, 250);

    // right column plate
    const int rx = getWidth() - 16 - 212;
    g.setColour(Cua::side);
    g.fillRoundedRectangle(Rectangle<float>((float) rx - 8, 60, 228, (float) getHeight() - 60 - 16), Cua::kR);
    g.setColour(Cua::line);
    g.drawRoundedRectangle(view.getBounds().toFloat().expanded(1.0f), Cua::kR, 1.0f);
}

void AsterizmPanel::paintOverChildren(Graphics& g) {
    // KEY card: what was heard
    const auto k = keyCard.getBounds();
    g.setFont(ChainedUpLookAndFeel::font(12.0f));
    g.setColour(Cua::dim);
    const auto& heard = proc.heardKeys();
    const int x = k.getX() + 14, w = k.getWidth() - 28;
    if (!heard.empty()) {
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(13.0f, true));
        g.drawText("heard " + String(heard.front().key.name()), x, k.getY() + 74, w - 50, 18, Justification::centredLeft);
        g.setFont(Cua::mono(11.5f));
        g.setColour(Cua::dim);
        g.drawText(String(roundToInt(heard.front().confidence * 100.0f)) + " %", x + w - 50, k.getY() + 74, 50, 18, Justification::centredRight);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        String alt = "or " + String(heard[1].key.name());
        if (heard.size() > 2) alt << ", " << String(heard[2].key.name());
        g.drawText(alt, x, k.getY() + 94, w, 16, Justification::centredLeft);
        if (const auto* a = proc.material()) {
            const int cents = roundToInt(a->tuningCents);
            g.drawText("tuning " + String(cents > 0 ? "+" : "") + String(cents) + " cents", x, k.getY() + 112, w, 16, Justification::centredLeft);
        }
    } else {
        g.drawFittedText("Nothing heard yet: writing in " + String(proc.keyInUse().name()) + ". Pick a key and scale, or load material.", x, k.getY() + 74, w, 46,
                         Justification::topLeft, 3, 0.9f);
    }
    if (!proc.keyIsAuto()) {
        g.setColour(Cua::purple);
        g.setFont(ChainedUpLookAndFeel::font(11.5f, true));
        g.drawText("using " + String(proc.keyInUse().name()), x, k.getY() + 130, w, 16, Justification::centredLeft);
    }

    // SHAPE card captions
    const auto s = shapeCard.getBounds();
    caption(g, "chord rate", s.getX() + 14, rateBox.getY() + 5);
    caption(g, "phrase", s.getX() + 14, phraseBox.getY() + 5);
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.setColour(Cua::faint);
    g.drawFittedText("Every chord is checked against the melody: no held note ever sits a semitone from a chord tone.",
                     s.getX() + 14, phraseBox.getBottom() + 10, s.getWidth() - 28, 30, Justification::topLeft, 2, 0.9f);

    // colour legend under the sidebar cards
    const int ly = shapeCard.getBottom() + 12;
    auto legend = [&](int lx, Colour c, const String& t) {
        g.setColour(c);
        g.fillRoundedRectangle((float) lx, (float) ly + 4, 8, 8, 1.5f);
        g.setColour(Cua::dim);
        g.setFont(ChainedUpLookAndFeel::font(11.0f));
        g.drawText(t, lx + 12, ly, 80, 16, Justification::centredLeft);
    };
    legend(18, Cua::purple, "in key");
    legend(78, Cua::alt, "borrowed");
    legend(150, AzColours::dominant(), "dominant");
    g.setColour(AzColours::melody());
    g.fillRoundedRectangle(18.0f, (float) ly + 24, 8, 8, 1.5f);
    g.setColour(Cua::dim);
    g.drawText("the material (vocal, lead, sample)", 30, ly + 20, 200, 16, Justification::centredLeft);
    Cua::paintMakerMark(g, Rectangle<float>(14.0f, (float) bypass.getY(), 222.0f, (float) bypass.getHeight()));

    // SOURCE / VOICING captions
    caption(g, "length", sourceCard.getX() + 14, captureBars.getY() + 4);
    caption(g, "material", sourceCard.getX() + 14, materialTabs.getY() - 18);
    caption(g, "bass", voiceCard.getX() + 14, bassTabs.getY() - 18);
    if (note.isEmpty() || Time::getMillisecondCounterHiRes() - noteAt >= 4000.0) {
        g.setFont(ChainedUpLookAndFeel::font(11.0f));
        g.setColour(Cua::faint);
        g.drawFittedText("or save it to Music / Chained Up Audio / ASTERIZM", midiCard.getX() + 14, save.getBottom() + 6, midiCard.getWidth() - 28, 28,
                         Justification::topLeft, 2, 0.9f);
    }
}

void AsterizmPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(250));
    const int W = getWidth(), H = getHeight();
    const int by = H - 16 - 30;

    // sidebar
    keyCard.setBounds(14, 72, 222, 152);
    keyBox.setBounds(26, 108, 92, 26);
    scaleBox.setBounds(124, 108, 100, 26);
    shapeCard.setBounds(14, 232, 222, 296);
    density.setBounds(28, 270, 88, 118);
    colour.setBounds(134, 270, 88, 118);
    rateBox.setBounds(114, 400, 110, 26);
    phraseBox.setBounds(114, 432, 110, 26);

    // centre
    presets.setBounds(266, 16, presets.preferredWidth(), 30);
    const int rx = W - 16 - 212;
    const int vw = rx - 16 - 266;
    view.setBounds(266, 60, vw, by - 12 - 60);
    for (int i = 0; i < optionTabs.size(); ++i) optionTabs[i]->setBounds(266 + 14 + i * 40, 60 + 12, 34, 26);
    newIdeas.setBounds(266 + vw - 14 - 104, 72, 104, 26);
    bypass.setBounds(266, by, 84, 30);
    play.setBounds(358, by, 70, 30);
    preview.setBounds(436, by, 84, 30);
    soundBox.setBounds(528, by, 82, 30);
    level.setBounds(view.getRight() - 140, by, 140, 30);

    // right column
    sourceCard.setBounds(rx, 68, 212, 214);
    load.setBounds(rx + 12, 106, 90, 28);
    capture.setBounds(rx + 110, 106, 90, 28);
    captureBars.setBounds(rx + 110, 140, 90, 24);
    materialTabs.setBounds(rx + 12, 190, 188, 24);
    status.setBounds(rx + 8, 222, 196, 56);
    midiCard.setBounds(rx, 290, 212, 156);
    drag.setBounds(rx + 12, 330, 188, 44);
    save.setBounds(rx + 12, 382, 188, 28);
    voiceCard.setBounds(rx, 454, 212, 128);
    bassTabs.setBounds(rx + 12, 512, 188, 24);
    registerField.setBounds(rx + 12, 546, 188, 26);
    output.setBounds(rx, by, 212, 30);
}

// ------------------------------------------------------------------------------------ editor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800;
} // namespace

AsterizmEditor::AsterizmEditor(AsterizmAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    int w = AsterizmPanel::kWidth, h = AsterizmPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) { w = savedW; h = cua::heightFor(savedW, AsterizmPanel::kWidth, AsterizmPanel::kHeight); }
    cua::lockAspect(*this, AsterizmPanel::kWidth, AsterizmPanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void AsterizmEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) AsterizmPanel::kWidth, (float) getHeight() / (float) AsterizmPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
