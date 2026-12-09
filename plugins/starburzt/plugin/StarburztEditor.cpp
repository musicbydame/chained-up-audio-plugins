#include "StarburztEditor.h"
#include "ChainedUpWindow.h"
#include "CuaV6Data.h"

using namespace juce;
namespace v6 = cua::v6;

namespace {
const v6::RangeIds kRange { SbIDs::loCutOn, SbIDs::loCut, SbIDs::hiCutOn, SbIDs::hiCut };
const Rectangle<float> kPeakMeter { 21, 639, 273, 46 };
float raw(StarburztProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }
String signedDb(float v) { return (std::abs(v) < 0.05f ? String("0.0") : (v > 0 ? "+" : "-") + String(std::abs(v), 1)) + " dB"; }
} // namespace

// ---------------------------------------------------------------------------------- panel

StarburztPanel::StarburztPanel(StarburztProcessor& p)
    : proc(p),
      header("STARBURZT", v6::loadImage(CuaV6Data::starburzt96_png, CuaV6Data::starburzt96_pngSize), p.presetManager(), p.apvts, p.undo),
      display(p), passband(p.apvts, kRange, &p.undo), loRead(p.apvts, kRange, false, &p.undo), hiRead(p.apvts, kRange, true, &p.undo),
      leds(p.outLevel) {
    auto& s = proc.apvts;
    auto* u = &proc.undo;
    header.logoGlow = false;

    // header right: window and resolution change the latency, so they are not automatable or in presets / A/B
    window.attach(s, SbIDs::window, nullptr);
    window.setTooltip("Analysis window. Short: tightest timing, least ringing, weaker lows (clicks). Medium: all-round. "
                      "Long: smoothest, best lows (piano, full mixes). Changes the latency, so it is not automatable.");
    hires.attach(s, SbIDs::hires, nullptr);
    hires.setTooltip("Finer time resolution (twice the analysis rate). More precise, more CPU.");
    header.right = { &latency, &window, &hires };
    latency.setSize(50, 14);
    window.setSize(roundToInt(window.naturalWidth()), 28);
    hires.setSize(roundToInt(hires.naturalWidth()), 28);
    addAndMakeVisible(header);
    addAndMakeVisible(display);
    display.setComponentID("display");

    depth.attach(s, SbIDs::depth, u);
    depth.setTooltip("How far transients are cut or boosted. 0 = nothing happens.");
    mode.attach(s, SbIDs::mode, u);
    mode.setTooltip("Cut: tame transients.  Boost: bring them forward. Either way only the frequencies that carry a transient are touched.");
    stereo.attach(s, SbIDs::stereo, u);
    stereo.setTooltip("Process left/right or mid/side");
    mode.setFixedWidth(140);
    stereo.setFixedWidth(140);

    sensitivity.attach(s, SbIDs::sensitivity, u);
    sensitivity.setTooltip("How many transients are caught. Higher catches more, and softer ones.");
    sharpness.attach(s, SbIDs::sharpness, u);
    sharpness.setTooltip("Bandwidth of each cut or boost. Low: broad, classic transient shaping (drums). High: narrow, follows single partials (piano, guitar, clicks).");
    decay.attach(s, SbIDs::decay, u);
    decay.setTooltip("How long a cut or boost takes to let go. 0 touches only the very onset. Below 5 is the most natural.");
    tilt.attach(s, SbIDs::tilt, u);
    tilt.setTooltip("Decay balance between lows and highs. Below 5 the lows decay longer, above 5 the highs do.");
    link.attach(s, SbIDs::link, u);
    link.setTooltip("Stereo link: 0% = each channel on its own, 100% = both get the same processing.");
    balA.attach(s, SbIDs::balA, u);
    balA.setTooltip("How much of the processing the mid (or left) channel gets.");
    balB.attach(s, SbIDs::balB, u);
    balB.setTooltip("How much of the processing the side (or right) channel gets.");

    loCutOn.attach(s, SbIDs::loCutOn, u);
    loCutOn.setTooltip("Multiband: switch the low cut on. Transients below it are left alone. Also drag its handle in the display.");
    hiCutOn.attach(s, SbIDs::hiCutOn, u);
    hiCutOn.setTooltip("Multiband: switch the high cut on. Transients above it are left alone. Also drag its handle in the display.");
    passband.weight = [](double f, double lo, double hi) { return umbra::focusWeight(f, lo > 0 ? lo : 1.0, hi); }; // the engine's own
    passband.active = [this] { return raw(proc, SbIDs::bypass) < 0.5f && raw(proc, SbIDs::depth) > 0.0f; };
    for (auto* id : { SbIDs::bypass, SbIDs::depth }) passband.repaintOn(s, id);
    loRead.setTooltip("Low cut frequency: no transient processing below it. Drag up or down; double-click resets.");
    hiRead.setTooltip("High cut frequency: no transient processing above it. Drag up or down; double-click resets.");

    bypass.attach(s, SbIDs::bypass, u);
    bypass.setTooltip("Bypass, keeping the latency so timing doesn't jump");
    delta.attach(s, SbIDs::delta, u);
    delta.setTooltip("Listen to only what STARBURZT changes.");
    mix.attach(s, SbIDs::mix, u);
    mix.setTooltip("Parallel blend with the latency-aligned dry signal.");
    trim.attach(s, SbIDs::trim, u);
    trim.setTooltip("Make-up gain on the processed signal only.");
    trim.valueText = [this] { return signedDb(raw(proc, SbIDs::trim)); };
    for (auto* b : { &bypass, &delta }) b->setSize(roundToInt(b->naturalWidth()), 24);
    for (auto* b : { &mix, &trim }) b->setSize(roundToInt(b->naturalWidth()), 15);
    leds.setSize(70, 9);
    footer.left = { &bypass, &delta };
    footer.right = { &mix, &trim, &leds };
    addAndMakeVisible(footer);

    for (Component* c : std::initializer_list<Component*> { &depth, &mode, &stereo, &sensitivity, &sharpness, &decay, &tilt, &link, &balA,
                                                            &balB, &loCutOn, &hiCutOn, &passband, &loRead, &hiRead })
        addAndMakeVisible(c);

    setSize(kWidth, kHeight);
    vblank.setFps(30.0); // meters and readouts: their easing is time-based, 30 fps looks the same
    tick();
    startTimerHz(30);
}

StarburztPanel::~StarburztPanel() { stopTimer(); }

void StarburztPanel::timerCallback() {
    if (Time::getMillisecondCounterHiRes() - lastTickMs > 100.0) tick(); // the vblank stops while hidden
}

void StarburztPanel::tick() {
    const double now = Time::getMillisecondCounterHiRes();
    const float dt = lastTickMs > 0.0 ? (float) jlimit(0.0, 0.1, (now - lastTickMs) / 1000.0) : 1.0f;
    lastTickMs = now;

    latency.set(String(1000.0 * proc.getLatencySamples() / proc.currentSampleRate(), 1) + " ms");
    leds.step(dt);

    const bool ms = raw(proc, SbIDs::stereo) > 0.5f;
    balA.setLabel(ms ? "MID" : "LEFT");
    balB.setLabel(ms ? "SIDE" : "RIGHT");
    const bool stereoBus = proc.getMainBusNumInputChannels() > 1;
    for (Component* c : std::initializer_list<Component*> { &stereo, &link, &balB }) {
        c->setEnabled(stereoBus);
        c->setAlpha(stereoBus ? 1.0f : 0.4f);
    }

    const bool boost = raw(proc, SbIDs::mode) > 0.5f;
    const float pk = std::abs(display.peakChangeDb());
    peakShown += (pk - peakShown) * (1.0f - std::exp(-dt / (pk > peakShown ? 0.02f : 0.3f)));
    if (boost != lastBoost || std::abs(peakShown - peakDrawn) > 0.01f) {
        lastBoost = boost;
        peakDrawn = peakShown;
        repaint(kPeakMeter.expanded(6).toNearestInt());
    }
}

void StarburztPanel::paint(Graphics& g) {
    v6::chassis(g, getLocalBounds().toFloat());
    v6::deckBg(g, { 314, 844 });
    const float v = lastBoost ? peakDrawn : -peakDrawn;
    v6::meterBar(g, kPeakMeter, lastBoost ? "PEAK BOOST" : "PEAK CUT", signedDb(v), peakDrawn / 20.0f, -1, -1,
                 { "0", "5", "10", "15", "20" });
}

void StarburztPanel::paintOverChildren(Graphics& g) { v6::panelBorder(g, getLocalBounds().toFloat()); }

void StarburztPanel::resized() {
    header.setBounds(1, 1, 1158, 56);
    display.setBounds(1, 57, 1158, 434);
    footer.setBounds(1, 701, 1158, 40);

    // deck left (UMBRA's .c1)
    depth.setBounds(21, 511, 76, 116);
    mode.setBounds(119, 534, 140, 30);
    stereo.setBounds(119, 574, 140, 30);

    // deck middle: four shape knobs, a gap, three stereo knobs, centred in the 530 px column
    v6::Knob* knobs[] = { &sensitivity, &sharpness, &decay, &tilt, &link, &balA, &balB };
    for (int i = 0; i < 7; ++i) {
        const float cx = 361.0f + 70.0f * (float) i + (i >= 4 ? 16.0f : 0.0f);
        knobs[i]->setBounds(Rectangle<float>(cx - 32, 546.5f, 64, 103).toNearestInt());
    }

    // deck right (UMBRA's .c3, without the skirt switch)
    loCutOn.setBounds(Rectangle<float>(865, 519.5f, loCutOn.naturalWidth(), 26).toNearestInt());
    hiCutOn.setBounds(Rectangle<float>(865 + loCutOn.naturalWidth() + 7, 519.5f, hiCutOn.naturalWidth(), 26).toNearestInt());
    passband.setBounds(Rectangle<float>(865, 557.5f, 274, 76).toNearestInt());
    loRead.setBounds(Rectangle<float>(865, 645.5f, 137, 31).toNearestInt());
    hiRead.setBounds(Rectangle<float>(1002, 645.5f, 137, 31).toNearestInt());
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
    panel.setBounds(0, 0, StarburztPanel::kWidth, StarburztPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
