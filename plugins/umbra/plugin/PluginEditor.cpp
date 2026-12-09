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

    // multiband module: resonances are only suppressed between the low and high cut
    loCutOn.attach(s, ParamIDs::focusLoOn);
    hiCutOn.attach(s, ParamIDs::focusHiOn);
    loCut.attach(s, ParamIDs::focusLo);
    hiCut.attach(s, ParamIDs::focusHi);
    loCutOn.setTooltip("Multiband: switch the low cut on. Resonances below it are left alone. Also drag its bar in the display.");
    hiCutOn.setTooltip("Multiband: switch the high cut on. Resonances above it are left alone. Also drag its bar in the display.");
    loCut.slider.setTooltip("Low cut frequency: no resonance suppression below it.");
    hiCut.slider.setTooltip("High cut frequency: no resonance suppression above it.");
    for (auto* t : { &loCutOn, &hiCutOn }) t->setColour(TextButton::buttonOnColourId, Palette::blue);
    for (auto* k : { &loCut, &hiCut }) k->setAccent(Palette::blue);
    for (Component* c : std::initializer_list<Component*> { &loCutOn, &hiCutOn, &loCut, &hiCut }) addAndMakeVisible(c);

    setLookAndFeel(&lnf); // after the children exist, so they all pick it up
    setSize(kWidth, kHeight);
    vblank.setFps(30.0); // meters and readouts: their easing is time-based, 30 fps looks the same
    tick();
    startTimerHz(30);
}

void UmbraPanel::timerCallback() {
    if (Time::getMillisecondCounterHiRes() - lastTickMs > 100.0) tick();
}

UmbraPanel::~UmbraPanel() { stopTimer(); setLookAndFeel(nullptr); }

void UmbraPanel::tick() {
    const double fs = proc.currentSampleRate();
    const int lat = proc.getLatencySamples();
    if (const auto t = String(1000.0 * lat / fs, 1) + " ms"; t != latencyText) {
        latencyText = t;
        repaint(latencyArea);
    }

    const bool res = proc.apvts.getRawParameterValue(ParamIDs::resOn)->load() > 0.5f;
    for (Component* k : std::initializer_list<Component*> { &depth, &sharpness, &selectivity, &attack, &release, &link, &mode, &stereo,
                                                            &loCutOn, &hiCutOn })
        k->setAlpha(res ? 1.0f : 0.45f);
    // a switched-off edge keeps its frequency but reads as inactive
    loCut.setAlpha(res && proc.apvts.getRawParameterValue(ParamIDs::focusLoOn)->load() > 0.5f ? 1.0f : 0.45f);
    hiCut.setAlpha(res && proc.apvts.getRawParameterValue(ParamIDs::focusHiOn)->load() > 0.5f ? 1.0f : 0.45f);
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
    // only repaint the readout when what it shows has actually moved
    if (std::abs(cutShown - cutDrawn) > 0.01f) { cutDrawn = cutShown; repaint(cutMeter); }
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
        Cua::studio::paintFooterBrand(g, getLocalBounds());
    });

    Cua::studio::paintTelemetry(g, latencyText, latencyArea.toFloat(), Justification::centredRight);
    Cua::studio::paintBarMeter(g, cutMeter.toFloat(), "MAX CUT", std::abs(cutShown) / 20.0f, dbText(-std::abs(cutShown)));
}

void UmbraPanel::resized() {
    // header
    presetBar.setBounds(290, 10, presetBar.preferredWidth(), 28);
    latencyArea = { 778, 10, 50, 28 };
    quality.setBounds(837, 10, 97, 28);
    sidechain.setBounds(941, 10, 86, 28);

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

    // multiband module (from the seam at x 478 to 1144): each edge's switch above its knob, with
    // equal gaps between the seam, the two columns and the edge (666 - 2 x 96 = 474, / 3 = 158)
    loCutOn.setBounds(636, 479, 96, 24);
    hiCutOn.setBounds(890, 479, 96, 24);
    loCut.setBounds(639, 559, 91, 82);
    hiCut.setBounds(893, 559, 91, 82);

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
