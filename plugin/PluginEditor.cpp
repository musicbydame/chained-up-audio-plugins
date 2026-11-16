#include "PluginEditor.h"
#include "DameLogo.h"

using namespace juce;

namespace {
constexpr int kSideW = 264, kPad = 16, kBarH = 30, kBandCardH = 196, kKnobH = 112, kCaptionH = 18;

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
    if (auto* p = state.getParameter(id))
        slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
}

void Field::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(34));
    r.removeFromLeft(8);
    slider.setBounds(r);
}

// ---------------------------------------------------------------------------------- panel

UmbraPanel::UmbraPanel(UmbraAudioProcessor& p) : proc(p), display(p), presetBar(p.presetManager()) {
    auto& s = proc.apvts;
    addAndMakeVisible(presetBar);

    addAndMakeVisible(display);
    display.setComponentID("display");
    display.onBandSelected = [this](int b) { selectBand(b); };

    // sidebar
    resOn.attach(s, ParamIDs::resOn);
    resOn.setTooltip("Turn the resonance suppressor on");
    mode.attach(s, ParamIDs::mode);
    mode.box.setTooltip("Soft follows the peaks gently; Hard cuts them closer to flat");
    stereo.attach(s, ParamIDs::stereo);
    depth.attach(s, ParamIDs::depth);
    sharpness.attach(s, ParamIDs::sharpness);
    selectivity.attach(s, ParamIDs::selectivity);
    link.attach(s, ParamIDs::link);
    attack.attach(s, ParamIDs::attack);
    release.attach(s, ParamIDs::release);
    depth.slider.setTooltip("Maximum cut. No frequency is ever reduced by more than this.");
    sharpness.slider.setTooltip("How narrow a peak must be to count as a resonance (and how narrow the cuts are).");
    selectivity.slider.setTooltip("How far above its surroundings a peak must stand before it is cut.");
    attack.slider.setTooltip("How fast a cut engages.");
    release.slider.setTooltip("How fast a cut lets go.");
    link.slider.setTooltip("Stereo link: 100% gives both channels identical cuts.");

    // top bar
    latency.setFont(UmbraLookAndFeel::font(12.5f));
    latency.setColour(Label::textColourId, Palette::ink);
    latency.setJustificationType(Justification::centredLeft);
    latency.setInterceptsMouseClicks(false, false);
    quality.attach(s, ParamIDs::quality);
    quality.label.setVisible(false);
    quality.box.setTooltip("FFT size. Changes the plug-in latency, so it is not automatable.");
    sidechain.attach(s, ParamIDs::sidechain);
    sidechain.setTooltip("Detect resonances on the sidechain input, cut them on the main input.");

    // bottom bar
    bypass.attach(s, ParamIDs::bypass);
    bypass.setTooltip("Bypass, keeping the latency so timing doesn't jump");
    delta.attach(s, ParamIDs::delta);
    delta.setTooltip("Listen to only what the resonance section removes.");
    mix.attach(s, ParamIDs::mix);
    mix.slider.setTooltip("Parallel blend with the latency-aligned dry signal.");
    output.attach(s, ParamIDs::output);
    output.slider.setTooltip("Output gain");

    for (Component* c : std::initializer_list<Component*> { &resOn, &mode, &stereo, &depth, &sharpness, &selectivity, &link, &attack,
                                                            &release, &latency, &quality, &sidechain, &bypass, &delta, &mix, &output })
        addAndMakeVisible(c);

    // band strip
    for (int b = 0; b < umbra::DynamicEq::kNumBands; ++b) {
        auto& btn = bandButtons[b];
        btn.setButtonText(String(b + 1));
        btn.getProperties().set("tab", true);
        btn.getProperties().set("bandOn", false);
        btn.setColour(TextButton::buttonOnColourId, Palette::band(b));
        btn.setTooltip("Band " + String(b + 1));
        btn.onClick = [this, b] { selectBand(b); };
        addAndMakeVisible(btn);
    }
    bandOn.setTooltip("Turn this band on");
    bandDyn.setTooltip("Make this band's gain follow the level in its own frequency range.");
    bandAutoRel.setTooltip("Release adapts to the material: short hits let go fast, sustained notes let go slowly.");
    bandThr.slider.setTooltip("Level in the band's range where the dynamics start.");
    bandRange.slider.setTooltip("How far the dynamics may move the gain. Negative cuts, positive boosts.");
    bandType.label.setVisible(false);
    bandSlope.label.setVisible(false);
    bandType.box.setTooltip("Filter type");
    bandSlope.box.setTooltip("Cut slope");
    for (Component* c : std::initializer_list<Component*> { &bandOn, &bandDyn, &bandAutoRel, &bandType, &bandSlope, &bandFreq, &bandGain,
                                                            &bandQ, &bandThr, &bandRange, &bandAtt, &bandRel })
        addAndMakeVisible(c);

    // start on the first enabled band, if any
    int first = 0;
    for (int b = 0; b < umbra::DynamicEq::kNumBands; ++b)
        if (proc.readBand(b).on) { first = b; break; }
    selectBand(first);

    setLookAndFeel(&lnf); // after the children exist, so they all pick it up
    setSize(kWidth, kHeight);
    tick();
    startTimerHz(30);
}

void UmbraPanel::timerCallback() {
    if (Time::getMillisecondCounterHiRes() - lastTickMs > 100.0) tick();
}

UmbraPanel::~UmbraPanel() { stopTimer(); setLookAndFeel(nullptr); }

void UmbraPanel::selectBand(int b) {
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
    bandAutoRel.attach(s, ParamIDs::band(b, "autorel"));
    const auto col = Palette::band(b);
    bandOn.setColour(TextButton::buttonOnColourId, col);
    bandDyn.setColour(TextButton::buttonOnColourId, col);
    bandAutoRel.setColour(TextButton::buttonOnColourId, col);
    for (auto* k : { &bandFreq, &bandGain, &bandQ, &bandThr, &bandRange, &bandAtt, &bandRel }) k->setAccent(col);
    display.setSelectedBand(b);
    liveGainShown = proc.readBand(b).gainDb;
    tick();
    repaint();
}

void UmbraPanel::tick() {
    const double fs = proc.currentSampleRate();
    const int lat = proc.getLatencySamples();
    latency.setText("latency " + String(lat) + String(CharPointer_UTF8(" smp  \xc2\xb7  ")) + String(1000.0 * lat / fs, 1) + " ms",
                    dontSendNotification);

    for (int b = 0; b < umbra::DynamicEq::kNumBands; ++b) {
        auto& btn = bandButtons[b];
        const bool on = proc.readBand(b).on;
        btn.setToggleState(b == selectedBand, dontSendNotification);
        if ((bool) btn.getProperties()["bandOn"] != on) {
            btn.getProperties().set("bandOn", on);
            btn.repaint();
        }
    }
    const auto band = proc.readBand(selectedBand);
    const bool hasGain = umbra::bandHasGain(band.type);
    const bool isCut = band.type == umbra::BandType::LowCut || band.type == umbra::BandType::HighCut;
    bandGain.setEnabled(hasGain);
    bandSlope.setEnabled(isCut);
    bandDyn.setEnabled(hasGain);
    const bool dynOn = hasGain && band.dynamic;
    for (auto* k : { &bandThr, &bandRange, &bandAtt }) k->setEnabled(dynOn);
    bandAutoRel.setEnabled(dynOn);
    bandRel.setEnabled(dynOn && !band.autoRelease);
    for (auto* k : { &bandFreq, &bandGain, &bandQ }) k->setAlpha(band.on ? 1.0f : 0.5f);

    const bool res = proc.apvts.getRawParameterValue(ParamIDs::resOn)->load() > 0.5f;
    for (Component* k : std::initializer_list<Component*> { &depth, &sharpness, &selectivity, &attack, &release, &link, &mode, &stereo })
        k->setAlpha(res ? 1.0f : 0.45f);
    const bool stereoBus = proc.getMainBusNumInputChannels() > 1;
    stereo.setEnabled(stereoBus);
    link.setEnabled(stereoBus);

    // live readouts: ease toward the target by elapsed time, so the meters glide at any frame rate
    const double now = Time::getMillisecondCounterHiRes();
    const float dt = lastTickMs > 0.0 ? (float) jlimit(0.0, 0.1, (now - lastTickMs) / 1000.0) : 1.0f;
    lastTickMs = now;
    auto ease = [dt](float tau) { return 1.0f - std::exp(-dt / tau); };
    const float cut = res ? display.maxCutDb() : 0.0f;
    cutShown += (cut - cutShown) * ease(cut < cutShown ? 0.04f : 0.25f);
    const float live = (band.on && hasGain) ? band.gainDb + (band.dynamic ? display.shownDynamicGainDb(selectedBand) : 0.0f) : 0.0f;
    liveGainShown += (live - liveGainShown) * ease(0.05f);
    // only repaint the readouts when what they show has actually moved
    if (std::abs(cutShown - cutDrawn) > 0.01f) { cutDrawn = cutShown; repaint(cutChip); }
    if (std::abs(liveGainShown - liveDrawn) > 0.01f) { liveDrawn = liveGainShown; repaint(liveCell); }
}

void UmbraPanel::paint(Graphics& g) {
    g.fillAll(Palette::face);

    // ---- sidebar
    g.setColour(Cua::side);
    g.fillRect(0, 0, kSideW, getHeight());
    g.setColour(Cua::line);
    g.drawVerticalLine(kSideW, 0.0f, (float) getHeight());

    static const Path dameLogo = Drawable::parseSVGPath(umbra_brand::kDameLogoPath);
    const float lh = 38.0f, lw = lh * umbra_brand::kDameLogoWidth / umbra_brand::kDameLogoHeight;
    const auto logo = Rectangle<float>(22, 22, lw, lh);
    g.setColour(Palette::ink);
    g.fillPath(dameLogo, dameLogo.getTransformToScaleToFit(logo, true));
    g.setFont(UmbraLookAndFeel::font(23.0f, true).withExtraKerningFactor(0.06f));
    g.drawText("UMBRA", Rectangle<float>(logo.getRight() + 12, 20, 170, 26), Justification::centredLeft);
    g.setFont(UmbraLookAndFeel::font(12.0f));
    g.setColour(Palette::dim);
    g.drawText("resonance suppressor + EQ", Rectangle<float>(logo.getRight() + 12, 44, 180, 16), Justification::centredLeft);

    g.setColour(Palette::ink);
    g.setFont(UmbraLookAndFeel::font(15.0f, true));
    g.drawText("resonance", Rectangle<int>(22, 92, 140, 28), Justification::centredLeft);

    // max cut meter
    {
        const auto chip = cutChip.toFloat();
        g.setColour(Cua::well);
        g.fillRoundedRectangle(chip, chip.getHeight() * 0.5f);
        g.setFont(UmbraLookAndFeel::font(12.0f));
        g.setColour(Palette::dim);
        g.drawText("max cut", chip.withWidth(70).withTrimmedLeft(12), Justification::centredLeft);
        const auto bar = Rectangle<float>(chip.getX() + 68, chip.getCentreY() - 3, chip.getWidth() - 68 - 70, 6);
        g.setColour(Cua::track);
        g.fillRoundedRectangle(bar, 3.0f);
        const float frac = jlimit(0.0f, 1.0f, std::abs(cutShown) / 20.0f);
        if (frac > 0.005f) {
            g.setGradientFill(ColourGradient(Cua::purpleHi, bar.getX(), 0, Cua::shade, bar.getRight(), 0, false));
            g.fillRoundedRectangle(bar.withWidth(jmax(6.0f, bar.getWidth() * frac)), 3.0f);
        }
        g.setColour(Cua::shade);
        g.setFont(UmbraLookAndFeel::font(12.0f, true));
        g.drawText(dbText(-std::abs(cutShown)), chip.withTrimmedLeft(chip.getWidth() - 66).withTrimmedRight(10), Justification::centredRight);
    }

    g.setColour(Palette::faint);
    g.setFont(UmbraLookAndFeel::font(11.0f));
    g.drawText("Chained Up Audio", Rectangle<int>(0, getHeight() - 30, kSideW, 16), Justification::centred);

    // ---- top bar: latency pill
    {
        const auto pill = latencyPill.toFloat();
        g.setColour(Cua::well);
        g.fillRoundedRectangle(pill, pill.getHeight() * 0.5f);
        g.setColour(Cua::purple);
        g.fillEllipse(Rectangle<float>(0, 0, 8, 8).withCentre({ pill.getX() + 16, pill.getCentreY() }));
        g.setColour(Palette::dim);
        g.setFont(UmbraLookAndFeel::caption());
        g.drawText("quality", qualityCaption, Justification::centredRight);
    }

    // ---- cards
    g.setColour(Cua::line);
    g.drawRoundedRectangle(displayCard.toFloat().reduced(0.5f), 12.0f, 1.0f);
    g.drawRoundedRectangle(bandCard.toFloat().reduced(0.5f), 12.0f, 1.0f);
    g.setColour(Palette::divider);
    g.fillRect(dynDivider);

    // ---- live gain cell: caption, meter well, value pill
    {
        const auto band = proc.readBand(selectedBand);
        const bool active = band.on && umbra::bandHasGain(band.type);
        const auto col = Palette::band(selectedBand);
        const float a = active ? 1.0f : 0.35f;
        auto r = liveCell;
        g.setColour(Palette::dim.withMultipliedAlpha(a));
        g.setFont(UmbraLookAndFeel::caption());
        g.drawText("live gain", r.removeFromTop(kCaptionH), Justification::centred);
        auto pill = r.removeFromBottom(22).withSizeKeepingCentre(72, 22).toFloat();
        r.removeFromBottom(6);
        const auto well = r.toFloat().withSizeKeepingCentre(52, jmin(60.0f, (float) r.getHeight() - 4.0f));
        g.setColour(Cua::well);
        g.fillRoundedRectangle(well, 12.0f);
        const auto meter = well.withSizeKeepingCentre(8, well.getHeight() - 14.0f);
        g.setColour(Cua::track.darker(0.03f));
        g.fillRoundedRectangle(meter, 4.0f);
        g.setColour(Palette::faint);
        g.fillRect(meter.withHeight(1.0f).withY(meter.getCentreY()));
        const float h = jlimit(0.0f, 1.0f, std::abs(liveGainShown) / 18.0f) * meter.getHeight() * 0.5f;
        if (active && h > 0.5f) {
            g.setColour(col);
            g.fillRoundedRectangle(liveGainShown >= 0 ? meter.withTop(meter.getCentreY() - h).withHeight(h)
                                                      : meter.withTop(meter.getCentreY()).withHeight(h), 3.0f);
        }
        g.setColour(Cua::bg.overlaidWith(col.withAlpha(active ? 0.12f : 0.05f)));
        g.fillRoundedRectangle(pill, pill.getHeight() * 0.5f);
        g.setColour(Palette::ink.withMultipliedAlpha(a));
        g.setFont(UmbraLookAndFeel::font(13.0f, true));
        g.drawText(dbText(active ? liveGainShown : 0.0f), pill, Justification::centred);
    }
}

void UmbraPanel::resized() {
    const int W = getWidth(), H = getHeight();

    // ---- sidebar
    resOn.setBounds(kSideW - 22 - 56, 92, 56, 28);
    cutChip = { 22, 128, kSideW - 44, 26 };
    mode.setBounds(22, 168, 104, 54);
    stereo.setBounds(kSideW - 22 - 104, 168, 104, 54);
    depth.setBounds(kSideW / 2 - 90, 236, 180, 196);
    {
        const int kw = 74, gap = (kSideW - 3 * kw) / 4;
        const int xs[3] = { gap, gap * 2 + kw, gap * 3 + kw * 2 };
        sharpness.setBounds(xs[0], 448, kw, kKnobH);
        selectivity.setBounds(xs[1], 448, kw, kKnobH);
        link.setBounds(xs[2], 448, kw, kKnobH);
        attack.setBounds(xs[0] + (kw + gap) / 2, 576, kw, kKnobH);
        release.setBounds(xs[1] + (kw + gap) / 2, 576, kw, kKnobH);
    }

    // ---- main column
    const int x0 = kSideW + kPad, x1 = W - kPad, mw = x1 - x0;

    latencyPill = { x0, kPad, 220, 28 };
    latency.setBounds(latencyPill.withTrimmedLeft(28).withTrimmedRight(8));
    presetBar.setBounds(latencyPill.getRight() + 12, kPad, presetBar.preferredWidth(), 28);
    sidechain.setBounds(x1 - 120, kPad, 120, 28);
    quality.setBounds(sidechain.getX() - 12 - 132, kPad, 132, 28);
    qualityCaption = { quality.getX() - 70, kPad, 62, 28 };

    const int by = H - kPad - kBarH;
    bypass.setBounds(x0, by, 86, kBarH);
    delta.setBounds(x0 + 94, by, 76, kBarH);
    output.setBounds(x1 - 130, by, 130, kBarH);
    mix.setBounds(output.getX() - 12 - 130, by, 130, kBarH);

    bandCard = { x0, by - 14 - kBandCardH, mw, kBandCardH };
    displayCard = { x0, kPad + 28 + 14, mw, bandCard.getY() - 14 - (kPad + 28 + 14) };
    display.setBounds(displayCard.reduced(10, 8));

    // ---- band strip
    {
        auto p = bandCard.reduced(16, 14);
        auto top = p.removeFromTop(30);
        for (int b = 0; b < umbra::DynamicEq::kNumBands; ++b) {
            bandButtons[b].setBounds(top.removeFromLeft(30));
            top.removeFromLeft(5);
        }
        top.removeFromLeft(12);
        bandOn.setBounds(top.removeFromLeft(52));
        bandDyn.setBounds(top.removeFromRight(100));
        top.removeFromRight(8);
        bandAutoRel.setBounds(top.removeFromRight(118));
        top.removeFromRight(10);
        bandSlope.setBounds(top.removeFromRight(118));
        top.removeFromRight(10);
        top.removeFromLeft(10);
        bandType.setBounds(top);
        p.removeFromTop(14);

        auto row = p.removeFromTop(kKnobH + 6);
        const int cw = row.getWidth() / 8;
        Knob* cells[] = { &bandFreq, &bandGain, &bandQ, nullptr, &bandThr, &bandRange, &bandAtt, &bandRel };
        for (int i = 0; i < 8; ++i) {
            const auto cell = Rectangle<int>(row.getX() + i * cw, row.getY(), cw, row.getHeight()).withSizeKeepingCentre(jmin(cw, 96), row.getHeight());
            if (cells[i]) cells[i]->setBounds(cell);
            else liveCell = cell;
        }
        dynDivider = { row.getX() + 4 * cw, row.getY() + 6, 1, row.getHeight() - 12 };
    }
}

// ---------------------------------------------------------------------------------- editor (scaling shell)

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960, kMinH = 640;

// First open: a comfortable size for the screen it is on (about 93% of its height),
// never smaller than the design size if that fits.
Rectangle<int> defaultEditorSize() {
    const double aspect = (double) UmbraPanel::kWidth / UmbraPanel::kHeight;
    auto area = Rectangle<int>(0, 0, 1600, 1000); // fallback when no display information is available
    if (auto* d = Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (d->userBounds.getWidth() > 0 && d->userBounds.getHeight() > 0) area = d->userBounds.toNearestInt();
    int h = roundToInt(area.getHeight() * 0.93), w = roundToInt(h * aspect);
    if (w > area.getWidth() * 0.94) { w = roundToInt(area.getWidth() * 0.94); h = roundToInt(w / aspect); }
    if (w < UmbraPanel::kWidth && UmbraPanel::kWidth <= area.getWidth() && UmbraPanel::kHeight <= area.getHeight())
        { w = UmbraPanel::kWidth; h = UmbraPanel::kHeight; }
    return { jmax(kMinW, w), jmax(kMinH, h) };
}
} // namespace

UmbraAudioProcessorEditor::UmbraAudioProcessorEditor(UmbraAudioProcessor& p) : AudioProcessorEditor(&p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    // reopen at the size the user left it (saved with the plug-in state), else size for the screen.
    // Read it before setResizeLimits: that call resizes the empty editor, which would overwrite it.
    auto size = defaultEditorSize();
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH >= kMinH) size = { savedW, savedH };
    setResizable(true, true);
    setResizeLimits(kMinW, kMinH, 5120, 3200); // any shape: the layout adapts, the scale stays uniform
    setSize(size.getWidth(), size.getHeight());
    constructed = true;
}

void UmbraAudioProcessorEditor::resized() {
    // uniform scale from the tighter axis; the panel's layout absorbs the other axis
    const float scale = jmin((float) getWidth() / (float) UmbraPanel::kWidth, (float) getHeight() / (float) UmbraPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
