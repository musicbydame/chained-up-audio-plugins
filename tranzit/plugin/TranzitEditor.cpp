#include "TranzitEditor.h"
#include "DameLogo.h"

using namespace juce;
using tranzit::Ducker;


// ------------------------------------------------------------------------------------ widgets

TzKnob::TzKnob(const String& caption, TzAPVTS& state, const char* id, const String& tip)
    : slider(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow), attachment(state, id, slider) {
    slider.setRotaryParameters(MathConstants<float>::pi * 1.2f, MathConstants<float>::pi * 2.8f, true);
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Cua::well);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setJustificationType(Justification::centred);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void TzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

TzField::TzField(const String& caption, TzAPVTS& state, const char* id, const String& tip)
    : slider(Slider::LinearBar, Slider::TextBoxLeft), attachment(state, id, slider) {
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setJustificationType(Justification::centredRight);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void TzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(34));
    r.removeFromLeft(8);
    slider.setBounds(r);
}

TzToggle::TzToggle(const String& text, TzAPVTS& state, const char* id, const String& tip)
    : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

// ------------------------------------------------------------------------------------ waveform view

namespace {
constexpr float kCutLane = 0.28f;  // share of the plot height for the cut lane
constexpr double kCutMaxDb = 24.0;
// Waveform amplitude -> share of the half-height. A gentle power curve, so a bass at -12 dBFS
// still fills a good part of the lane while peaks near 0 dBFS reach the edge.
float shape(float a) { return std::pow(jlimit(0.0f, 1.0f, std::abs(a)), 0.6f); }
const Identifier kViewProp { "scopeView" };
constexpr double kViewBeats[] = { 1.0, 2.0, 4.0, 8.0 };
} // namespace

TranzitScope::TranzitScope(TranzitAudioProcessor& p) : proc(p) { setOpaque(false); }

Rectangle<float> TranzitScope::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(16).withTrimmedRight(44).withTrimmedTop(34).withTrimmedBottom(28);
}

void TranzitScope::setBeats(double b) {
    if (std::abs(b - beats) < 1e-9) return;
    beats = b;
    for (auto& bin : bins) bin = {};
    lastBin = -1;
    repaint();
}

void TranzitScope::add(const tranzit::ScopeFrame& f) {
    double pos = std::fmod(f.ppq, beats);
    if (pos < 0.0) pos += beats;
    const int bin = jlimit(0, kBins - 1, (int) (pos / beats * kBins));
    if (bin == lastBin && bins[(size_t) bin].set) { // several columns land in one bin: merge them
        auto& b = bins[(size_t) bin];
        b.inMin = jmin(b.inMin, f.inMin); b.inMax = jmax(b.inMax, f.inMax);
        b.outMin = jmin(b.outMin, f.outMin); b.outMax = jmax(b.outMax, f.outMax);
        b.kick = jmax(b.kick, f.kick); b.cut = jmin(b.cut, f.cutDb);
        return;
    }
    bpm = f.bpm;
    const Bin fresh { f.inMin, f.inMax, f.outMin, f.outMax, f.kick, f.cutDb, true };
    // fill small gaps (a bin narrower than a column) so the trace stays continuous
    if (lastBin >= 0) {
        const int gap = (bin - lastBin + kBins) % kBins;
        if (gap > 1 && gap < kBins / 8)
            for (int k = 1; k < gap; ++k) bins[(size_t) ((lastBin + k) % kBins)] = fresh;
    }
    bins[(size_t) bin] = fresh;
    lastBin = bin;
}

void TranzitScope::tick() {
    const int n = proc.popScope(scratch.data(), (int) scratch.size());
    for (int i = 0; i < n; ++i) add(scratch[(size_t) i]);
    if (n > 0 || !proc.engine().sidechainActive()) repaint();
}

void TranzitScope::paint(Graphics& g) {
    const auto p = plot();
    const float laneH = p.getHeight() * kCutLane;
    const auto cutLane = p.withHeight(laneH);
    const auto wave = p.withTrimmedTop(laneH + 10.0f);
    const float mid = wave.getCentreY(), half = wave.getHeight() * 0.5f - 2.0f;
    auto xOf = [&](int i) { return p.getX() + p.getWidth() * ((float) i + 0.5f) / (float) kBins; };

    // ---- beat grid: a line per beat, faint 16ths, numbers underneath
    const int sixteenths = roundToInt(beats * 4.0);
    for (int k = 0; k <= sixteenths; ++k) {
        const float x = p.getX() + p.getWidth() * (float) k / (float) sixteenths;
        const bool beat = k % 4 == 0;
        g.setColour(beat ? Cua::gridMaj : Cua::grid);
        g.drawVerticalLine(roundToInt(x), p.getY(), p.getBottom());
        if (beat && k < sixteenths) {
            g.setColour(Cua::dim);
            g.setFont(ChainedUpLookAndFeel::font(11.0f));
            const int beatNo = k / 4;
            const String label = beats > 4.0 ? String(beatNo / 4 + 1) + "." + String(beatNo % 4 + 1) : String(beatNo + 1);
            g.drawText(label, Rectangle<float>(x + 4, p.getBottom() + 6, 40, 14), Justification::centredLeft);
        }
    }
    g.setColour(Cua::line);
    g.drawHorizontalLine(roundToInt(cutLane.getBottom() + 5.0f), p.getX(), p.getRight());
    g.setColour(Cua::gridMaj);
    g.drawHorizontalLine(roundToInt(mid), p.getX(), p.getRight());

    // contiguous runs of filled bins, leaving a short gap ahead of the write head
    const int gapAhead = kBins / 48;
    auto visible = [&](int i) {
        if (!bins[(size_t) i].set) return false;
        if (lastBin < 0) return true;
        const int ahead = (i - lastBin + kBins) % kBins;
        return ahead == 0 || ahead > gapAhead;
    };
    auto forRuns = [&](auto&& fn) {
        int i = 0;
        while (i < kBins) {
            while (i < kBins && !visible(i)) ++i;
            const int start = i;
            while (i < kBins && visible(i) && !(i > start && i - 1 == lastBin)) ++i;
            if (i > start) fn(start, i);
        }
    };
    // Smoothed outlines: each bin shows the loudest peak within about 12 ms either side, so the
    // view reads as the shape of each sound rather than every cycle of the bass.
    const double binSeconds = beats * 60.0 / jmax(20.0, (double) bpm) / kBins;
    const int radius = jlimit(0, 64, (int) std::ceil(0.012 / binSeconds));
    std::vector<float> envIn((size_t) kBins), envOut((size_t) kBins), envKick((size_t) kBins);
    auto smooth = [&](int a, int b) {
        for (int i = a; i < b; ++i) {
            float vi = 0, vo = 0, vk = 0;
            for (int j = jmax(a, i - radius); j < jmin(b, i + radius + 1); ++j) {
                const auto& x = bins[(size_t) j];
                vi = jmax(vi, jmax(-x.inMin, x.inMax));
                vo = jmax(vo, jmax(-x.outMin, x.outMax));
                vk = jmax(vk, x.kick);
            }
            envIn[(size_t) i] = vi; envOut[(size_t) i] = vo; envKick[(size_t) i] = vk;
        }
        // then a short moving average, so the outlines are smooth rather than stepped
        const int r2 = jmax(1, radius / 2);
        std::vector<float> tmp((size_t) (b - a));
        for (auto* env : { &envIn, &envOut, &envKick }) {
            for (int i = a; i < b; ++i) {
                float sum = 0; int n = 0;
                for (int j = jmax(a, i - r2); j < jmin(b, i + r2 + 1); ++j) { sum += (*env)[(size_t) j]; ++n; }
                tmp[(size_t) (i - a)] = sum / (float) n;
            }
            std::copy(tmp.begin(), tmp.end(), env->begin() + a);
        }
    };
    auto mirrored = [&](int a, int b, const std::vector<float>& env) {
        Path path;
        path.startNewSubPath(xOf(a), mid - half * shape(env[(size_t) a]));
        for (int i = a + 1; i < b; ++i) path.lineTo(xOf(i), mid - half * shape(env[(size_t) i]));
        for (int i = b - 1; i >= a; --i) path.lineTo(xOf(i), mid + half * shape(env[(size_t) i]));
        path.closeSubPath();
        return path;
    };

    // ---- bass before (light) and after (purple) ducking, kick outline on top
    forRuns([&](int a, int b) {
        smooth(a, b);
        g.setColour(Cua::bass);
        g.fillPath(mirrored(a, b, envIn));
        g.setColour(Cua::purple.withAlpha(0.85f));
        g.fillPath(mirrored(a, b, envOut));
        Path top, bottom;
        float loudestKick = 0.0f;
        for (int i = a; i < b; ++i) loudestKick = jmax(loudestKick, envKick[(size_t) i]);
        for (int i = a; i < b && loudestKick > 1e-3f; ++i) {
            const float k = half * shape(envKick[(size_t) i]);
            if (i == a) { top.startNewSubPath(xOf(i), mid - k); bottom.startNewSubPath(xOf(i), mid + k); }
            else { top.lineTo(xOf(i), mid - k); bottom.lineTo(xOf(i), mid + k); }
        }
        g.setColour(Cua::shade.withAlpha(0.8f));
        g.strokePath(top, PathStrokeType(1.6f, PathStrokeType::curved, PathStrokeType::rounded));
        g.strokePath(bottom, PathStrokeType(1.6f, PathStrokeType::curved, PathStrokeType::rounded));

        // ---- cut lane: how deep the cut is, hanging from the top
        Path cut, line;
        cut.startNewSubPath(xOf(a), cutLane.getY());
        for (int i = a; i < b; ++i) {
            const float y = cutLane.getY() + laneH * (float) (jlimit(0.0, kCutMaxDb, (double) -bins[(size_t) i].cut) / kCutMaxDb);
            cut.lineTo(xOf(i), y);
            if (i == a) line.startNewSubPath(xOf(i), y); else line.lineTo(xOf(i), y);
        }
        cut.lineTo(xOf(b - 1), cutLane.getY());
        cut.closeSubPath();
        g.setColour(Cua::shade.withAlpha(0.18f));
        g.fillPath(cut);
        g.setColour(Cua::shade);
        g.strokePath(line, PathStrokeType(2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    });

    // ---- write head
    if (lastBin >= 0) {
        g.setColour(Cua::purpleLo.withAlpha(0.5f));
        g.drawVerticalLine(roundToInt(xOf(lastBin)) + 1, p.getY(), p.getBottom());
    }

    // ---- axes and legend
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.setColour(Cua::shade);
    for (int db : { 0, -12, -24 })
        g.drawText(String(db), Rectangle<float>(p.getRight() + 6, cutLane.getY() + laneH * (float) (-db / kCutMaxDb) - 7, 36, 14),
                   Justification::centredLeft);
    g.setColour(Cua::dim);
    g.drawText("cut", Rectangle<float>(p.getX() + 6, cutLane.getY() + 2, 40, 14), Justification::centredLeft);
    {
        struct Item { const char* name; Colour c; } items[] = {
            { "bass in", Cua::bass.darker(0.1f) }, { "bass out", Cua::purple }, { "kick", Cua::shade.withAlpha(0.75f) }, { "cut", Cua::shade } };
        float x = p.getRight() - 300.0f;
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        for (auto& it : items) {
            g.setColour(it.c);
            g.fillRoundedRectangle(Rectangle<float>(x, p.getY() - 19, 14, 4), 2.0f);
            g.setColour(Cua::dim);
            g.drawText(it.name, Rectangle<float>(x + 19, p.getY() - 26, 60, 18), Justification::centredLeft);
            x += 76.0f;
        }
    }

    // ---- sidechain hint
    if (!proc.sidechainConnected() || !proc.engine().sidechainActive()) {
        const bool connected = proc.sidechainConnected();
        auto box = Rectangle<float>(0, 0, 440, connected ? 46.0f : 64.0f).withCentre(wave.getCentre());
        g.setColour(Colours::white.withAlpha(0.92f));
        g.fillRoundedRectangle(box, 12.0f);
        g.setColour(Cua::line);
        g.drawRoundedRectangle(box, 12.0f, 1.0f);
        g.setColour(Cua::ink);
        g.setFont(ChainedUpLookAndFeel::font(14.0f, true));
        g.drawText(connected ? "Waiting for the kick" : "No kick on the sidechain", box.reduced(14, 8).removeFromTop(20),
                   Justification::centred);
        if (!connected) {
            g.setFont(ChainedUpLookAndFeel::font(12.0f));
            g.setColour(Cua::dim);
            g.drawText("In Live, open the sidechain panel and choose your kick track.", box.reduced(14, 8).withTrimmedTop(24),
                       Justification::centred);
        }
    }
}

// ------------------------------------------------------------------------------------ panel

TranzitPanel::TranzitPanel(TranzitAudioProcessor& p)
    : proc(p),
      depth("depth", p.apvts, TzIds::depth, "The deepest cut, reached where the kick is at or above the threshold"),
      threshold("threshold", p.apvts, TzIds::threshold, "Kick level that gives the full depth"),
      range("range", p.apvts, TzIds::range, "How far below the threshold the cut starts. Lower is more on/off"),
      precision("precision", p.apvts, TzIds::precision, "How strictly the cut follows the kick's own spectrum. Higher spares more of the bass"),
      attack("attack", p.apvts, TzIds::attack, "How fast the cut closes in"),
      hold("hold", p.apvts, TzIds::hold, "How long the cut stays after the kick drops"),
      release("release", p.apvts, TzIds::release, "How fast the bass comes back"),
      scope(p),
      bypass("bypass", p.apvts, TzIds::bypass, "Bypass, keeping the lookahead delay so timing doesn't jump"),
      delta("delta", p.apvts, TzIds::delta, "Hear only what is being removed"),
      listen("listen to kick", p.apvts, TzIds::listen, "Hear the sidechain, to check the routing"),
      focusLo("focus", p.apvts, TzIds::focusLo, "Lowest frequency TRANZIT ducks (fades out over half an octave)"),
      focusHi("to", p.apvts, TzIds::focusHi, "Highest frequency TRANZIT ducks (fades out over half an octave)"),
      mix("mix", p.apvts, TzIds::mix, "Blend of ducked and dry"),
      output("out", p.apvts, TzIds::output, "Output gain") {
    setLookAndFeel(&lnf);
    for (auto* c : std::initializer_list<Component*> { &depth, &threshold, &range, &precision, &attack, &hold, &release, &scope,
                                                       &bypass, &delta, &listen, &focusLo, &focusHi, &mix, &output })
        addAndMakeVisible(c);

    lookahead.addItemList(p.apvts.getParameter(TzIds::lookahead)->getAllValueStrings(), 1);
    lookahead.setTooltip("Starts the cut before the kick lands. Adds this much latency; Live compensates it");
    lookaheadAttachment = std::make_unique<TzAPVTS::ComboBoxAttachment>(p.apvts, TzIds::lookahead, lookahead);
    addAndMakeVisible(lookahead);
    lookaheadLabel.setText("lookahead", dontSendNotification);
    lookaheadLabel.setFont(ChainedUpLookAndFeel::caption());
    lookaheadLabel.setColour(Label::textColourId, Cua::dim);
    lookaheadLabel.setJustificationType(Justification::centredRight);
    addAndMakeVisible(lookaheadLabel);

    // view length (a UI setting, saved with the plug-in state)
    view.addItemList({ "1 beat", "2 beats", "1 bar", "2 bars" }, 1);
    view.setTooltip("How much time the waveform view shows. It locks to the beat while Live plays");
    const int saved = jlimit(0, 3, (int) p.apvts.state.getProperty(kViewProp, 2));
    view.setSelectedItemIndex(saved, dontSendNotification);
    scope.setBeats(kViewBeats[saved]);
    view.onChange = [this] {
        const int i = jlimit(0, 3, view.getSelectedItemIndex());
        proc.apvts.state.setProperty(kViewProp, i, nullptr);
        scope.setBeats(kViewBeats[i]);
    };
    addAndMakeVisible(view);
    viewLabel.setText("view", dontSendNotification);
    viewLabel.setFont(ChainedUpLookAndFeel::caption());
    viewLabel.setColour(Label::textColourId, Cua::dim);
    viewLabel.setJustificationType(Justification::centredRight);
    addAndMakeVisible(viewLabel);
    setSize(kWidth, kHeight);
    startTimerHz(4);
}

TranzitPanel::~TranzitPanel() { setLookAndFeel(nullptr); }

void TranzitPanel::paint(Graphics& g) {
    g.fillAll(Cua::bg);
    // sidebar
    g.setColour(Cua::side);
    g.fillRect(0, 0, 250, kHeight);
    g.setColour(Cua::line);
    g.drawVerticalLine(250, 0.0f, (float) kHeight);

    // logo and name
    static const Path logo = Drawable::parseSVGPath(umbra_brand::kDameLogoPath);
    const float lh = 38.0f, lw = lh * umbra_brand::kDameLogoWidth / umbra_brand::kDameLogoHeight;
    const auto lr = Rectangle<float>(22, 22, lw, lh);
    g.setColour(Cua::ink);
    g.fillPath(logo, logo.getTransformToScaleToFit(lr, true));
    g.setFont(ChainedUpLookAndFeel::font(23.0f, true).withExtraKerningFactor(0.06f));
    g.drawText("TRANZIT", Rectangle<float>(lr.getRight() + 12, 20, 160, 26), Justification::centredLeft);
    g.setFont(ChainedUpLookAndFeel::font(12.0f));
    g.setColour(Cua::dim);
    g.drawText("kick / bass spectral ducker", Rectangle<float>(lr.getRight() + 12, 44, 170, 16), Justification::centredLeft);
    g.setColour(Cua::faint);
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.drawText("Chained Up Audio", Rectangle<float>(0, (float) kHeight - 30, 250, 16), Justification::centred);

    // sidechain status pill
    const bool connected = proc.sidechainConnected(), active = connected && proc.engine().sidechainActive();
    const auto pill = Rectangle<float>(268, 16, 168, 28);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(pill, 14.0f);
    g.setColour(active ? Cua::ok : connected ? Cua::faint : Cua::warn);
    g.fillEllipse(Rectangle<float>(0, 0, 8, 8).withCentre({ pill.getX() + 16, pill.getCentreY() }));
    g.setColour(Cua::ink);
    g.setFont(ChainedUpLookAndFeel::font(12.5f));
    g.drawText(active ? "kick detected" : connected ? "sidechain silent" : "no sidechain", pill.withTrimmedLeft(28),
               Justification::centredLeft);

    // waveform card
    g.setColour(Cua::line);
    g.drawRoundedRectangle(scope.getBounds().toFloat().expanded(1.0f), 12.0f, 1.0f);
}

void TranzitPanel::resized() {
    depth.setBounds(35, 84, 180, 200);
    const int kw = 72, kh = 112;
    const int xs[3] = { 16, 89, 162 };
    threshold.setBounds(xs[0], 304, kw, kh);
    range.setBounds(xs[1], 304, kw, kh);
    precision.setBounds(xs[2], 304, kw, kh);
    attack.setBounds(xs[0], 432, kw, kh);
    hold.setBounds(xs[1], 432, kw, kh);
    release.setBounds(xs[2], 432, kw, kh);

    listen.setBounds(kWidth - 16 - 128, 16, 128, 28);
    lookahead.setBounds(listen.getX() - 12 - 96, 16, 96, 28);
    lookaheadLabel.setBounds(lookahead.getX() - 84, 16, 80, 28);
    view.setBounds(lookaheadLabel.getX() - 8 - 96, 16, 96, 28);
    viewLabel.setBounds(view.getX() - 50, 16, 46, 28);

    scope.setBounds(268, 58, kWidth - 268 - 16, 476);

    const int by = kHeight - 16 - 30;
    bypass.setBounds(268, by, 86, 30);
    delta.setBounds(362, by, 76, 30);
    output.setBounds(kWidth - 16 - 116, by, 116, 30);
    mix.setBounds(output.getX() - 10 - 116, by, 116, 30);
    focusLo.setBounds(452, by, 140, 30);
    focusHi.setBounds(focusLo.getRight() + 6, by, 112, 30);
}

// ------------------------------------------------------------------------------------ editor

TranzitEditor::TranzitEditor(TranzitAudioProcessor& p) : AudioProcessorEditor(p), panel(p) {
    addAndMakeVisible(panel);
    setResizable(true, true);
    getConstrainer()->setFixedAspectRatio((double) TranzitPanel::kWidth / TranzitPanel::kHeight);
    setResizeLimits(TranzitPanel::kWidth * 4 / 5, TranzitPanel::kHeight * 4 / 5, TranzitPanel::kWidth * 3, TranzitPanel::kHeight * 3);
    setSize(TranzitPanel::kWidth, TranzitPanel::kHeight);
}

void TranzitEditor::resized() {
    const float scale = (float) getWidth() / (float) TranzitPanel::kWidth;
    panel.setTransform({});
    panel.setBounds(0, 0, TranzitPanel::kWidth, TranzitPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
}
