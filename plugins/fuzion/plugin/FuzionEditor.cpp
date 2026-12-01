#include "FuzionEditor.h"
#include "ChainedUpWindow.h"

using namespace juce;

// ------------------------------------------------------------------------------------ widgets

FzKnob::FzKnob(const String& caption, FzAPVTS& state, const char* id, const String& tip)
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

void FzKnob::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromTop(18));
    slider.setBounds(r);
}

FzField::FzField(const String& caption, FzAPVTS& state, const char* id, const String& tip, int captionWidth)
    : captionW(captionWidth), slider(Slider::LinearBar, Slider::TextBoxLeft), attachment(state, id, slider) {
    slider.setTooltip(tip);
    slider.setDoubleClickReturnValue(true, state.getParameter(id)->convertFrom0to1(state.getParameter(id)->getDefaultValue()));
    slider.setColour(Slider::textBoxTextColourId, Cua::ink);
    slider.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    slider.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    label.setText(caption, dontSendNotification);
    label.setFont(ChainedUpLookAndFeel::caption());
    label.setColour(Label::textColourId, Cua::dim);
    label.setJustificationType(Justification::centredLeft);
    addAndMakeVisible(label);
    addAndMakeVisible(slider);
}

void FzField::resized() {
    auto r = getLocalBounds();
    label.setBounds(r.removeFromLeft(captionW));
    slider.setBounds(r);
}

FzToggle::FzToggle(const String& text, FzAPVTS& state, const char* id, const String& tip) : TextButton(text), attachment(state, id, *this) {
    setClickingTogglesState(true);
    setTooltip(tip);
}

FzTabs::FzTabs(FzAPVTS& state, const char* id, const StringArray& labels, const String& tip)
    : attachment(*state.getParameter(id), [this](float v) {
          selected = roundToInt(v);
          for (int i = 0; i < tabs.size(); ++i) tabs[i]->setToggleState(i == selected, dontSendNotification);
      }, state.undoManager) {
    for (int i = 0; i < labels.size(); ++i) {
        auto* b = tabs.add(new TextButton(labels[i]));
        b->getProperties().set("tab", true);
        b->setColour(TextButton::buttonOnColourId, Cua::purple);
        b->setTooltip(tip);
        b->onClick = [this, i] { attachment.setValueAsCompleteGesture((float) i); };
        addAndMakeVisible(b);
    }
    attachment.sendInitialUpdate();
}

void FzTabs::resized() {
    const int n = tabs.size(), gap = 4;
    const int w = (getWidth() - gap * (n - 1)) / jmax(1, n);
    for (int i = 0; i < n; ++i) tabs[i]->setBounds(i * (w + gap), 0, i == n - 1 ? getWidth() - i * (w + gap) : w, getHeight());
}

// ------------------------------------------------------------------------------------ cards

FzCard::FzCard(const String& t, int knobsPerRow) : title(t), perRow(knobsPerRow) {}

void FzCard::addKnob(std::unique_ptr<FzKnob> k) { addAndMakeVisible(*k); knobs.add(k.release()); }

void FzCard::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat().reduced(0.5f);
    Cua::paintCard(g, r);
    Cua::paintHeading(g, title, Rectangle<float>(14, 8, 140, 24));
}

void FzCard::resized() {
    if (header != nullptr) header->setBounds(getWidth() - 10 - headerW, 8, headerW, 24);
    const auto a = customArea.isEmpty() ? knobArea() : customArea;
    const int n = knobs.size();
    if (n == 0) return;
    const int rows = (n + perRow - 1) / perRow, rowH = a.getHeight() / rows;
    for (int i = 0; i < n; ++i) {
        const int row = i / perRow, inRow = jmin(perRow, n - row * perRow), col = i % perRow;
        const int kw = jmin(84, a.getWidth() / jmax(1, inRow));
        const int gap = inRow > 1 ? (a.getWidth() - inRow * kw) / (inRow - 1) : 0;
        const int x0 = inRow == 1 ? a.getX() + (a.getWidth() - kw) / 2 : a.getX();
        knobs[i]->setBounds(x0 + col * (kw + gap), a.getY() + row * rowH, kw, rowH);
    }
}

AlignCard::AlignCard(FuzionAudioProcessor& p) : FzCard("ALIGN", 1), proc(p) {
    addKnob(std::make_unique<FzKnob>("rotate", p.apvts, FzIds::align,
                                     "Rotates the sub layer's phase against the top layer (layers mode). Line them up and the low-mids "
                                     "fill in instead of cancelling. Auto sets it from what's playing"));
    autoButton.setTooltip("Listen to both layers and set the rotation that lines them up best (play both layers first)");
    autoButton.onClick = [this] {
        message = proc.autoAlign() ? String() : String(proc.layersMode() ? "play both layers" : "layers mode only");
        messageAt = Time::getMillisecondCounterHiRes();
        repaint();
    };
    setHeader(&autoButton, 64);
}

void AlignCard::resized() {
    setKnobArea({ 10, 36, 80, getHeight() - 40 });
    FzCard::resized();
}

void AlignCard::refresh(double now) {
    const bool on = proc.layersMode();
    knobs[0]->setEnabled(on);
    autoButton.setEnabled(on);
    const float dt = now > 0.0 && lastRefresh > 0.0 ? (float) jlimit(0.0, 0.1, now - lastRefresh) : -1.0f;
    lastRefresh = now;
    const float target = proc.meters().phase.load();
    shownPhase += (target - shownPhase) * (dt < 0.0f ? 1.0f : 1.0f - std::exp(-dt / 0.12f));
    // only redraw when the meter or message visibly changes
    const bool msg = message.isNotEmpty() && Time::getMillisecondCounterHiRes() - messageAt < 3200.0;
    if (std::abs(shownPhase - drawnPhase) > 0.002f || on != drawnOn || msg || msgWasShown) {
        drawnPhase = shownPhase;
        drawnOn = on;
        msgWasShown = msg;
        repaint();
    }
}

void AlignCard::paint(Graphics& g) {
    FzCard::paint(g);
    auto r = Rectangle<float>(98, 40, (float) getWidth() - 110, (float) getHeight() - 48);
    const bool on = proc.layersMode();
    g.setFont(ChainedUpLookAndFeel::caption());
    g.setColour(Cua::dim);
    g.drawText("PHASE AT CROSSOVER", r.removeFromTop(16), Justification::centredLeft);
    if (!on) {
        g.setColour(Cua::faint);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        g.drawFittedText("needs layers mode: the layers are already summed on a bus", r.toNearestInt().withTrimmedTop(4), Justification::topLeft, 3);
        return;
    }
    const bool signal = proc.meters().sidechainSignal.load();
    // the meter: -1 (cancelling) .. +1 (lined up)
    auto bar = r.removeFromTop(10).withTrimmedTop(2);
    g.setColour(Cua::track);
    g.fillRoundedRectangle(bar, 3.0f);
    const float mid = bar.getCentreX(), v = jlimit(-1.0f, 1.0f, shownPhase);
    const float x = mid + v * bar.getWidth() * 0.5f;
    g.setColour(v >= 0.0f ? Cua::ok : Cua::warn);
    g.fillRoundedRectangle(Rectangle<float>(jmin(mid, x), bar.getY(), std::abs(x - mid), bar.getHeight()), 3.0f);
    g.setColour(Cua::faint);
    g.drawVerticalLine((int) mid, bar.getY() - 2, bar.getBottom() + 2);
    r.removeFromTop(4);
    g.setFont(ChainedUpLookAndFeel::font(12.5f, true));
    g.setColour(signal ? Cua::ink : Cua::faint);
    g.drawText(signal ? (v >= 0 ? "+" : "") + String(v, 2) + (v > 0.7f ? "  lined up" : v < 0.0f ? "  cancelling" : "") : String("--"),
               r.removeFromTop(18), Justification::centredLeft);
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.setColour(Cua::dim);
    const float conf = proc.meters().alignConfidence.load();
    if (signal && conf >= 0.3f) {
        const int s = roundToInt(proc.meters().suggestedAlign.load());
        g.drawText("best: " + String(s > 0 ? "+" : "") + String(s) + String(CharPointer_UTF8("\xc2\xb0")), r.removeFromTop(16), Justification::centredLeft);
    }
    if (message.isNotEmpty() && Time::getMillisecondCounterHiRes() - messageAt < 3000.0) {
        g.setColour(Cua::warn);
        g.drawText(message, r.removeFromTop(16), Justification::centredLeft);
    }
}

// ------------------------------------------------------------------------------------ scope

namespace {
constexpr double kWindowSeconds = 2.0;
}

FzScope::FzScope(FuzionAudioProcessor& p) : proc(p) { setInterceptsMouseClicks(false, false); }

Rectangle<float> FzScope::plot() const { return getLocalBounds().toFloat().reduced(14.0f, 12.0f).withTrimmedTop(18.0f); }

int FzScope::framesShown() const {
    return jlimit(16, kCap, (int) (kWindowSeconds * proc.sampleRateNow() / fuzion::Engine::kScopeStride));
}

// Once per screen refresh. Easing uses the real time between frames, so the meters and zoom
// move at the same speed on a 60, 120 or 180 Hz display.
void FzScope::tick(double now) {
    const float dt = now > 0.0 && lastTick > 0.0 ? (float) jlimit(0.0, 0.1, now - lastTick) : -1.0f; // -1: jump (snapshot)
    lastTick = now;
    auto k = [dt](float tau) { return dt < 0.0f ? 1.0f : 1.0f - std::exp(-dt / tau); };

    int got = 0;
    for (;;) { // straight into the ring, at most up to its end each time
        const int room = kCap - head, n = proc.popScope(ring.data() + head, room);
        head = (head + n) % kCap;
        got += n;
        if (n < room) break;
    }
    filled = jmin(kCap, filled + got);
    const auto& m = proc.meters();
    auto ease = [&](float& shown, float v) { shown = v < 0.0f ? v : (shown < 0.0f ? v : shown + (v - shown) * k(0.2f)); };
    ease(cohIn, m.cohesionIn.load());
    ease(cohOut, m.cohesionOut.load());

    // vertical zoom: the loudest thing in view fills ~90 % of the lane; zooms out fast, in slowly
    const int frames = jmin(filled, framesShown());
    float peak = 1e-4f;
    for (int i = 0; i < frames; ++i) {
        const auto& f = ring[(size_t) ((head - 1 - i + kCap) % kCap)];
        peak = jmax(peak, std::abs(f.subMin), std::abs(f.subMax), jmax(std::abs(f.topMin), std::abs(f.topMax), std::abs(f.subInMax), std::abs(f.topInMax)));
    }
    const float want = 0.9f / peak;
    scale = scale <= 0.0f ? want : scale + (want - scale) * k(want < scale ? 0.06f : 0.55f);
    updateSpectrum(dt);
    repaint();
}

// The crossover spectrum: reads the engine's band tap (copies of the audio, written after the
// output), so analysing it here never touches the sound.
void FzScope::updateSpectrum(float dt) {
    using Tap = fuzion::BandTap;
    constexpr int fftN = cua::RingSpectrum::kFft, hop = cua::RingSpectrum::kHop;
    const auto& tap = proc.bandTap();
    const double fs = proc.sampleRateNow();
    const long long now = tap.written.load(std::memory_order_acquire);
    if (now < fftN) return;
    // spectrogram rows of the output, one per hop; start a screenful back the first time
    const long long oldest = now - Tap::kSize + fftN + hop;
    if (specPos < 0 || specPos < oldest || specPos > now) specPos = jmax(oldest, now - (long long) kSpecRows * hop);
    float row[kSpecPts];
    for (int added = 0; specPos + hop <= now && added < kSpecRows; ++added) {
        specPos += hop;
        analyzer.analyse(tap.out.data(), Tap::kMask, specPos, fs, row);
        spectro.push(row, kSpecPts);
    }
    analyzer.analyse(tap.sub.data(), Tap::kMask, now, fs, tSub);
    analyzer.analyse(tap.top.data(), Tap::kMask, now, fs, tTop);
    analyzer.analyse(tap.out.data(), Tap::kMask, now, fs, tOut);
    const bool jump = !specReady || dt < 0.0f;
    cua::easeSpectrum(sSub, tSub, kSpecPts, jmax(dt, 0.0f), jump);
    cua::easeSpectrum(sTop, tTop, kSpecPts, jmax(dt, 0.0f), jump);
    cua::easeSpectrum(sOut, tOut, kSpecPts, jmax(dt, 0.0f), jump);
    specReady = true;
}

void FzScope::paint(Graphics& g) {
    g.setColour(Cua::bg);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), Cua::kR);
    const auto a = plot();
    auto waves = a.withHeight(a.getHeight() * 0.40f);
    auto spectrum = a.withTrimmedTop(waves.getHeight() + 10.0f).withHeight(a.getHeight() * 0.36f);
    auto gains = a.withTrimmedTop(spectrum.getBottom() - a.getY() + 10.0f);

    // legend
    auto legend = Rectangle<float>(a.getX(), 10, 360, 14);
    g.setFont(ChainedUpLookAndFeel::caption());
    auto item = [&](const String& text, Colour c, float w) {
        g.setColour(c);
        g.fillRoundedRectangle(legend.getX(), legend.getCentreY() - 2, 14, 4, 2);
        g.setColour(Cua::dim);
        g.drawText(String(text).toUpperCase(), legend.withTrimmedLeft(20), Justification::centredLeft);
        legend.removeFromLeft(w);
    };
    item("sub", FzColours::sub, 58);
    item("top", FzColours::top, 58);
    item("input", FzColours::topPale, 70);

    paintWaves(g, waves);
    paintSpectrum(g, spectrum);
    paintGains(g, gains);
    paintCohesion(g, Rectangle<float>(a.getRight() - 176, a.getY() + 4, 170, 88));
}

void FzScope::paintWaves(Graphics& g, Rectangle<float> lane) {
    const int frames = jmin(filled, framesShown()), total = framesShown();
    const int w = (int) lane.getWidth();
    if (w <= 0) return;
    const float mid = lane.getCentreY(), half = lane.getHeight() * 0.5f;

    g.setColour(Cua::grid);
    g.drawHorizontalLine((int) mid, lane.getX(), lane.getRight());
    for (int s = 1; s < (int) kWindowSeconds * 4; ++s) { // quarter-second ticks
        const float x = lane.getX() + lane.getWidth() * (float) s / (float) (kWindowSeconds * 4);
        g.drawVerticalLine((int) x, lane.getY(), lane.getBottom());
    }

    // one column per pixel: min/max over the frames that land in it (newest on the right)
    auto band = [&](auto getMin, auto getMax, Colour fill, Colour edge) {
        cua::spec::Envelope env(0.5f, 0.8f);
        Path top;
        bool started = false;
        for (int x = 0; x < w; ++x) {
            const int f0 = (int) ((double) x / w * total), f1 = jmax(f0 + 1, (int) ((double) (x + 1) / w * total));
            float lo = 0, hi = 0;
            bool any = false;
            for (int k = f0; k < f1; ++k) {
                const int age = total - 1 - k; // 0 = newest
                if (age >= frames) continue;
                const auto& f = ring[(size_t) ((head - 1 - age + kCap) % kCap)];
                lo = any ? jmin(lo, getMin(f)) : getMin(f);
                hi = any ? jmax(hi, getMax(f)) : getMax(f);
                any = true;
            }
            if (!any) { env.gap(); continue; }
            const float yTop = mid - jlimit(-1.0f, 1.0f, hi * scale) * half, yBot = mid - jlimit(-1.0f, 1.0f, lo * scale) * half;
            const float cx = lane.getX() + (float) x + 0.5f;
            env.add(cx, yTop, yBot);
            if (!started) { top.startNewSubPath(cx, yTop); started = true; }
            else top.lineTo(cx, yTop);
        }
        g.setColour(fill);
        g.fillPath(env.done());
        if (!edge.isTransparent() && started) {
            g.setColour(edge);
            g.strokePath(top, PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded));
        }
    };
    using F = const fuzion::ScopeFrame&;
    band([](F f) { return f.subInMin; }, [](F f) { return f.subInMax; }, FzColours::subPale.withAlpha(0.55f), Colours::transparentBlack);
    band([](F f) { return f.topInMin; }, [](F f) { return f.topInMax; }, FzColours::topPale.withAlpha(0.7f), Colours::transparentBlack);
    band([](F f) { return f.subMin; }, [](F f) { return f.subMax; }, FzColours::sub.withAlpha(0.55f), FzColours::sub.withAlpha(0.9f));
    band([](F f) { return f.topMin; }, [](F f) { return f.topMax; }, FzColours::top.withAlpha(0.6f), Colours::transparentBlack);

    if (filled == 0) {
        g.setColour(Cua::faint);
        g.setFont(ChainedUpLookAndFeel::font(13.0f));
        g.drawText(proc.layersMode() ? "play the sub here and the top into the sidechain" : "play your bass group through FUZION", lane, Justification::centred);
    }
}

void FzScope::paintGains(Graphics& g, Rectangle<float> lane) {
    constexpr float kRange = 24.0f; // dB shown
    const int frames = jmin(filled, framesShown()), total = framesShown();
    const int w = (int) lane.getWidth();
    auto yOf = [&](float db) { return lane.getY() + lane.getHeight() * jlimit(0.0f, 1.0f, -db / kRange); };

    g.setColour(Cua::side);
    g.fillRoundedRectangle(lane, Cua::kR);
    g.setFont(ChainedUpLookAndFeel::font(10.0f));
    for (float db : { 0.0f, -6.0f, -12.0f, -18.0f }) {
        g.setColour(db == 0.0f ? Cua::gridMaj : Cua::grid);
        g.drawHorizontalLine((int) yOf(db), lane.getX(), lane.getRight());
    }
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText("GAIN CHANGE", lane.withTrimmedLeft(36).withHeight(16), Justification::centredLeft);

    auto line = [&](auto get, Colour c, float thick, bool fill) {
        Path p;
        bool started = false;
        float lastX = 0;
        for (int x = 0; x < w; x += 2) {
            const int k = (int) ((double) x / w * total), age = total - 1 - k;
            if (age >= frames) continue;
            const auto& f = ring[(size_t) ((head - 1 - age + kCap) % kCap)];
            const float px = lane.getX() + (float) x, py = yOf(get(f));
            if (!started) { p.startNewSubPath(px, fill ? lane.getY() : py); if (fill) p.lineTo(px, py); started = true; }
            else p.lineTo(px, py);
            lastX = px;
        }
        if (!started) return;
        if (fill) {
            p.lineTo(lastX, lane.getY());
            p.closeSubPath();
            g.setColour(c.withAlpha(0.12f));
            g.fillPath(p);
        } else {
            g.setColour(c);
            g.strokePath(p, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));
        }
    };
    using F = const fuzion::ScopeFrame&;
    line([](F f) { return f.subGainDb; }, FzColours::sub, 0, true);
    line([](F f) { return f.glueDb; }, Cua::shade.withAlpha(0.55f), 1.2f, false);
    line([](F f) { return f.topGainDb; }, FzColours::top, 1.8f, false);
    line([](F f) { return f.subGainDb; }, FzColours::sub, 1.8f, false);
    g.setFont(ChainedUpLookAndFeel::font(10.0f));
    g.setColour(Cua::dim);
    for (float db : { -6.0f, -12.0f, -18.0f })
        g.drawText(String((int) db), Rectangle<float>(lane.getX() + 4, yOf(db) + 1, 30, 11), Justification::centredLeft);

    // current values, in a box at the right
    const auto& m = proc.meters();
    auto box = Rectangle<float>(lane.getRight() - 132, lane.getY() + 8, 124, 62);
    g.setColour(Cua::bg.withAlpha(0.92f));
    g.fillRoundedRectangle(box, Cua::kR);
    g.setColour(Cua::line);
    g.drawRoundedRectangle(box, Cua::kR, 1.0f);
    box = box.reduced(10, 8);
    g.setFont(ChainedUpLookAndFeel::font(11.0f, true));
    auto row = [&](const String& name, float v, Colour c) {
        auto r = box.removeFromTop(15);
        g.setColour(c);
        g.fillEllipse(r.getX(), r.getCentreY() - 3, 6, 6);
        g.setColour(Cua::dim);
        g.drawText(name, r.withTrimmedLeft(12), Justification::centredLeft);
        g.setColour(Cua::ink);
        g.drawText(String(v, 1) + " dB", r, Justification::centredRight);
    };
    row("sub", m.subGainDb.load(), FzColours::sub);
    row("top", m.topGainDb.load(), FzColours::top);
    row("glue", m.glueDb.load(), Cua::shade);
}

void FzScope::paintSpectrum(Graphics& g, Rectangle<float> lane) {
    constexpr float kTop = -6.0f, kBottom = -96.0f;
    const auto p = lane.withTrimmedTop(16.0f).withTrimmedBottom(14.0f).withTrimmedRight(30.0f);
    const float lmin = std::log(cua::RingSpectrum::kMinHz), lspan = std::log(cua::RingSpectrum::kMaxHz) - lmin;
    auto xOf = [&](float hz) { return p.getX() + (std::log(jmax(hz, 1.0f)) - lmin) / lspan * p.getWidth(); };
    auto yOf = [&](float db) { return p.getY() + (kTop - jlimit(kBottom, kTop, db)) / (kTop - kBottom) * p.getHeight(); };
    auto xPt = [&](int i) { return p.getX() + (float) i / (float) (kSpecPts - 1) * p.getWidth(); };

    // caption and legend
    g.setFont(ChainedUpLookAndFeel::caption());
    g.setColour(Cua::dim);
    g.drawText("CROSSOVER + HARMONIC BRIDGE SPECTRUM", lane.withHeight(14.0f), Justification::centredLeft);
    {
        auto lg = lane.withHeight(14.0f).withTrimmedRight(30.0f);
        auto item = [&](const String& t, Colour c) {
            auto r = lg.removeFromRight(52.0f);
            g.setColour(c);
            g.fillRoundedRectangle(r.getX(), r.getCentreY() - 2, 12, 4, 2);
            g.setColour(Cua::dim);
            g.drawText(t, r.withTrimmedLeft(17), Justification::centredLeft);
        };
        item("SUM", Cua::ink.withAlpha(0.7f));
        item("TOP", FzColours::top);
        item("SUB", FzColours::sub);
    }

    // well and the output's spectrogram behind everything
    g.setGradientFill(ColourGradient(Cua::well.interpolatedWith(Cua::raised, 0.3f), 0, p.getY(), Cua::well, 0, p.getBottom(), false));
    g.fillRect(p);
    g.saveState();
    g.reduceClipRegion(p.toNearestInt());
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.setOpacity(0.45f);
    g.drawImage(spectro.image(), p);
    g.setOpacity(1.0f);

    // grid
    for (float d : { 10.0f, 100.0f, 1000.0f, 10000.0f })
        for (int m = 2; m < 10; ++m) {
            const float f = d * (float) m;
            if (f < 20.0f || f > 20000.0f) continue;
            g.setColour(Cua::ink.withAlpha(0.03f));
            g.fillRect(Rectangle<float>(xOf(f), p.getY(), 1.0f, p.getHeight()));
        }
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
        g.setColour(Cua::ink.withAlpha(0.07f));
        g.fillRect(Rectangle<float>(xOf(f), p.getY(), 1.0f, p.getHeight()));
    }
    for (float db : { -24.0f, -48.0f, -72.0f }) {
        g.setColour(Cua::ink.withAlpha(0.05f));
        g.fillRect(Rectangle<float>(p.getX(), yOf(db), p.getWidth(), 1.0f));
    }
    cua::spec::freqTicks(g, xOf, p.getBottom());
    cua::spec::atmosGrid(g, p);

    // the bridge's band (where its harmonics of the sub land) and the crossover
    const auto& apv = proc.apvts;
    const float xo = apv.getRawParameterValue(FzIds::xover)->load();
    const float bridge = apv.getRawParameterValue(FzIds::bridge)->load();
    const float xx = xOf(xo);
    if (bridge > 0.5f) {
        const float b0 = xOf(0.8f * xo), b1 = xOf(jmin(5.0f * xo, 20000.0f));
        g.setGradientFill(ColourGradient(Cua::purple.withAlpha(0.02f), 0, p.getBottom(), Cua::purple.withAlpha(0.09f), 0, p.getY(), false));
        g.fillRect(Rectangle<float>(b0, p.getY(), b1 - b0, p.getHeight()));
        g.setColour(Cua::purpleHi.withAlpha(0.8f));
        g.setFont(Cua::mono(9.0f).withExtraKerningFactor(0.1f));
        g.drawText("BRIDGE", Rectangle<float>(b0 + 6, p.getBottom() - 16, b1 - b0 - 12, 12), Justification::centredRight);
    }

    if (specReady) {
        auto line = [&](const float* db) {
            Path path;
            Point<float> pts[kSpecPts];
            for (int i = 0; i < kSpecPts; ++i) pts[i] = { xPt(i), yOf(db[i]) };
            cua::spec::addSmooth(path, pts, kSpecPts);
            return path;
        };
        auto fillOf = [&](const Path& l) {
            Path f = l;
            f.lineTo(p.getRight(), p.getBottom());
            f.lineTo(p.getX(), p.getBottom());
            f.closeSubPath();
            return f;
        };
        const Path topL = line(sTop), subL = line(sSub), outL = line(sOut);
        const Path topF = fillOf(topL), subF = fillOf(subL);
        g.setColour(FzColours::top.withAlpha(cua::spec::fillAlpha(0.22f)));
        g.fillPath(topF);
        cua::spec::fadeDown(g, topF, p.getY() + p.getHeight() * 0.3f, p.getBottom(), 0.45f);
        g.setColour(FzColours::sub.withAlpha(cua::spec::fillAlpha(0.24f)));
        g.fillPath(subF);
        cua::spec::fadeDown(g, subF, p.getY() + p.getHeight() * 0.3f, p.getBottom(), 0.45f);
        g.setColour(Cua::ink.withAlpha(cua::spec::atmosphere() ? 0.3f : 0.5f));
        g.strokePath(outL, PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded));
        cua::spec::trace(g, topL, FzColours::top, 1.4f);
        cua::spec::trace(g, subL, FzColours::sub, 1.4f);
    }

    // crossover marker over the curves
    {
        Path l;
        l.startNewSubPath(xx, p.getY());
        l.lineTo(xx, p.getBottom());
        Path d;
        const float dashes[] = { 4.0f, 3.0f };
        PathStrokeType(1.2f).createDashedStroke(d, l, dashes, 2);
        g.setColour(Cua::ink.withAlpha(0.75f));
        g.fillPath(d);
        const String t = "XO " + String(roundToInt(xo)) + " Hz";
        g.setFont(Cua::mono(9.5f));
        const float tw = GlyphArrangement::getStringWidth(g.getCurrentFont(), t) + 10.0f;
        const auto chip = Rectangle<float>(xx + 5, p.getY() + 18, tw, 14);
        g.setColour(Cua::well.withAlpha(0.9f));
        g.fillRect(chip);
        g.setColour(Cua::ink);
        g.drawText(t, chip, Justification::centred);
    }
    if (!specReady) {
        g.setColour(Cua::faint);
        g.setFont(ChainedUpLookAndFeel::font(12.0f));
        g.drawText("the spectrum shows once audio plays", p, Justification::centred);
    }
    g.restoreState();

    // axis labels outside the plot
    g.setFont(Cua::mono(9.5f));
    g.setColour(Cua::dim);
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        g.drawText(f >= 1000.0f ? String((int) (f / 1000.0f)) + "k" : String((int) f), Rectangle<float>(xOf(f) - 20, p.getBottom() + 2, 40, 12), Justification::centred);
    for (float db : { -24.0f, -48.0f, -72.0f })
        g.drawText(String((int) db), Rectangle<float>(p.getRight() + 4, yOf(db) - 6, 28, 12), Justification::centredLeft);
}

void FzScope::paintCohesion(Graphics& g, Rectangle<float> box) {
    DropShadow(Cua::purpleLo.withAlpha(0.10f), 12, { 0, 3 }).drawForRectangle(g, box.toNearestInt());
    g.setColour(Cua::bg.withAlpha(0.94f));
    g.fillRoundedRectangle(box, Cua::kR);
    g.setColour(Cua::line);
    g.drawRoundedRectangle(box, Cua::kR, 1.0f);
    auto in = box.reduced(12, 8);
    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText("COHESION", in.removeFromTop(16), Justification::centredLeft);
    auto pct = [](float v) { return v < 0.0f ? String("--") : String(roundToInt(jmax(0.0f, v) * 100.0f)) + " %"; };
    auto big = in.removeFromTop(30);
    g.setColour(cohOut < 0.0f ? Cua::faint : Cua::ink);
    g.setFont(Cua::display(34.0f));
    g.drawText(pct(cohOut), big, Justification::centredLeft);
    g.setFont(ChainedUpLookAndFeel::font(11.0f));
    g.setColour(Cua::dim);
    g.drawText("was " + pct(cohIn), big, Justification::centredRight);
    // the bar: input marker, output fill
    auto bar = in.removeFromTop(14).withTrimmedTop(4).withHeight(6);
    g.setColour(Cua::track);
    g.fillRoundedRectangle(bar, 3.0f);
    if (cohOut >= 0.0f) {
        g.setColour(Cua::purple);
        g.fillRoundedRectangle(bar.withWidth(bar.getWidth() * jlimit(0.0f, 1.0f, cohOut)), 3.0f);
    }
    if (cohIn >= 0.0f) {
        g.setColour(Cua::ink);
        g.fillRect(bar.getX() + bar.getWidth() * jlimit(0.0f, 1.0f, cohIn) - 1.0f, bar.getY() - 2, 2.0f, bar.getHeight() + 4);
    }
    g.setFont(ChainedUpLookAndFeel::font(10.5f));
    g.setColour(Cua::faint);
    g.drawText("how closely sub and top move", in.removeFromTop(14), Justification::centredLeft);
}

// ------------------------------------------------------------------------------------ panel

FuzionPanel::FuzionPanel(FuzionAudioProcessor& p)
    : proc(p),
      presets(p.presetManager(), &p.undo),
      mode(p.apvts, FzIds::mode, { "bus", "layers" },
           "Bus: put FUZION on your bass group; it splits the sub and top at the crossover.\n"
           "Layers: put FUZION on the sub and send the mid/top bass to its sidechain (set that track to Sends Only so you don't hear it twice). "
           "Hearing each layer on its own makes ALIGN possible"),
      compress("COMPRESS", 2), link("LINK", 2), follow("FOLLOW", 2),
      autoRel("auto release", p.apvts, FzIds::autoRel, "Auto release: lets go faster after short hits and slower when it's holding down a lot"),
      xover("crossover", p.apvts, FzIds::xover, "Where the sub ends and the top begins. Use listen sub / top to set it by ear", 76),
      align(p),
      bind("BIND", 2), stereo("STEREO", 1),
      monoSub("mono sub", p.apvts, FzIds::monoSub, "Everything below the crossover is made mono"),
      scope(p),
      bypass("bypass", p.apvts, FzIds::bypass, "Bypass (in layers mode: the two layers simply added)"),
      autoGain("auto gain", p.apvts, FzIds::autoGain, "Keeps the output as loud as the input, so you judge the glue and not the level"),
      listen(p.apvts, FzIds::listen, { "both", "sub", "top" }, "Listen to the sub band or the top band alone, after FUZION's processing"),
      mix("mix", p.apvts, FzIds::mix, "Blend with the dry signal", 40),
      output("out", p.apvts, FzIds::output, "Output gain", 40) {
    addAndMakeVisible(finishPicker);
    setLookAndFeel(&lnf);

    compress.addKnob(std::make_unique<FzKnob>("threshold", p.apvts, FzIds::thresh, "Where compression starts. Both bands use the same threshold"));
    compress.addKnob(std::make_unique<FzKnob>("ratio", p.apvts, FzIds::ratio, "How hard it compresses above the threshold"));
    compress.addKnob(std::make_unique<FzKnob>("attack", p.apvts, FzIds::attack, "How fast it clamps down. Slower lets the front of each note through"));
    compress.addKnob(std::make_unique<FzKnob>("release", p.apvts, FzIds::release, "How fast it lets go"));
    compress.setHeader(&autoRel, 104);

    link.addKnob(std::make_unique<FzKnob>("link", p.apvts, FzIds::link,
                                          "0 %: sub and top are compressed separately. 100 %: both get exactly the same gain change, "
                                          "so their balance stays locked and they move as one"));
    link.addKnob(std::make_unique<FzKnob>("focus", p.apvts, FzIds::focus,
                                          "Who drives the linked compressor. Even: the whole bass, like a bus compressor (the sub's weight "
                                          "dominates). Toward top: the growl's rhythm drives it instead"));
    follow.addKnob(std::make_unique<FzKnob>("follow", p.apvts, FzIds::follow,
                                            "The sub takes the top's rhythm: when the growl gaps, chops or dips, the sub dips with it. "
                                            "It only ever turns the sub down"));
    follow.addKnob(std::make_unique<FzKnob>("smooth", p.apvts, FzIds::smooth, "How tightly the sub follows. Short for chops, longer for wobbles and swells"));

    bind.addKnob(std::make_unique<FzKnob>("bridge", p.apvts, FzIds::bridge,
                                          "Adds the sub's 2nd and 3rd harmonics in the gap just above the crossover, plus light saturation "
                                          "of the sum, so the two layers share a voice"));
    bind.addKnob(std::make_unique<FzKnob>("glue", p.apvts, FzIds::glue,
                                          "A gentle bus compressor on the finished bass. It sets its own threshold from the level, and "
                                          "listens above the crossover so the sub doesn't pump it"));
    stereo.addKnob(std::make_unique<FzKnob>("taper", p.apvts, FzIds::taper,
                                            "The top's width fades in over this many octaves above the crossover, instead of switching on, "
                                            "so there's no jump between a mono sub and a wide top"));
    stereo.setHeader(&monoSub, 92);

    for (auto* c : std::initializer_list<Component*> { &presets, &mode, &compress, &link, &follow, &xover, &align, &bind, &stereo, &scope,
                                                       &bypass, &autoGain, &listen, &mix, &output })
        addAndMakeVisible(c);

    setSize(kWidth, kHeight);
    timerCallback();
    startTimerHz(20);
}

FuzionPanel::~FuzionPanel() { setLookAndFeel(nullptr); }

void FuzionPanel::timerCallback() {
    // the sidechain warning in the header: redraw only when it changes
    const int warning = !proc.layersMode() || proc.meters().sidechainSignal.load() ? 0 : proc.sidechainConnected() ? 1 : 2;
    if (warning != shownWarning) {
        shownWarning = warning;
        repaint(0, 0, getWidth(), 60);
    }

    // group parameter moves into one undo step once they settle
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 8) { proc.undo.beginNewTransaction(); quietTicks = 0; lastUndoCount = 0; return; }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

void FuzionPanel::paint(Graphics& g) {
    Cua::paintChassis(g, getLocalBounds(), 250);
    Cua::paintBrand(g, "FUZION", "sub + top bass glue", 20.0f, 250);

    // right column
    const int rx = getWidth() - 16 - 212;
    g.setColour(Cua::side);
    g.fillRoundedRectangle(Rectangle<float>((float) rx - 8, 60, 228, (float) getHeight() - 60 - 16), Cua::kR);
    // maker mark at the bottom of the sidebar
    Cua::paintMakerMark(g, Rectangle<float>(16.0f, (float) getHeight() - 46.0f, 250.0f - 32.0f, 30.0f));

    g.setColour(Cua::dim);
    g.setFont(ChainedUpLookAndFeel::caption());
    g.drawText("LISTEN", rx + 4, 548, 200, 16, Justification::centredLeft);

    g.setColour(Cua::line);
    g.drawRoundedRectangle(scope.getBounds().toFloat().expanded(1.0f), Cua::kR, 1.0f);

    if (proc.layersMode() && !proc.meters().sidechainSignal.load()) {
        g.setColour(Cua::warn);
        g.setFont(ChainedUpLookAndFeel::font(11.5f));
        const String msg = proc.sidechainConnected() ? "layers: nothing on the sidechain yet - send it your top bass"
                                                     : "layers: route your top bass to FUZION's sidechain";
        g.drawText(msg, Rectangle<float>((float) getWidth() - 16 - 360, 45, 360, 13), Justification::centredRight);
    }
}

void FuzionPanel::resized() {
    finishPicker.setBounds(cua::FinishPicker::boundsFor(250));
    const int W = getWidth(), H = getHeight();
    // sidebar (keeps its design size)
    compress.setBounds(14, 72, 222, 226);
    link.setBounds(14, 306, 222, 132);
    follow.setBounds(14, 446, 222, 132);

    presets.setBounds(266, 16, presets.preferredWidth(), 30);
    mode.setBounds(W - 16 - 140, 16, 140, 28);

    // right column
    const int rx = W - 16 - 212;
    xover.setBounds(rx + 4, 70, 204, 28);
    align.setBounds(rx, 106, 212, 150);
    bind.setBounds(rx, 264, 212, 132);
    stereo.setBounds(rx, 404, 212, 132);
    listen.setBounds(rx, 568, 212, 28);

    // the display and the bottom bar take the spare room
    const int by = H - 16 - 30;
    scope.setBounds(266, 60, rx - 16 - 266, by - 12 - 60);
    bypass.setBounds(266, by, 84, 30);
    autoGain.setBounds(358, by, 98, 30);
    output.setBounds(scope.getRight() - 118, by, 118, 30);
    mix.setBounds(output.getX() - 8 - 118, by, 118, 30);
}

// ------------------------------------------------------------------------------------ editor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800; // the height follows the design proportions
} // namespace

// Same resizing rules as the other Chained Up Audio plug-ins.
FuzionEditor::FuzionEditor(FuzionAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = FuzionPanel::kWidth, h = FuzionPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) { w = savedW; h = cua::heightFor(savedW, FuzionPanel::kWidth, FuzionPanel::kHeight); }
    cua::lockAspect(*this, FuzionPanel::kWidth, FuzionPanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void FuzionEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) FuzionPanel::kWidth, (float) getHeight() / (float) FuzionPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, roundToInt((float) getWidth() / scale), roundToInt((float) getHeight() / scale));
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
