#include "PluginEditor.h"
#include "ChainedUpWindow.h"

using namespace juce;

namespace {
String dbText(float v) {
    if (std::abs(v) < 0.05f) return "0.0 dB";
    return (v > 0 ? "+" : "-") + String(std::abs(v), 1) + " dB";
}
} // namespace

// ---------------------------------------------------------------------------------- panel

UmbraPanel::UmbraPanel(UmbraAudioProcessor& p) : proc(p), display(p), presetBar(p.presetManager(), &p.undo), leds(p.outLevel) {
    auto& s = proc.apvts;
    addAndMakeVisible(presetBar);

    addAndMakeVisible(display);
    display.setComponentID("display");
    display.onBandSelected = [this](int b) { selectBand(b); };

    // resonance module
    resOn.attach(s, ParamIDs::resOn);
    resOn.setTooltip("Turn the resonance suppressor on");
    mode.attach(s, ParamIDs::mode);
    mode.box.setTooltip("Soft follows the peaks gently; Hard cuts them closer to flat");
    stereo.attach(s, ParamIDs::stereo);
    stereo.box.setTooltip("Stereo mode");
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

    // header
    quality.attach(s, ParamIDs::quality);
    quality.box.setTooltip("FFT size. Changes the plug-in latency, so it is not automatable.");
    sidechain.attach(s, ParamIDs::sidechain);
    sidechain.setTooltip("Detect resonances on the sidechain input, cut them on the main input.");

    // footer
    bypass.attach(s, ParamIDs::bypass);
    bypass.setTooltip("Bypass, keeping the latency so timing doesn't jump");
    delta.attach(s, ParamIDs::delta);
    delta.setTooltip("Listen to only what the resonance section removes.");
    mix.attach(s, ParamIDs::mix);
    mix.slider.setTooltip("Parallel blend with the latency-aligned dry signal.");
    output.attach(s, ParamIDs::output);
    output.slider.setTooltip("Output gain");

    for (Component* c : std::initializer_list<Component*> { &resOn, &mode, &stereo, &depth, &sharpness, &selectivity, &link, &attack,
                                                            &release, &quality, &sidechain, &bypass, &delta, &mix, &output, &leds })
        addAndMakeVisible(c);

    // band module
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

    addAndMakeVisible(finishPicker);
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
    if (const auto t = String(1000.0 * lat / fs, 1) + " ms"; t != latencyText) {
        latencyText = t;
        repaint(latencyArea);
    }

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
    if (std::abs(cutShown - cutDrawn) > 0.01f) { cutDrawn = cutShown; repaint(cutMeter); }
    if (std::abs(liveGainShown - liveDrawn) > 0.01f) { liveDrawn = liveGainShown; repaint(liveCell); }
}

// Studio V5 layout (docs/mockups/studio-v5, UMBRA): every rectangle below is the mock-up's.
namespace {
constexpr int kDeckY = 466;
}

void UmbraPanel::paint(Graphics& g) {
    chrome.paint(g, getLocalBounds(), [this](Graphics& g) {
        Cua::studio::paintChassis(g, getLocalBounds(), kDeckY);
        Cua::studio::paintBrand(g, "UMBRA");
        Cua::paintDisplayWell(g, aperture.toFloat());
        Cua::studio::paintModuleTitle(g, "Resonance", 16.0f, 479.0f);
        Cua::studio::paintMacroBay(g, Rectangle<float>(16.0f, 515.0f, 154.0f, 181.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(476.0f, 483.0f, 2.0f, 197.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(808.0f, 567.0f, 2.0f, 64.0f));
        Cua::studio::paintFooterBrand(g, getLocalBounds());
    });

    Cua::studio::paintTelemetry(g, latencyText, latencyArea.toFloat(), Justification::centredRight);
    Cua::studio::paintBarMeter(g, cutMeter.toFloat(), "MAX CUT", std::abs(cutShown) / 20.0f, dbText(-std::abs(cutShown)));

    // live gain column: caption, rail, value
    {
        const auto band = proc.readBand(selectedBand);
        const bool active = band.on && umbra::bandHasGain(band.type);
        const float a = active ? 1.0f : 0.36f;
        auto r = liveCell.toFloat();
        g.setColour(Palette::faint.withMultipliedAlpha(a));
        g.setFont(Cua::css(9.5f, 500, 0.08f));
        g.drawText("LIVE", r.removeFromTop(10.0f), Justification::centred, false);
        const auto rail = Rectangle<float>(r.getCentreX() - 4.0f, r.getY() + 4.5f, 8.0f, 48.0f);
        g.setOpacity(a);
        Cua::studio::paintGainRail(g, rail, active ? liveGainShown / 18.0f : 0.0f, Palette::band(selectedBand));
        g.setColour(Palette::ink.withMultipliedAlpha(a));
        g.setFont(Cua::css(10.5f, 500));
        g.drawText(dbText(active ? liveGainShown : 0.0f), Rectangle<float>(r.getX() - 8.0f, rail.getBottom() + 4.0f, r.getWidth() + 16.0f, 14.0f),
                   Justification::centred, false);
    }
}

void UmbraPanel::resized() {
    // header
    presetBar.setBounds(290, 10, presetBar.preferredWidth(), 28);
    latencyArea = { 778, 10, 50, 28 };
    quality.setBounds(837, 10, 97, 28);
    sidechain.setBounds(941, 10, 86, 28);
    finishPicker.setBounds(cua::FinishPicker::headerBounds(getWidth()));

    // visual stage
    aperture = { 16, 60, 1128, 394 };
    display.setBounds(aperture.reduced(1));

    // resonance module
    resOn.setBounds(96, 479, 36, 24);
    cutMeter = { 290, 479, 170, 24 };
    depth.setBounds(51, 528, 84, 123);
    mode.setBounds(33, 659, 63, 24);
    stereo.setBounds(100, 659, 54, 24);
    sharpness.setBounds(186, 522, 86, 78);
    selectivity.setBounds(280, 522, 86, 78);
    link.setBounds(374, 522, 86, 78);
    attack.setBounds(210, 611, 109, 78);
    release.setBounds(327, 611, 109, 78);

    // band module
    for (int b = 0; b < umbra::DynamicEq::kNumBands; ++b) bandButtons[b].setBounds(494 + 28 * b, 479, 24, 24);
    bandOn.setBounds(722, 479, 39, 24);
    bandType.setBounds(769, 479, 88, 24);
    bandSlope.setBounds(865, 479, 92, 24);
    bandAutoRel.setBounds(981, 479, 78, 24);
    bandDyn.setBounds(1067, 479, 77, 24);
    bandFreq.setBounds(494, 559, 75, 82);
    bandGain.setBounds(577, 559, 75, 82);
    bandQ.setBounds(661, 559, 75, 82);
    liveCell = { 744, 560, 56, 82 };
    bandThr.setBounds(818, 560, 75, 80);
    bandRange.setBounds(902, 560, 75, 80);
    bandAtt.setBounds(985, 560, 75, 80);
    bandRel.setBounds(1069, 560, 75, 80);

    cua::ui::layoutFooter(*this, { &bypass, &delta }, { &mix, &output }, &leds);
}

// ---------------------------------------------------------------------------------- editor (scaling shell)

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960; // the height follows the design proportions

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
    w = jmax(kMinW, w);
    return { w, cua::heightFor(w, UmbraPanel::kWidth, UmbraPanel::kHeight) };
}
} // namespace

UmbraAudioProcessorEditor::UmbraAudioProcessorEditor(UmbraAudioProcessor& p) : AudioProcessorEditor(&p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    // reopen at the size the user left it (saved with the plug-in state), else size for the screen.
    // Read it before setResizeLimits: that call resizes the empty editor, which would overwrite it.
    auto size = defaultEditorSize();
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) size = { savedW, cua::heightFor(savedW, UmbraPanel::kWidth, UmbraPanel::kHeight) };
    cua::lockAspect(*this, UmbraPanel::kWidth, UmbraPanel::kHeight, kMinW); // any size, always the design proportions
    setSize(size.getWidth(), size.getHeight());
    constructed = true;
}

void UmbraAudioProcessorEditor::resized() {
    // uniform scale from the tighter axis; the panel's layout absorbs the other axis
    const float scale = jmin((float) getWidth() / (float) UmbraPanel::kWidth, (float) getHeight() / (float) UmbraPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
