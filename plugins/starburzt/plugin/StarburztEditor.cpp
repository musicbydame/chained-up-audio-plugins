#include "StarburztEditor.h"
#include "ChainedUpWindow.h"

using namespace juce;
using namespace sbui;

namespace {
constexpr int kDeckY = 476;

String dbText(float v) {
    if (std::abs(v) < 0.05f) return "0.0 dB";
    return (v > 0 ? "+" : "-") + String(std::abs(v), 1) + " dB";
}

} // namespace

// ---------------------------------------------------------------------------------- panel

StarburztPanel::StarburztPanel(StarburztProcessor& p)
    : proc(p), display(p), presetBar(p.presetManager(), &p.undo), mode(p.apvts, SbIDs::mode, { "cut", "boost" }), leds(p.outLevel) {
    auto& s = proc.apvts;
    addAndMakeVisible(presetBar);
    addAndMakeVisible(display);
    display.setComponentID("display");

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

    window.attach(s, SbIDs::window);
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

    for (Component* c : std::initializer_list<Component*> { &mode, &depth, &sensitivity, &sharpness, &decay, &tilt, &window, &hires,
                                                            &bypass, &delta, &mix, &trim, &leds })
        addAndMakeVisible(c);

    // multiband range: transients are only processed between the low and high cut
    loCutOn.attach(s, SbIDs::loCutOn);
    hiCutOn.attach(s, SbIDs::hiCutOn);
    loCut.attach(s, SbIDs::loCut);
    hiCut.attach(s, SbIDs::hiCut);
    loCutOn.setTooltip("Multiband: switch the low cut on. Transients below it are left alone. Also drag its bar in the display.");
    hiCutOn.setTooltip("Multiband: switch the high cut on. Transients above it are left alone. Also drag its bar in the display.");
    loCut.slider.setTooltip("Low cut frequency: no transient processing below it.");
    hiCut.slider.setTooltip("High cut frequency: no transient processing above it.");
    for (auto* t : { &loCutOn, &hiCutOn }) t->setColour(TextButton::buttonOnColourId, Palette::blue);
    for (auto* k : { &loCut, &hiCut }) k->setAccent(Palette::blue);
    stereo.attach(s, SbIDs::stereo);
    stereo.box.setTooltip("Process left/right or mid/side");
    link.attach(s, SbIDs::link);
    link.slider.setTooltip("Stereo link: 0% = each channel on its own, 100% = both get the same processing.");
    balA.attach(s, SbIDs::balA);
    balB.attach(s, SbIDs::balB);
    balA.slider.setTooltip("How much of the processing the mid (or left) channel gets.");
    balB.slider.setTooltip("How much of the processing the side (or right) channel gets.");
    for (auto* k : { &link, &balA, &balB }) k->setAccent(Cua::purple);
    for (Component* c : std::initializer_list<Component*> { &loCutOn, &hiCutOn, &loCut, &hiCut, &stereo, &link, &balA, &balB })
        addAndMakeVisible(c);

    setLookAndFeel(&lnf);
    setSize(kWidth, kHeight);
    vblank.setFps(30.0); // meters and readouts: their easing is time-based, 30 fps looks the same
    tick();
    startTimerHz(30);
}

StarburztPanel::~StarburztPanel() { stopTimer(); setLookAndFeel(nullptr); }

void StarburztPanel::timerCallback() {
    if (Time::getMillisecondCounterHiRes() - lastTickMs > 100.0) tick();
}

void StarburztPanel::tick() {
    const double fs = proc.currentSampleRate();
    const int lat = proc.getLatencySamples();
    if (const auto t = String(1000.0 * lat / fs, 1) + " ms"; t != latencyText) { latencyText = t; repaint(latencyArea); }

    // a switched-off edge keeps its frequency but reads as inactive
    loCut.setAlpha(proc.apvts.getRawParameterValue(SbIDs::loCutOn)->load() > 0.5f ? 1.0f : 0.5f);
    hiCut.setAlpha(proc.apvts.getRawParameterValue(SbIDs::hiCutOn)->load() > 0.5f ? 1.0f : 0.5f);

    const bool ms = proc.apvts.getRawParameterValue(SbIDs::stereo)->load() > 0.5f;
    balA.setCaption(ms ? "mid" : "left");
    balB.setCaption(ms ? "side" : "right");
    const bool stereoBus = proc.getMainBusNumInputChannels() > 1;
    for (Component* c : std::initializer_list<Component*> { &stereo, &link, &balB }) c->setEnabled(stereoBus);

    const bool boost = proc.apvts.getRawParameterValue(SbIDs::mode)->load() > 0.5f;
    if (boost != lastBoost) { lastBoost = boost; repaint(peakMeter); }

    const double now = Time::getMillisecondCounterHiRes();
    const float dt = lastTickMs > 0.0 ? (float) jlimit(0.0, 0.1, (now - lastTickMs) / 1000.0) : 1.0f;
    lastTickMs = now;
    const float pk = std::abs(display.peakChangeDb());
    peakShown += (pk - peakShown) * (1.0f - std::exp(-dt / (pk > peakShown ? 0.02f : 0.3f)));
    if (std::abs(peakShown - peakDrawn) > 0.01f) { peakDrawn = peakShown; repaint(peakMeter); }

    // group parameter moves into one undo step once they settle
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 20) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

// Studio V5 layout (docs/mockups/studio-v5, STARBURZT): every rectangle below is the mock-up's.
void StarburztPanel::paint(Graphics& g) {
    chrome.paint(g, getLocalBounds(), [this](Graphics& g) {
        Cua::studio::paintChassis(g, getLocalBounds(), kDeckY);
        Cua::studio::paintBrand(g, "STARBURZT");
        Cua::paintDisplayWell(g, aperture.toFloat());
        Cua::studio::paintModuleTitle(g, "Transients", 16.0f, 489.0f);
        Cua::studio::paintMacroBay(g, Rectangle<float>(16.0f, 525.0f, 138.0f, 159.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(508.0f, 493.0f, 2.0f, 187.0f));
        Cua::studio::paintSeam(g, Rectangle<float>(834.0f, 572.0f, 2.0f, 64.0f));
        // .param-key "STEREO" before its select
        g.setColour(Cua::faint);
        g.setFont(Cua::css(9.5f, 500, 0.08f));
        g.drawText("STEREO", Rectangle<float>(1000.0f, 489.0f, 72.0f, 24.0f), Justification::centredRight, false);
        Cua::studio::paintFooterBrand(g, getLocalBounds());
    });

    Cua::studio::paintTelemetry(g, latencyText, latencyArea.toFloat(), Justification::centredRight);
    const bool boost = lastBoost;
    Cua::studio::paintBarMeter(g, peakMeter.toFloat(), boost ? "PEAK BOOST" : "PEAK CUT", peakShown / 20.0f,
                               dbText(boost ? peakShown : -peakShown));
}

void StarburztPanel::resized() {
    // header
    presetBar.setBounds(300, 10, presetBar.preferredWidth(), 28);
    latencyArea = { 764, 10, 51, 28 };
    window.setBounds(823, 10, 132, 28);
    hires.setBounds(963, 10, 64, 28);

    // visual stage
    aperture = { 16, 60, 1128, 404 };
    display.setBounds(aperture.reduced(1));

    // transients module
    mode.setBounds(97, 489, 99, 24);
    peakMeter = { 318, 489, 174, 24 };
    depth.setBounds(42, 542, 86, 125);
    sensitivity.setBounds(170, 565, 75, 80);
    sharpness.setBounds(253, 565, 75, 80);
    decay.setBounds(335, 565, 75, 80);
    tilt.setBounds(418, 565, 75, 80);

    // multiband + stereo module: each edge's switch above its frequency knob
    loCutOn.setBounds(545, 489, 86, 24);
    hiCutOn.setBounds(697, 489, 86, 24);
    loCut.setBounds(542, 564, 91, 82);
    hiCut.setBounds(694, 564, 91, 82);
    stereo.setBounds(1080, 489, 64, 24);
    link.setBounds(848, 565, 91, 80);
    balA.setBounds(951, 565, 91, 80);
    balB.setBounds(1053, 565, 91, 80);

    cua::ui::layoutFooter(*this, { &bypass, &delta }, { &mix, &trim }, &leds);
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
