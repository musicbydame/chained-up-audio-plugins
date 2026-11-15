#include "PluginEditor.h"

using namespace juce;

namespace {
constexpr int kWidth = 1180, kHeight = 900;
constexpr int kPad = 20, kHeaderH = 52, kGap = 14, kDisplayCardH = 400;
constexpr int kKnobH = 100, kCaptionH = 14;

void styleCaption(Label& l, const String& text, Justification j = Justification::centred) {
    l.setText(text, dontSendNotification);
    l.setFont(QuellLookAndFeel::caption());
    l.setColour(Label::textColourId, Palette::dim);
    l.setJustificationType(j);
    l.setBorderSize({});
    l.setInterceptsMouseClicks(false, false);
}

String dbText(float v) {
    if (std::abs(v) < 0.05f) return "0.0 dB";
    return (v > 0 ? "+" : "-") + String(std::abs(v), 1) + " dB";
}
} // namespace

// ---------------------------------------------------------------------------------- widgets

Knob::Knob(const String& name) {
    slider.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(Slider::TextBoxBelow, false, 72, 20);
    slider.setRotaryParameters(MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.setVelocityBasedMode(false);
    slider.setMouseDragSensitivity(220);
    slider.setWantsKeyboardFocus(true);
    styleCaption(label, name);
    addAndMakeVisible(slider);
    addAndMakeVisible(label);
}

void Knob::attach(APVTS& state, const String& id) {
    attachment.reset();
    attachment = std::make_unique<APVTS::SliderAttachment>(state, id, slider);
    if (auto* p = state.getParameter(id))
        slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
}

void Knob::setAccent(Colour c) {
    slider.setColour(Slider::rotarySliderFillColourId, c);
    slider.repaint();
}

void Knob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(kCaptionH));
    r.removeFromTop(4);
    slider.setBounds(r);
}

Toggle::Toggle(const String& text, bool pill) : TextButton(text) {
    setClickingTogglesState(true);
    if (pill) getProperties().set("pill", true);
}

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
        r.removeFromTop(6);
    }
    box.setBounds(r.removeFromTop(36));
}

// ---------------------------------------------------------------------------------- editor

QuellAudioProcessorEditor::QuellAudioProcessorEditor(QuellAudioProcessor& p)
    : AudioProcessorEditor(&p), proc(p), display(p) {
    auto& s = proc.apvts;

    addAndMakeVisible(display);
    display.onBandSelected = [this](int b) { selectBand(b); };

    bypass.attach(s, ParamIDs::bypass);
    bypass.setColour(TextButton::buttonOnColourId, Palette::amber);
    quality.attach(s, ParamIDs::quality);
    quality.label.setVisible(false);
    quality.box.setColour(ComboBox::backgroundColourId, Palette::panel);
    quality.box.setTooltip("FFT size. Changes the plug-in latency, so it is not automatable.");
    latency.setFont(QuellLookAndFeel::font(12.5f));
    latency.setColour(Label::textColourId, Palette::dim);
    latency.setJustificationType(Justification::centredLeft);
    latency.setInterceptsMouseClicks(false, false);
    for (Component* c : std::initializer_list<Component*> { &bypass, &quality, &latency }) addAndMakeVisible(c);

    resOn.attach(s, ParamIDs::resOn);
    resOn.setColour(TextButton::buttonOnColourId, Palette::coral);
    depth.attach(s, ParamIDs::depth);
    sharpness.attach(s, ParamIDs::sharpness);
    selectivity.attach(s, ParamIDs::selectivity);
    attack.attach(s, ParamIDs::attack);
    release.attach(s, ParamIDs::release);
    mix.attach(s, ParamIDs::mix);
    output.attach(s, ParamIDs::output);
    link.attach(s, ParamIDs::link);
    mode.attach(s, ParamIDs::mode);
    stereo.attach(s, ParamIDs::stereo);
    sidechain.attach(s, ParamIDs::sidechain);
    sidechain.setColour(TextButton::buttonOnColourId, Palette::resonance(0.6f));
    delta.attach(s, ParamIDs::delta);
    delta.setColour(TextButton::buttonOnColourId, Palette::amber);

    {
        Knob* ramp[] = { &depth, &sharpness, &selectivity, &attack, &release, &mix, &output };
        for (int i = 0; i < 7; ++i) ramp[i]->setAccent(Palette::resonance((float) i / 6.0f));
        link.setAccent(Palette::coral);
    }

    depth.slider.setTooltip("Maximum cut. No frequency is ever reduced by more than this.");
    sharpness.slider.setTooltip("How narrow a peak must be to count as a resonance (and how narrow the cuts are).");
    selectivity.slider.setTooltip("How far above its surroundings a peak must stand before it is cut.");
    attack.slider.setTooltip("How fast a cut engages.");
    release.slider.setTooltip("How fast a cut lets go.");
    mix.slider.setTooltip("Parallel blend with the latency-aligned dry signal.");
    link.slider.setTooltip("Stereo link: 100% gives both channels identical cuts.");
    sidechain.setTooltip("Detect resonances on the sidechain input, cut them on the main input.");
    delta.setTooltip("Listen to only what the resonance section removes.");
    for (Component* c : std::initializer_list<Component*> { &resOn, &depth, &sharpness, &selectivity, &attack, &release, &mix,
                                                            &output, &link, &mode, &stereo, &sidechain, &delta })
        addAndMakeVisible(c);

    for (int b = 0; b < quell::DynamicEq::kNumBands; ++b) {
        auto& btn = bandButtons[b];
        btn.setButtonText(String(b + 1));
        btn.getProperties().set("tab", true);
        btn.getProperties().set("bandOn", false);
        btn.setColour(TextButton::buttonOnColourId, Palette::band(b));
        btn.setColour(TextButton::textColourOnId, Colours::white);
        btn.setColour(TextButton::textColourOffId, Palette::dim);
        btn.setTooltip("Band " + String(b + 1));
        btn.onClick = [this, b] { selectBand(b); };
        addAndMakeVisible(btn);
    }
    bandDyn.setTooltip("Make this band's gain follow the level in its own frequency range.");
    bandThr.slider.setTooltip("Level in the band's range where the dynamics start.");
    bandRange.slider.setTooltip("How far the dynamics may move the gain. Negative cuts, positive boosts.");
    bandType.label.setVisible(false);
    bandSlope.label.setVisible(false);
    bandType.box.setTooltip("Filter type");
    bandSlope.box.setTooltip("Cut slope");
    for (Component* c : std::initializer_list<Component*> { &bandOn, &bandDyn, &bandType, &bandSlope, &bandFreq, &bandGain,
                                                            &bandQ, &bandThr, &bandRange, &bandAtt, &bandRel })
        addAndMakeVisible(c);

    // start on the first enabled band, if any
    int first = 0;
    for (int b = 0; b < quell::DynamicEq::kNumBands; ++b)
        if (proc.readBand(b).on) { first = b; break; }
    selectBand(first);

    setLookAndFeel(&lnf); // after the children exist, so they all pick it up
    setSize(kWidth, kHeight);
    startTimerHz(30);
    timerCallback();
}

QuellAudioProcessorEditor::~QuellAudioProcessorEditor() { setLookAndFeel(nullptr); }

void QuellAudioProcessorEditor::selectBand(int b) {
    selectedBand = b;
    auto& s = proc.apvts;
    bandOn.attach(s, ParamIDs::band(b, "on"));
    bandDyn.attach(s, ParamIDs::band(b, "dyn"));
    bandType.attach(s, ParamIDs::band(b, "type"));
    bandSlope.attach(s, ParamIDs::band(b, "slope"));
    bandFreq.attach(s, ParamIDs::band(b, "freq"));
    bandGain.attach(s, ParamIDs::band(b, "gain"));
    bandQ.attach(s, ParamIDs::band(b, "q"));
    bandThr.attach(s, ParamIDs::band(b, "thr"));
    bandRange.attach(s, ParamIDs::band(b, "range"));
    bandAtt.attach(s, ParamIDs::band(b, "att"));
    bandRel.attach(s, ParamIDs::band(b, "rel"));
    const auto col = Palette::band(b);
    bandOn.setColour(TextButton::buttonOnColourId, col);
    bandDyn.setColour(TextButton::buttonOnColourId, col);
    for (auto* k : { &bandFreq, &bandGain, &bandQ, &bandThr, &bandRange, &bandAtt, &bandRel }) k->setAccent(col);
    display.setSelectedBand(b);
    liveGainShown = proc.readBand(b).gainDb;
    timerCallback();
    repaint();
}

void QuellAudioProcessorEditor::timerCallback() {
    const double fs = proc.currentSampleRate();
    const int lat = proc.getLatencySamples();
    latency.setText("Latency " + String(lat) + String(CharPointer_UTF8(" smp  \xc2\xb7  ")) + String(1000.0 * lat / fs, 1) + " ms", dontSendNotification);

    for (int b = 0; b < quell::DynamicEq::kNumBands; ++b) {
        auto& btn = bandButtons[b];
        const bool on = proc.readBand(b).on;
        btn.setToggleState(b == selectedBand, dontSendNotification);
        if ((bool) btn.getProperties()["bandOn"] != on) {
            btn.getProperties().set("bandOn", on);
            btn.repaint();
        }
    }
    const auto band = proc.readBand(selectedBand);
    const bool hasGain = quell::bandHasGain(band.type);
    const bool isCut = band.type == quell::BandType::LowCut || band.type == quell::BandType::HighCut;
    bandGain.setEnabled(hasGain);
    bandSlope.setEnabled(isCut);
    bandDyn.setEnabled(hasGain);
    const bool dynOn = hasGain && band.dynamic;
    for (auto* k : { &bandThr, &bandRange, &bandAtt, &bandRel }) k->setEnabled(dynOn);
    for (auto* k : { &bandFreq, &bandGain, &bandQ }) k->setAlpha(band.on ? 1.0f : 0.5f);

    const bool res = proc.apvts.getRawParameterValue(ParamIDs::resOn)->load() > 0.5f;
    for (auto* k : { &depth, &sharpness, &selectivity, &attack, &release, &mix, &link }) k->setAlpha(res ? 1.0f : 0.45f);
    const bool stereoBus = proc.getMainBusNumInputChannels() > 1;
    stereo.setEnabled(stereoBus);
    link.setEnabled(stereoBus);

    // live readouts: ease toward the target so the meters glide
    const float cut = res ? display.maxCutDb() : 0.0f;
    cutShown += (cut - cutShown) * (cut > cutShown ? 0.5f : 0.15f);
    const float live = (band.on && hasGain) ? band.gainDb + (band.dynamic ? proc.bandDynamicGainDb(selectedBand) : 0.0f) : 0.0f;
    liveGainShown += (live - liveGainShown) * 0.35f;
    repaint(cutChip);
    repaint(liveCell);
}

void QuellAudioProcessorEditor::paintCard(Graphics& g, Rectangle<int> r, Colour tint) const {
    const auto rf = r.toFloat();
    Path shape;
    shape.addRoundedRectangle(rf, 18.0f);
    DropShadow(Colour(0x12161a23), 22, { 0, 8 }).drawForPath(g, shape);
    g.setColour(Palette::panel);
    g.fillPath(shape);
    if (!tint.isTransparent()) {
        g.saveState();
        g.reduceClipRegion(shape);
        g.setGradientFill(ColourGradient(tint.withAlpha(0.08f), 0.0f, rf.getY(), tint.withAlpha(0.0f), 0.0f, rf.getY() + 120.0f, false));
        g.fillRect(rf.withHeight(120.0f));
        g.restoreState();
    }
    g.setColour(Palette::border);
    g.drawRoundedRectangle(rf.reduced(0.5f), 18.0f, 1.0f);
}

void QuellAudioProcessorEditor::paint(Graphics& g) {
    g.fillAll(Palette::face);

    // ---- header: logo, name, latency chip, quality caption
    {
        const auto logo = Rectangle<float>((float) kPad, (float) kPad + 7, 38, 38);
        ColourGradient logoFill(Palette::blue, logo.getX(), logo.getY(), Palette::band(5), logo.getRight(), logo.getBottom(), false);
        logoFill.addColour(0.5, Palette::band(6));
        g.setGradientFill(logoFill);
        g.fillRoundedRectangle(logo, 11.0f);
        Path wave;
        wave.startNewSubPath(logo.getX() + 7, logo.getY() + 24);
        wave.cubicTo(logo.getX() + 11, logo.getY() + 24, logo.getX() + 12.5f, logo.getY() + 13, logo.getX() + 17, logo.getY() + 14.5f);
        wave.cubicTo(logo.getX() + 21.5f, logo.getY() + 16, logo.getX() + 22, logo.getY() + 28, logo.getX() + 31, logo.getY() + 12);
        g.setColour(Colours::white);
        g.strokePath(wave, PathStrokeType(3.0f, PathStrokeType::curved, PathStrokeType::rounded));

        g.setColour(Palette::ink);
        g.setFont(QuellLookAndFeel::font(21.0f, true));
        g.drawText("Quell EQ", (int) logo.getRight() + 12, kPad + 6, 200, 24, Justification::centredLeft);
        g.setColour(Palette::dim);
        g.setFont(QuellLookAndFeel::font(12.0f));
        g.drawText("Resonance suppressor + dynamic EQ", (int) logo.getRight() + 12, kPad + 30, 260, 16, Justification::centredLeft);

        g.setColour(Palette::panel);
        g.fillRoundedRectangle(latencyChip.toFloat(), 10.0f);
        g.setColour(Palette::border);
        g.drawRoundedRectangle(latencyChip.toFloat().reduced(0.5f), 10.0f, 1.0f);
        g.setColour(Palette::band(1));
        g.fillEllipse((float) latencyChip.getX() + 14, (float) latencyChip.getCentreY() - 3.5f, 7, 7);

        g.setColour(Palette::dim);
        g.setFont(QuellLookAndFeel::caption());
        g.drawText("QUALITY", qualityCaption, Justification::centredRight);
    }

    // ---- cards
    paintCard(g, displayCard, Colours::transparentBlack);
    paintCard(g, resPanel, Palette::coral);
    paintCard(g, bandPanel, Palette::band(selectedBand));

    auto title = [&](int x, int y, const String& t) {
        g.setColour(Palette::ink);
        g.setFont(QuellLookAndFeel::font(17.0f, true));
        g.drawText(t, x, y, 140, 26, Justification::centredLeft);
    };

    // ---- resonance header: gradient badge, title, max-cut meter
    {
        const auto badge = Rectangle<float>((float) resPanel.getX() + 20, (float) resPanel.getY() + 18, 26, 26);
        g.setGradientFill(ColourGradient(Palette::coral, badge.getX(), badge.getY(), Palette::amber, badge.getRight(), badge.getBottom(), false));
        g.fillRoundedRectangle(badge, 8.0f);
        Path w;
        w.startNewSubPath(badge.getX() + 7, badge.getY() + 16);
        w.cubicTo(badge.getX() + 9, badge.getY() + 16, badge.getX() + 10, badge.getY() + 9, badge.getX() + 12, badge.getY() + 11);
        w.cubicTo(badge.getX() + 14, badge.getY() + 13, badge.getX() + 15, badge.getY() + 18, badge.getX() + 19, badge.getY() + 10);
        g.setColour(Colours::white);
        g.strokePath(w, PathStrokeType(1.8f, PathStrokeType::curved, PathStrokeType::rounded));
        title((int) badge.getRight() + 10, (int) badge.getY(), "Resonance");

        const auto chip = cutChip.toFloat();
        g.setColour(Colour(0xfffff0f4));
        g.fillRoundedRectangle(chip, chip.getHeight() * 0.5f);
        g.setFont(QuellLookAndFeel::font(12.0f));
        g.setColour(Palette::dim);
        g.drawText("Max cut", chip.withWidth(64).withTrimmedLeft(12), Justification::centredLeft);
        const auto bar = Rectangle<float>(chip.getX() + 70, chip.getCentreY() - 3, 80, 6);
        g.setColour(Colour(0xfff6d9e2));
        g.fillRoundedRectangle(bar, 3.0f);
        const float frac = jlimit(0.0f, 1.0f, std::abs(cutShown) / 20.0f);
        if (frac > 0.005f) {
            g.setGradientFill(ColourGradient(Palette::coral, bar.getX(), 0, Palette::amber, bar.getRight(), 0, false));
            g.fillRoundedRectangle(bar.withWidth(jmax(6.0f, bar.getWidth() * frac)), 3.0f);
        }
        g.setColour(Colour(0xffc42a5c));
        g.setFont(QuellLookAndFeel::font(12.0f, true));
        g.drawText(dbText(-std::abs(cutShown)), chip.withTrimmedLeft(158).withTrimmedRight(10), Justification::centredLeft);
    }

    // ---- band header: numbered badge and title
    {
        const auto col = Palette::band(selectedBand);
        const auto badge = Rectangle<float>((float) bandPanel.getX() + 20, (float) bandPanel.getY() + 18, 26, 26);
        g.setColour(col);
        g.fillRoundedRectangle(badge, 8.0f);
        g.setColour(Colours::white);
        g.setFont(QuellLookAndFeel::font(13.0f, true));
        g.drawText(String(selectedBand + 1), badge, Justification::centred);
        title((int) badge.getRight() + 10, (int) badge.getY(), "EQ Band");
    }

    // ---- dividers
    g.setColour(Palette::divider);
    g.fillRect(resDivider);
    g.fillRect(bandDivider);

    // ---- dynamics header
    {
        const auto band = proc.readBand(selectedBand);
        const bool dynOn = band.dynamic && quell::bandHasGain(band.type);
        g.setColour(dynOn ? Palette::band(selectedBand) : Colour(0xffc9cfda));
        g.fillEllipse((float) dynHeader.getX(), (float) dynHeader.getCentreY() - 4, 8, 8);
        g.setColour(Palette::dim);
        g.setFont(QuellLookAndFeel::caption());
        g.drawText("DYNAMICS", dynHeader.withTrimmedLeft(16), Justification::centredLeft);
        g.setFont(QuellLookAndFeel::font(11.0f));
        g.setColour(Colour(0xff6b7385));
        g.drawText(String(CharPointer_UTF8("Drag up/down  \xc2\xb7  double-click resets")), dynHeader, Justification::centredRight);
    }

    // ---- live gain cell: caption, meter well, value pill
    {
        const auto band = proc.readBand(selectedBand);
        const bool active = band.on && quell::bandHasGain(band.type);
        const auto col = Palette::band(selectedBand);
        const float a = active ? 1.0f : 0.35f;
        auto r = liveCell;
        g.setColour(Palette::dim.withMultipliedAlpha(a));
        g.setFont(QuellLookAndFeel::caption());
        g.drawText("LIVE GAIN", r.removeFromTop(kCaptionH), Justification::centred);
        r.removeFromTop(4);
        auto pill = r.removeFromBottom(20).withSizeKeepingCentre(72, 20).toFloat();
        r.removeFromBottom(5);
        const auto well = r.toFloat().withSizeKeepingCentre(54, 54);
        g.setColour(Palette::raised);
        g.fillRoundedRectangle(well, 12.0f);
        g.setColour(Palette::track);
        g.drawRoundedRectangle(well.reduced(0.5f), 12.0f, 1.0f);
        const auto meter = well.withSizeKeepingCentre(8, 40);
        g.setColour(Palette::track);
        g.fillRoundedRectangle(meter, 4.0f);
        g.setColour(Colour(0xffc3cad7));
        g.fillRect(meter.withHeight(1.0f).withY(meter.getCentreY()));
        const float h = jlimit(0.0f, 1.0f, std::abs(liveGainShown) / 18.0f) * meter.getHeight() * 0.5f;
        if (active && h > 0.5f) {
            g.setColour(col);
            g.fillRoundedRectangle(liveGainShown >= 0 ? meter.withTop(meter.getCentreY() - h).withHeight(h)
                                                      : meter.withTop(meter.getCentreY()).withHeight(h), 3.0f);
        }
        g.setColour(col.withAlpha(active ? 0.11f : 0.05f));
        g.fillRoundedRectangle(pill, 10.0f);
        g.setColour(Palette::ink.withMultipliedAlpha(a));
        g.setFont(QuellLookAndFeel::font(12.5f, true));
        g.drawText(dbText(active ? liveGainShown : 0.0f), pill, Justification::centred);
    }
}

void QuellAudioProcessorEditor::resized() {
    auto r = getLocalBounds().reduced(kPad);

    // header
    auto header = r.removeFromTop(kHeaderH);
    bypass.setBounds(header.removeFromRight(100).withSizeKeepingCentre(100, 38));
    header.removeFromRight(12);
    quality.setBounds(header.removeFromRight(150).withSizeKeepingCentre(150, 36));
    header.removeFromRight(8);
    qualityCaption = header.removeFromRight(56);
    header.removeFromRight(16);
    latencyChip = header.removeFromRight(210).withSizeKeepingCentre(210, 36);
    latency.setBounds(latencyChip.withTrimmedLeft(28).withTrimmedRight(8));

    r.removeFromTop(kGap);
    displayCard = r.removeFromTop(kDisplayCardH);
    display.setBounds(displayCard.reduced(10, 10));
    r.removeFromTop(kGap);

    bandPanel = r.removeFromRight(520);
    r.removeFromRight(kGap);
    resPanel = r;

    // resonance panel
    {
        auto p = resPanel.reduced(20, 18);
        auto top = p.removeFromTop(26);
        resOn.setBounds(top.removeFromRight(56).withSizeKeepingCentre(56, 30));
        cutChip = Rectangle<int>(resPanel.getX() + 20 + 26 + 10 + 104, top.getY() - 1, 226, 28);
        p.removeFromTop(16);

        auto row1 = p.removeFromTop(kKnobH);
        Knob* knobs[] = { &depth, &sharpness, &selectivity, &attack, &release, &mix, &output };
        const int n = 7, kw = row1.getWidth() / n;
        for (int i = 0; i < n; ++i) knobs[i]->setBounds(row1.getX() + i * kw, row1.getY(), kw, kKnobH);

        p.removeFromTop(14);
        resDivider = p.removeFromTop(1);
        p.removeFromTop(14);

        auto row2 = p.removeFromTop(kKnobH);
        auto controlsY = row2.withTrimmedTop(kKnobH - 56);
        mode.setBounds(controlsY.removeFromLeft(128));
        controlsY.removeFromLeft(14);
        stereo.setBounds(controlsY.removeFromLeft(128));
        row2.removeFromLeft(128 + 14 + 128 + 10);
        link.setBounds(row2.removeFromLeft(kw));
        auto btns = row2.removeFromRight(150).withTrimmedTop(kKnobH - 84);
        sidechain.setBounds(btns.removeFromTop(38));
        btns.removeFromTop(8);
        delta.setBounds(btns.removeFromTop(38));
    }

    // band panel
    {
        auto p = bandPanel.reduced(20, 18);
        auto top = p.removeFromTop(26);
        for (int b = quell::DynamicEq::kNumBands - 1; b >= 0; --b) {
            bandButtons[b].setBounds(top.removeFromRight(32).withSizeKeepingCentre(32, 30));
            if (b > 0) top.removeFromRight(5);
        }
        p.removeFromTop(14);

        auto rowA = p.removeFromTop(36);
        bandOn.setBounds(rowA.removeFromLeft(56));
        rowA.removeFromLeft(10);
        bandDyn.setBounds(rowA.removeFromRight(104));
        rowA.removeFromRight(10);
        bandSlope.setBounds(rowA.removeFromRight(124));
        rowA.removeFromRight(10);
        bandType.setBounds(rowA);
        p.removeFromTop(14);

        const int cw = p.getWidth() / 4;
        auto rowB = p.removeFromTop(kKnobH);
        Knob* top3[] = { &bandFreq, &bandGain, &bandQ };
        for (int i = 0; i < 3; ++i) top3[i]->setBounds(rowB.getX() + i * cw, rowB.getY(), cw, kKnobH);
        liveCell = Rectangle<int>(rowB.getX() + 3 * cw, rowB.getY(), cw, kKnobH);

        p.removeFromTop(12);
        bandDivider = p.removeFromTop(1);
        p.removeFromTop(10);
        dynHeader = p.removeFromTop(14);
        p.removeFromTop(8);

        auto rowC = p.removeFromTop(kKnobH);
        Knob* dyn4[] = { &bandThr, &bandRange, &bandAtt, &bandRel };
        for (int i = 0; i < 4; ++i) dyn4[i]->setBounds(rowC.getX() + i * cw, rowC.getY(), cw, kKnobH);
    }
}
