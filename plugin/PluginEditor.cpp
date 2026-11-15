#include "PluginEditor.h"

using namespace juce;

namespace {
constexpr int kWidth = 1060, kHeight = 690, kHeader = 50, kDisplayH = 340;

void styleSmallLabel(Label& l, const String& text) {
    l.setText(text, dontSendNotification);
    l.setFont(QuellLookAndFeel::font(10.5f, true));
    l.setColour(Label::textColourId, Palette::dim);
    l.setJustificationType(Justification::centred);
    l.setInterceptsMouseClicks(false, false);
}
} // namespace

// ---------------------------------------------------------------------------------- widgets

Knob::Knob(const String& name) {
    slider.setSliderStyle(Slider::RotaryHorizontalVerticalDrag);
    slider.setTextBoxStyle(Slider::TextBoxBelow, false, 76, 16);
    slider.setRotaryParameters(MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
    slider.setVelocityBasedMode(false);
    slider.setMouseDragSensitivity(220);
    styleSmallLabel(label, name);
    addAndMakeVisible(slider);
    addAndMakeVisible(label);
}

void Knob::attach(APVTS& state, const String& id) {
    attachment.reset();
    attachment = std::make_unique<APVTS::SliderAttachment>(state, id, slider);
    if (auto* p = state.getParameter(id))
        slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
}

void Knob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(14));
    slider.setBounds(r);
}

Toggle::Toggle(const String& text) : TextButton(text) { setClickingTogglesState(true); }

void Toggle::attach(APVTS& state, const String& id) {
    attachment.reset();
    attachment = std::make_unique<APVTS::ButtonAttachment>(state, id, *this);
}

Choice::Choice(const String& name, const StringArray& items) {
    box.addItemList(items, 1);
    styleSmallLabel(label, name);
    addAndMakeVisible(box);
    addAndMakeVisible(label);
}

void Choice::attach(APVTS& state, const String& id) {
    attachment.reset();
    attachment = std::make_unique<APVTS::ComboBoxAttachment>(state, id, box);
}

void Choice::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(14));
    box.setBounds(r.removeFromTop(24));
}

// ---------------------------------------------------------------------------------- editor

QuellAudioProcessorEditor::QuellAudioProcessorEditor(QuellAudioProcessor& p)
    : AudioProcessorEditor(&p), proc(p), display(p) {
    auto& s = proc.apvts;

    addAndMakeVisible(display);
    display.onBandSelected = [this](int b) { selectBand(b); };

    bypass.attach(s, ParamIDs::bypass);
    bypass.setColour(TextButton::buttonOnColourId, Palette::orange);
    quality.attach(s, ParamIDs::quality);
    quality.box.setTooltip("FFT size. Changes the plug-in latency, so it is not automatable.");
    latency.setFont(QuellLookAndFeel::font(11.5f));
    latency.setColour(Label::textColourId, Palette::dim);
    latency.setJustificationType(Justification::centredRight);
    for (Component* c : std::initializer_list<Component*> { &bypass, &quality, &latency }) addAndMakeVisible(c);

    resOn.attach(s, ParamIDs::resOn);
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
    delta.attach(s, ParamIDs::delta);
    delta.setColour(TextButton::buttonOnColourId, Palette::orange);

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
        btn.setColour(TextButton::buttonOnColourId, Palette::band(b));
        btn.setColour(TextButton::textColourOnId, Palette::panel);
        btn.onClick = [this, b] { selectBand(b); };
        addAndMakeVisible(btn);
    }
    bandDyn.setTooltip("Make this band's gain follow the level in its own frequency range.");
    bandThr.slider.setTooltip("Level in the band's range where the dynamics start.");
    bandRange.slider.setTooltip("How far the dynamics may move the gain. Negative cuts, positive boosts.");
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
    startTimerHz(15);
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
    for (auto* k : { &bandFreq, &bandGain, &bandQ, &bandThr, &bandRange, &bandAtt, &bandRel })
        k->slider.setColour(Slider::rotarySliderFillColourId, col);
    display.setSelectedBand(b);
    timerCallback();
    repaint();
}

void QuellAudioProcessorEditor::timerCallback() {
    const double fs = proc.currentSampleRate();
    const int lat = proc.getLatencySamples();
    latency.setText("latency " + String(lat) + " smp  ·  " + String(1000.0 * lat / fs, 1) + " ms", dontSendNotification);

    for (int b = 0; b < quell::DynamicEq::kNumBands; ++b) {
        const bool on = proc.readBand(b).on;
        bandButtons[b].setToggleState(b == selectedBand, dontSendNotification);
        bandButtons[b].setColour(TextButton::textColourOffId, on ? Palette::band(b) : Palette::dim.withAlpha(0.6f));
    }
    const auto band = proc.readBand(selectedBand);
    const bool hasGain = quell::bandHasGain(band.type);
    const bool isCut = band.type == quell::BandType::LowCut || band.type == quell::BandType::HighCut;
    bandGain.setEnabled(hasGain);
    bandSlope.setEnabled(isCut);
    bandDyn.setEnabled(hasGain);
    const bool dynOn = hasGain && band.dynamic;
    for (auto* k : { &bandThr, &bandRange, &bandAtt, &bandRel }) k->setEnabled(dynOn);

    const bool res = proc.apvts.getRawParameterValue(ParamIDs::resOn)->load() > 0.5f;
    for (auto* k : { &depth, &sharpness, &selectivity, &attack, &release, &mix, &link }) k->setAlpha(res ? 1.0f : 0.45f);
    const bool stereoBus = proc.getMainBusNumInputChannels() > 1;
    stereo.setEnabled(stereoBus);
    link.setEnabled(stereoBus);
}

void QuellAudioProcessorEditor::paint(Graphics& g) {
    g.fillAll(Palette::face);

    g.setColour(Palette::ink);
    g.setFont(QuellLookAndFeel::font(18.0f, true));
    g.drawText("QUELL EQ", 18, 0, 140, kHeader, Justification::centredLeft);
    g.setColour(Palette::dim);
    g.setFont(QuellLookAndFeel::font(12.0f));
    g.drawText("resonance suppressor + dynamic EQ", 124, 0, 260, kHeader, Justification::centredLeft);

    auto drawPanel = [&](Rectangle<int> r, const String& title, Colour accent) {
        g.setColour(Palette::panel);
        g.fillRoundedRectangle(r.toFloat(), 8.0f);
        g.setColour(Palette::line);
        g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 8.0f, 1.0f);
        g.setColour(accent);
        g.fillRoundedRectangle((float) r.getX() + 14, (float) r.getY() + 14, 3, 12, 1.5f);
        g.setColour(Palette::ink);
        g.setFont(QuellLookAndFeel::font(12.0f, true));
        g.drawText(title, r.getX() + 24, r.getY() + 8, 200, 24, Justification::centredLeft);
    };
    drawPanel(resPanel, "RESONANCE", Palette::orange);
    drawPanel(bandPanel, "EQ BAND", Palette::band(selectedBand));
}

void QuellAudioProcessorEditor::resized() {
    auto r = getLocalBounds();
    auto header = r.removeFromTop(kHeader).reduced(14, 10);
    bypass.setBounds(header.removeFromRight(74));
    header.removeFromRight(10);
    quality.label.setVisible(false);
    quality.setBounds(header.removeFromRight(124).withTrimmedTop(-14));
    header.removeFromRight(12);
    latency.setBounds(header.removeFromRight(220));

    display.setBounds(r.removeFromTop(kDisplayH).reduced(6, 0));
    r.removeFromTop(8);
    auto panels = r.reduced(12, 0).withTrimmedBottom(12);
    resPanel = panels.removeFromLeft(604);
    panels.removeFromLeft(12);
    bandPanel = panels;

    // resonance panel
    {
        auto p = resPanel.reduced(14, 0);
        auto title = p.removeFromTop(38).withTrimmedTop(8);
        resOn.setBounds(title.removeFromRight(46).withHeight(22));
        const int kw = 82, kh = 98;
        auto row1 = p.removeFromTop(kh);
        for (auto* k : { &depth, &sharpness, &selectivity, &attack, &release, &mix, &output }) k->setBounds(row1.removeFromLeft(kw));
        p.removeFromTop(10);
        auto row2 = p.removeFromTop(kh);
        auto col = row2.removeFromLeft(120).reduced(6, 0);
        mode.setBounds(col.removeFromTop(40));
        col.removeFromTop(8);
        stereo.setBounds(col.removeFromTop(40));
        row2.removeFromLeft(6);
        link.setBounds(row2.removeFromLeft(kw));
        row2.removeFromLeft(14);
        auto btns = row2.removeFromLeft(130).withSizeKeepingCentre(130, 70);
        sidechain.setBounds(btns.removeFromTop(30));
        btns.removeFromTop(10);
        delta.setBounds(btns.removeFromTop(30));
    }

    // band panel
    {
        auto p = bandPanel.reduced(14, 0);
        auto title = p.removeFromTop(38).withTrimmedTop(8);
        title.removeFromLeft(80);
        for (int b = quell::DynamicEq::kNumBands - 1; b >= 0; --b) {
            bandButtons[b].setBounds(title.removeFromRight(28).withHeight(22));
            title.removeFromRight(4);
        }
        auto rowA = p.removeFromTop(40);
        bandOn.setBounds(rowA.removeFromLeft(52).withTrimmedTop(14).withHeight(24));
        rowA.removeFromLeft(10);
        bandType.setBounds(rowA.removeFromLeft(130));
        rowA.removeFromLeft(10);
        bandSlope.setBounds(rowA.removeFromLeft(110));
        rowA.removeFromLeft(10);
        bandDyn.setBounds(rowA.withTrimmedTop(14).withHeight(24));
        p.removeFromTop(4);
        const int kw = 80, kh = 92;
        auto rowB = p.removeFromTop(kh);
        for (auto* k : { &bandFreq, &bandGain, &bandQ }) k->setBounds(rowB.removeFromLeft(kw));
        p.removeFromTop(6);
        auto rowC = p.removeFromTop(kh);
        for (auto* k : { &bandThr, &bandRange, &bandAtt, &bandRel }) k->setBounds(rowC.removeFromLeft(kw));
    }
}
