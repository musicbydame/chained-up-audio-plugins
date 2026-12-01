#include "StarburztEditor.h"
#include "ChainedUpEqIcons.h"
#include "ChainedUpWindow.h"

using namespace juce;
using namespace sbui;

namespace {
constexpr int kSideW = 264, kPad = 16, kBarH = 30, kBandCardH = 196, kKnobH = 112, kCaptionH = 18;
const char* const kTabText[StarburztProcessor::kBands] = { "L", "1", "2", "3", "H" };
const char* const kTabTips[StarburztProcessor::kBands] = { "Lo cut: no processing below it", "Band 1", "Band 2", "Band 3",
                                                           "Hi cut: no processing above it" };

void styleCaption(Label& l, const String& text, Justification j = Justification::centred) {
    l.setText(text, dontSendNotification);
    l.setFont(UmbraLookAndFeel::caption());
    l.setColour(Label::textColourId, Palette::dim);
    l.setJustificationType(j);
    l.setBorderSize({});
    l.setInterceptsMouseClicks(false, false);
}

String dbText(float v) {
    if (std::abs(v) < 0.05f) return "0.0 dB";
    return (v > 0 ? "+" : "-") + String(std::abs(v), 1) + " dB";
}

int tabShape(int band, int type) {
    if (band == starburzt::Curve::kLoCut) return cua::eq::LowCut;
    if (band == starburzt::Curve::kHiCut) return cua::eq::HighCut;
    return type == 3 ? (int) cua::eq::Tilt : type;
}
} // namespace

// ---------------------------------------------------------------------------------- widgets

Knob::Knob(const String& name) {
    slider.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(Slider::TextBoxBelow, false, 72, 22);
    slider.setRotaryParameters(MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    slider.setVelocityBasedMode(false);
    slider.setMouseDragSensitivity(220);
    slider.setColour(Slider::textBoxTextColourId, Palette::ink);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    styleCaption(label, name);
    addAndMakeVisible(slider);
    addAndMakeVisible(label);
}

void Knob::attach(APVTS& state, const String& id) {
    attachment.reset();
    attachment = std::make_unique<APVTS::SliderAttachment>(state, id, slider);
    if (auto* p = state.getParameter(id)) slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
}

void Knob::setAccent(Colour c) {
    slider.setColour(Slider::rotarySliderFillColourId, c);
    slider.repaint();
}

void Knob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(kCaptionH));
    slider.setBounds(r);
}

Toggle::Toggle(const String& text) : TextButton(text) { setClickingTogglesState(true); }

void Toggle::attach(APVTS& state, const String& id) {
    attachment.reset();
    attachment = std::make_unique<APVTS::ButtonAttachment>(state, id, *this);
}

Choice::Choice(const String& name, const StringArray& items) {
    box.addItemList(items, 1);
    styleCaption(label, name, Justification::centredLeft);
    addAndMakeVisible(box);
    addAndMakeVisible(label);
}

void Choice::attach(APVTS& state, const String& id) {
    attachment.reset();
    attachment = std::make_unique<APVTS::ComboBoxAttachment>(state, id, box);
}

void Choice::resized() {
    auto r = getLocalBounds();
    if (label.isVisible()) {
        label.setBounds(r.removeFromTop(kCaptionH));
        r.removeFromTop(4);
    }
    box.setBounds(r);
}

Field::Field(const String& name) {
    slider.setSliderStyle(Slider::LinearBar);
    slider.setTextBoxStyle(Slider::TextBoxLeft, false, 80, 30);
    slider.setColour(Slider::textBoxTextColourId, Palette::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    styleCaption(label, name, Justification::centredRight);
    addAndMakeVisible(slider);
    addAndMakeVisible(label);
}

void Field::attach(APVTS& state, const String& id) {
    attachment.reset();
    attachment = std::make_unique<APVTS::SliderAttachment>(state, id, slider);
    if (auto* p = state.getParameter(id)) slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
}

void Field::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(34));
    r.removeFromLeft(8);
    slider.setBounds(r);
}

Segmented::Segmented(APVTS& state, const char* id, const StringArray& labels)
    : attachment(*state.getParameter(id), [this](float v) {
          const int sel = roundToInt(v);
          for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState(i == sel, dontSendNotification);
      }, state.undoManager) {
    for (int i = 0; i < labels.size(); ++i) {
        auto* b = tabs.add(new TextButton(labels[i]));
        b->getProperties().set("tab", true);
        b->setColour(TextButton::buttonOnColourId, Cua::purple);
        b->onClick = [this, i] { attachment.setValueAsCompleteGesture((float) i); };
        addAndMakeVisible(b);
    }
    attachment.sendInitialUpdate();
}

void Segmented::resized() {
    auto r = getLocalBounds();
    const int w = r.getWidth() / jmax(1, tabs.size());
    for (auto* t : tabs) t->setBounds(r.removeFromLeft(w).reduced(1, 0));
}

// ---------------------------------------------------------------------------------- panel

StarburztPanel::StarburztPanel(StarburztProcessor& p)
    : proc(p), display(p), presetBar(p.presetManager(), &p.undo), mode(p.apvts, SbIDs::mode, { "cut", "boost" }) {
    auto& s = proc.apvts;
    addAndMakeVisible(presetBar);
    addAndMakeVisible(display);
    display.setComponentID("display");
    display.onBandSelected = [this](int b) { selectBand(b); };

    for (auto* t : mode.tabs)
        t->setTooltip("Cut: tame transients.  Boost: bring them forward. Either way only the frequencies that carry a transient are touched.");
    depth.attach(s, SbIDs::depth);
    sensitivity.attach(s, SbIDs::sensitivity);
    sharpness.attach(s, SbIDs::sharpness);
    decay.attach(s, SbIDs::decay);
    tilt.attach(s, SbIDs::tilt);
    depth.slider.setTooltip("How far transients are cut or boosted. 0 = nothing happens.");
    sensitivity.slider.setTooltip("How many transients are caught. Higher catches more, and softer ones.");
    sharpness.slider.setTooltip("Bandwidth of each cut or boost. Low: broad, classic transient shaping (drums). High: narrow, follows single partials (piano, guitar, clicks).");
    decay.slider.setTooltip("How long a cut or boost takes to let go. 0 touches only the very onset. Below 5 is the most natural.");
    tilt.slider.setTooltip("Decay balance between lows and highs. Below 5 the lows decay longer, above 5 the highs do.");

    latency.setFont(UmbraLookAndFeel::font(12.5f));
    latency.setColour(Label::textColourId, Palette::ink);
    latency.setJustificationType(Justification::centredLeft);
    latency.setInterceptsMouseClicks(false, false);
    window.attach(s, SbIDs::window);
    window.label.setVisible(false);
    window.box.setTooltip("Analysis window. Short: tightest timing, least ringing, weaker lows (clicks). Medium: all-round. "
                          "Long: smoothest, best lows (piano, full mixes). Changes the latency, so it is not automatable.");
    hires.attach(s, SbIDs::hires);
    hires.setTooltip("Finer time resolution (twice the analysis rate). More precise, more CPU.");

    bypass.attach(s, SbIDs::bypass);
    bypass.setTooltip("Bypass, keeping the latency so timing doesn't jump");
    delta.attach(s, SbIDs::delta);
    delta.setTooltip("Listen to only what STARBURZT changes.");
    mix.attach(s, SbIDs::mix);
    mix.slider.setTooltip("Parallel blend with the latency-aligned dry signal.");
    trim.attach(s, SbIDs::trim);
    trim.slider.setTooltip("Make-up gain on the processed signal only.");

    for (Component* c : std::initializer_list<Component*> { &mode, &depth, &sensitivity, &sharpness, &decay, &tilt, &latency, &window, &hires,
                                                            &bypass, &delta, &mix, &trim })
        addAndMakeVisible(c);

    // band + stereo card
    for (int b = 0; b < StarburztProcessor::kBands; ++b) {
        auto& btn = bandButtons[b];
        btn.setButtonText(kTabText[b]);
        btn.getProperties().set("tab", true);
        btn.getProperties().set("bandOn", false);
        btn.getProperties().set("eqType", tabShape(b, 0));
        btn.setColour(TextButton::buttonOnColourId, Palette::band(b));
        btn.setTooltip(kTabTips[b]);
        btn.onClick = [this, b] { selectBand(b); };
        addAndMakeVisible(btn);
    }
    bandOn.setTooltip("Turn this band of the sensitivity curve on");
    listen.setTooltip("Band listen: hear only what is being changed in this band's range. Also: alt-drag a node.");
    listen.onClick = [this] {
        if (auto* prm = proc.apvts.getParameter(SbIDs::listen))
            prm->setValueNotifyingHost(prm->convertTo0to1(listen.getToggleState() ? (float) (selectedBand + 1) : 0.0f));
    };
    bandType.label.setVisible(false);
    bandSlope.label.setVisible(false);
    bandType.box.setTooltip("Band shape");
    {
        PopupMenu::MenuItemIterator it(*bandType.box.getRootMenu());
        int i = 0;
        while (it.next()) it.getItem().image = cua::eq::makeIcon(tabShape(2, i++), Colour(0xffd8dde4));
    }
    bandSlope.box.setTooltip("How steeply processing is shut out past the cut");
    bandFreq.slider.setTooltip("Band frequency");
    bandGain.slider.setTooltip("Up: more processing in this range. Down: less. The curve weights detection and depth; it never EQs the sound.");
    bandQ.slider.setTooltip("Band width");
    stereo.attach(s, SbIDs::stereo);
    stereo.label.setVisible(false);
    stereo.box.setTooltip("Process left/right or mid/side");
    link.attach(s, SbIDs::link);
    link.slider.setTooltip("Stereo link: 0% = each channel on its own, 100% = both get the same processing.");
    balA.attach(s, SbIDs::balA);
    balB.attach(s, SbIDs::balB);
    balA.slider.setTooltip("How much of the processing the mid (or left) channel gets.");
    balB.slider.setTooltip("How much of the processing the side (or right) channel gets.");
    for (auto* k : { &link, &balA, &balB }) k->setAccent(Cua::purple);
    for (Component* c : std::initializer_list<Component*> { &bandOn, &listen, &bandType, &bandSlope, &bandFreq, &bandGain, &bandQ, &stereo, &link,
                                                            &balA, &balB })
        addAndMakeVisible(c);

    selectBand(2);
    addAndMakeVisible(finishPicker);
    setLookAndFeel(&lnf);
    setSize(kWidth, kHeight);
    tick();
    startTimerHz(30);
}

StarburztPanel::~StarburztPanel() { stopTimer(); setLookAndFeel(nullptr); }

void StarburztPanel::timerCallback() {
    if (Time::getMillisecondCounterHiRes() - lastTickMs > 100.0) tick();
}

void StarburztPanel::selectBand(int b) {
    selectedBand = b;
    auto& s = proc.apvts;
    bandOn.attach(s, SbIDs::band(b, "on"));
    bandType.attach(s, SbIDs::band(b, "type"));
    bandSlope.attach(s, SbIDs::band(b, "slope"));
    bandFreq.attach(s, SbIDs::band(b, "freq"));
    bandGain.attach(s, SbIDs::band(b, "gain"));
    bandQ.attach(s, SbIDs::band(b, "q"));
    const bool cut = b == starburzt::Curve::kLoCut || b == starburzt::Curve::kHiCut;
    bandType.setVisible(!cut);
    bandSlope.setVisible(cut);
    const auto col = Palette::band(b);
    bandOn.setColour(TextButton::buttonOnColourId, col);
    listen.setColour(TextButton::buttonOnColourId, col);
    for (auto* k : { &bandFreq, &bandGain, &bandQ }) k->setAccent(col);
    // listening follows the selection
    if (roundToInt(s.getRawParameterValue(SbIDs::listen)->load()) > 0)
        if (auto* prm = s.getParameter(SbIDs::listen)) prm->setValueNotifyingHost(prm->convertTo0to1((float) (b + 1)));
    display.setSelectedBand(b);
    tick();
    repaint();
}

void StarburztPanel::tick() {
    const double fs = proc.currentSampleRate();
    const int lat = proc.getLatencySamples();
    latency.setText("latency " + String(lat) + String(CharPointer_UTF8(" smp  \xc2\xb7  ")) + String(1000.0 * lat / fs, 1) + " ms",
                    dontSendNotification);

    const auto curve = proc.readCurve();
    for (int b = 0; b < StarburztProcessor::kBands; ++b) {
        auto& btn = bandButtons[b];
        const bool on = curve.band[b].on;
        const int shape = tabShape(b, (int) curve.band[b].type);
        btn.setToggleState(b == selectedBand, dontSendNotification);
        if ((bool) btn.getProperties()["bandOn"] != on || (int) btn.getProperties()["eqType"] != shape) {
            btn.getProperties().set("bandOn", on);
            btn.getProperties().set("eqType", shape);
            btn.repaint();
        }
    }
    const bool cut = selectedBand == starburzt::Curve::kLoCut || selectedBand == starburzt::Curve::kHiCut;
    bandGain.setEnabled(!cut);
    bandQ.setEnabled(!cut);
    for (auto* k : { &bandFreq, &bandGain, &bandQ }) k->setAlpha(curve.band[selectedBand].on ? 1.0f : 0.5f);
    listen.setToggleState(roundToInt(proc.apvts.getRawParameterValue(SbIDs::listen)->load()) > 0, dontSendNotification);

    const bool ms = proc.apvts.getRawParameterValue(SbIDs::stereo)->load() > 0.5f;
    balA.label.setText(ms ? "mid" : "left", dontSendNotification);
    balB.label.setText(ms ? "side" : "right", dontSendNotification);
    const bool stereoBus = proc.getMainBusNumInputChannels() > 1;
    for (Component* c : std::initializer_list<Component*> { &stereo, &link, &balB }) c->setEnabled(stereoBus);

    const bool boost = proc.apvts.getRawParameterValue(SbIDs::mode)->load() > 0.5f;
    if (boost != lastBoost) { lastBoost = boost; repaint(peakChip); }

    const double now = Time::getMillisecondCounterHiRes();
    const float dt = lastTickMs > 0.0 ? (float) jlimit(0.0, 0.1, (now - lastTickMs) / 1000.0) : 1.0f;
    lastTickMs = now;
    const float pk = std::abs(display.peakChangeDb());
    peakShown += (pk - peakShown) * (1.0f - std::exp(-dt / (pk > peakShown ? 0.02f : 0.3f)));
    if (std::abs(peakShown - peakDrawn) > 0.01f) { peakDrawn = peakShown; repaint(peakChip); }

    // group parameter moves into one undo step once they settle
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 20) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

void StarburztPanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), kSideW);
    Cua::paintBrand(g, "STARBURZT", "adaptive transient processor", 20.0f, kSideW);
    Cua::paintMakerMark(g, Rectangle<float>(16.0f, (float) getHeight() - 46.0f, (float) kSideW - 32.0f, 30.0f));
    Cua::paintHeading(g, "transients", Rectangle<float>(22, 92, 140, 28), Justification::centredLeft, 24.0f);

    // peak change meter
    {
        const bool boost = lastBoost;
        const auto chip = peakChip.toFloat();
        g.setColour(Cua::well);
        g.fillRoundedRectangle(chip, Cua::kR);
        g.setFont(UmbraLookAndFeel::font(12.0f));
        g.setColour(Palette::dim);
        g.drawText(boost ? "peak boost" : "peak cut", chip.withWidth(84).withTrimmedLeft(12), Justification::centredLeft);
        const auto bar = Rectangle<float>(chip.getX() + 82, chip.getCentreY() - 3, chip.getWidth() - 82 - 70, 6);
        g.setColour(Cua::track);
        g.fillRoundedRectangle(bar, 3.0f);
        const float frac = jlimit(0.0f, 1.0f, peakShown / 20.0f);
        const auto col = boost ? Cua::alt : Cua::shade;
        if (frac > 0.005f) {
            g.setGradientFill(ColourGradient(Cua::purpleHi, bar.getX(), 0, col, bar.getRight(), 0, false));
            g.fillRoundedRectangle(bar.withWidth(jmax(6.0f, bar.getWidth() * frac)), 3.0f);
        }
        g.setColour(col);
        g.setFont(UmbraLookAndFeel::font(12.0f, true));
        g.drawText(dbText(boost ? peakShown : -peakShown), chip.withTrimmedLeft(chip.getWidth() - 66).withTrimmedRight(10), Justification::centredRight);
    }

    {
        const auto pill = latencyPill.toFloat();
        g.setColour(Cua::well);
        g.fillRoundedRectangle(pill, Cua::kR);
        g.setColour(Cua::purple);
        g.fillEllipse(Rectangle<float>(0, 0, 8, 8).withCentre({ pill.getX() + 16, pill.getCentreY() }));
    }

    g.setColour(Cua::line);
    g.drawRoundedRectangle(displayCard.toFloat().reduced(0.5f), Cua::kR, 1.0f);
    g.drawRoundedRectangle(bandCard.toFloat().reduced(0.5f), Cua::kR, 1.0f);
    g.setColour(Palette::divider);
    g.fillRect(divider);
    g.setColour(Palette::dim);
    g.setFont(UmbraLookAndFeel::caption());
    g.drawText("STEREO", stereoCaption, Justification::centredRight);
}

void StarburztPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(kSideW));
    const int W = getWidth(), H = getHeight();

    // ---- sidebar
    mode.setBounds(kSideW - 22 - 124, 92, 124, 28);
    peakChip = { 22, 132, kSideW - 44, 26 };
    depth.setBounds(kSideW / 2 - 90, 176, 180, 206);
    {
        const int kw = 74, gap = (kSideW - 2 * kw) / 3;
        const int xs[2] = { gap, gap * 2 + kw };
        sensitivity.setBounds(xs[0], 404, kw, kKnobH);
        sharpness.setBounds(xs[1], 404, kw, kKnobH);
        decay.setBounds(xs[0], 540, kw, kKnobH);
        tilt.setBounds(xs[1], 540, kw, kKnobH);
    }

    // ---- main column
    const int x0 = kSideW + kPad, x1 = W - kPad, mw = x1 - x0;
    latencyPill = { x0, kPad, 204, 28 };
    latency.setBounds(latencyPill.withTrimmedLeft(28).withTrimmedRight(8));
    presetBar.setBounds(latencyPill.getRight() + 12, kPad, presetBar.preferredWidth(), 28);
    hires.setBounds(x1 - 84, kPad, 84, 28);
    window.setBounds(hires.getX() - 10 - 140, kPad, 140, 28);

    const int by = H - kPad - kBarH;
    bypass.setBounds(x0, by, 86, kBarH);
    delta.setBounds(x0 + 94, by, 76, kBarH);
    trim.setBounds(x1 - 130, by, 130, kBarH);
    mix.setBounds(trim.getX() - 12 - 130, by, 130, kBarH);

    bandCard = { x0, by - 14 - kBandCardH, mw, kBandCardH };
    displayCard = { x0, kPad + 28 + 14, mw, bandCard.getY() - 14 - (kPad + 28 + 14) };
    display.setBounds(displayCard.reduced(10, 8));

    {
        auto p = bandCard.reduced(16, 14);
        auto top = p.removeFromTop(30);
        for (int b = 0; b < StarburztProcessor::kBands; ++b) {
            bandButtons[b].setBounds(top.removeFromLeft(30));
            top.removeFromLeft(5);
        }
        top.removeFromLeft(12);
        bandOn.setBounds(top.removeFromLeft(52));
        top.removeFromLeft(10);
        const auto typeArea = top.removeFromLeft(140);
        bandType.setBounds(typeArea);
        bandSlope.setBounds(typeArea);
        top.removeFromLeft(10);
        listen.setBounds(top.removeFromLeft(76));
        stereo.setBounds(top.removeFromRight(110));
        stereoCaption = top.removeFromRight(80).withTrimmedRight(10);
        p.removeFromTop(14);

        auto row = p.removeFromTop(kKnobH + 6);
        const int cw = row.getWidth() / 6;
        Knob* cells[] = { &bandFreq, &bandGain, &bandQ, &link, &balA, &balB };
        for (int i = 0; i < 6; ++i)
            cells[i]->setBounds(Rectangle<int>(row.getX() + i * cw, row.getY(), cw, row.getHeight()).withSizeKeepingCentre(jmin(cw, 96), row.getHeight()));
        divider = { row.getX() + 3 * cw, row.getY() + 6, 1, row.getHeight() - 12 };
    }
}

// ---------------------------------------------------------------------------------- editor (scaling shell)

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960;

Rectangle<int> defaultEditorSize() {
    const double aspect = (double) StarburztPanel::kWidth / StarburztPanel::kHeight;
    auto area = Rectangle<int>(0, 0, 1600, 1000);
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (d->userBounds.getWidth() > 0 && d->userBounds.getHeight() > 0) area = d->userBounds.toNearestInt();
    int h = roundToInt(area.getHeight() * 0.93), w = roundToInt(h * aspect);
    if (w > area.getWidth() * 0.94) { w = roundToInt(area.getWidth() * 0.94); h = roundToInt(w / aspect); }
    if (w < StarburztPanel::kWidth && StarburztPanel::kWidth <= area.getWidth() && StarburztPanel::kHeight <= area.getHeight())
        { w = StarburztPanel::kWidth; h = StarburztPanel::kHeight; }
    w = jmax(kMinW, w);
    return { w, cua::heightFor(w, StarburztPanel::kWidth, StarburztPanel::kHeight) };
}
} // namespace

StarburztEditor::StarburztEditor(StarburztProcessor& p) : AudioProcessorEditor(&p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    auto size = defaultEditorSize();
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) size = { savedW, cua::heightFor(savedW, StarburztPanel::kWidth, StarburztPanel::kHeight) };
    cua::lockAspect(*this, StarburztPanel::kWidth, StarburztPanel::kHeight, kMinW);
    setSize(size.getWidth(), size.getHeight());
    constructed = true;
}

void StarburztEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) StarburztPanel::kWidth, (float) getHeight() / (float) StarburztPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
