#include "FuzionEditor.h"
#include "ChainedUpWindow.h"
#include "CuaV6Data.h"

using namespace juce;
namespace v6 = cua::v6;

// ------------------------------------------------------------------------------------ scope

namespace {
constexpr double kWindowSeconds = 2.0;
constexpr float kSpectrumTop = -6.0f, kSpectrumBottom = -96.0f;
float sstep(float a, float b, float x) { const float t = jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3 - 2 * t); }

float frequencyX(Rectangle<float> plot, double hz) {
    return plot.getX() + (float) (std::log10(hz / 20.0) / 3.0) * plot.getWidth();
}

float spectrumY(Rectangle<float> plot, float db) {
    return plot.getY() + (kSpectrumTop - jlimit(kSpectrumBottom, kSpectrumTop, db))
                       / (kSpectrumTop - kSpectrumBottom) * plot.getHeight();
}

float gainY(Rectangle<float> plot, float db) {
    return plot.getY() + 6.0f + (plot.getHeight() - 10.0f) * jlimit(0.0f, 1.0f, -db / 24.0f);
}
} // namespace

FzScope::FzScope(FuzionAudioProcessor& p) : proc(p) {
    setOpaque(false);
    setInterceptsMouseClicks(false, false);
}

Rectangle<float> FzScope::wavesArea() const { return { 20, 39, (float) getWidth() - 40, 132 }; }
Rectangle<float> FzScope::spectrumArea() const { return { 20, 205, (float) getWidth() - 66, 112 }; }
Rectangle<float> FzScope::gainsArea() const { return { 20, 366, (float) getWidth() - 40, 52 }; }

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
    const float crossover = proc.apvts.getRawParameterValue(FzIds::xover)->load();
    const float bridge = proc.apvts.getRawParameterValue(FzIds::bridge)->load();
    const bool markersMoved = std::abs(crossover - lastCrossover) > 1.0e-3f || std::abs(bridge - lastBridge) > 1.0e-3f;
    lastCrossover = crossover;
    lastBridge = bridge;

    if (dt < 0.0f) {
        repaint();
        return;
    }
    if (wavesMoved || std::abs(scale - oldScale) > 1e-3f * scale)
        repaint(wavesArea().getSmallestIntegerContainer());
    if (wavesMoved)
        repaint(gainsArea().getSmallestIntegerContainer());
    // the spectrum at UMBRA's rate: 60 fps while it moves fast, else 30 (the waves keep scrolling at 60)
    specPending = specPending || specMoved || markersMoved;
    const bool specFast = specRate.fps(now, specGate.motion() > 10.0f || markersMoved) > 30.0;
    if (specPending && (specFast || now - lastSpecPaint > 1.0 / 30.0 - 0.004)) {
        repaint(spectrumArea().getSmallestIntegerContainer());
        specPending = false;
        lastSpecPaint = now;
    }
    if (cohMoved)
        repaint(getWidth() - 172, 43, 152, 83);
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

void FzScope::paintStatic(Graphics& g) const {
    g.fillAll(v6::col::well);
    g.setColour(v6::col::line);
    g.fillRect(0, getHeight() - 1, getWidth(), 1);
    v6::legend(g, 20, 12, { { v6::col::cryo, "SUB (PHASE LOCKED)" }, { v6::col::ink2, "TOP BASS" } });

    const auto wave = wavesArea();
    v6::stageLine(g, wave, wave.getCentreY(), true);
    g.setColour(v6::col::white(0.026f));
    for (int tick = 1; tick < 8; ++tick) {
        const auto x = roundToInt(wave.getX() + wave.getWidth() * (float) tick / 8);
        g.drawVerticalLine(x, wave.getY(), wave.getBottom());
    }

    const auto spectrum = spectrumArea();
    v6::text(g, "CROSSOVER + HARMONIC BRIDGE", spectrum.withY(185).withHeight(16),
             v6::sans(11, 600, 0.08f), v6::col::ink2, Justification::centredLeft);
    v6::stageFreqGrid(g, spectrum, [spectrum](double hz) { return frequencyX(spectrum, hz); });
    for (int db : { -24, -48, -72 }) {
        const float y = spectrumY(spectrum, (float) db);
        v6::stageLine(g, spectrum, y, true);
        v6::stageScale(g, String(db), spectrum.getRight() + 6, y, Justification::centredLeft, true);
    }

    const auto gains = gainsArea();
    v6::text(g, "GAIN REDUCTION", gains.withY(343).withHeight(16),
             v6::sans(11, 600, 0.08f), v6::col::ink2, Justification::centredLeft);
    g.setColour(v6::col::chassis);
    g.fillRoundedRectangle(gains, 4.0f);
    g.setColour(v6::col::line);
    g.drawRoundedRectangle(gains.reduced(0.5f), 4.0f, 1.0f);
    for (float db : { 0.0f, -6.0f, -12.0f, -18.0f })
        v6::stageLine(g, gains.reduced(1, 0), gainY(gains, db), db > -1.0f);
}

void FzScope::paint(Graphics& g) {
    const float deviceScale = jlimit(0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const auto pixels = getLocalBounds().toFloat().transformedBy(AffineTransform::scale(deviceScale)).toNearestInt();
    if (staticLayer.getBounds() != pixels || std::abs(staticScale - deviceScale) > 1.0e-3f) {
        staticLayer = Image(Image::RGB, pixels.getWidth(), pixels.getHeight(), false);
        Graphics cached(staticLayer);
        cached.addTransform(AffineTransform::scale(deviceScale));
        paintStatic(cached);
        staticScale = deviceScale;
    }
    g.drawImageTransformed(staticLayer, AffineTransform::scale(1.0f / staticScale));

    const auto wave = wavesArea(), spectrum = spectrumArea(), gains = gainsArea();
    if (g.clipRegionIntersects(wave.getSmallestIntegerContainer())) paintWaves(g, wave);
    if (g.clipRegionIntersects(spectrum.getSmallestIntegerContainer())) paintSpectrum(g, spectrum);
    if (g.clipRegionIntersects(gains.getSmallestIntegerContainer())) paintGains(g, gains);
    const Rectangle<float> cohesion((float) getWidth() - 172, 43, 152, 83);
    if (g.clipRegionIntersects(cohesion.getSmallestIntegerContainer())) paintCohesion(g, cohesion);
}

void FzScope::paintWaves(Graphics& g, Rectangle<float> lane) {
    const int frames = jmin(filled, framesShown()), total = framesShown();
    const int w = (int) lane.getWidth();
    if (w <= 0) return;
    const float mid = lane.getCentreY(), half = lane.getHeight() * 0.5f;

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
         v6::col::cryo.withAlpha(0.12f), v6::col::cryo.withAlpha(0.06f), Colours::transparentBlack, 0.0f);
    band([](F f) { return f.topInMin; }, [](F f) { return f.topInMax; },
         v6::col::ink1.withAlpha(0.08f), v6::col::ink1.withAlpha(0.03f), Colours::transparentBlack, 0.0f);
    band([](F f) { return f.subMin; }, [](F f) { return f.subMax; },
         v6::col::cryo.withAlpha(0.36f), v6::col::cryo.withAlpha(0.16f), v6::col::cryoHi.withAlpha(0.92f), 1.4f);
    band([](F f) { return f.topMin; }, [](F f) { return f.topMax; },
         v6::col::ink1.withAlpha(0.10f), v6::col::ink1.withAlpha(0.04f), v6::col::ink1.withAlpha(0.55f), 1.0f);
}

void FzScope::paintSpectrum(Graphics& g, Rectangle<float> p) {
    const auto xOf = [p](double hz) { return frequencyX(p, hz); };
    const auto xPt = [p](int i) { return p.getX() + (float) i / (kSpecPts - 1) * p.getWidth(); };

    Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(p.getSmallestIntegerContainer());
    if (specReady) {
        g.setOpacity(0.25f);
        g.drawImage(spectro.image(), p);
        g.setOpacity(1.0f);
    }

    // harmonic bridge band and crossover
    const auto& apv = proc.apvts;
    const float xo = apv.getRawParameterValue(FzIds::xover)->load();
    const float bridge = apv.getRawParameterValue(FzIds::bridge)->load();
    const float xx = xOf(xo);
    if (bridge > 0.5f) {
        const float b0 = xOf(0.8f * xo), b1 = xOf(jmin(5.0f * xo, 20000.0f));
        g.setGradientFill(ColourGradient(v6::col::cryo.withAlpha(0.02f), 0, p.getBottom(), v6::col::cryo.withAlpha(0.09f), 0, p.getY(), false));
        g.fillRect(Rectangle<float>(b0, p.getY(), b1 - b0, p.getHeight()));
    }

    if (specReady) {
        // UMBRA's look: the output as its calm contour and body, the top bass as a quiet line, and light
        // only where the phase-locked sub carries the output
        float x[kSpecPts], smOut[kSpecPts], smTop[kSpecPts], smSub[kSpecPts], yOut[kSpecPts], yTop[kSpecPts], gain[kSpecPts], act[kSpecPts];
        cua::spec::smoothDisplay(smOut, sOut, kSpecPts);
        cua::spec::smoothDisplay(smTop, sTop, kSpecPts);
        cua::spec::smoothDisplay(smSub, sSub, kSpecPts);
        for (int i = 0; i < kSpecPts; ++i) {
            x[i] = xPt(i);
            yOut[i] = spectrumY(p, smOut[i]);
            yTop[i] = spectrumY(p, smTop[i]);
            gain[i] = 0.0f;
            act[i] = sstep(-9.0f, -1.0f, smSub[i] - smOut[i]) * sstep(-68.0f, -32.0f, smOut[i]);
        }
        v6::litSpectrum(g, p, pocket, x, yOut, yOut, gain, act, kSpecPts, p.getX(), p.getRight());
        Path topL;
        v6::smoothLines(topL, x, yTop, kSpecPts);
        g.setColour(v6::col::rgba(154, 166, 186, 0.34f));
        g.strokePath(topL, PathStrokeType(1.05f));
    }

    g.setColour(v6::col::white(0.26f));
    g.drawVerticalLine(roundToInt(xx), p.getY(), p.getBottom());
    v6::pill(g, p, "XO " + String(roundToInt(xo)) + " Hz", xx + 6, p.getY() + 6, -1);
}

void FzScope::paintGains(Graphics& g, Rectangle<float> box) {
    const int frames = jmin(filled, framesShown()), total = framesShown();
    const int w = (int) box.getWidth();
    const auto yOf = [box](float db) { return gainY(box, db); };
    Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(box.reduced(1).getSmallestIntegerContainer());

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
    line([](F f) { return f.subGainDb; }, v6::col::cryo, 0.0f, true);
    line([](F f) { return f.glueDb; }, v6::col::ink3.withAlpha(0.45f), 1.0f, false);
    line([](F f) { return f.topGainDb; }, v6::col::ink2.withAlpha(0.75f), 1.2f, false);
    line([](F f) { return f.subGainDb; }, v6::col::cryoHi.withAlpha(0.88f), 1.4f, false);
}

void FzScope::paintCohesion(Graphics& g, Rectangle<float> box) {
    g.setColour(v6::col::chassis.withAlpha(0.90f));
    g.fillRoundedRectangle(box, 6.0f);
    g.setColour(v6::col::line);
    g.drawRoundedRectangle(box.reduced(0.5f), 6.0f, 1.0f);
    g.setColour(Colours::white.withAlpha(0.06f));
    g.fillRect(box.reduced(6.0f, 0.0f).withHeight(1.0f));

    auto in = box.reduced(17.0f, 15.0f);
    g.setColour(v6::col::ink3);
    g.setFont(v6::sans(11, 600, 0.08f));
    g.drawText("COHESION", in.removeFromTop(12.0f), Justification::centredLeft, false);

    in.removeFromTop(5.0f);
    const String pct = cohOut < 0.0f ? String("--") : String(roundToInt(jlimit(0.0f, 1.0f, cohOut) * 100.0f)) + "%";
    g.setColour(cohOut < 0.0f ? v6::col::ink3 : v6::col::ink1);
    g.setFont(v6::mono(24, 500));
    g.drawText(pct, in.removeFromTop(26.0f), Justification::centredLeft, false);

    in.removeFromTop(8.0f);
    const auto rail = in.withHeight(4.0f);
    g.setColour(v6::col::well);
    g.fillRoundedRectangle(rail, 2.0f);
    g.setColour(v6::col::line);
    g.drawRoundedRectangle(rail.reduced(0.5f), 2.0f, 1.0f);
    if (cohOut >= 0.0f) {
        const float fw = (rail.getWidth() - 2.0f) * jlimit(0.0f, 1.0f, cohOut);
        if (fw > 0.5f) {
            const auto fill = Rectangle<float>(rail.getX() + 1.0f, rail.getY() + 1.0f, fw, 2.0f);
            g.setGradientFill(ColourGradient(v6::col::cryo, fill.getX(), 0.0f, v6::col::cryoHi, fill.getRight(), 0.0f, false));
            g.fillRoundedRectangle(fill, 1.0f);
        }
    }
}

// ------------------------------------------------------------------------------------ panel

FuzionPanel::FuzionPanel(FuzionAudioProcessor& p)
    : proc(p),
      header("FUZION", v6::loadImage(CuaV6Data::fuzion96_png, CuaV6Data::fuzion96_pngSize),
             p.presetManager(), p.apvts, p.undo),
      scope(p), leds(p.outLevel) {
    auto& s = proc.apvts;
    const auto attach = [&](auto& control, const char* id) {
        control.attach(s, id, p.presetManager().excludes(id) ? nullptr : &p.undo);
    };
    header.right = { &xover, &mode };
    xover.setSize(roundToInt(xover.naturalWidth()), 16);
    mode.setSize(roundToInt(mode.naturalWidth()), 28);
    attach(xover, FzIds::xover);
    attach(mode, FzIds::mode);
    xover.setTooltip("Crossover frequency: where the sub ends and the top begins");
    const String modeTip = "Bus: put FUZION on your bass group; it splits sub and top at the crossover.\n"
                           "Layers: put FUZION on the sub and send the top bass to its sidechain for phase alignment.";
    mode.setTooltip(modeTip);

    // Compress
    attach(autoRel, FzIds::autoRel);
    autoRel.setTooltip("Auto release: lets go faster after short hits and slower when holding down sustained notes");
    attach(thresh, FzIds::thresh);
    thresh.setTooltip("Where compression starts. Both bands share the same threshold");
    attach(ratio, FzIds::ratio);
    ratio.setTooltip("How hard it compresses above the threshold");
    attach(attack, FzIds::attack);
    attack.setTooltip("How fast it clamps down. Slower lets the front of each note through");
    attach(release, FzIds::release);
    release.setTooltip("How fast it lets go");

    // Link & Follow
    attach(link, FzIds::link);
    link.setTooltip("0%: sub and top compress separately. 100%: both get identical gain change so their balance stays locked");
    attach(follow, FzIds::follow);
    follow.setTooltip("The sub takes the top's rhythm: when the growl gaps or dips, the sub dips with it");

    // Align & Bind
    autoPhase.setTooltip("Listen to both layers and automatically lock the sub phase rotation (Layers mode)");
    autoPhase.isOn = [this] { return autoPhaseArmed; };
    autoPhase.onClick = [this] {
        autoPhaseArmed = !autoPhaseArmed;
        autoPhasePending = autoPhaseArmed && (!proc.layersMode() || !proc.autoAlign());
        updateRotateState();
        autoPhase.repaint();
    };
    rotate.attach(s, FzIds::align, &p.undo); // manual alignment was undoable in V5, but stays out of presets
    rotate.setTooltip("Rotates the sub layer's phase against the top layer (Layers mode)");
    attach(bridge, FzIds::bridge);
    bridge.setTooltip("Adds the sub's 2nd and 3rd harmonics above the crossover plus light saturation so both layers share a voice");
    attach(glue, FzIds::glue);
    glue.setTooltip("Gentle bus compression on the finished bass, listening above the crossover so the sub doesn't pump it");

    // Stereo
    attach(monoSub, FzIds::monoSub);
    monoSub.setTooltip("Everything below the crossover is summed to mono");
    attach(taper, FzIds::taper);
    taper.setTooltip("The top's stereo width fades in over this many octaves above the crossover");
    attach(listen, FzIds::listen);
    listen.setFixedWidth(177);
    const String listenTip = "Monitor both bands, the sub band alone, or the top band alone";
    listen.setTooltip(listenTip);

    // Footer
    attach(bypass, FzIds::bypass);
    bypass.setTooltip("Bypass (in Layers mode: the two layers simply added)");
    attach(autoGain, FzIds::autoGain);
    autoGain.setTooltip("Keeps the output as loud as the input, so you judge the glue and not the level");
    attach(mix, FzIds::mix);
    mix.setTooltip("Parallel blend with the dry signal");
    attach(output, FzIds::output);
    output.setTooltip("Output gain");

    for (auto* b : { &bypass, &autoGain }) b->setSize(roundToInt(b->naturalWidth()), 24);
    for (auto* bar : { &mix, &output }) bar->setSize(roundToInt(bar->naturalWidth()), 15);
    leds.setSize(70, 9);
    footer.left = { &bypass, &autoGain };
    footer.right = { &mix, &output, &leds };

    for (Component* c : std::initializer_list<Component*> {
             &header, &scope, &autoRel, &thresh, &ratio, &attack, &release, &link, &follow,
             &autoPhase, &rotate, &bridge, &glue, &monoSub, &taper, &listen, &footer })
        addAndMakeVisible(c);

    meterClock.setFps(30.0);
    updateRotateState();
    setSize(kWidth, kHeight);
    startTimerHz(20);
}

FuzionPanel::~FuzionPanel() {
    stopTimer();
}

void FuzionPanel::updateRotateState() {
    const bool dim = !proc.layersMode() || autoPhaseArmed;
    if (!rotateStateInit || dim != lastRotateDimmed) {
        rotateStateInit = true;
        lastRotateDimmed = dim;
        rotate.setEnabled(!dim);
        rotate.setAlpha(dim ? 0.45f : 1.0f);
    }
}

void FuzionPanel::refresh() {
    updateRotateState();
    scope.tick();
    leds.step(0.1f);
    repaint();
}

void FuzionPanel::timerCallback() {
    updateRotateState();
    if (autoPhasePending && autoPhaseArmed && proc.layersMode())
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
    v6::chassis(g, getLocalBounds().toFloat());
    v6::deckBg(g, { 326, 844 });
    const auto title = [&](const char* label, float x, float y, float width) {
        v6::text(g, label, { x, y, width, 16 }, v6::sans(11, 600, 0.08f), v6::col::ink2, Justification::centredLeft);
    };
    title("COMPRESS", 21, 518, 160);
    title("LINK & FOLLOW", 347, 518, 170);
    title("ALIGN & BIND", 550, 518, 156);
    title("STEREO", 865, 518, 100);
    title("MONITOR", 962, 589, 177);
}

void FuzionPanel::paintOverChildren(Graphics& g) {
    v6::panelBorder(g, getLocalBounds().toFloat());
}

void FuzionPanel::resized() {
    header.setBounds(1, 1, 1158, 56);
    scope.setBounds(1, 57, 1158, 434);
    footer.setBounds(1, 701, 1158, 39);

    autoRel.setBounds(214, 513, roundToInt(autoRel.naturalWidth()), 26);
    thresh.setBounds(21, 553, 76, 116);
    ratio.setBounds(105, 560, 64, 103);
    attack.setBounds(176, 560, 64, 103);
    release.setBounds(247, 560, 64, 103);

    link.setBounds(347, 560, 64, 103);
    follow.setBounds(425, 560, 64, 103);
    autoPhase.setBounds(713, 513, roundToInt(autoPhase.naturalWidth()), 26);
    rotate.setBounds(550, 560, 64, 103);
    bridge.setBounds(643, 560, 64, 103);
    glue.setBounds(736, 560, 64, 103);

    taper.setBounds(865, 560, 64, 103);
    monoSub.setBounds(962, 550, roundToInt(monoSub.naturalWidth()), 26);
    listen.setBounds(962, 611, 177, 30);
}

// ------------------------------------------------------------------------------------ editor (scaling shell)

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960; // height follows the design proportions
} // namespace

FuzionEditor::FuzionEditor(FuzionAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = FuzionPanel::kWidth, h = FuzionPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW > 0 && savedH > 0) {
        w = jmax(kMinW, savedW);
        h = cua::heightFor(w, FuzionPanel::kWidth, FuzionPanel::kHeight);
    }
    cua::lockAspect(*this, FuzionPanel::kWidth, FuzionPanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void FuzionEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) FuzionPanel::kWidth, (float) getHeight() / (float) FuzionPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, FuzionPanel::kWidth, FuzionPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
