#include "ImplozionEditor.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpWindow.h"

using namespace juce;

namespace {
const String kDot = String::fromUTF8("  \xc2\xb7  ");
const StringArray kAudioExts { ".wav", ".aif", ".aiff", ".flac", ".mp3", ".m4a", ".aac", ".ogg", ".caf" };
}

// ------------------------------------------------------------------------------------ widgets

IzKnob::IzKnob(const String& caption, IzAPVTS& state, const char* id, const String& tip)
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
    label.setBorderSize({}); // the full knob width for long captions ("THRESHOLD" in the three-up card)
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void IzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

IzField::IzField(const String& caption, IzAPVTS& state, const char* id, const String& tip, int captionWidth)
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

void IzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    slider.setBounds(r);
}

IzToggle::IzToggle(const String& text, IzAPVTS& state, const char* id, const String& tip) : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

IzTabs::IzTabs(IzAPVTS& state, const char* id, const StringArray& labels, const String& tip)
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

void IzTabs::resized() {
    const int n = tabs.size(), gap = 4;
    const int w = (getWidth() - gap * (n - 1)) / jmax(1, n);
    for (int i = 0; i < n; ++i) tabs[i]->setBounds(i * (w + gap), 0, i == n - 1 ? getWidth() - i * (w + gap) : w, getHeight());
}

IzCombo::IzCombo(IzAPVTS& state, const char* id, const String& tip)
    : attachment(state, id, box) {
    box.addItemList(state.getParameter(id)->getAllValueStrings(), 1);
    // the attachment was made before the items existed: sync again
    box.setSelectedItemIndex(roundToInt(state.getRawParameterValue(id)->load()), dontSendNotification);
    box.setTooltip(tip);
    addAndMakeVisible(box);
}

IzCard::IzCard(const String& t, int knobsPerRow) : title(t), perRow(knobsPerRow) {}

void IzCard::addKnob(std::unique_ptr<IzKnob> k) { addAndMakeVisible(*k); knobs.add(k.release()); }

void IzCard::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    Cua::paintCard(g, r);
    Cua::paintHeading(g, title, Rectangle<float>(14, 8, 120, 24));
}

void IzCard::resized() {
    if (header != nullptr) header->setBounds(getWidth() - 10 - headerW, 8, headerW, 24);
    const auto a = getLocalBounds().withTrimmedTop(36).reduced(10, 0).withTrimmedBottom(4);
    const int n = knobs.size();
    if (n == 0) return;
    const int rows = (n + perRow - 1) / perRow, rowH = a.getHeight() / rows;
    for (int i = 0; i < n; ++i) {
        const int row = i / perRow, inRow = jmin(perRow, n - row * perRow), col = i % perRow;
        const int kw = jmin(84, a.getWidth() / jmax(1, inRow));
        const int gap = inRow > 1 ? (a.getWidth() - inRow * kw) / (inRow - 1) : 0;
        const int x0 = inRow == 1 ? a.getX() + (a.getWidth() - kw) / 2 : a.getX();
        knobs[i]->setBounds(x0 + col * (kw + gap), a.getY() + row * rowH, kw, rowH);
    }
}

// ------------------------------------------------------------------------------------ drag handle

void DragHandle::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool on = isEnabled();
    g.setColour(on ? (dragging ? Cua::purpleLo : Cua::purple) : Cua::well);
    g.fillRoundedRectangle(r, Cua::kR);
    // grip dots
    g.setColour(on ? Colours::white.withAlpha(0.8f) : Cua::faint);
    for (int row = 0; row < 3; ++row)
        for (int col = 0; col < 2; ++col) g.fillEllipse(r.getX() + 16.0f + (float) col * 6.0f, r.getCentreY() - 7.0f + (float) row * 6.0f, 3.0f, 3.0f);
    g.setColour(on ? Colours::white : Cua::faint);
    g.setFont(ChainedUpLookAndFeel::font(13.5f, true));
    g.drawText("drag riser into Live", r.withTrimmedLeft(34), Justification::centredLeft);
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

Rectangle<float> RiserView::content() const { return getLocalBounds().toFloat().reduced(16.0f, 12.0f).withTrimmedTop(34.0f); }
Rectangle<float> RiserView::plot() const { const auto c = content(); return c.withHeight(c.getHeight() * 0.5f - 24.0f); }
Rectangle<float> RiserView::spectrumLane() const { const auto c = content(); return c.withTrimmedTop(c.getHeight() * 0.5f + 4.0f); }

void RiserView::mouseDown(const MouseEvent&) {
    if (proc.sampleMode() && !proc.hasSample() && onEmptyClick) onEmptyClick();
}

void RiserView::tick() {
    bool changed = false;
    auto& ui = proc.ui();
    if (proc.sampleMode()) {
        if (proc.sampleView().serial != sampleSerial) { sampleSerial = proc.sampleView().serial; changed = true; }
    } else {
        if (proc.liveShownSerial() != liveSerial) { // copy the display data only when a new riser arrives
            auto s = proc.liveShown();
            liveSerial = s.serial;
            shownLive = std::move(s);
            changed = true;
        }
        const float in = ui.inputDb.load();
        if (std::abs(in - lastInput) > 0.5f) { lastInput = in; changed = true; }
        if (ui.risers.load() != lastRisers) { lastRisers = ui.risers.load(); changed = true; }
    }
    const float pr = ui.progress.load(), hp = ui.hitProgress.load();
    if (std::abs(pr - lastProgress) > 1e-5f || std::abs(hp - lastHitProgress) > 1e-5f) { lastProgress = pr; lastHitProgress = hp; changed = true; }
    if (changed) repaint();
}

void RiserView::paint(Graphics& g) {
    g.setColour(Cua::bg);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), Cua::kR);
    const auto a = plot();
    const bool sampleMode = proc.sampleMode();
    auto& ui = proc.ui();

    // header: what's going on
    auto head = getLocalBounds().toFloat().reduced(16.0f, 0.0f).withHeight(40.0f).withTrimmedTop(12.0f);
    g.setFont(ChainedUpLookAndFeel::font(14.0f, true));
    g.setColour(Cua::ink);
    if (sampleMode) {
        const String what = proc.sampleBusy() ? String("rendering...") : proc.hasSample() ? proc.sampleName() : String("no sample yet");
        g.drawText(what, head.withTrimmedRight(200.0f), Justification::centredLeft);
    } else {
        const int n = ui.risers.load();
        g.drawText(n == 0 ? String("listening") : "listening" + kDot + String(n) + (n == 1 ? " riser" : " risers"), head.withTrimmedRight(200.0f),
                   Justification::centredLeft);
        // input meter with the threshold
        const bool midi = proc.apvts.getRawParameterValue(IzIds::trigger)->load() > 0.5f;
        auto m = head.removeFromRight(180.0f).withSizeKeepingCentre(180.0f, 8.0f);
        g.setColour(Cua::track);
        g.fillRoundedRectangle(m, Cua::kR);
        auto xOf = [&](float db) { return m.getX() + m.getWidth() * jlimit(0.0f, 1.0f, (db + 60.0f) / 60.0f); };
        g.setColour(Cua::purple);
        g.fillRoundedRectangle(m.withRight(xOf(ui.inputDb.load())), Cua::kR);
        if (!midi) {
            const float tx = xOf(proc.apvts.getRawParameterValue(IzIds::threshold)->load());
            g.setColour(Cua::ink);
            g.fillRect(tx - 1.0f, m.getY() - 4.0f, 2.0f, m.getHeight() + 8.0f);
        }
        g.setFont(ChainedUpLookAndFeel::font(10.5f));
        g.setColour(Cua::dim);
        g.drawText(midi ? "input (MIDI marks the hits)" : "input  |  threshold", m.translated(0.0f, 10.0f).withHeight(12.0f), Justification::centredRight);
    }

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
        // drop zone / how it works
        auto zone = content().reduced(4.0f);
        if (sampleMode || hover) {
            g.setColour(hover ? Cua::purple.withAlpha(0.08f) : Cua::side);
            g.fillRoundedRectangle(zone, Cua::kR);
            Path border, dashed;
            border.addRoundedRectangle(zone.reduced(0.5f), 10.0f);
            const float dash[] = { 6.0f, 5.0f };
            PathStrokeType(1.2f).createDashedStroke(dashed, border, dash, 2);
            g.setColour(hover ? Cua::purple : Cua::faint);
            g.fillPath(dashed);
        }
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(15.0f, true));
        const bool showDrop = sampleMode || hover;
        g.drawText(showDrop ? (hover ? String("Drop to build its riser") : String("Drop a sample here")) : String("Play something with hits"),
                   zone.withTrimmedBottom(30.0f), Justification::centred);
        g.setFont(ChainedUpLookAndFeel::font(12.5f));
        g.setColour(Cua::dim);
        const String sub = showDrop ? (proc.lastError().isNotEmpty() ? proc.lastError() : String("or click to load   WAV, AIFF, FLAC, MP3   up to 20 s"))
                                    : "IMPLOZION hears each hit " + String(proc.latencySeconds(), 1) + " s early and builds a riser that lands on it";
        g.drawText(sub, zone.withTrimmedTop(30.0f), Justification::centred);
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
    g.setColour(Cua::grid);
    g.drawHorizontalLine(roundToInt(mid), a.getX(), a.getRight());

    float peak = 1e-6f;
    for (size_t i = 0; i < rLo->size(); ++i) peak = jmax(peak, -(*rLo)[i], (*rHi)[i]);
    const size_t hitCols = (size_t) jmin((double) hLo->size(), std::ceil((double) hLo->size() * hitShow / jmax(1e-9, hitSec)));
    for (size_t i = 0; i < hitCols; ++i) peak = jmax(peak, -(*hLo)[i], (*hHi)[i]);
    const float scale = half / peak;

    auto columns = [&](const std::vector<float>& lo, const std::vector<float>& hi, size_t count, float x0, float w) {
        RectangleList<float> rects;
        const float cw = w / (float) jmax<size_t>(1, count);
        for (size_t i = 0; i < count; ++i) {
            const float y0 = mid - hi[i] * scale, y1 = mid - lo[i] * scale;
            rects.addWithoutMerging({ x0 + cw * (float) i, y0, jmax(1.0f, cw + 0.3f), jmax(1.0f, y1 - y0) });
        }
        return rects;
    };
    // the riser: lighter where it starts, full purple where it lands
    g.setGradientFill(ColourGradient(Cua::purpleHi.withAlpha(0.25f), a.getX(), 0.0f, Cua::purple, xHit, 0.0f, false));
    g.fillRectList(columns(*rLo, *rHi, rLo->size(), a.getX(), xHit - a.getX()));
    // the hit
    // the hit: full where the riser lands, fading as it decays (the riser's gradient, mirrored)
    g.setGradientFill(ColourGradient(IzColours::hit, xHit, 0.0f, IzColours::hit.withAlpha(0.45f), xHit + (float) hitShow * pxPerSec, 0.0f, false));
    g.fillRectList(columns(*hLo, *hHi, hitCols, xHit, (float) hitShow * pxPerSec));

    // the implosion point
    g.setColour(Cua::ink);
    g.fillRect(xHit - 1.0f, a.getY() - 6.0f, 2.0f, a.getHeight() + 6.0f);
    g.setFont(ChainedUpLookAndFeel::font(11.0f, true));
    const bool labelLeft = xHit > a.getRight() - 80.0f; // near the right edge: put it on the riser side
    g.drawText("hit", Rectangle<float>(labelLeft ? xHit - 45.0f : xHit + 5.0f, a.getY() + 2.0f, 40.0f, 14.0f),
               labelLeft ? Justification::centredRight : Justification::centredLeft);

    // play head
    const float pr = ui.progress.load(), hp = ui.hitProgress.load();
    float px = -1.0f;
    if (pr >= 0.0f) px = a.getX() + pr * (xHit - a.getX());
    else if (hp >= 0.0f && hp * hitSec <= hitShow) px = xHit + (float) (hp * hitSec) * pxPerSec;
    if (px >= 0.0f) {
        g.setColour(Cua::purpleLo);
        g.fillRect(px - 1.0f, a.getY(), 2.0f, a.getHeight());
    }

    // labels
    g.setFont(ChainedUpLookAndFeel::font(11.5f));
    g.setColour(Cua::dim);
    const auto len = proc.apvts.getParameter(IzIds::length)->getCurrentValueAsText();
    g.drawText((lenIdx < 6 ? len + kDot : String()) + String(riserSec, 2) + " s riser", Rectangle<float>(a.getX(), a.getBottom() + 6.0f, 240.0f, 14.0f),
               Justification::centredLeft);
    const auto spaceName = proc.apvts.getParameter(IzIds::space)->getCurrentValueAsText();
    g.drawText(spaceName + kDot + "decay " + proc.apvts.getParameter(IzIds::decay)->getCurrentValueAsText(),
               Rectangle<float>(a.getRight() - 260.0f, a.getBottom() + 6.0f, 260.0f, 14.0f), Justification::centredRight);

    if (spectroSample != sampleMode) { spectroSample = sampleMode; spectroSerial = -1; } // the two modes number risers separately
    paintSpectrum(g, specDb, specCells, specSerial);
}

// The riser's spectrum: its average level per frequency, with its spectrogram behind (the riser's
// start at the top, the landing at the bottom). Computed when the riser was rendered, off the audio thread.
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
    top = std::ceil((top + 4.0f) / 6.0f) * 6.0f; // the riser's loudest region near the top
    const float bottom = top - 84.0f;
    auto yOf = [&](float v) { return p.getY() + (top - jlimit(bottom, top, v)) / (top - bottom) * p.getHeight(); };
    auto xPt = [&](int i) { return p.getX() + (float) i / (float) (kSpecPoints - 1) * p.getWidth(); };

    // caption: what made this sound
    const auto spaceName = proc.apvts.getParameter(IzIds::space)->getCurrentValueAsText();
    const auto fxName = proc.apvts.getParameter(IzIds::fx)->getCurrentValueAsText();
    const bool fxOn = proc.apvts.getRawParameterValue(IzIds::fx)->load() > 0.5f;
    g.setFont(ChainedUpLookAndFeel::caption());
    g.setColour(Cua::dim);
    g.drawText(String("riser spectrum" + kDot + spaceName + (fxOn ? " + " + fxName : String())).toUpperCase(), lane.withHeight(14.0f), Justification::centredLeft);

    // the spectrogram image, rebuilt when the riser or the finish changes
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
    g.setGradientFill(ColourGradient(Cua::well.interpolatedWith(Cua::raised, 0.3f), 0, p.getY(), Cua::well, 0, p.getBottom(), false));
    g.fillRect(p);
    g.saveState();
    g.reduceClipRegion(p.toNearestInt());
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.setOpacity(0.5f);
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

    // the low cut, if it's in play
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
        g.setFont(Cua::mono(9.5f));
        g.drawText("LC " + String(roundToInt(lc)) + " Hz", Rectangle<float>(x + 5, p.getBottom() - 16, 80, 12), Justification::centredLeft);
    }

    Point<float> pts[kSpecPoints];
    for (int i = 0; i < kSpecPoints; ++i) pts[i] = { xPt(i), yOf(db[(size_t) i]) };
    Path line;
    cua::spec::addSmooth(line, pts, kSpecPoints);
    Path fill = line;
    fill.lineTo(p.getRight(), p.getBottom());
    fill.lineTo(p.getX(), p.getBottom());
    fill.closeSubPath();
    g.setGradientFill(ColourGradient(Cua::purple.withAlpha(cua::spec::fillAlpha(0.3f)), 0, p.getY(), Cua::purple.withAlpha(0.04f), 0, p.getBottom(), false));
    g.fillPath(fill);
    cua::spec::fadeDown(g, fill, p.getY() + p.getHeight() * 0.35f, p.getBottom(), 0.4f);
    cua::spec::trace(g, line, Cua::purple, 1.5f);
    g.restoreState();

    g.setFont(Cua::mono(9.5f));
    g.setColour(Cua::dim);
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        g.drawText(f >= 1000.0f ? String((int) (f / 1000.0f)) + "k" : String((int) f), Rectangle<float>(xOf(f) - 20, p.getBottom() + 2, 40, 12), Justification::centred);
}

// ------------------------------------------------------------------------------------ panel

ImplozionPanel::ImplozionPanel(ImplozionAudioProcessor& p)
    : proc(p),
      presets(p.presetManager(), &p.undo),
      liveListen("live listen", p.apvts, IzIds::liveListen,
                 "Off (default): drop a sample to build its riser; play it from MIDI so it lands on the note, or drag it into Live as audio.\n"
                 "On: IMPLOZION listens to the track ahead (it adds latency, which Live compensates) and puts a riser before every hit"),
      space("SPACE", 2), riser("RISER", 2), trigger("LIVE LISTEN", 3), sample("SAMPLE", 1), fxCard("FX", 1), tremCard("TREMOLO", 2),
      spaceBox(p.apvts, IzIds::space, "The reverb: hall, plate, cathedral, room, dark, shimmer (an octave up) or air (bright and open)"),
      lengthBox(p.apvts, IzIds::length, "Riser length, in time with the song (or free, in seconds)"),
      maxLen(p.apvts, IzIds::maxLen, "The longest riser when live listening. IMPLOZION delays the track by this plus 1.5 s so it can hear each hit early; "
                                     "Live compensates the delay, but it adds latency while you play"),
      fxBox(p.apvts, IzIds::fx, "An effect on the riser: chorus, flanger, telephone, lo-fi, underwater, pitch rise (glides up an octave "
                                "into the hit) or ping-pong (bounces left and right on 1/8 notes)"),
      tremRate(p.apvts, IzIds::tremRate, "Tremolo rate at the hit, in time with the song (T = triplet)"),
      triggerTabs(p.apvts, IzIds::trigger, { "audio", "MIDI" }, "What marks a hit: the audio crossing the threshold, or MIDI notes (route a MIDI clip to IMPLOZION)"),
      tremShape(p.apvts, IzIds::tremShape, { "smooth", "gate", "ramp" }, "Smooth: a sine. Gate: on and off (a stutter). Ramp: swells into each pulse"),
      view(p), drag(p),
      bypass("bypass", p.apvts, IzIds::bypass, "Bypass (the delay stays, so timing doesn't jump)"),
      hits("hits", p.apvts, IzIds::hit, "Let the track itself through. Off: only the risers come out (to bounce them to their own track)"),
      level("riser", p.apvts, IzIds::level, "Riser level. 0 dB puts the riser's peak a little under the hit, whatever the space or length", 46),
      output("out", p.apvts, IzIds::output, "Output gain", 40) {
    addAndMakeVisible(finishPicker);
    setLookAndFeel(&lnf);

    space.addKnob(std::make_unique<IzKnob>("decay", p.apvts, IzIds::decay, "How long the reverb is. Longer tails make a smoother, slower swell"));
    space.addKnob(std::make_unique<IzKnob>("tone", p.apvts, IzIds::tone, "Dark: the highs fade first, like a big room. Bright: an airy, glassy swell"));
    space.addKnob(std::make_unique<IzKnob>("width", p.apvts, IzIds::width, "Stereo width of the riser"));
    space.addKnob(std::make_unique<IzKnob>("low cut", p.apvts, IzIds::lowCut, "Keeps the lows out of the riser so it doesn't muddy the drop"));
    space.setHeader(&spaceBox, 116);
    riser.addKnob(std::make_unique<IzKnob>("time", p.apvts, IzIds::freeTime, "Riser length in seconds (with length set to free)"));
    riser.addKnob(std::make_unique<IzKnob>("tension", p.apvts, IzIds::tension, "Holds the swell back so it shoots up at the end"));
    riser.addKnob(std::make_unique<IzKnob>("sweep", p.apvts, IzIds::sweep, "A low pass that opens across the riser, from muffled to wide open on the hit"));
    riser.addKnob(std::make_unique<IzKnob>("gap", p.apvts, IzIds::gap, "Ends the riser this long before the hit, for a breath of silence"));
    riser.setHeader(&lengthBox, 96);
    trigger.addKnob(std::make_unique<IzKnob>("threshold", p.apvts, IzIds::threshold, "A hit is anything that jumps above this level"));
    trigger.addKnob(std::make_unique<IzKnob>("spacing", p.apvts, IzIds::spacing, "At least this long between risers, so a busy pattern doesn't stack them"));
    trigger.addKnob(std::make_unique<IzKnob>("source", p.apvts, IzIds::source, "How much of the hit feeds the reverb. Longer catches more of a vocal or a tail"));
    trigger.setHeader(&triggerTabs, 104);
    fxCard.addKnob(std::make_unique<IzKnob>("amount", p.apvts, IzIds::fxAmount, "How much of the effect"));
    fxCard.setHeader(&fxBox, 112);
    tremCard.addKnob(std::make_unique<IzKnob>("depth", p.apvts, IzIds::tremDepth, "How deep the tremolo cuts (0 is off). It's locked so a pulse lands on the hit"));
    tremCard.addKnob(std::make_unique<IzKnob>("accelerate", p.apvts, IzIds::tremAccel, "Starts slower (down to a quarter of the rate) and speeds up into the hit, like a snare roll"));
    tremCard.setHeader(&tremShape, 162); // room for "SMOOTH" without squashing
    rateLabel.setText("rate", dontSendNotification);
    rateLabel.setFont(ChainedUpLookAndFeel::caption());
    rateLabel.setColour(Label::textColourId, Cua::dim);
    rateLabel.setJustificationType(Justification::centred);

    load.setTooltip("Load a sample (or drop one anywhere on IMPLOZION)");
    load.onClick = [this] { browse(); };
    play.setTooltip("Hear the riser into the sample");
    play.onClick = [this] { proc.previewSample(); };
    save.setTooltip("Save the riser as a WAV in Music / Chained Up Audio / IMPLOZION");
    save.onClick = [this] {
        const auto f = proc.exportRiser(withHit.getToggleState());
        note = f.existsAsFile() ? "saved " + f.getFileName() : String("couldn't save");
        noteAt = Time::getMillisecondCounterHiRes();
        repaint();
    };
    withHit.setClickingTogglesState(true);
    withHit.setTooltip("Exports include the sample after the riser (otherwise just the riser, ending where the hit starts)");
    withHit.setToggleState((bool) proc.apvts.state.getProperty("exportHit", false), dontSendNotification);
    withHit.onClick = [this] { proc.apvts.state.setProperty("exportHit", withHit.getToggleState(), nullptr); };
    drag.setTooltip("Drag into a Live track: a WAV of the riser (the end of the riser is where the hit goes)");
    drag.withHit = [this] { return withHit.getToggleState(); };
    view.onEmptyClick = [this] { browse(); };

    status.setFont(ChainedUpLookAndFeel::font(11.5f));
    status.setMinimumHorizontalScale(0.8f);
    for (auto* c : std::initializer_list<Component*> { &presets, &liveListen, &space, &riser, &trigger, &maxLen, &sample, &view, &fxCard, &tremCard, &tremRate, &rateLabel,
                                                       &load, &play, &drag, &save,
                                                       &withHit, &status, &bypass, &hits, &level, &output })
        addAndMakeVisible(c);

    proc.sampleChanged.addChangeListener(this);
    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(10);
}

ImplozionPanel::~ImplozionPanel() {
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
    const bool midi = proc.apvts.getRawParameterValue(IzIds::trigger)->load() > 0.5f;
    trigger.setEnabled(!sampleMode);
    if (auto* k = trigger.knob(0)) k->setEnabled(!sampleMode && !midi);
    if (auto* k = trigger.knob(2)) k->setEnabled(true); // source applies to samples too
    maxLen.setEnabled(true);
    const bool ready = proc.hasSample() && !proc.sampleBusy();
    for (Component* c : std::initializer_list<Component*> { &play, &save, &drag, &withHit }) c->setEnabled(ready);
    if (auto* k = riser.knob(0)) k->setEnabled(roundToInt(proc.apvts.getRawParameterValue(IzIds::length)->load()) == 6);
    {
        const bool fresh = note.isNotEmpty() && Time::getMillisecondCounterHiRes() - noteAt < 4000.0;
        const String text = fresh ? note
                          : proc.lastError().isNotEmpty() ? proc.lastError()
                          : proc.sampleBusy() ? String("rendering...")
                          : proc.hasSample() ? proc.sampleName() + (proc.sampleMode() ? kDot + "MIDI notes play it" : String())
                                              : String("drop a sample anywhere on IMPLOZION");
        status.setText(text, dontSendNotification);
        status.setColour(Label::textColourId, proc.lastError().isNotEmpty() && !fresh ? Cua::warn : Cua::dim);
    }
    repaint(maxLen.getBounds().getUnion(maxLen.getBounds().translated(0, 26)).expanded(4));

    // group parameter moves into one undo step once they settle
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 4) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

void ImplozionPanel::caption(Graphics& g, const String& text, int x, int y) const {
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText(String(text).toUpperCase(), x, y, 200, 16, Justification::centredLeft);
}

void ImplozionPanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), 250);
    Cua::paintBrand(g, "IMPLOZION", "reverse reverb riser", 20.0f, 250);

    // right column
    const int rx = getWidth() - 16 - 212;
    g.setColour(Cua::side);
    g.fillRoundedRectangle(Rectangle<float>((float) rx - 8, 60, 228, (float) getHeight() - 60 - 16), Cua::kR);
    // maker mark at the bottom of the sidebar
    Cua::paintMakerMark(g, Rectangle<float>(16.0f, (float) getHeight() - 46.0f, 250.0f - 32.0f, 30.0f));
    caption(g, "max length", rx + 4, maxLen.getY() + 6);
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.setColour(Cua::dim);
    g.drawText("live lookahead " + String(proc.latencySeconds(), 1) + " s  (Live compensates it)", rx + 4, maxLen.getBottom() + 4, 212, 14,
               Justification::centredLeft);

    g.setColour(Cua::line);
    g.drawRoundedRectangle(view.getBounds().toFloat().expanded(1.0f), Cua::kR, 1.0f);
}

void ImplozionPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(250));
    const int W = getWidth(), H = getHeight();
    space.setBounds(14, 72, 222, 226);
    riser.setBounds(14, 306, 222, 226);

    presets.setBounds(266, 16, presets.preferredWidth(), 30);
    liveListen.setBounds(W - 16 - 120, 16, 120, 28);

    const int rx = W - 16 - 212;
    // the sample first (the default way in), then live listening under it
    sample.setBounds(rx, 68, 212, 220);
    load.setBounds(rx + 12, 106, 90, 28);
    play.setBounds(rx + 110, 106, 90, 28);
    drag.setBounds(rx + 12, 142, 188, 44);
    save.setBounds(rx + 12, 196, 90, 28);
    withHit.setBounds(rx + 110, 196, 90, 28);
    status.setBounds(rx + 10, 234, 192, 40);
    trigger.setBounds(rx, 300, 212, 146);
    maxLen.setBounds(rx + 96, 456, 116, 28);

    const int by = H - 16 - 30;
    // the display, then the FX and tremolo cards under it
    const int cardsY = by - 12 - 132, vw = rx - 16 - 266;
    view.setBounds(266, 60, vw, cardsY - 8 - 60);
    fxCard.setBounds(266, cardsY, 196, 132);
    tremCard.setBounds(266 + 204, cardsY, vw - 204, 132);
    // the rate sits between the two knobs
    tremRate.setBounds(tremCard.getX() + tremCard.getWidth() / 2 - 40, cardsY + 65, 80, 24);
    rateLabel.setBounds(tremRate.getX(), cardsY + 40, 80, 18);
    bypass.setBounds(266, by, 84, 30);
    hits.setBounds(358, by, 76, 30);
    output.setBounds(view.getRight() - 118, by, 118, 30);
    level.setBounds(output.getX() - 8 - 130, by, 130, 30);
}

// ------------------------------------------------------------------------------------ editor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800; // the height follows the design proportions
} // namespace

// Same resizing rules as the other Chained Up Audio plug-ins.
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
