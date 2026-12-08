#include "StarburztEditor.h"
#include "ChainedUpEqIcons.h"
#include "ChainedUpWindow.h"

using namespace juce;
using namespace sbui;

namespace {
constexpr int kDeckY = 476;
const char* const kTabText[StarburztProcessor::kBands] = { "L", "1", "2", "3", "H" };
const char* const kTabTips[StarburztProcessor::kBands] = { "Lo cut: no processing below it", "Band 1", "Band 2", "Band 3",
                                                           "Hi cut: no processing above it" };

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

// ---------------------------------------------------------------------------------- panel

StarburztPanel::StarburztPanel(StarburztProcessor& p)
    : proc(p), display(p), presetBar(p.presetManager(), &p.undo), mode(p.apvts, SbIDs::mode, { "cut", "boost" }), leds(p.outLevel) {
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
    if (const auto t = String(1000.0 * lat / fs, 1) + " ms"; t != latencyText) { latencyText = t; repaint(latencyArea); }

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
    finishPicker.setBounds(cua::FinishPicker::headerBounds(getWidth()));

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

    // band + stereo module
    for (int b = 0; b < StarburztProcessor::kBands; ++b) bandButtons[b].setBounds(526 + 28 * b, 489, 24, 24);
    bandOn.setBounds(670, 489, 39, 24);
    bandType.setBounds(717, 489, 72, 24);
    bandSlope.setBounds(717, 489, 72, 24);
    listen.setBounds(797, 489, 60, 24);
    stereo.setBounds(1080, 489, 64, 24);
    bandFreq.setBounds(526, 564, 91, 82);
    bandGain.setBounds(629, 564, 91, 82);
    bandQ.setBounds(731, 564, 91, 82);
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
