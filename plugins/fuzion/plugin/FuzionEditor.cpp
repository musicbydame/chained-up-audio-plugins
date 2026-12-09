#include "FuzionEditor.h"
#include "ChainedUpWindow.h"

using namespace juce;

// ------------------------------------------------------------------------------------ scope

namespace {
constexpr double kWindowSeconds = 2.0;
constexpr int kDeckY = 506;
} // namespace

FzScope::FzScope(FuzionAudioProcessor& p) : proc(p) {
    setOpaque(false);
    setInterceptsMouseClicks(false, false);
}

Rectangle<float> FzScope::plot() const {
    return getLocalBounds().toFloat().withTrimmedLeft(16.0f).withTrimmedRight(16.0f).withTrimmedTop(38.0f).withTrimmedBottom(12.0f);
}

int FzScope::framesShown() const {
    return jlimit(16, kCap, (int) (kWindowSeconds * proc.sampleRateNow() / fuzion::Engine::kScopeStride));
}

// Once per screen refresh (capped at 60 Hz by VBlank60). Easing uses elapsed time so meters and
// zoom move at the same speed on 60, 120 or 180 Hz displays.
void FzScope::tick(double now) {
    const float dt = now > 0.0 && lastTick > 0.0 ? (float) jlimit(0.0, 0.1, now - lastTick) : -1.0f; // -1: jump (snapshot)
    lastTick = now;
    auto k = [dt](float tau) { return dt < 0.0f ? 1.0f : 1.0f - std::exp(-dt / tau); };

    int got = 0;
    for (;;) {
        const int room = kCap - head, n = proc.popScope(ring.data() + head, room);
        head = (head + n) % kCap;
        got += n;
        if (n < room) break;
    }
    filled = jmin(kCap, filled + got);
    // A host that is stopped still sends blocks, so frames keep arriving. Once every frame in view
    // is the same (silence, gains settled), scrolling draws the identical picture.
    static_assert(sizeof(fuzion::ScopeFrame) == 11 * sizeof(float));
    for (int i = jmin(got, kCap); i > 0; --i) {
        const auto* a = &ring[(size_t) ((head - i + kCap) % kCap)].subMin;
        const auto* b = &ring[(size_t) ((head - i - 1 + kCap) % kCap)].subMin;
        bool same = true;
        for (int j = 0; j < 11 && same; ++j) same = std::abs(a[j] - b[j]) < 1e-5f;
        stillRun = same ? jmin(stillRun + 1, kCap) : 0;
    }
    const auto& m = proc.meters();
    const float oldCohIn = cohIn, oldCohOut = cohOut;
    auto ease = [&](float& shown, float v) { shown = v < 0.0f ? v : (shown < 0.0f ? v : shown + (v - shown) * k(0.2f)); };
    ease(cohIn, m.cohesionIn.load());
    ease(cohOut, m.cohesionOut.load());

    // vertical zoom: loudest peak in view fills ~90% of the lane; zooms out fast, in slowly
    const int frames = jmin(filled, framesShown());
    float peak = 1e-4f;
    for (int i = 0; i < frames; ++i) {
        const auto& f = ring[(size_t) ((head - 1 - i + kCap) % kCap)];
        peak = jmax(peak, std::abs(f.subMin), std::abs(f.subMax),
                    jmax(std::abs(f.topMin), std::abs(f.topMax), std::abs(f.subInMax), std::abs(f.topInMax)));
    }
    const float want = 0.9f / peak;
    const float oldScale = scale;
    scale = scale <= 0.0f ? want : scale + (want - scale) * k(want < scale ? 0.06f : 0.55f);
    const bool specMoved = updateSpectrum(dt);
    // nothing visibly new and zoom settled: keep the last picture without burning CPU
    const bool wavesMoved = got > 0 && stillRun < frames;
    const bool cohMoved = std::abs(cohIn - oldCohIn) > 1e-3f || std::abs(cohOut - oldCohOut) > 1e-3f;
    if (wavesMoved || specMoved || cohMoved || dt < 0.0f || std::abs(scale - oldScale) > 1e-3f * scale)
        repaint();
}

// Crossover spectrum: reads the engine's band tap (copies of audio written after output).
bool FzScope::updateSpectrum(float dt) {
    using Tap = fuzion::BandTap;
    constexpr int fftN = cua::RingSpectrum::kFft, hop = cua::RingSpectrum::kHop;
    const auto& tap = proc.bandTap();
    const double fs = proc.sampleRateNow();
    const long long now = tap.written.load(std::memory_order_acquire);
    if (now < fftN) return false;
    if (now == lastWritten && specReady && dt >= 0.0f) return false;
    lastWritten = now;
    const long long oldest = now - Tap::kSize + fftN + hop;
    if (specPos < 0 || specPos < oldest || specPos > now) specPos = jmax(oldest, now - (long long) kSpecRows * hop);
    float row[kSpecPts];
    bool moved = false;
    for (int added = 0; specPos + hop <= now && added < kSpecRows; ++added) {
        specPos += hop;
        analyzer.analyse(tap.out.data(), Tap::kMask, specPos, fs, row);
        moved = spectro.push(row, kSpecPts) || moved;
    }
    analyzer.analyse(tap.sub.data(), Tap::kMask, now, fs, tSub);
    analyzer.analyse(tap.top.data(), Tap::kMask, now, fs, tTop);
    analyzer.analyse(tap.out.data(), Tap::kMask, now, fs, tOut);
    const bool jump = !specReady || dt < 0.0f;
    cua::easeSpectrum(sSub, tSub, kSpecPts, jmax(dt, 0.0f), jump);
    cua::easeSpectrum(sTop, tTop, kSpecPts, jmax(dt, 0.0f), jump);
    cua::easeSpectrum(sOut, tOut, kSpecPts, jmax(dt, 0.0f), jump);
    specReady = true;
    // lines: a visible step is 0.05 dB; below the plot floor (-96 dB) everything looks the same
    specGate.begin();
    for (const float* s : { sSub, sTop, sOut }) specGate.track(s, kSpecPts, 0.05f, -97.0f);
    return specGate.end() || moved || jump;
}

void FzScope::paint(Graphics& g) {
    const auto a = plot();
    auto waves = a.withHeight(a.getHeight() * 0.35f);
    auto spectrum = a.withTrimmedTop(waves.getHeight() + 14.0f).withHeight(a.getHeight() * 0.39f);
    auto gains = a.withTrimmedTop(spectrum.getBottom() - a.getY() + 10.0f);

    Cua::paintLegend(g, 12.0f, 8.0f, { { Cua::alt, "Sub (phase locked)" }, { Cua::ink, "Top bass" } });

    paintWaves(g, waves);
    paintSpectrum(g, spectrum);
    paintGains(g, gains);
    paintCohesion(g, Rectangle<float>((float) getWidth() - 176.0f, 40.0f, 152.0f, 83.0f));
}

void FzScope::paintWaves(Graphics& g, Rectangle<float> lane) {
    const int frames = jmin(filled, framesShown()), total = framesShown();
    const int w = (int) lane.getWidth();
    if (w <= 0) return;
    const float mid = lane.getCentreY(), half = lane.getHeight() * 0.5f;

    g.setColour(Cua::ink.withAlpha(0.06f));
    g.drawHorizontalLine((int) mid, lane.getX(), lane.getRight());
    g.setColour(Cua::ink.withAlpha(0.035f));
    for (int s = 1; s < (int) kWindowSeconds * 4; ++s) {
        const float x = lane.getX() + lane.getWidth() * (float) s / (float) (kWindowSeconds * 4);
        g.drawVerticalLine((int) x, lane.getY(), lane.getBottom());
    }

    auto band = [&](auto getMin, auto getMax, Colour fillTop, Colour fillBot, Colour edge, float strokeW) {
        cua::spec::Envelope env(0.5f, 0.8f);
        Path top;
        bool started = false;
        for (int x = 0; x < w; ++x) {
            const int f0 = (int) ((double) x / w * total), f1 = jmax(f0 + 1, (int) ((double) (x + 1) / w * total));
            float lo = 0, hi = 0;
            bool any = false;
            for (int k = f0; k < f1; ++k) {
                const int age = total - 1 - k;
                if (age >= frames) continue;
                const auto& f = ring[(size_t) ((head - 1 - age + kCap) % kCap)];
                lo = any ? jmin(lo, getMin(f)) : getMin(f);
                hi = any ? jmax(hi, getMax(f)) : getMax(f);
                any = true;
            }
            if (!any) { env.gap(); continue; }
            const float yTop = mid - jlimit(-1.0f, 1.0f, hi * scale) * half;
            const float yBot = mid - jlimit(-1.0f, 1.0f, lo * scale) * half;
            const float cx = lane.getX() + (float) x + 0.5f;
            env.add(cx, yTop, yBot);
            if (!started) { top.startNewSubPath(cx, yTop); started = true; }
            else top.lineTo(cx, yTop);
        }
        const Path envPath = env.done();
        if (!fillTop.isTransparent()) {
            g.setGradientFill(ColourGradient(fillTop, 0.0f, lane.getY(), fillBot, 0.0f, lane.getBottom(), false));
            g.fillPath(envPath);
        }
        if (!edge.isTransparent() && started) {
            g.setColour(edge);
            g.strokePath(top, PathStrokeType(strokeW, PathStrokeType::curved, PathStrokeType::rounded));
        }
    };

    using F = const fuzion::ScopeFrame&;
    band([](F f) { return f.subInMin; }, [](F f) { return f.subInMax; },
         Cua::purple.withAlpha(0.12f), Cua::purpleLo.withAlpha(0.06f), Colours::transparentBlack, 0.0f);
    band([](F f) { return f.topInMin; }, [](F f) { return f.topInMax; },
         Cua::ink.withAlpha(0.08f), Cua::ink.withAlpha(0.03f), Colours::transparentBlack, 0.0f);
    band([](F f) { return f.subMin; }, [](F f) { return f.subMax; },
         Cua::purple.withAlpha(0.36f), Cua::purpleLo.withAlpha(0.16f), Cua::purpleHi.withAlpha(0.92f), 1.4f);
    band([](F f) { return f.topMin; }, [](F f) { return f.topMax; },
         Cua::ink.withAlpha(0.10f), Cua::ink.withAlpha(0.04f), Cua::ink.withAlpha(0.55f), 1.0f);
}

void FzScope::paintSpectrum(Graphics& g, Rectangle<float> lane) {
    constexpr float kTop = -6.0f, kBottom = -96.0f;
    const auto p = lane.withTrimmedTop(16.0f).withTrimmedBottom(15.0f).withTrimmedRight(30.0f);
    const float lmin = std::log(cua::RingSpectrum::kMinHz), lspan = std::log(cua::RingSpectrum::kMaxHz) - lmin;
    auto xOf = [&](float hz) { return p.getX() + (std::log(jmax(hz, 1.0f)) - lmin) / lspan * p.getWidth(); };
    auto yOf = [&](float db) { return p.getY() + (kTop - jlimit(kBottom, kTop, db)) / (kTop - kBottom) * p.getHeight(); };
    auto xPt = [&](int i) { return p.getX() + (float) i / (float) (kSpecPts - 1) * p.getWidth(); };

    // section caption
    g.setFont(Cua::css(9.5f, 600, 0.08f));
    g.setColour(Cua::faint);
    g.drawText("CROSSOVER + HARMONIC BRIDGE", lane.withHeight(14.0f), Justification::centredLeft, false);

    g.saveState();
    g.reduceClipRegion(p.toNearestInt());
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.setOpacity(0.28f);
    g.drawImage(spectro.image(), p);
    g.setOpacity(1.0f);

    // grid
    for (float d : { 10.0f, 100.0f, 1000.0f, 10000.0f })
        for (int m = 2; m < 10; ++m) {
            const float f = d * (float) m;
            if (f < 20.0f || f > 20000.0f) continue;
            g.setColour(Cua::ink.withAlpha(0.025f));
            g.fillRect(Rectangle<float>(xOf(f), p.getY(), 1.0f, p.getHeight()));
        }
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f }) {
        g.setColour(Cua::ink.withAlpha(0.06f));
        g.fillRect(Rectangle<float>(xOf(f), p.getY(), 1.0f, p.getHeight()));
    }
    for (float db : { -24.0f, -48.0f, -72.0f }) {
        g.setColour(Cua::ink.withAlpha(0.05f));
        g.fillRect(Rectangle<float>(p.getX(), yOf(db), p.getWidth(), 1.0f));
    }
    cua::spec::freqTicks(g, xOf, p.getBottom());
    cua::spec::atmosGrid(g, p);

    // harmonic bridge band and crossover
    const auto& apv = proc.apvts;
    const float xo = apv.getRawParameterValue(FzIds::xover)->load();
    const float bridge = apv.getRawParameterValue(FzIds::bridge)->load();
    const float xx = xOf(xo);
    if (bridge > 0.5f) {
        const float b0 = xOf(0.8f * xo), b1 = xOf(jmin(5.0f * xo, 20000.0f));
        g.setGradientFill(ColourGradient(Cua::purple.withAlpha(0.02f), 0, p.getBottom(), Cua::purple.withAlpha(0.09f), 0, p.getY(), false));
        g.fillRect(Rectangle<float>(b0, p.getY(), b1 - b0, p.getHeight()));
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
        g.setGradientFill(ColourGradient(Cua::dim.withAlpha(0.22f), 0.0f, p.getY(), Colours::transparentBlack, 0.0f, p.getBottom(), false));
        g.fillPath(topF);
        g.setGradientFill(ColourGradient(Cua::purple.withAlpha(0.38f), 0.0f, p.getY(), Cua::purpleLo.withAlpha(0.04f), 0.0f, p.getBottom(), false));
        g.fillPath(subF);
        g.setColour(Cua::ink.withAlpha(0.26f));
        g.strokePath(outL, PathStrokeType(1.0f, PathStrokeType::curved, PathStrokeType::rounded));
        cua::spec::trace(g, topL, Cua::dim, 1.2f);
        cua::spec::trace(g, subL, Cua::purpleHi, 1.5f);
    }

    // crossover marker line + chip
    {
        g.setColour(Cua::ink.withAlpha(0.38f));
        g.fillRect(Rectangle<float>(xx, p.getY(), 1.0f, p.getHeight()));
        const String t = "XO " + String(roundToInt(xo)) + " Hz";
        const auto f = Cua::css(9.5f, 500);
        g.setFont(f);
        const float tw = GlyphArrangement::getStringWidth(f, t) + 12.0f;
        const auto chip = Rectangle<float>(xx + 6.0f, p.getY() + 6.0f, tw, 18.0f);
        g.setColour(Cua::well.withAlpha(0.92f));
        g.fillRoundedRectangle(chip, 3.0f);
        g.setColour(Cua::seam);
        g.drawRoundedRectangle(chip.reduced(0.5f), 3.0f, 1.0f);
        g.setColour(Cua::ink);
        g.drawText(t, chip, Justification::centred, false);
    }
    g.restoreState();

    // axis labels outside the plot
    g.setFont(Cua::css(9.5f, 500));
    g.setColour(Cua::faint);
    for (float f : { 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f })
        g.drawText(f >= 1000.0f ? String((int) (f / 1000.0f)) + "k" : String((int) f),
                   Rectangle<float>(xOf(f) - 20.0f, p.getBottom() + 3.0f, 40.0f, 12.0f), Justification::centred, false);
    for (float db : { -24.0f, -48.0f, -72.0f })
        g.drawText(String((int) db), Rectangle<float>(p.getRight() + 4.0f, yOf(db) - 6.0f, 26.0f, 12.0f), Justification::centredLeft, false);
}

void FzScope::paintGains(Graphics& g, Rectangle<float> lane) {
    constexpr float kRange = 24.0f;
    g.setFont(Cua::css(9.5f, 600, 0.08f));
    g.setColour(Cua::faint);
    g.drawText("GAIN REDUCTION", lane.removeFromTop(15.0f), Justification::centredLeft, false);

    const auto box = lane.withTrimmedTop(2.0f);
    const int frames = jmin(filled, framesShown()), total = framesShown();
    const int w = (int) box.getWidth();
    if (w <= 0 || box.getHeight() <= 2.0f) return;
    auto yOf = [&](float db) { return box.getY() + 6.0f + (box.getHeight() - 10.0f) * jlimit(0.0f, 1.0f, -db / kRange); };

    g.setColour(Cua::well.withAlpha(0.55f));
    g.fillRoundedRectangle(box, 4.0f);
    g.setColour(Cua::seam);
    g.drawRoundedRectangle(box.reduced(0.5f), 4.0f, 1.0f);

    g.saveState();
    Path clip;
    clip.addRoundedRectangle(box.reduced(1.0f), 3.0f);
    g.reduceClipRegion(clip);

    for (float db : { 0.0f, -6.0f, -12.0f, -18.0f }) {
        g.setColour(Cua::ink.withAlpha(db == 0.0f ? 0.14f : 0.04f));
        g.drawHorizontalLine((int) yOf(db), box.getX(), box.getRight());
    }

    const float y0 = yOf(0.0f);
    auto line = [&](auto get, Colour c, float thick, bool fill) {
        Path p;
        bool started = false;
        float lastX = 0.0f;
        for (int x = 0; x < w; x += 2) {
            const int k = (int) ((double) x / w * total), age = total - 1 - k;
            if (age >= frames) continue;
            const auto& f = ring[(size_t) ((head - 1 - age + kCap) % kCap)];
            const float px = box.getX() + (float) x, py = yOf(get(f));
            if (!started) {
                p.startNewSubPath(px, fill ? y0 : py);
                if (fill) p.lineTo(px, py);
                started = true;
            } else {
                p.lineTo(px, py);
            }
            lastX = px;
        }
        if (!started) return;
        if (fill) {
            p.lineTo(lastX, y0);
            p.closeSubPath();
            g.setGradientFill(ColourGradient(c.withAlpha(0.06f), 0.0f, y0, c.withAlpha(0.24f), 0.0f, box.getBottom(), false));
            g.fillPath(p);
        } else {
            g.setColour(c);
            g.strokePath(p, PathStrokeType(thick, PathStrokeType::curved, PathStrokeType::rounded));
        }
    };

    using F = const fuzion::ScopeFrame&;
    line([](F f) { return f.subGainDb; }, Cua::purple, 0.0f, true);
    line([](F f) { return f.glueDb; }, Cua::shade.withAlpha(0.45f), 1.0f, false);
    line([](F f) { return f.topGainDb; }, Cua::dim.withAlpha(0.75f), 1.2f, false);
    line([](F f) { return f.subGainDb; }, Cua::purpleHi.withAlpha(0.88f), 1.4f, false);
    g.restoreState();
}

void FzScope::paintCohesion(Graphics& g, Rectangle<float> box) {
    DropShadow(Colours::black.withAlpha(0.45f), 14, { 0, 4 }).drawForRectangle(g, box.toNearestInt());
    g.setColour(Cua::chassis.withAlpha(0.90f));
    g.fillRoundedRectangle(box, 6.0f);
    g.setColour(Cua::seam);
    g.drawRoundedRectangle(box.reduced(0.5f), 6.0f, 1.0f);
    g.setColour(Colours::white.withAlpha(0.06f));
    g.fillRect(box.reduced(6.0f, 0.0f).withHeight(1.0f));

    auto in = box.reduced(17.0f, 15.0f);
    g.setColour(Cua::faint);
    g.setFont(Cua::css(9.5f, 600, 0.10f));
    g.drawText("COHESION", in.removeFromTop(12.0f), Justification::centredLeft, false);

    in.removeFromTop(5.0f);
    const String pct = cohOut < 0.0f ? String("--") : String(roundToInt(jlimit(0.0f, 1.0f, cohOut) * 100.0f)) + "%";
    g.setColour(cohOut < 0.0f ? Cua::faint : Cua::ink);
    g.setFont(Cua::css(24.0f, 500));
    g.drawText(pct, in.removeFromTop(26.0f), Justification::centredLeft, false);

    in.removeFromTop(8.0f);
    const auto rail = in.withHeight(4.0f);
    g.setColour(Cua::well);
    g.fillRoundedRectangle(rail, 2.0f);
    g.setColour(Cua::seam);
    g.drawRoundedRectangle(rail.reduced(0.5f), 2.0f, 1.0f);
    if (cohOut >= 0.0f) {
        const float fw = (rail.getWidth() - 2.0f) * jlimit(0.0f, 1.0f, cohOut);
        if (fw > 0.5f) {
            const auto fill = Rectangle<float>(rail.getX() + 1.0f, rail.getY() + 1.0f, fw, 2.0f);
            g.setGradientFill(ColourGradient(Cua::purple, fill.getX(), 0.0f, Cua::purpleHi, fill.getRight(), 0.0f, false));
            g.fillRoundedRectangle(fill, 1.0f);
        }
    }
}

// ------------------------------------------------------------------------------------ panel

FuzionPanel::FuzionPanel(FuzionAudioProcessor& p)
    : proc(p),
      presets(p.presetManager(), &p.undo),
      mode(p.apvts, FzIds::mode, { "Bus", "Layers" }),
      scope(p),
      listen(p.apvts, FzIds::listen, { "Both", "Sub", "Top" }, true),
      leds(p.outLevel) {
    auto& s = proc.apvts;

    // header
    xover.attach(s, FzIds::xover);
    xover.slider.setTooltip("Crossover frequency: where the sub ends and the top begins");
    const String modeTip = "Bus: put FUZION on your bass group; it splits sub and top at the crossover.\n"
                           "Layers: put FUZION on the sub and send the top bass to its sidechain for phase alignment.";
    mode.setTooltip(modeTip);
    for (auto* t : mode.tabs) t->setTooltip(modeTip);

    // Compress
    autoRel.attach(s, FzIds::autoRel);
    autoRel.setTooltip("Auto release: lets go faster after short hits and slower when holding down sustained notes");
    thresh.attach(s, FzIds::thresh);
    thresh.slider.setTooltip("Where compression starts. Both bands share the same threshold");
    ratio.attach(s, FzIds::ratio);
    ratio.slider.setTooltip("How hard it compresses above the threshold");
    attack.attach(s, FzIds::attack);
    attack.slider.setTooltip("How fast it clamps down. Slower lets the front of each note through");
    release.attach(s, FzIds::release);
    release.slider.setTooltip("How fast it lets go");

    // Link & Follow
    link.attach(s, FzIds::link);
    link.slider.setTooltip("0%: sub and top compress separately. 100%: both get identical gain change so their balance stays locked");
    follow.attach(s, FzIds::follow);
    follow.slider.setTooltip("The sub takes the top's rhythm: when the growl gaps or dips, the sub dips with it");

    // Align & Bind
    autoPhase.setClickingTogglesState(true);
    autoPhase.setTooltip("Listen to both layers and automatically lock the sub phase rotation (Layers mode)");
    autoPhase.onClick = [this] {
        if (autoPhase.getToggleState()) {
            if (proc.layersMode()) autoPhasePending = !proc.autoAlign();
            else autoPhasePending = true;
        } else {
            autoPhasePending = false;
        }
        updateRotateState();
    };
    rotate.attach(s, FzIds::align);
    rotate.slider.setTooltip("Rotates the sub layer's phase against the top layer (Layers mode)");
    bridge.attach(s, FzIds::bridge);
    bridge.slider.setTooltip("Adds the sub's 2nd and 3rd harmonics above the crossover plus light saturation so both layers share a voice");
    glue.attach(s, FzIds::glue);
    glue.slider.setTooltip("Gentle bus compression on the finished bass, listening above the crossover so the sub doesn't pump it");

    // Stereo
    monoSub.attach(s, FzIds::monoSub);
    monoSub.setTooltip("Everything below the crossover is summed to mono");
    taper.attach(s, FzIds::taper);
    taper.slider.setTooltip("The top's stereo width fades in over this many octaves above the crossover");
    const String listenTip = "Monitor both bands, the sub band alone, or the top band alone";
    listen.setTooltip(listenTip);
    for (auto* t : listen.tabs) t->setTooltip(listenTip);

    // Footer
    bypass.attach(s, FzIds::bypass);
    bypass.setTooltip("Bypass (in Layers mode: the two layers simply added)");
    autoGain.attach(s, FzIds::autoGain);
    autoGain.setTooltip("Keeps the output as loud as the input, so you judge the glue and not the level");
    mix.attach(s, FzIds::mix);
    mix.slider.setTooltip("Parallel blend with the dry signal");
    output.attach(s, FzIds::output);
    output.slider.setTooltip("Output gain");

    for (Component* c : std::initializer_list<Component*> {
             &presets, &xover, &mode, &scope,
             &autoRel, &thresh, &ratio, &attack, &release,
             &link, &follow,
             &autoPhase, &rotate, &bridge, &glue,
             &monoSub, &taper, &listen,
             &bypass, &autoGain, &mix, &output, &leds })
        addAndMakeVisible(c);

    setLookAndFeel(&lnf); // after children exist so they all pick it up
    updateRotateState();
    setSize(kWidth, kHeight);
    startTimerHz(20);
}

FuzionPanel::~FuzionPanel() {
    stopTimer();
    setLookAndFeel(nullptr);
}

void FuzionPanel::updateRotateState() {
    const bool dim = !proc.layersMode() || autoPhase.getToggleState();
    if (!rotateStateInit || dim != lastRotateDimmed) {
        rotateStateInit = true;
        lastRotateDimmed = dim;
        rotate.setEnabled(!dim);
    }
}

void FuzionPanel::refresh() {
    updateRotateState();
    scope.tick();
    repaint();
}

void FuzionPanel::timerCallback() {
    updateRotateState();
    if (autoPhasePending && autoPhase.getToggleState() && proc.layersMode())
        if (proc.autoAlign()) autoPhasePending = false;

    // group parameter moves into one undo step once they settle
    const int n = proc.undo.getNumActionsInCurrentTransaction();
    if (n > 0 && n == lastUndoCount) {
        if (++quietTicks > 8) {
            proc.undo.beginNewTransaction();
            quietTicks = 0;
            lastUndoCount = 0;
            return;
        }
    } else {
        quietTicks = 0;
    }
    lastUndoCount = n;
}

void FuzionPanel::paint(Graphics& g) {
    chrome.paint(g, getLocalBounds(), [this](Graphics& g) {
        Cua::studio::paintChassis(g, getLocalBounds(), kDeckY);
        Cua::studio::paintBrand(g, "FUZION");
        Cua::paintDisplayWell(g, aperture.toFloat());

        // control deck module titles & vertical seams (exact Studio V5 coordinates)
        Cua::studio::paintModuleTitle(g, "Compress", 16.0f, 519.0f);
        Cua::studio::paintSeam(g, Rectangle<float>(352.0f, 523.0f, 2.0f, 157.0f));
        Cua::studio::paintModuleTitle(g, "Link & Follow", 370.0f, 519.0f);
        Cua::studio::paintSeam(g, Rectangle<float>(550.0f, 523.0f, 2.0f, 157.0f));
        Cua::studio::paintModuleTitle(g, "Align & Bind", 568.0f, 519.0f);
        Cua::studio::paintSeam(g, Rectangle<float>(832.0f, 523.0f, 2.0f, 157.0f));
        Cua::studio::paintModuleTitle(g, "Stereo", 850.0f, 519.0f);

        // MONITOR caption above the quiet Segmented rocker in Stereo
        g.setColour(Cua::faint);
        g.setFont(Cua::css(9.5f, 500, 0.08f));
        g.drawText("MONITOR", Rectangle<float>(914.0f, 597.0f, 230.0f, 13.0f), Justification::centredLeft, false);

        Cua::studio::paintFooterBrand(g, getLocalBounds());
    });
}

void FuzionPanel::resized() {
    // header (48 px)
    presets.setBounds(282, 10, presets.preferredWidth(), 28);
    const int modeW = mode.preferredWidth(false);
    mode.setBounds(getWidth() - Cua::studio::kPad - modeW, 10, modeW, 28);
    xover.setBounds(mode.getX() - 8 - 132, 12, 132, 24);

    // visual stage
    aperture = { 16, 60, 1128, 434 };
    scope.setBounds(aperture.reduced(1));

    // control deck: Compress
    autoRel.setBounds(255, 519, 81, 24);
    thresh.setBounds(16, 580, 74, 80);
    ratio.setBounds(98, 580, 74, 80);
    attack.setBounds(180, 580, 74, 80);
    release.setBounds(262, 580, 74, 80);

    // control deck: Link & Follow
    link.setBounds(370, 580, 78, 80);
    follow.setBounds(456, 580, 78, 80);

    // control deck: Align & Bind
    autoPhase.setBounds(722, 519, 94, 24);
    rotate.setBounds(568, 580, 77, 80);
    bridge.setBounds(653, 580, 77, 80);
    glue.setBounds(739, 580, 77, 80);

    // control deck: Stereo
    monoSub.setBounds(1058, 519, 86, 24);
    taper.setBounds(850, 580, 48, 80);
    listen.setBounds(914, 618, 230, 24);

    // footer (40 px)
    cua::ui::layoutFooter(*this, { &bypass, &autoGain }, { &mix, &output }, &leds);
}

// ------------------------------------------------------------------------------------ editor (scaling shell)

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 800; // height follows the design proportions
} // namespace

FuzionEditor::FuzionEditor(FuzionAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = FuzionPanel::kWidth, h = FuzionPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW >= kMinW && savedH > 0) {
        w = savedW;
        h = cua::heightFor(savedW, FuzionPanel::kWidth, FuzionPanel::kHeight);
    }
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
