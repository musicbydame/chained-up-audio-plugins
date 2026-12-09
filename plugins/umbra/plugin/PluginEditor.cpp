#include "PluginEditor.h"
#include "ChainedUpWindow.h"
#include "CuaV6Data.h"

using namespace juce;
namespace v6 = cua::v6;
namespace col = cua::v6::col;

namespace {
// GR meter: piecewise scale so 0 / -3 / -6 / -12 / -18 / -24 sit evenly
float grPos(float db) {
    static const float seg[] = { 0, 3, 6, 12, 18, 24 };
    const float v = jlimit(0.0f, 24.0f, -db);
    int i = 0;
    while (i < 4 && v > seg[i + 1]) ++i;
    return ((float) i + (v - seg[i]) / (seg[i + 1] - seg[i])) / 5.0f;
}
float raw(UmbraAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }
const v6::RangeIds kRange { ParamIDs::focusLoOn, ParamIDs::focusLo, ParamIDs::focusHiOn, ParamIDs::focusHi };
} // namespace

// ---------------------------------------------------------------------------------- panel

UmbraPanel::UmbraPanel(UmbraAudioProcessor& p)
    : proc(p),
      header("UMBRA", v6::loadImage(CuaV6Data::umbrab2borealis128_png, CuaV6Data::umbrab2borealis128_pngSize), p.presetManager(), p.apvts, p.undo),
      display(p), passband(p.apvts, kRange, &p.undo), loRead(p.apvts, kRange, false, &p.undo), hiRead(p.apvts, kRange, true, &p.undo), leds(p.outLevel) {
    auto& s = proc.apvts;
    auto* u = &proc.undo;
    passband.weight = [this](double f, double lo, double hi) {
        return umbra::rangeWeight(f, lo, hi, roundToInt(raw(proc, ParamIDs::skirt)) == 0 ? 0.42 : 0.18);
    };
    passband.active = [this] { return raw(proc, ParamIDs::resOn) > 0.5f && raw(proc, ParamIDs::bypass) < 0.5f; };
    for (auto* id : { ParamIDs::skirt, ParamIDs::resOn, ParamIDs::bypass }) passband.repaintOn(s, id);

    quality.attach(s, ParamIDs::quality, nullptr); // FFT size: not automatable, not in presets or A/B
    quality.setTooltip("FFT size. Changes the plug-in latency, so it is not automatable.");
    sidechain.attach(s, ParamIDs::sidechain, u);
    sidechain.setTooltip("Detect on the sidechain input, cut on the main input.");
    header.right = { &latency, &quality, &sidechain };
    latency.setSize(50, 14);
    quality.setSize(roundToInt(quality.naturalWidth()), 28);
    sidechain.setSize(roundToInt(sidechain.naturalWidth()), 28);
    addAndMakeVisible(header);
    addAndMakeVisible(display);
    display.setComponentID("display");
    display.onFrame = [this](float dt) { frame(dt); };

    depth.attach(s, ParamIDs::depth, u);
    depth.setTooltip("Maximum cut. No frequency is ever reduced by more than this.");
    mode.attach(s, ParamIDs::mode, u);
    mode.setTooltip("Soft follows the peaks gently; Hard cuts them closer to flat");
    stereo.attach(s, ParamIDs::stereo, u);
    // Mid / Side (from older sessions) keep working; neither button lights until you pick one
    stereo.setTooltip("Stereo mode: left/right or mid/side");
    mode.setFixedWidth(140);
    stereo.setFixedWidth(140);

    resOn.attach(s, ParamIDs::resOn, u);
    resOn.setTooltip("Turn the resonance suppressor on or off");
    sharpness.attach(s, ParamIDs::sharpness, u);
    sharpness.setTooltip("How narrow a peak must be to count as a resonance (and how narrow the cuts are).");
    selectivity.attach(s, ParamIDs::selectivity, u);
    selectivity.setTooltip("How far above its surroundings a peak must stand before it is cut.");
    link.attach(s, ParamIDs::link, u);
    link.setTooltip("Stereo link: 100% gives both channels identical cuts.");
    attack.attach(s, ParamIDs::attack, u);
    attack.setTooltip("How fast a cut engages.");
    release.attach(s, ParamIDs::release, u);
    release.setTooltip("How fast a cut lets go.");

    loCutOn.attach(s, ParamIDs::focusLoOn, u);
    loCutOn.setTooltip("Switch the low cut on. Resonances below it are left alone. Drag its handle on the display.");
    hiCutOn.attach(s, ParamIDs::focusHiOn, u);
    hiCutOn.setTooltip("Switch the high cut on. Resonances above it are left alone. Drag its handle on the display.");
    skirt.attach(s, ParamIDs::skirt, u);
    skirt.setTooltip("Range edge slope: 12 fades in over 0.42 octave, 24 over 0.18 octave.");
    loRead.setTooltip("Low cut frequency. Drag up or down; double-click resets.");
    hiRead.setTooltip("High cut frequency. Drag up or down; double-click resets.");

    bypass.attach(s, ParamIDs::bypass, u);
    bypass.setTooltip("Bypass, keeping the latency so timing doesn't jump");
    delta.attach(s, ParamIDs::delta, u);
    delta.setTooltip("Listen to only what the resonance section removes.");
    mix.attach(s, ParamIDs::mix, u);
    mix.setTooltip("Parallel blend with the latency-aligned dry signal.");
    output.attach(s, ParamIDs::output, u);
    output.setTooltip("Output gain");
    output.valueText = [this] { // the prototype's "+1.5 dB" / "0.0 dB"
        const float v = raw(proc, ParamIDs::output);
        return (std::abs(v) < 0.05f ? String("0.0") : (v > 0 ? "+" : "") + String(v, 1)) + " dB";
    };
    for (auto* b : { &bypass, &delta }) b->setSize(roundToInt(b->naturalWidth()), 24);
    for (auto* b : { &mix, &output }) b->setSize(roundToInt(b->naturalWidth()), 15);
    leds.setSize(70, 9);
    footer.left = { &bypass, &delta };
    footer.right = { &mix, &output, &leds };
    addAndMakeVisible(footer);

    for (Component* c : std::initializer_list<Component*> { &depth, &mode, &stereo, &resOn, &sharpness, &selectivity, &link, &attack, &release,
                                                            &loCutOn, &hiCutOn, &skirt, &passband, &loRead, &hiRead })
        addAndMakeVisible(c);

    setWantsKeyboardFocus(true);
    setSize(kWidth, kHeight);
}

UmbraPanel::~UmbraPanel() = default;

// F / H only reach us when the editor has keyboard focus; everything else goes back to the host
bool UmbraPanel::keyPressed(const KeyPress& k) {
    const auto c = CharacterFunctions::toLowerCase(k.getTextCharacter());
    if (k.getModifiers().isAnyModifierKeyDown()) return false;
    if (c == 'f') { display.toggleFreeze(); return true; }
    if (c == 'h') { display.toggleHold(); return true; }
    return false;
}

// once per display frame (while not frozen): meters, readouts, enabled states
void UmbraPanel::frame(float dt) {
    const double fs = proc.currentSampleRate();
    latency.set(String(1000.0 * proc.getLatencySamples() / fs, 1) + " ms");
    leds.step(dt);

    const bool res = raw(proc, ParamIDs::resOn) > 0.5f && raw(proc, ParamIDs::bypass) < 0.5f;
    for (Component* k : std::initializer_list<Component*> { &depth, &sharpness, &selectivity, &link, &attack, &release })
        k->setAlpha(res ? 1.0f : 0.4f);
    const bool stereoBus = proc.getMainBusNumInputChannels() > 1;
    stereo.setEnabled(stereoBus);
    link.setEnabled(stereoBus);
    if (!stereoBus) { stereo.setAlpha(0.4f); link.setAlpha(0.4f); } else stereo.setAlpha(1.0f);

    const float shown = display.grShown();
    const float fill = grPos(shown), held = grPos(display.grHeld()), ceil = grPos(-raw(proc, ParamIDs::depth));
    const String t = (std::abs(shown) < 0.05f ? String("0.0") : String(shown, 1)) + " dB";
    if (std::abs(fill - grFill) > 1e-4f || std::abs(held - grHoldPos) > 1e-4f || std::abs(ceil - grCeil) > 1e-4f || t != grText) {
        grFill = fill; grHoldPos = held; grCeil = ceil; grText = t;
        repaint(Rectangle<int>(15, 636, 285, 52));
    }
}

void UmbraPanel::paint(Graphics& g) {
    v6::chassis(g, getLocalBounds().toFloat());
    v6::deckBg(g, { 314, 844 });
    paintGrMeter(g);
}

void UmbraPanel::paintGrMeter(Graphics& g) const {
    v6::meterBar(g, { 21, 639, 273, 46 }, "GR", grText, grFill, grHoldPos, grCeil, { "0", "-3", "-6", "-12", "-18", "-24" });
}

void UmbraPanel::paintOverChildren(Graphics& g) {
    v6::panelBorder(g, getLocalBounds().toFloat());
}

void UmbraPanel::resized() {
    header.setBounds(1, 1, 1158, 56);
    display.setBounds(1, 57, 1158, 434);
    footer.setBounds(1, 701, 1158, 40);

    // deck left (.c1)
    depth.setBounds(21, 511, 76, 116);
    mode.setBounds(119, 534, 140, 30);
    stereo.setBounds(119, 574, 140, 30);

    // deck middle (.c2): the resonance toggle on a top row like .c3-top, the knob row below it
    resOn.setBounds(335, 520, roundToInt(resOn.naturalWidth()), 26);
    const float kx[] = { 351.89f, 449.69f, 547.48f, 645.30f, 743.09f };
    v6::Knob* knobs[] = { &sharpness, &selectivity, &link, &attack, &release };
    for (int i = 0; i < 5; ++i) knobs[i]->setBounds(Rectangle<float>(kx[i], 557.5f, 64, 103).toNearestInt());

    // deck right (.c3)
    loCutOn.setBounds(Rectangle<float>(865, 519.5f, loCutOn.naturalWidth(), 26).toNearestInt());
    hiCutOn.setBounds(Rectangle<float>(865 + loCutOn.naturalWidth() + 7, 519.5f, hiCutOn.naturalWidth(), 26).toNearestInt());
    skirt.setBounds(Rectangle<float>(1139 - skirt.naturalWidth(), 519.5f, skirt.naturalWidth(), 26).toNearestInt());
    passband.setBounds(Rectangle<float>(865, 557.5f, 274, 76).toNearestInt());
    loRead.setBounds(Rectangle<float>(865, 645.5f, 137, 31).toNearestInt());
    hiRead.setBounds(Rectangle<float>(1002, 645.5f, 137, 31).toNearestInt());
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
    auto size = defaultEditorSize();
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) size = { savedW, cua::heightFor(savedW, UmbraPanel::kWidth, UmbraPanel::kHeight) };
    cua::lockAspect(*this, UmbraPanel::kWidth, UmbraPanel::kHeight, kMinW); // any size, always the design proportions
    setSize(size.getWidth(), size.getHeight());
    constructed = true;
}

void UmbraAudioProcessorEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) UmbraPanel::kWidth, (float) getHeight() / (float) UmbraPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, UmbraPanel::kWidth, UmbraPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
