#include "QuazarEditor.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpWindow.h"

using namespace juce;

// ------------------------------------------------------------------------------------ widgets

QzKnob::QzKnob(const String& caption, QzAPVTS& state, const char* id, const String& tip)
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
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void QzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

QzField::QzField(const String& caption, QzAPVTS& state, const char* id, const String& tip, int captionWidth)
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

void QzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    slider.setBounds(r);
}

QzToggle::QzToggle(const String& text, QzAPVTS& state, const char* id, const String& tip)
    : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

QzTabs::QzTabs(QzAPVTS& state, const char* id, const StringArray& labels, const String& tip)
    : attachment(*state.getParameter(id), [this](float v) {
          selected = roundToInt(v);
          for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState(i == selected, dontSendNotification);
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

void QzTabs::resized() {
    const int n = tabs.size(), gap = 4;
    const int w = (getWidth() - gap * (n - 1)) / jmax(1, n);
    for (int i = 0; i < n; ++i) tabs[i]->setBounds(i * (w + gap), 0, w, getHeight());
}

// ------------------------------------------------------------------------------------ engine card

EngineCard::EngineCard(QzAPVTS& state, const char* id, const String& title, const String& tip)
    : apvts(state), onId(id), power(title, state, id, tip) {
    addAndMakeVisible(power);
}

void EngineCard::addKnob(std::unique_ptr<QzKnob> k) { addAndMakeVisible(*k); knobs.add(k.release()); }

void EngineCard::setHeaderTabs(std::unique_ptr<QzTabs> t, int width) {
    headerTabs = std::move(t);
    tabsWidth = width;
    addAndMakeVisible(*headerTabs);
}

void EngineCard::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    const bool on = apvts.getRawParameterValue(onId)->load() > 0.5f;
    Cua::paintCard(g, r);
    g.setColour(on ? Cua::purple.withAlpha(0.35f) : Cua::line);
    g.drawRect(r, 1.0f);
}

void EngineCard::resized() {
    power.setBounds(10, 6, 104, 24);
    if (headerTabs) headerTabs->setBounds(getWidth() - 10 - tabsWidth, 6, tabsWidth, 24);
    // one column pitch for every card (three knobs fill it), with fewer knobs centred on it, so the
    // two-knob cards don't push their knobs out to the edges
    const int n = knobs.size(), pitch = (getWidth() - 20) / 3, y = 32, h = getHeight() - y - 4;
    const int x0 = (getWidth() - n * pitch) / 2;
    for (int i = 0; i < n; ++i) knobs[i]->setBounds(x0 + i * pitch, y, pitch, h);
}

void EngineCard::refreshEnabled() {
    const bool on = apvts.getRawParameterValue(onId)->load() > 0.5f;
    for (auto* k : knobs) k->setEnabled(on);
    if (headerTabs) headerTabs->setEnabled(on);
    repaint();
}

// ------------------------------------------------------------------------------------ spectrum

namespace {
constexpr float kLoHz = 20.0f, kHiHz = 20000.0f, kTopDb = 0.0f, kBottomDb = -96.0f;

String noteText(float hz) {
    int oct; float cents;
    const char* n = quazar::noteName(hz, oct, cents);
    return String(n) + String(oct);
}
} // namespace

QzSpectrum::QzSpectrum(QuazarAudioProcessor& p) : proc(p) {
    fft.prepare(kFftSize);
    fft.setSize(kFftSize);
    for (int i = 0; i < kFftSize; ++i) window[(size_t) i] = 0.5f - 0.5f * std::cos(MathConstants<float>::twoPi * (float) i / (float) (kFftSize - 1));
    setInterceptsMouseClicks(true, false);
}

Rectangle<float> QzSpectrum::plot() const { return getLocalBounds().toFloat().withTrimmedLeft(14).withTrimmedRight(40).withTrimmedTop(14).withTrimmedBottom(26); }

float QzSpectrum::xOf(float hz) const {
    const auto a = plot();
    return a.getX() + a.getWidth() * std::log(jmax(hz, 1.0f) / kLoHz) / std::log(kHiHz / kLoHz);
}

float QzSpectrum::yOf(float db) const {
    const auto a = plot();
    return a.getY() + a.getHeight() * (kTopDb - jlimit(kBottomDb, kTopDb, db)) / (kTopDb - kBottomDb);
}

void QzSpectrum::pull() {
    auto& f = proc.fifo;
    const int ready = f.getNumReady();
    if (ready > 0) {
        const auto scope = f.read(ready);
        auto take = [&](int start, int count) {
            for (int i = 0; i < count; ++i) {
                ringDry[(size_t) ringPos] = proc.fifoData.getSample(0, start + i);
                ringAdd[(size_t) ringPos] = proc.fifoData.getSample(1, start + i);
                ringPos = (ringPos + 1) % kFftSize;
            }
        };
        take(scope.startIndex1, scope.blockSize1);
        take(scope.startIndex2, scope.blockSize2);
        fresh = true;
    }
    if (fresh) { analyse(); fresh = false; }
    repaint();
}

void QzSpectrum::settle() {
    pull();
    analyse(false);
}

void QzSpectrum::analyse(bool realTime) {
    // fall back at 72 dB per second of real time (it used to be 1.2 dB per analysis, which fell
    // three times faster on a 180 Hz display than on a 60 Hz one)
    const double now = Time::getMillisecondCounterHiRes() / 1000.0;
    const float fall = realTime && lastAnalyse > 0.0 ? 72.0f * (float) jlimit(0.0, 0.1, now - lastAnalyse) : 1.2f;
    lastAnalyse = now;
    float wsum = 0.0f;
    for (auto w : window) wsum += w;
    for (int k = 0; k < 2; ++k) {
        const auto& ring = k == 0 ? ringDry : ringAdd;
        auto& db = k == 0 ? dbDry : dbAdd;
        for (int i = 0; i < kFftSize; ++i) work[(size_t) i] = ring[(size_t) ((ringPos + i) % kFftSize)] * window[(size_t) i];
        fft.forward(work.data(), re.data(), im.data());
        for (int b = 0; b < kBins; ++b) {
            const float mag = 2.0f * std::sqrt(re[(size_t) b] * re[(size_t) b] + im[(size_t) b] * im[(size_t) b]) / wsum;
            const float v = 20.0f * std::log10(mag + 1e-9f);
            db[(size_t) b] = v > db[(size_t) b] ? v : jmax(v, db[(size_t) b] - fall); // fall back slowly
        }
    }
}

Path QzSpectrum::curve(const std::vector<float>& db, bool closed) const {
    const auto a = plot();
    const double fs = proc.sampleRateNow();
    Path p;
    const int w = (int) a.getWidth();
    std::vector<Point<float>> pts;
    pts.reserve((size_t) (w / 2 + 1));
    for (int x = 0; x <= w; x += 2) {
        const float f0 = kLoHz * std::pow(kHiHz / kLoHz, (float) x / (float) w);
        const float f1 = kLoHz * std::pow(kHiHz / kLoHz, (float) (x + 2) / (float) w);
        const float b0 = (float) (f0 / fs * kFftSize), b1 = (float) (f1 / fs * kFftSize);
        float v;
        if (b1 - b0 < 1.0f) { // interpolate between bins
            const int i = jlimit(0, kBins - 2, (int) b0);
            const float t = jlimit(0.0f, 1.0f, b0 - (float) i);
            v = db[(size_t) i] + (db[(size_t) i + 1] - db[(size_t) i]) * t;
        } else { // several bins per step: the loudest
            v = -200.0f;
            for (int i = jlimit(0, kBins - 1, (int) b0); i <= jlimit(0, kBins - 1, (int) b1); ++i) v = jmax(v, db[(size_t) i]);
        }
        pts.push_back({ a.getX() + (float) x, yOf(v) });
    }
    if (pts.empty()) return p;
    // a smooth curve through the points, so narrow harmonic peaks are rounded, not sharp V's
    if (closed) p.startNewSubPath(pts.front().x, a.getBottom());
    cua::spec::addSmooth(p, pts.data(), (int) pts.size(), !closed);
    if (closed) { p.lineTo(pts.back().x, a.getBottom()); p.closeSubPath(); }
    return p;
}

void QzSpectrum::paint(Graphics& g) {
    const auto a = plot();
    g.setColour(Cua::bg);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), Cua::kR);

    // grid
    g.setFont(ChainedUpLookAndFeel::font(10.5f));
    for (float hz : { 30.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
        const float x = xOf(hz);
        g.setColour(hz == 100.0f || hz == 1000.0f || hz == 10000.0f ? Cua::gridMaj : Cua::grid);
        g.drawVerticalLine((int) x, a.getY(), a.getBottom());
        g.setColour(Cua::faint);
        g.drawText(hz >= 1000.0f ? String((int) (hz / 1000.0f)) + "k" : String((int) hz), Rectangle<float>(x - 20, a.getBottom() + 6, 40, 14), Justification::centred);
    }
    for (float db = -12.0f; db > kBottomDb; db -= 12.0f) {
        g.setColour(Cua::grid);
        g.drawHorizontalLine((int) yOf(db), a.getX(), a.getRight());
        g.setColour(Cua::faint);
        g.drawText(String((int) db), Rectangle<float>(a.getRight() + 6, yOf(db) - 7, 32, 14), Justification::centredLeft);
    }
    cua::spec::freqTicks(g, [this](float f) { return xOf(f); }, a.getBottom());
    cua::spec::atmosGrid(g, a);

    const auto& apv = proc.apvts;
    auto val = [&](const char* id) { return apv.getRawParameterValue(id)->load(); };
    const auto& st = proc.trackState();
    const bool voiced = st.voiced;
    const float f0 = st.hz;

    // root boost: a soft bell at the note
    if (val(QzIds::rootOn) > 0.5f && f0 > 0.0f) {
        const float gain = val(QzIds::rootGain), width = val(QzIds::rootWidth) / 100.0f;
        const float octaves = 0.15f + 1.2f * width; // roughly the bell's width
        Path bell;
        bool first = true;
        for (float o = -2.0f; o <= 2.0f; o += 0.05f) {
            const float hz = f0 * std::exp2(o * octaves);
            const float h = std::exp(-o * o * 2.0f) * gain / 18.0f * a.getHeight() * 0.35f;
            const float x = xOf(hz), y = a.getBottom() - h;
            if (first) { bell.startNewSubPath(x, a.getBottom()); bell.lineTo(x, y); first = false; }
            else bell.lineTo(x, y);
        }
        bell.lineTo(xOf(f0 * std::exp2(2.0f * octaves)), a.getBottom());
        bell.closeSubPath();
        g.setColour(Cua::purple.withAlpha(voiced ? 0.10f : 0.05f));
        g.fillPath(bell);
    }

    // the input behind, what QUAZAR adds in front
    g.saveState();
    g.reduceClipRegion(a.toNearestInt());
    const Path dryFill = curve(dbDry, true), addFill = curve(dbAdd, true);
    g.setColour(cua::spec::atmosphere() ? Cua::alt.withAlpha(0.12f) : QzColours::dry.withAlpha(0.55f));
    g.fillPath(dryFill);
    cua::spec::fadeDown(g, dryFill, a.getY() + a.getHeight() * 0.3f, a.getBottom(), 0.45f);
    if (cua::spec::atmosphere()) {
        cua::spec::neon(g, curve(dbDry, false), Cua::alt.withAlpha(0.75f), 1.1f);
    } else {
        g.setColour(QzColours::dry.darker(0.25f));
        g.strokePath(curve(dbDry, false), PathStrokeType(1.1f, PathStrokeType::curved, PathStrokeType::rounded));
    }
    g.setColour(QzColours::added.withAlpha(cua::spec::fillAlpha(0.2f)));
    g.fillPath(addFill);
    cua::spec::fadeDown(g, addFill, a.getY() + a.getHeight() * 0.25f, a.getBottom(), 0.5f);
    cua::spec::trace(g, curve(dbAdd, false), QzColours::added, 1.6f);
    g.restoreState();

    // markers: where each engine works
    if (f0 > 0.0f) {
        const float alpha = voiced ? 1.0f : 0.35f;
        auto marker = [&](float hz, Colour c, const String& text, bool dashed, int row) {
            if (hz < kLoHz || hz > kHiHz) return;
            const float x = xOf(hz);
            g.setColour(c.withMultipliedAlpha(alpha));
            if (dashed) {
                const float dash[] = { 4.0f, 4.0f };
                g.drawDashedLine(Line<float>(x, a.getY() + 30, x, a.getBottom()), dash, 2, 1.3f);
            } else {
                g.drawLine(x, a.getY() + 30, x, a.getBottom(), 1.3f);
            }
            g.setFont(ChainedUpLookAndFeel::font(10.5f, true));
            g.drawText(text, Rectangle<float>(x - 30, a.getY() + 14 + (float) row * 13, 60, 13), Justification::centred);
        };
        marker(f0, Cua::ink, "NOTE", false, 0);
        if (val(QzIds::subOn) > 0.5f) {
            const int oct = roundToInt(val(QzIds::subOct));
            if (oct > 0) marker(f0 * std::exp2((float) -oct), Cua::purple, "SUB", true, 1);
        }
        if (val(QzIds::resOn) > 0.5f) marker(f0 * std::exp2(val(QzIds::resTune) / 12.0f), QzColours::res, "RES", true, 1);
        if (val(QzIds::harmOn) > 0.5f)
            for (int h = 2; h <= 4; ++h) marker(f0 * (float) h, Cua::purpleHi, "H" + String(h), true, 1);
    }

    // the pitch readout
    auto box = Rectangle<float>(a.getRight() - 162, a.getY() + 36, 150, 64); // top right: the low end stays clear
    g.setColour(Cua::bg.withAlpha(0.85f));
    g.fillRoundedRectangle(box, Cua::kR);
    g.setColour(Cua::line);
    g.drawRoundedRectangle(box, Cua::kR, 1.0f);
    auto in = box.reduced(12, 6);
    const bool midi = roundToInt(val(QzIds::mode)) == 1;
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText(String(midi ? "pitch from MIDI" : "tracked pitch").toUpperCase(), in.removeFromTop(16), Justification::centredLeft);
    if (f0 > 0.0f) {
        int oct; float cents;
        quazar::noteName(f0, oct, cents);
        g.setColour(voiced ? Cua::ink : Cua::faint);
        g.setFont(Cua::display(31.0f));
        auto row = in.removeFromTop(28);
        g.drawText(noteText(f0), row, Justification::centredLeft);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        g.setColour(voiced ? Cua::dim : Cua::faint);
        g.drawText(String(f0, f0 < 100 ? 1 : 0) + " Hz  " + (cents >= 0 ? "+" : "") + String(roundToInt(cents)) + " ct", row.withTrimmedLeft(52),
                   Justification::centredLeft);
        g.drawText(voiced ? "locked" : "waiting for a note", in, Justification::centredLeft);
    } else {
        g.setColour(Cua::faint);
        g.setFont(ChainedUpLookAndFeel::font(15.0f, true));
        g.drawText("--", in.removeFromTop(28), Justification::centredLeft);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        g.drawText(midi ? "play a MIDI note" : "play a note", in, Justification::centredLeft);
    }

    paintFit(g, box);

    // legend
    auto legend = Rectangle<float>(a.getRight() - 170, a.getY() + 12, 170, 14);
    g.setFont(ChainedUpLookAndFeel::caption());
    for (int k = 0; k < 2; ++k) {
        g.setColour(k == 0 ? (cua::spec::atmosphere() ? Cua::alt : QzColours::dry.darker(0.25f)) : QzColours::added);
        g.fillRoundedRectangle(legend.getX(), legend.getCentreY() - 2, 14, 4, 2);
        g.setColour(Cua::dim);
        g.drawText(String(k == 0 ? "input" : "added").toUpperCase(), legend.withTrimmedLeft(20), Justification::centredLeft);
        legend.removeFromLeft(80);
    }
}

// The card that says what listen & fit heard and set (shown for 25 s, or until clicked).
void QzSpectrum::paintFit(Graphics& g, Rectangle<float> below) {
    if (proc.fitSerial() != seenSerial) {
        seenSerial = proc.fitSerial();
        fitShownSerial = seenSerial;
        fitShownAt = Time::getMillisecondCounterHiRes();
    }
    if (fitShownSerial != seenSerial || seenSerial == 0) return;
    if (Time::getMillisecondCounterHiRes() - fitShownAt > 25000.0) { fitShownSerial = -1; return; }
    const auto& fit = proc.lastFit();
    const int lines = (int) (fit.heard.size() + fit.did.size()) + 3;
    auto card = Rectangle<float>(below.getRight() - 300, below.getBottom() + 10, 300, 18.0f + 16.0f * (float) lines);
    DropShadow(Cua::purpleLo.withAlpha(0.18f), 14, { 0, 4 }).drawForRectangle(g, card.toNearestInt());
    g.setColour(Cua::bg);
    g.fillRoundedRectangle(card, Cua::kR);
    g.setColour(fit.ok ? Cua::purple.withAlpha(0.5f) : Cua::warn);
    g.drawRoundedRectangle(card, Cua::kR, 1.2f);
    auto in = card.reduced(14, 10);
    g.setColour(Cua::ink);
    g.setFont(ChainedUpLookAndFeel::font(13.5f, true));
    g.drawText(fit.ok ? "Listened and fitted" : "Couldn't fit", in.removeFromTop(18), Justification::centredLeft);
    auto section = [&](const char* title, const std::vector<std::string>& items, Colour c) {
        g.setColour(Cua::dim);
        g.setFont(ChainedUpLookAndFeel::caption());
        g.drawText(String(title).toUpperCase(), in.removeFromTop(16), Justification::centredLeft);
        g.setFont(ChainedUpLookAndFeel::font(12.0f));
        g.setColour(c);
        for (const auto& s : items) g.drawFittedText(String(s), in.removeFromTop(16).withTrimmedLeft(6).toNearestInt(), Justification::centredLeft, 1, 0.8f);
    };
    section("heard", fit.heard, Cua::dim);
    section(fit.ok ? "set" : "try", fit.did, Cua::ink);
    g.setColour(Cua::faint);
    g.setFont(ChainedUpLookAndFeel::font(10.5f));
    g.drawText(fit.ok ? "undo to go back - click to close" : "click to close", in.removeFromTop(16), Justification::centredLeft);
}

// ------------------------------------------------------------------------------------ presets

PresetBar::PresetBar(QuazarAudioProcessor& p) : proc(p) {
    for (auto* b : { &prev, &next, &name, &saveButton, &undoButton, &redoButton }) addAndMakeVisible(b);
    prev.setTooltip("Previous preset");
    next.setTooltip("Next preset");
    name.setTooltip("Browse presets");
    saveButton.setTooltip("Save these settings as your own preset");
    undoButton.setTooltip("Undo");
    redoButton.setTooltip("Redo");
    prev.onClick = [this] { step(-1); };
    next.onClick = [this] { step(1); };
    name.onClick = [this] { showMenu(); };
    saveButton.onClick = [this] { save(); };
    undoButton.onClick = [this] { proc.undo.undo(); };
    redoButton.onClick = [this] { proc.undo.redo(); };
    startTimerHz(8);
}

void PresetBar::resized() {
    prev.setBounds(0, 0, 30, getHeight());
    name.setBounds(36, 0, 190, getHeight());
    next.setBounds(232, 0, 30, getHeight());
    saveButton.setBounds(270, 0, 54, getHeight());
    undoButton.setBounds(334, 0, 52, getHeight());
    redoButton.setBounds(392, 0, 52, getHeight());
}

void PresetBar::paint(Graphics&) {
    const String text = proc.presetName() + (proc.presetEdited() ? " *" : "");
    if (name.getButtonText() != text) name.setButtonText(text);
    undoButton.setEnabled(proc.undo.canUndo());
    redoButton.setEnabled(proc.undo.canRedo());
}

void PresetBar::showMenu() {
    PopupMenu m;
    const char* lastCat = "";
    for (int i = 0; i < qzpresets::kCount; ++i) {
        const auto& pr = qzpresets::kFactory[i];
        if (std::strcmp(pr.category, lastCat) != 0) { m.addSectionHeader(pr.category); lastCat = pr.category; }
        m.addItem(i + 1, pr.name, true, proc.factoryPresetIndex() == i);
    }
    const auto user = proc.userPresets();
    m.addSectionHeader("Your presets");
    if (user.isEmpty()) m.addItem(-1, "(none saved yet)", false);
    for (int i = 0; i < user.size(); ++i)
        m.addItem(1000 + i, user[i].getFileNameWithoutExtension(), true,
                  proc.factoryPresetIndex() < 0 && proc.presetName() == user[i].getFileNameWithoutExtension());
    m.addSeparator();
    m.addItem(2000, "Save as...");
    m.addItem(2001, "Show presets folder");
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(&name), [this, user, safe = Component::SafePointer<PresetBar>(this)](int r) {
        if (safe == nullptr) return;
        if (r >= 1 && r <= qzpresets::kCount) proc.loadFactoryPreset(r - 1);
        else if (r >= 1000 && r < 1000 + user.size()) proc.loadUserPreset(user[r - 1000]);
        else if (r == 2000) save();
        else if (r == 2001) {
            auto folder = QuazarAudioProcessor::userPresetFolder();
            folder.createDirectory();
            folder.revealToUser();
        }
    });
}

void PresetBar::step(int delta) {
    const auto user = proc.userPresets();
    const int total = qzpresets::kCount + user.size();
    int cur = proc.factoryPresetIndex();
    if (cur < 0) {
        cur = 0;
        for (int i = 0; i < user.size(); ++i)
            if (user[i].getFileNameWithoutExtension() == proc.presetName()) cur = qzpresets::kCount + i;
    }
    const int nxt = ((cur + delta) % total + total) % total;
    if (nxt < qzpresets::kCount) proc.loadFactoryPreset(nxt);
    else proc.loadUserPreset(user[nxt - qzpresets::kCount]);
}

void PresetBar::save() {
    saveDialog = std::make_unique<AlertWindow>("Save preset", "Name your preset. It will appear under \"Your presets\".", MessageBoxIconType::NoIcon, this);
    saveDialog->setLookAndFeel(&getLookAndFeel());
    saveDialog->addTextEditor("name", proc.factoryPresetIndex() > 0 ? proc.presetName() + " (mine)" : proc.presetName());
    saveDialog->addButton("Save", 1, KeyPress(KeyPress::returnKey));
    saveDialog->addButton("Cancel", 0, KeyPress(KeyPress::escapeKey));
    // Deleting the bar deletes the dialog, and JUCE still calls back afterwards (with 0), so the
    // callback must not touch `this` unless the bar is still alive.
    saveDialog->enterModalState(true, ModalCallbackFunction::create([this, safe = Component::SafePointer<PresetBar>(this)](int result) {
        if (safe == nullptr) return;
        if (result == 1 && saveDialog != nullptr) {
            const auto text = saveDialog->getTextEditorContents("name");
            if (!proc.saveUserPreset(text))
                AlertWindow::showMessageBoxAsync(MessageBoxIconType::WarningIcon, "Couldn't save", "Check the name and try again.");
        }
        MessageManager::callAsync([safe] { if (safe) safe->saveDialog.reset(); });
    }));
}

// ------------------------------------------------------------------------------------ panel

QuazarPanel::QuazarPanel(QuazarAudioProcessor& p)
    : proc(p),
      presets(p),
      mode(p.apvts, QzIds::mode, { "audio", "MIDI" }, "Where the pitch comes from: tracked from the audio, or played from MIDI "
                                                      "(route a MIDI track to QUAZAR; use it for chords or exact notes)"),
      sub(p.apvts, QzIds::subOn, "SUB", "A clean oscillator under the note, following the input's level"),
      root(p.apvts, QzIds::rootOn, "ROOT", "A boost that follows the note's fundamental, so every note has the same weight"),
      res(p.apvts, QzIds::resOn, "RESONANCE", "A resonant filter tuned above the note, for growl. At 100 % it rings on its own"),
      harm(p.apvts, QzIds::harmOn, "HARMONICS", "Overtones of the note, so the low end still reads on phones and laptops"),
      spectrum(p),
      satType(p.apvts, QzIds::satType, { "warm", "tube", "fuzz" }, "Saturation character"),
      drive("drive", p.apvts, QzIds::drive, "Saturation amount (0 is off)"),
      comp("compress", p.apvts, QzIds::comp, "Glue compression after the saturation (0 is off)"),
      eqLow("low", p.apvts, QzIds::eqLow, "Low shelf at 100 Hz"),
      eqMid("mid", p.apvts, QzIds::eqMid, "Bell at 700 Hz"),
      eqHigh("high", p.apvts, QzIds::eqHigh, "High shelf at 4 kHz"),
      lowCut("low cut", p.apvts, QzIds::lowCut, "High-pass filter on the output, 24 dB/oct (off at 0)", 86),
      mono("mono below", p.apvts, QzIds::mono, "Everything below this is made mono (off at 0)", 86),
      sens("sensitivity", p.apvts, QzIds::sens, "How readily a sound counts as a note. Lower if noise makes it jump, higher if notes are missed", 86),
      glide("glide", p.apvts, QzIds::glide, "How fast the generated layers slide to a new note", 86),
      bypass("bypass", p.apvts, QzIds::bypass, "Bypass, keeping the lookahead delay so timing doesn't jump"),
      autoGain("auto gain", p.apvts, QzIds::autoGain, "Keeps the output as loud as the input, so you hear the change and not just more level"),
      mix("mix", p.apvts, QzIds::mix, "Blend with the dry signal", 40),
      output("out", p.apvts, QzIds::output, "Output gain", 40) {
    addAndMakeVisible(finishPicker);
    setLookAndFeel(&lnf);

    sub.setHeaderTabs(std::make_unique<QzTabs>(p.apvts, QzIds::subOct, StringArray { "0", "-1", "-2" }, "Octaves below the note"), 84);
    sub.addKnob(std::make_unique<QzKnob>("level", p.apvts, QzIds::subLvl, "Sub level"));
    sub.addKnob(std::make_unique<QzKnob>("shape", p.apvts, QzIds::subShape, "Sine to rounded square: more shape is easier to hear on small speakers"));
    root.addKnob(std::make_unique<QzKnob>("gain", p.apvts, QzIds::rootGain, "How much the fundamental is boosted"));
    root.addKnob(std::make_unique<QzKnob>("width", p.apvts, QzIds::rootWidth, "Narrow hits only the fundamental, wide takes the area around it"));
    res.addKnob(std::make_unique<QzKnob>("level", p.apvts, QzIds::resLvl, "Resonance level"));
    res.addKnob(std::make_unique<QzKnob>("tune", p.apvts, QzIds::resTune, "Semitones above the note (12 is an octave, 19 an octave and a fifth)"));
    res.addKnob(std::make_unique<QzKnob>("amount", p.apvts, QzIds::resQ, "How sharp the resonance is. At 100 % it self-oscillates"));
    harm.addKnob(std::make_unique<QzKnob>("level", p.apvts, QzIds::harmLvl, "Harmonics level"));
    harm.addKnob(std::make_unique<QzKnob>("tone", p.apvts, QzIds::harmTone, "Low: mostly the 2nd harmonic (round). High: more 3rd and 4th (edgier)"));

    fitButton.setTooltip("Listen & fit: play your bass (solo it if you can) and QUAZAR listens for up to 8 seconds, then picks settings "
                         "for it from what it hears. Click again to finish early. Undo takes you back");
    fitButton.onClick = [this] {
        if (proc.fitListening()) proc.stopFit();
        else proc.startFit();
        timerCallback();
    };
    for (auto* c : std::initializer_list<Component*> { &fitButton, &presets, &mode, &sub, &root, &res, &harm, &spectrum, &satType, &drive, &comp, &eqLow, &eqMid, &eqHigh,
                                                       &lowCut, &mono, &sens, &glide, &bypass, &autoGain, &mix, &output })
        addAndMakeVisible(c);

    auto setupCombo = [&](ComboBox& box, Label& label, const char* id, const String& caption, const String& tip,
                          std::unique_ptr<QzAPVTS::ComboBoxAttachment>& att) {
        box.addItemList(p.apvts.getParameter(id)->getAllValueStrings(), 1);
        box.setTooltip(tip);
        att = std::make_unique<QzAPVTS::ComboBoxAttachment>(p.apvts, id, box);
        addAndMakeVisible(box);
        label.setText(caption, dontSendNotification);
        label.setFont(ChainedUpLookAndFeel::caption());
        label.setColour(Label::textColourId, Cua::dim);
        addAndMakeVisible(label);
    };
    setupCombo(range, rangeLabel, QzIds::range, "range", "The pitch range to look for notes in. Narrower is steadier", rangeAttachment);
    setupCombo(look, lookLabel, QzIds::look, "lookahead", "Delays the audio so new notes are tracked before they sound. Adds this much latency; Live compensates it",
               lookAttachment);

    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(20);
}

QuazarPanel::~QuazarPanel() { setLookAndFeel(nullptr); }

void QuazarPanel::timerCallback() {
    for (auto* c : { &sub, &root, &res, &harm }) c->refreshEnabled();
    const bool listening = proc.fitListening();
    fitButton.setToggleState(listening, dontSendNotification);
    fitButton.setButtonText(listening ? "listening " + String(roundToInt(proc.fitProgress() * 100.0f)) + " %" : String("listen & fit"));
    const bool midi = roundToInt(proc.apvts.getRawParameterValue(QzIds::mode)->load()) == 1;
    for (Component* c : std::initializer_list<Component*> { &sens, &range, &look }) c->setEnabled(!midi);

    // group parameter moves into one undo step once they settle
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 8) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

void QuazarPanel::caption(Graphics& g, const String& text, int x, int y) const {
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText(String(text).toUpperCase(), x, y, 200, 16, Justification::centredLeft);
}

void QuazarPanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), 250);
    Cua::paintBrand(g, "QUAZAR", "pitch-tracking bass enhancer", 20.0f, 250);
    Cua::paintMakerMark(g, Rectangle<float>(16.0f, (float) getHeight() - 46.0f, 250.0f - 32.0f, 30.0f));

    // right column
    const int rx = getWidth() - 16 - 212;
    g.setColour(Cua::side);
    g.fillRoundedRectangle(Rectangle<float>((float) rx - 8, 60, 228, (float) getHeight() - 60 - 16), Cua::kR);
    caption(g, "saturation", rx, 68);
    caption(g, "tone", rx, 242);
    caption(g, "output filters", rx, 364);
    caption(g, "tracking", rx, 452);

    g.setColour(Cua::line);
    g.drawRoundedRectangle(spectrum.getBounds().toFloat().expanded(1.0f), Cua::kR, 1.0f);

    if (proc.apvts.getRawParameterValue(QzIds::mode)->load() > 0.5f && !proc.midiActive.load()) {
        g.setColour(Cua::warn);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        g.drawText("no MIDI yet: route a MIDI track to QUAZAR", Rectangle<float>((float) getWidth() - 16 - 260, 45, 260, 13), Justification::centredRight);
    }
}

void QuazarPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(250));
    const int W = getWidth(), H = getHeight();
    // engines (the sidebar keeps its design size)
    int y = 70;
    for (auto* c : { &sub, &root, &res, &harm }) { c->setBounds(14, y, 222, 124); y += 129; }

    presets.setBounds(266, 16, 444, 30);
    fitButton.setBounds(720, 16, 120, 30);
    mode.setBounds(W - 16 - 124, 16, 124, 28);

    // right column
    const int rx = W - 16 - 212;
    satType.setBounds(rx, 87, 212, 24);
    drive.setBounds(rx + 2, 118, 100, 118);
    comp.setBounds(rx + 110, 118, 100, 118);
    eqLow.setBounds(rx, 260, 68, 98);
    eqMid.setBounds(rx + 72, 260, 68, 98);
    eqHigh.setBounds(rx + 144, 260, 68, 98);
    lowCut.setBounds(rx, 382, 212, 28);
    mono.setBounds(rx, 414, 212, 28);
    rangeLabel.setBounds(rx, 470, 86, 28);
    range.setBounds(rx + 86, 470, 126, 28);
    lookLabel.setBounds(rx, 502, 86, 28);
    look.setBounds(rx + 86, 502, 126, 28);
    sens.setBounds(rx, 534, 212, 28);
    glide.setBounds(rx, 566, 212, 28);

    // the spectrum and the bottom bar take the spare room
    const int by = H - 16 - 30;
    spectrum.setBounds(266, 60, rx - 16 - 266, by - 12 - 60);
    bypass.setBounds(266, by, 84, 30);
    autoGain.setBounds(358, by, 98, 30);
    output.setBounds(spectrum.getRight() - 118, by, 118, 30);
    mix.setBounds(output.getX() - 8 - 118, by, 118, 30);
}

// ------------------------------------------------------------------------------------ editor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800; // the height follows the design proportions
} // namespace

// Same resizing rules as the other Chained Up Audio plug-ins.
QuazarEditor::QuazarEditor(QuazarAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = QuazarPanel::kWidth, h = QuazarPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) { w = savedW; h = cua::heightFor(savedW, QuazarPanel::kWidth, QuazarPanel::kHeight); }
    cua::lockAspect(*this, QuazarPanel::kWidth, QuazarPanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void QuazarEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) QuazarPanel::kWidth, (float) getHeight() / (float) QuazarPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
