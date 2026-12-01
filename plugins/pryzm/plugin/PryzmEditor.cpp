#include "PryzmEditor.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpWindow.h"

using namespace juce;
using namespace pryzm;

namespace {
const StringArray kExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf", ".mid", ".midi" };

String join(const std::vector<std::string>& v) {
    String s;
    for (const auto& x : v) s << (s.isEmpty() ? "" : " ") << String(x);
    return s;
}

bool isAccidentalChar(juce_wchar c) {
    return c == 0x266d || c == 0x266e || c == 0x266f || c == 0x1d12a || c == 0x1d12b;
}

// Clean musical chord label with zero extension numbers ("E♭m", "A♭m", "D♭", "G♭", "F♯ø", "C°"),
// keeping slash bass ("/G", "/E♭") if present.
// When forDisplay is true, maps minor 'm' to Bolden Display's custom lowercase 'm' (U+E875) and
// quality symbols to the Bolden-matched SMuFL glyphs so chords match the PRYZM display face.
String chordLabel(const Chord& c, const std::string& fullSymbol = {}, bool forDisplay = false) {
    String s(c.simpleSymbol());
    const String full(fullSymbol);
    for (int i = 1; i + 1 < full.length(); ++i) {
        if (full[i] == '/' && full[i + 1] >= 'A' && full[i + 1] <= 'G') {
            s << full.substring(i);
            break;
        }
    }
    if (forDisplay) {
        s = s.replace("m", String::charToString(0xe875))
             .replace("sus", String::charToString(0xe876) + String::charToString(0xe877) + String::charToString(0xe876))
             .replace(String::charToString(0x00b0), String::charToString(0xe870))
             .replace(String::charToString(0x00f8), String::charToString(0xe871));
    } else {
        s = s.replace(String::charToString(0x00b0), String::charToString(0xe870))
             .replace(String::charToString(0x00f8), String::charToString(0xe871))
             .replace("+", String::charToString(0xe872));
    }
    return s;
}

// Typeset a chord symbol in Bolden Display (matching the PRYZM wordmark) with our custom
// Bolden-weight musical glyphs (♭, ♯, ♮, 𝄪, 𝄫, °, ø, +, /, lowercase m).
void drawChordSymbol(Graphics& g, const String& sym, Rectangle<float> area, float rootSize, Colour rootCol, Colour extCol) {
    if (sym.isEmpty() || area.getWidth() < 4.0f) return;

    String mainPart = sym, bassPart;
    for (int i = 1; i + 1 < sym.length(); ++i) {
        if (sym[i] == '/' && sym[i + 1] >= 'A' && sym[i + 1] <= 'G') {
            mainPart = sym.substring(0, i);
            bassPart = sym.substring(i + 1);
            break;
        }
    }

    int split = 0;
    if (mainPart.isNotEmpty() && mainPart[0] >= 'A' && mainPart[0] <= 'G') split = 1;
    String root = mainPart.substring(0, split);
    String acc;
    while (split < mainPart.length() && isAccidentalChar(mainPart[split])) acc << String::charToString(mainPart[split++]);
    String ext = mainPart.substring(split);

    struct Run { String text; float scale; float lead; Colour col; };
    std::vector<Run> runs;
    if (root.isNotEmpty()) runs.push_back({ root, 1.0f, 0.0f, rootCol });
    if (acc.isNotEmpty())  runs.push_back({ acc,  0.94f, 0.01f, rootCol });
    if (ext.isNotEmpty())
        runs.push_back({ ext, 0.94f, 0.02f, extCol });
    if (bassPart.isNotEmpty()) {
        runs.push_back({ "/", 0.82f, 0.06f, extCol.withAlpha(0.7f) });
        runs.push_back({ bassPart, 0.84f, 0.04f, extCol });
    }

    auto runAdvance = [](const Font& f, const String& s) {
        GlyphArrangement ga;
        ga.addLineOfText(f, s, 0.0f, 0.0f);
        float adv = 0.0f;
        for (int i = 0; i < ga.getNumGlyphs(); ++i) adv = jmax(adv, ga.getGlyph(i).getRight());
        return adv;
    };

    auto measure = [&](float sz) {
        float w = 0.0f;
        for (const auto& r : runs)
            w += r.lead * sz + runAdvance(Cua::display(sz * r.scale), r.text);
        return w;
    };

    float sz = rootSize;
    float totalW = measure(sz);
    if (totalW > area.getWidth() && totalW > 1.0f) {
        sz = jmax(12.0f, sz * (area.getWidth() / totalW));
        totalW = measure(sz);
    }
    const float hScale = totalW > area.getWidth() && totalW > 1.0f ? jmax(0.65f, area.getWidth() / totalW) : 1.0f;
    // BoldenDisplay capHeight is 0.772 em, so vertical centring puts baseline at centreY + 0.36 * sz.
    const float baseY = area.getCentreY() + sz * 0.36f;

    Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(area.toNearestInt());
    if (hScale < 0.999f)
        g.addTransform(AffineTransform::translation(-area.getX(), 0.0f).scaled(hScale, 1.0f).translated(area.getX(), 0.0f));

    float x = area.getX();
    for (const auto& r : runs) {
        x += r.lead * sz;
        const auto f = Cua::display(sz * r.scale);
        GlyphArrangement ga;
        ga.addLineOfText(f, r.text, x, baseY);
        g.setColour(r.col);
        ga.draw(g);
        x += runAdvance(f, r.text);
    }
}
} // namespace

// ------------------------------------------------------------------------------------ widgets

PzKnob::PzKnob(const String& caption, PzAPVTS& state, const char* id, const String& tip)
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

void PzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

PzField::PzField(const String& caption, PzAPVTS& state, const char* id, const String& tip, int captionWidth)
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

void PzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    slider.setBounds(r);
}

PzToggle::PzToggle(const String& text, PzAPVTS& state, const char* id, const String& tip) : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

PzCombo::PzCombo(PzAPVTS& state, const char* id, const String& tip) : attachment(state, id, box) {
    box.addItemList(state.getParameter(id)->getAllValueStrings(), 1);
    box.setSelectedItemIndex(roundToInt(state.getRawParameterValue(id)->load()), dontSendNotification);
    box.setTooltip(tip);
    addAndMakeVisible(box);
}

PzCard::PzCard(const String& t) : title(t) { setInterceptsMouseClicks(false, true); }

void PzCard::paint(Graphics& g) {
    Cua::paintCard(g, getLocalBounds().toFloat().reduced(0.5f));
    Cua::paintHeading(g, title, Rectangle<float>(14, 8, 140, 24));
}

void PzCard::resized() {
    if (header != nullptr) header->setBounds(getWidth() - 10 - headerW, 8, headerW, 24);
}

// ------------------------------------------------------------------------------------ option cards

MidiCard::MidiCard(PryzmAudioProcessor& p, int i) : proc(p), index(i) { setMouseCursor(MouseCursor::DraggingHandCursor); }

String MidiCard::getTooltip() { return "Drag to a MIDI track"; }

void MidiCard::mouseDrag(const MouseEvent& e) {
    if (dragged || e.getDistanceFromDragStart() < 6 || !isPositiveAndBelow(index, (int) proc.options().size())) return;
    dragged = true;
    repaint();
    const auto file = proc.exportMidi(index);
    if (file.existsAsFile()) DragAndDropContainer::performExternalDragDropOfFiles({ file.getFullPathName() }, false, this);
}

void MidiCard::mouseUp(const MouseEvent&) {
    if (!dragged) proc.setOption(index);
    dragged = false;
    repaint();
}

void MidiCard::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool has = isPositiveAndBelow(index, (int) proc.options().size());
    const bool selected = has && index == proc.optionIndex();
    g.setColour(selected ? Cua::raised : (hover ? Cua::raised.interpolatedWith(Cua::bg, 0.5f) : Cua::bg));
    g.fillRoundedRectangle(r, Cua::kR);
    g.setColour(selected ? Cua::purple : (hover ? Cua::lineHi : Cua::line));
    g.drawRoundedRectangle(r, Cua::kR, selected ? 1.6f : 1.0f);

    // header: letter, what it does, grip
    const String letter = String::charToString((juce_wchar) ('A' + index));
    const auto badge = Rectangle<float>(8.0f, 7.0f, 20.0f, 18.0f);
    g.setColour(selected ? Cua::purple : Cua::well);
    g.fillRoundedRectangle(badge, Cua::kR);
    g.setColour(selected ? Cua::onAccent : Cua::ink);
    g.setFont(ChainedUpLookAndFeel::font(12.5f, true));
    g.drawText(letter, badge, Justification::centred);
    g.setColour(hover || selected ? Cua::ink.withAlpha(0.8f) : Cua::faint);
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col) g.fillEllipse(r.getRight() - 17.0f + (float) col * 5.0f, 9.0f + (float) row * 5.0f, 2.5f, 2.5f);
    if (!has) {
        g.setColour(Cua::faint);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        g.drawText(proc.busy() ? "writing..." : "", r, Justification::centred);
        return;
    }
    const auto& pr = proc.options()[(size_t) index];

    // mini roll
    const auto roll = Rectangle<float>(8.0f, 30.0f, r.getWidth() - 16.0f, r.getHeight() - 30.0f - 36.0f);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(roll, Cua::kR);
    int lo = 127, hi = 0;
    for (const auto& c : pr.chords) {
        for (int m : c.notes) { lo = jmin(lo, m); hi = jmax(hi, m); }
        if (c.bass >= 0) { lo = jmin(lo, c.bass); hi = jmax(hi, c.bass); }
    }
    const auto* a = proc.material();
    if (a != nullptr)
        for (const auto& n : a->notes) if (n.start < pr.lengthBeats) { lo = jmin(lo, n.midi); hi = jmax(hi, n.midi); }
    if (lo > hi) { lo = 48; hi = 72; }
    lo -= 1; hi += 1;
    const float rowH = roll.getHeight() / (float) (hi - lo + 1);
    auto xOf = [&](double beat) { return roll.getX() + (float) (beat / jmax(1.0, pr.lengthBeats)) * roll.getWidth(); };
    auto yOf = [&](int m) { return roll.getBottom() - (float) (m - lo + 1) * rowH; };
    for (const auto& c : pr.chords) {
        const auto col = PzColours::forSource(c.chord.source);
        const float x0 = xOf(c.start) + 0.5f, w = jmax(1.0f, xOf(c.start + c.length) - xOf(c.start) - 1.0f);
        g.setColour(col.withAlpha(0.6f));
        for (int m : c.notes) g.fillRect(Rectangle<float>(x0, yOf(m), w, jmax(1.0f, rowH - 0.5f)));
        if (c.bass >= 0) { g.setColour(col.withAlpha(0.35f)); g.fillRect(Rectangle<float>(x0, yOf(c.bass), w, jmax(1.0f, rowH - 0.5f))); }
        g.setColour(col);
        g.fillRect(Rectangle<float>(x0, roll.getY(), w, 2.0f));
    }
    if (a != nullptr) {
        g.setColour(PzColours::melody().withAlpha(0.85f));
        for (const auto& n : a->notes)
            if (n.start < pr.lengthBeats)
                g.fillRect(Rectangle<float>(xOf(n.start), yOf(n.midi), jmax(1.0f, xOf(n.start + n.length) - xOf(n.start) - 0.5f), jmax(1.0f, rowH - 0.5f)));
    }
    if (selected) {
        const double pb = proc.playBeat();
        if (pb >= 0.0) { g.setColour(Cua::ink); g.fillRect(Rectangle<float>(xOf(pb) - 0.5f, roll.getY(), 1.0f, roll.getHeight())); }
    }

    // the chords, matched to Bolden Display (PRYZM's display face)
    String names;
    for (size_t k = 0; k < pr.chords.size(); ++k) names << (k ? "   " : "") << chordLabel(pr.chords[k].chord, pr.chords[k].symbol, true);
    g.setColour(selected ? Cua::ink : Cua::ink.withAlpha(0.86f));
    g.setFont(Cua::display(17.5f));
    g.drawFittedText(names, Rectangle<int>(9, (int) roll.getBottom() + 4, getWidth() - 18, 30), Justification::centredLeft, 2, 0.78f);
}

// ------------------------------------------------------------------------------------ the progression

ProgressionView::ProgressionView(PryzmAudioProcessor& p) : proc(p) {}

Rectangle<float> ProgressionView::strip() const { return { 16.0f, 14.0f, (float) getWidth() - 32.0f, 62.0f }; }

Rectangle<float> ProgressionView::roll() const {
    const float bottom = (float) getHeight() - (barsTotal() > barsShown() ? 46.0f : 26.0f);
    return { 16.0f, 84.0f, (float) getWidth() - 32.0f, jmax(40.0f, bottom - 84.0f) };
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
    const auto curLabel = chordLabel(vc.chord, vc.symbol);
    const auto rawAlts = proc.alternativesFor(index, 28);
    std::vector<Chord> alts;
    StringArray seen;
    seen.add(curLabel);
    for (const auto& c : rawAlts) {
        const auto lbl = chordLabel(c);
        if (seen.contains(lbl)) continue;
        seen.add(lbl);
        alts.push_back(c);
        if (alts.size() >= 10) break;
    }
    PopupMenu m;
    m.addSectionHeader(curLabel);
    if (alts.empty()) m.addItem(-1, "no other chord fits here", false);
    for (size_t i = 0; i < alts.size(); ++i)
        m.addItem((int) i + 1, chordLabel(alts[i]));
    juce::Component::SafePointer<ProgressionView> safe(this);
    const auto area = localAreaToGlobal(Rectangle<float>(xOf(vc.start), strip().getY(), xOf(vc.start + vc.length) - xOf(vc.start), strip().getHeight()).toNearestInt());
    m.showMenuAsync(PopupMenu::Options().withTargetScreenArea(area).withMinimumWidth(180), [safe, alts, index](int r) {
        if (safe == nullptr || r <= 0 || r > (int) alts.size()) return;
        safe->proc.replaceChord(index, alts[(size_t) r - 1]);
    });
}

String ProgressionView::getTooltip() {
    const auto* p = proc.current();
    if (p == nullptr || hovered < 0 || hovered >= (int) p->chords.size()) return {};
    return join(p->chords[(size_t) hovered].chord.spelledNotes());
}

void ProgressionView::paint(Graphics& g) {
    g.setColour(Cua::bg);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), Cua::kR);
    const auto* p = proc.current();
    const auto* a = proc.material();
    const auto s = strip(), r = roll();
    const double first = page * barsShown() * 4.0, span = barsShown() * 4.0;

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
        const int per = Analysis::kOverviewPerBeat;
        const int c0 = jmax(0, (int) (first * per)), c1 = jmin((int) a->overview.size(), (int) ((first + span) * per));
        const float cw = r.getWidth() / (float) (span * per), mid = r.getCentreY();
        cua::spec::Envelope wave(cw * 0.5f);
        for (int c = c0; c < c1; ++c) {
            const float h = a->overview[(size_t) c] * r.getHeight() * 0.42f;
            wave.add(r.getX() + ((float) (c - first * per) + 0.5f) * cw, mid - h, mid + h);
        }
        g.setColour(PzColours::melody().withAlpha(0.07f));
        g.fillPath(wave.done());
    }
    // the chords' notes
    if (p != nullptr)
        for (int i = 0; i < (int) p->chords.size(); ++i) {
            const auto& c = p->chords[(size_t) i];
            if (c.start >= first + span || c.start + c.length <= first) continue;
            const auto col = PzColours::forSource(c.chord.source);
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
            g.setColour(PzColours::melody().withAlpha(0.55f + 0.4f * n.strength));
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
        g.setColour(dropHover ? Cua::ink : Cua::dim);
        g.setFont(ChainedUpLookAndFeel::font(15.0f, true));
        g.drawText(dropHover ? String("Drop") : String("Drop audio or MIDI here"), zone, Justification::centred);
    }

    // ---- chord blocks
    if (p != nullptr)
        for (int i = 0; i < (int) p->chords.size(); ++i) {
            const auto& c = p->chords[(size_t) i];
            if (c.start >= first + span || c.start + c.length <= first) continue;
            const auto col = PzColours::forSource(c.chord.source);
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
            const auto inner = box.reduced(8.0f, 6.0f);
            drawChordSymbol(g, chordLabel(c.chord, c.symbol, true), inner, box.getWidth() > 70.0f ? 26.0f : 20.0f, Cua::ink, Cua::ink.withAlpha(0.84f));
            if (proc.edited() && i == hovered) {
                g.setColour(Cua::dim);
                g.fillEllipse(box.getRight() - 9.0f, box.getY() + 7.0f, 4.0f, 4.0f);
            }
        }
    else {
        g.setFont(ChainedUpLookAndFeel::font(13.0f));
        g.setColour(Cua::dim);
        g.drawText(proc.busy() ? "..." : "", s, Justification::centred);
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
            g.setColour(PzColours::forSource(c.chord.source).withAlpha(0.55f));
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

PryzmPanel::PryzmPanel(PryzmAudioProcessor& p)
    : proc(p),
      presets(p.presetManager(), &p.undo),
      keyCard("KEY"), shapeCard("SHAPE"), sourceCard("SOURCE"),
      keyBox(p.apvts, PzIds::key, "Key (auto: heard)"),
      scaleBox(p.apvts, PzIds::scale, "Scale (auto: heard)"),
      flavourBox(p.apvts, PzIds::flavour, "Style"),
      captureBars(p.apvts, PzIds::captureBars, "Capture length"),
      rhythmBox(p.apvts, PzIds::rhythm, "Rhythm"),
      soundBox(p.apvts, PzIds::sound, "Preview sound"),
      density("density", p.apvts, PzIds::density, "Simple to dense"),
      colour("colour", p.apvts, PzIds::colour, "In key to colourful"),
      level("chords", p.apvts, PzIds::level, "Chord level", 52),
      output("out", p.apvts, PzIds::output, "Output", 40),
      view(p),
      bypass("bypass", p.apvts, PzIds::bypass, "Bypass"),
      preview("preview", p.apvts, PzIds::preview, "Play chords with Live") {
    addAndMakeVisible(finishPicker);
    setLookAndFeel(&lnf);
    shapeCard.setHeader(&flavourBox, 112);

    for (int i = 0; i < PryzmAudioProcessor::kOptions; ++i) addAndMakeVisible(cards.add(new MidiCard(proc, i)));
    fit.setTooltip("Fit settings to the material");
    fit.onClick = [this] { proc.autoFit(); };
    newIdeas.setTooltip("Eight new progressions");
    newIdeas.onClick = [this] { proc.newIdeas(); };
    load.onClick = [this] { browse(); };
    capture.setTooltip("Record the track from the next bar");
    capture.onClick = [this] {
        if (proc.captureArmed() || proc.capturing()) proc.cancelCapture();
        else proc.armCapture();
    };
    save.setTooltip("Save to Music / Chained Up Audio / PRYZM");
    save.onClick = [this] {
        const auto f = proc.exportMidi();
        note = f.existsAsFile() ? String("saved") : String("couldn't save");
        noteAt = Time::getMillisecondCounterHiRes();
        timerCallback();
    };
    play.onClick = [this] { proc.toggleAudition(); };
    view.onEmptyClick = [this] { browse(); };

    status.setFont(ChainedUpLookAndFeel::font(12.0f));
    status.setJustificationType(Justification::topLeft);
    status.setMinimumHorizontalScale(0.8f);
    for (auto* c : std::initializer_list<Component*> { &presets, &keyCard, &shapeCard, &sourceCard, &keyBox, &scaleBox, &captureBars, &rhythmBox, &soundBox,
                                                       &density, &colour, &level, &output, &view, &fit, &newIdeas, &load, &capture, &save, &play, &status,
                                                       &bypass, &preview })
        addAndMakeVisible(c);

    proc.changed.addChangeListener(this);
    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(10);
}

PryzmPanel::~PryzmPanel() {
    proc.changed.removeChangeListener(this);
    setLookAndFeel(nullptr);
}

void PryzmPanel::browse() {
    chooser = std::make_unique<FileChooser>("Load audio or MIDI", File(), "*.wav;*.aif;*.aiff;*.flac;*.mp3;*.m4a;*.aac;*.ogg;*.caf;*.mid;*.midi");
    Component::SafePointer<PryzmPanel> safe(this);
    chooser->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [safe](const FileChooser& fc) {
        const auto f = fc.getResult();
        if (safe != nullptr && f.existsAsFile()) safe->proc.loadFile(f);
    });
}

bool PryzmPanel::isInterestedInFileDrag(const StringArray& files) {
    for (const auto& f : files)
        for (const auto& ext : kExts)
            if (f.endsWithIgnoreCase(ext)) return true;
    return false;
}

void PryzmPanel::filesDropped(const StringArray& files, int, int) {
    view.setDragHover(false);
    for (const auto& f : files)
        for (const auto& ext : kExts)
            if (f.endsWithIgnoreCase(ext)) { proc.loadFile(File(f)); return; }
}

void PryzmPanel::timerCallback() {
    for (auto* c : cards) c->repaint();
    fit.setEnabled(proc.hasMaterial() && !proc.busy());
    fit.setToggleState(proc.fitActive(), dontSendNotification);
    save.setEnabled(proc.current() != nullptr && !proc.busy());
    newIdeas.setEnabled(!proc.busy());
    capture.setButtonText(proc.capturing() ? "stop" : proc.captureArmed() ? "armed" : "capture");
    capture.setToggleState(proc.captureArmed() || proc.capturing(), dontSendNotification);
    capture.setColour(TextButton::buttonOnColourId, Cua::alt);
    play.setButtonText(proc.auditioning() ? "stop" : "play");
    play.setToggleState(proc.auditioning(), dontSendNotification);

    const bool fresh = note.isNotEmpty() && Time::getMillisecondCounterHiRes() - noteAt < 3000.0;
    String text;
    bool warn = false;
    if (fresh) text = note;
    else if (proc.lastError().isNotEmpty()) { text = proc.lastError(); warn = true; }
    else if (proc.capturing()) {
        const int bars = (2 << jlimit(0, 2, roundToInt(proc.apvts.getRawParameterValue(PzIds::captureBars)->load())));
        text = "recording " + String(jmin(bars, 1 + (int) (proc.captureProgress() * (float) bars))) + " / " + String(bars);
    } else if (proc.captureArmed()) text = "waiting for Live";
    else if (proc.busy() && !proc.hasMaterial()) text = "listening...";
    else if (proc.hasMaterial()) text = proc.materialName();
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

void PryzmPanel::caption(Graphics& g, const String& text, int x, int y, int w) const {
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText(String(text).toUpperCase(), x, y, w, 16, Justification::centredLeft);
}

void PryzmPanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), 250);
    Cua::paintBrand(g, "PRYZM", "chord writer", 20.0f, 250);
    g.setColour(Cua::line);
    g.drawRoundedRectangle(view.getBounds().toFloat().expanded(1.0f), Cua::kR, 1.0f);
}

void PryzmPanel::paintOverChildren(Graphics& g) {
    // the key in use: tonic in Bolden Display (matching PRYZM & chord symbols), mode beside it
    const auto k = keyCard.getBounds();
    const auto key = proc.keyInUse();
    const String tonic(key.tonicName());
    const String mode(modeName(key.mode));
    const auto tonicFont = Cua::display(24.0f);
    const float tx = (float) k.getX() + 14.0f, baseY = (float) k.getY() + 92.0f;
    GlyphArrangement ga;
    ga.addLineOfText(tonicFont, tonic, tx, baseY);
    g.setColour(Cua::ink);
    ga.draw(g);
    float mx = tx;
    for (int i = 0; i < ga.getNumGlyphs(); ++i) mx = jmax(mx, ga.getGlyph(i).getRight());
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::font(13.5f));
    g.drawSingleLineText(mode, roundToInt(mx + 8.0f), roundToInt(baseY));
    caption(g, "length", sourceCard.getX() + 14, captureBars.getY() + 4);
    Cua::paintMakerMark(g, Rectangle<float>(16.0f, (float) getHeight() - 46.0f, 250.0f - 32.0f, 30.0f));
}

void PryzmPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(250));
    const int W = getWidth(), H = getHeight();
    const int by = H - 16 - 30;

    // sidebar: key, shape, source
    keyCard.setBounds(14, 72, 222, 112);
    keyBox.setBounds(26, 108, 92, 26);
    scaleBox.setBounds(124, 108, 100, 26);
    shapeCard.setBounds(14, 194, 222, 222);
    density.setBounds(28, 232, 88, 118);
    colour.setBounds(134, 232, 88, 118);
    fit.setBounds(26, 368, 198, 30);
    sourceCard.setBounds(14, 426, 222, by - 14 - 426);
    load.setBounds(26, 464, 96, 28);
    capture.setBounds(128, 464, 96, 28);
    captureBars.setBounds(128, 500, 96, 24);
    status.setBounds(22, 534, 206, by - 14 - 538);

    // centre: the eight options, then the picked one
    const int cx = 266, cw = W - 16 - cx;
    presets.setBounds(cx, 16, presets.preferredWidth(), 30);
    newIdeas.setBounds(cx + cw - 120, 16, 120, 30);
    const int gap = 10, cols = 4, cardW = (cw - gap * (cols - 1)) / cols, cardH = 128;
    for (int i = 0; i < cards.size(); ++i) {
        const int row = i / cols, col = i % cols;
        cards[i]->setBounds(cx + col * (cardW + gap), 60 + row * (cardH + gap), col == cols - 1 ? cw - col * (cardW + gap) : cardW, cardH);
    }
    const int vy = 60 + 2 * cardH + gap + 12;
    view.setBounds(cx, vy, cw, by - 12 - vy);

    // bottom bar
    bypass.setBounds(cx, by, 84, 30);
    play.setBounds(cx + 92, by, 76, 30);
    preview.setBounds(cx + 176, by, 88, 30);
    rhythmBox.setBounds(cx + 272, by, 100, 30);
    soundBox.setBounds(cx + 380, by, 90, 30);
    save.setBounds(cx + 478, by, 100, 30);
    output.setBounds(cx + cw - 120, by, 120, 30);
    level.setBounds(output.getX() - 8 - 140, by, 140, 30);
}

// ------------------------------------------------------------------------------------ editor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800;
} // namespace

PryzmEditor::PryzmEditor(PryzmAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = PryzmPanel::kWidth, h = PryzmPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) { w = savedW; h = cua::heightFor(savedW, PryzmPanel::kWidth, PryzmPanel::kHeight); }
    cua::lockAspect(*this, PryzmPanel::kWidth, PryzmPanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void PryzmEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) PryzmPanel::kWidth, (float) getHeight() / (float) PryzmPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
