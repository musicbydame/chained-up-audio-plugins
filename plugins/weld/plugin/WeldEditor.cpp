#include "WeldEditor.h"
#include "ChainedUpWindow.h"
#include "CuaV6Data.h"

using namespace juce;
namespace v6 = cua::v6;

// ------------------------------------------------------------------------------------ scope

namespace {
constexpr double kWindowSeconds = 1.5;
// Recoil's silver and blue: the sub is silver, the top bass blue, in every lane and the legend
const Colour kSub { 0xffd6deea }, kTop = v6::col::cryo, kBase = v6::col::rgba(162, 174, 192, 0.58f);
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

FzScope::FzScope(WeldAudioProcessor& p) : proc(p) {
    setOpaque(true);
    xover.bind(p.apvts, FzIds::xover, {}, &p.undo);
    shownXover = xover.value(); // the host can paint before the first tick
    shownBridge = p.apvts.getRawParameterValue(FzIds::bridge)->load();
}

float FzScope::crossoverX() const { return frequencyX(spectrumArea(), xover.value()); }
bool FzScope::overCrossover(Point<float> pos) const {
    return spectrumArea().contains(pos) && std::abs(pos.x - crossoverX()) <= 8.0f;
}

void FzScope::mouseMove(const MouseEvent& e) {
    overXover = overCrossover(e.position);
    setMouseCursor(overXover ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
}
void FzScope::mouseExit(const MouseEvent&) { overXover = false; }

void FzScope::mouseDown(const MouseEvent& e) {
    if (draggingXover || !e.mods.isLeftButtonDown() || !overCrossover(e.position)) return;
    draggingXover = true;
    grabOffset = crossoverX() - e.position.x;
    xover.begin();
}

void FzScope::mouseDrag(const MouseEvent& e) {
    if (!draggingXover) return;
    const auto p = spectrumArea();
    const float hz = 20.0f * std::pow(1000.0f, (e.position.x + grabOffset - p.getX()) / p.getWidth());
    xover.setNorm(xover.param->convertTo0to1(jlimit(40.0f, 300.0f, hz)));
}

void FzScope::mouseUp(const MouseEvent& e) {
    if (!draggingXover) return;
    draggingXover = false;
    ripple = 0.0f;
    xover.end();
    mouseMove(e);
}

void FzScope::mouseDoubleClick(const MouseEvent& e) { if (overCrossover(e.position)) xover.reset(); }

Rectangle<float> FzScope::wavesArea() const { return { 20, 39, (float) getWidth() - 40, 132 }; }
Rectangle<float> FzScope::spectrumArea() const { return v6::stagePlot(205, 112); }
Rectangle<float> FzScope::gainsArea() const { return { 20, 366, (float) getWidth() - 40, 52 }; }

int FzScope::framesShown() const {
    return jlimit(16, kCap, (int) (kWindowSeconds * proc.sampleRateNow() / weld::Engine::kScopeStride));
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
    for (int i = jmin(got, kCap); i > 0; --i) {
        const auto& a = ring[(size_t) ((head - i + kCap) % kCap)];
        const auto& b = ring[(size_t) ((head - i - 1 + kCap) % kCap)];
        const bool same = a.subMin == b.subMin && a.subMax == b.subMax && a.topMin == b.topMin && a.topMax == b.topMax
                       && a.subInMin == b.subInMin && a.subInMax == b.subInMax && a.topInMin == b.topInMin && a.topInMax == b.topInMax
                       && std::abs(a.subGainDb - b.subGainDb) < 1e-5f && std::abs(a.topGainDb - b.topGainDb) < 1e-5f
                       && std::abs(a.glueDb - b.glueDb) < 1e-5f;
        stillRun = same ? jmin(stillRun + 1, kCap) : 0;
    }
    const auto& m = proc.meters();
    const float oldCohIn = cohIn, oldCohOut = cohOut;
    auto ease = [&](float& shown, float v) { shown = v < 0.0f ? v : (shown < 0.0f ? v : shown + (v - shown) * k(0.2f)); };
    ease(cohIn, m.cohesionIn.load());
    ease(cohOut, m.cohesionOut.load());

    // vertical zoom: loudest peak in view fills ~90% of the lane; zooms out fast, in slowly
    const int frames = jmin(filled, framesShown());
    // A constant window needs only its newest column. Keep the final redraw
    // when the last different column leaves the window.
    const bool constant = stillRun >= frames;
    const bool wavesMoved = got > 0 && (!constant || !wasConstant);
    wasConstant = constant;
    float peak = 0.0f;
    for (int i = 0; i < (constant ? jmin(1, frames) : frames); ++i) {
        const auto& f = ring[(size_t) ((head - 1 - i + kCap) % kCap)];
        peak = jmax(peak, std::abs(f.subMin), std::abs(f.subMax),
                    jmax(std::abs(f.topMin), std::abs(f.topMax), jmax(-f.subInMin, f.subInMax), jmax(-f.topInMin, f.topInMax)));
    }
    const float want = 0.9f / jmax(peak, 1e-4f);
    const float oldScale = scale;
    scale = scale <= 0.0f ? want : scale + (want - scale) * k(want < scale ? 0.06f : 0.55f);
    const bool specMoved = updateSpectrum(dt);
    // nothing visibly new and zoom settled: keep the last picture without burning CPU
    const bool cohMoved = std::abs(cohIn - oldCohIn) > 1e-3f || std::abs(cohOut - oldCohOut) > 1e-3f;
    bool markersMoved = false;
    auto glide = [&](float& shown, float target, float tau, float step) {
        if (shown == target) return;
        shown = dt < 0.0f || std::abs(target - shown) < step || v6::reduceMotion() ? target : shown + (target - shown) * k(tau);
        markersMoved = true;
    };
    glide(shownXover, xover.value(), draggingXover ? 0.012f : 0.07f, 0.05f);
    glide(shownBridge, proc.apvts.getRawParameterValue(FzIds::bridge)->load(), 0.09f, 0.1f);
    glide(xoverLight, draggingXover ? 1.0f : overXover ? 0.55f : 0.0f, draggingXover || overXover ? 0.05f : 0.16f, 0.01f);

    if (ripple < 1.0f) {
        ripple = dt < 0.0f || v6::reduceMotion() ? 1.0f : jmin(1.0f, ripple + dt / 0.45f);
        markersMoved = true;
    }

    if (dt < 0.0f) {
        repaint();
        return;
    }
    if (wavesMoved || (peak > 0.0f && std::abs(scale - oldScale) > 1e-3f * scale))
        repaint(wavesArea().getSmallestIntegerContainer());
    if (wavesMoved)
        repaint(gainsArea().withTop(343).getSmallestIntegerContainer()); // with the values above it
    // the spectrum at Velvet's rate: 60 fps while it moves fast, else 30 (the waves keep scrolling at 60)
    specPending = specPending || specMoved || markersMoved;
    const bool specFast = specRate.fps(now, (specMoved && specGate.motion() > 10.0f) || markersMoved) > 30.0;
    vblank.setFps(wavesMoved || specFast ? 60.0 : 30.0);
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
    using Tap = weld::BandTap;
    const auto& tap = proc.bandTap();
    const double fs = proc.sampleRateNow();
    const long long now = tap.read(spectrumHistory);
    if (now < cua::RingSpectrum::kFft) return false;
    if (now == lastWritten && specReady && dt >= 0.0f) return false;
    lastWritten = now;
    analyzer.analyse(spectrumHistory.audio[0].data(), Tap::kMask, now, fs, tSub);
    analyzer.analyse(spectrumHistory.audio[1].data(), Tap::kMask, now, fs, tTop);
    analyzer.analyse(spectrumHistory.audio[2].data(), Tap::kMask, now, fs, tOut);

    const bool jump = !specReady || dt < 0.0f;
    const cua::spec::SpectrumEase ease(dt, jump);
    ease.apply(sSub, tSub, kSpecPts);
    ease.apply(sTop, tTop, kSpecPts);
    ease.apply(sOut, tOut, kSpecPts);
    specReady = true;
    // lines: a visible step is 0.05 dB; below the plot floor (-96 dB) everything looks the same
    specGate.begin();
    for (const float* s : { sSub, sTop, sOut }) specGate.track(s, kSpecPts, 0.05f, -97.0f);
    return specGate.end() || jump;
}

void FzScope::paintStatic(Graphics& g) const {
    g.fillAll(v6::col::well);
    g.setColour(v6::col::line);
    g.fillRect(0, getHeight() - 1, getWidth(), 1);
    // the key: each layer's own wave, a slow swell for the sub and tight spikes for the top bass
    float keyX = 20.0f;
    const auto key = [&](Colour c, const char* label, std::initializer_list<float> heights, bool smooth) {
        constexpr float width = 22.0f, midY = 20.0f;
        float xs[16], ys[16];
        int n = 0;
        for (const float h : heights) {
            xs[n] = keyX + width * (float) n / (float) (heights.size() - 1);
            ys[n++] = midY - h * 5.5f;
        }
        Path wave;
        if (smooth) v6::smoothLines(wave, xs, ys, n);
        else for (int i = 0; i < n; ++i) i == 0 ? wave.startNewSubPath(xs[i], ys[i]) : wave.lineTo(xs[i], ys[i]);
        g.setColour(c);
        g.strokePath(wave, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
        const auto font = v6::sans(10.5f, 500, 0.08f);
        const float w = v6::textWidth(font, label);
        v6::text(g, label, { keyX + width + 8.0f, 13.0f, w + 4.0f, 14.0f }, font, v6::col::ink2, Justification::centredLeft);
        keyX += width + 8.0f + w + 20.0f;
    };
    key(kSub, "SUB (PHASE LOCKED)", { 0.0f, 0.7f, 1.0f, 0.7f, 0.0f, -0.7f, -1.0f, -0.7f, 0.0f, 0.7f, 1.0f, 0.7f, 0.0f }, true);
    key(kTop, "TOP BASS", { 0.0f, 0.35f, -0.4f, 1.0f, -0.9f, 0.45f, -0.3f, 0.8f, -1.0f, 0.5f, -0.3f, 0.0f }, false);

    const auto wave = wavesArea();
    v6::stageLine(g, wave, wave.getCentreY(), true);
    for (int tick = 1; tick < 8; ++tick) {
        const auto x = roundToInt(wave.getX() + wave.getWidth() * (float) tick / 8);
        v6::timeGridLine(g, (float) x, wave.getY(), wave.getBottom(), tick % 2 == 0);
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
    if (g.clipRegionIntersects(gains.withTop(343).getSmallestIntegerContainer())) paintGains(g, gains);
    const Rectangle<float> cohesion((float) getWidth() - 172, 43, 152, 83);
    if (g.clipRegionIntersects(cohesion.getSmallestIntegerContainer())) paintCohesion(g, cohesion);
}

void FzScope::paintWaves(Graphics& g, Rectangle<float> lane) {
    const int frames = jmin(filled, framesShown()), total = framesShown();
    const int w = (int) lane.getWidth();
    if (w <= 0) return;
    const float mid = lane.getCentreY(), half = lane.getHeight() * 0.5f;

    if (frames < 2) return;
    // the frames behind each pixel column, all four signals in one pass
    struct Column { float x; Range<float> sub, top, subIn, topIn; };
    thread_local std::vector<Column> cols;
    cols.clear();
    for (int x = 0; x < w; ++x) {
        const int f0 = (int) ((double) x / w * total), f1 = jmax(f0 + 1, (int) ((double) (x + 1) / w * total));
        const int from = jmax(f0, total - frames);
        if (from >= f1) continue;
        Column c;
        for (int i = from; i < f1; ++i) {
            const auto& f = ring[(size_t) ((head - total + i + kCap) % kCap)];
            const auto add = [first = i == from](Range<float>& r, float lo, float hi) {
                r = first ? Range<float>(lo, hi) : r.getUnionWith(Range<float>(lo, hi));
            };
            add(c.sub, f.subMin, f.subMax);
            add(c.top, f.topMin, f.topMax);
            add(c.subIn, f.subInMin, f.subInMax);
            add(c.topIn, f.topInMin, f.topInMax);
        }
        c.x = lane.getX() + (float) x + 0.5f;
        cols.push_back(c);
    }
    if (cols.size() < 2) return;

    const auto yOf = [&](float v) { return mid - jlimit(-1.0f, 1.0f, v * scale) * half; };
    // the area between a signal and the centre line, grown by `spread` px
    const auto addArea = [&](Range<float> Column::* r, float spread = 0.0f) {
        wavePath.startNewSubPath(cols.front().x, mid);
        for (const auto& c : cols) wavePath.lineTo(c.x, jmin(mid, yOf((c.*r).getEnd())) - spread);
        for (size_t i = cols.size(); i-- > 0;) wavePath.lineTo(cols[i].x, jmax(mid, yOf((cols[i].*r).getStart())) + spread);
        wavePath.closeSubPath();
    };
    // light at the crests falling to shadow at the core, as in Recoil
    const auto body = [&](Range<float> Column::* r, Colour c, float crest, float core) {
        wavePath.clear();
        addArea(r);
        ColourGradient fill(c.withAlpha(crest), 0, lane.getY(), c.withAlpha(crest), 0, lane.getBottom(), false);
        fill.addColour(0.28, c.withAlpha(crest));
        fill.addColour(0.5, c.withAlpha(core));
        fill.addColour(0.72, c.withAlpha(crest));
        g.setGradientFill(fill);
        g.fillPath(wavePath);
    };

    wavePath.clear(); // the two inputs: one flat shadow
    addArea(&Column::subIn);
    addArea(&Column::topIn);
    g.setColour(v6::col::rgba(154, 166, 186, 0.07f));
    g.fillPath(wavePath);

    body(&Column::sub, kSub, 0.44f, 0.05f); // the phase-locked sub: silver, with a clean contour
    // filtered below the crossover, so a column spans little more than the line itself
    waveLine.clear();
    waveLine.startNewSubPath(cols.front().x, yOf(cols.front().sub.getStart() + cols.front().sub.getLength() * 0.5f));
    for (size_t i = 1; i < cols.size(); ++i) waveLine.lineTo(cols[i].x, yOf(cols[i].sub.getStart() + cols[i].sub.getLength() * 0.5f));
    g.setColour(kSub.withAlpha(0.85f));
    g.strokePath(waveLine, PathStrokeType(1.15f, PathStrokeType::curved));

    // the top bass: blue, in a soft light that swells with its loudness. The light is its envelope
    // every 6 px, blurred: a few points, where a wide stroke of the wave itself is by far the slowest part
    constexpr size_t kStep = 6;
    halo.clear();
    for (size_t i = 0; i < cols.size(); i += kStep) {
        float e = 0.0f;
        for (size_t k = i; k < jmin(cols.size(), i + kStep); ++k) e = jmax(e, cols[k].top.getEnd(), -cols[k].top.getStart());
        halo.push_back(jmin(1.0f, e * scale) * half);
    }
    for (int pass = 0; pass < 2; ++pass) {
        float prev = halo.front();
        for (size_t k = 0; k < halo.size(); ++k) {
            const float here = halo[k];
            halo[k] = (prev + 2.0f * here + halo[jmin(halo.size() - 1, k + 1)]) * 0.25f;
            prev = here;
        }
    }
    const auto haloX = [&](size_t k) { return cols[jmin(cols.size() - 1, k * kStep + kStep / 2)].x; };
    for (const float size : { 1.35f, 0.95f, 0.6f }) {
        wavePath.clear();
        wavePath.startNewSubPath(haloX(0), mid);
        for (size_t k = 0; k < halo.size(); ++k) wavePath.lineTo(haloX(k), mid - halo[k] * size);
        for (size_t k = halo.size(); k-- > 0;) wavePath.lineTo(haloX(k), mid + halo[k] * size);
        wavePath.closeSubPath();
        g.setColour(v6::col::cryoA(0.075f));
        g.fillPath(wavePath);
    }
    body(&Column::top, kTop, 0.95f, 0.70f);
}

void FzScope::paintSpectrum(Graphics& g, Rectangle<float> p) {
    const auto xOf = [p](double hz) { return frequencyX(p, hz); };
    const auto xPt = [p](int i) { return p.getX() + (float) i / (kSpecPts - 1) * p.getWidth(); };

    Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(p.getSmallestIntegerContainer());
    const float xo = shownXover, xx = xOf(xo), light = xoverLight;
    const float b1 = xOf(jmin(5.0f * xo, 20000.0f)); // where the harmonic bridge ends
    // on whole pixels at rest, between them while it glides
    const float lineX = shownXover == xover.value() ? (float) roundToInt(xx) : xx;
    const float bridge = shownBridge / 100.0f, bridgeOn = jmin(1.0f, bridge * 12.0f);

    if (light > 0.004f) { // while you hold the crossover: which side is whose
        const auto side = [&](float to, Colour c) {
            g.setGradientFill(ColourGradient(c, xx, 0.0f, c.withAlpha(0.0f), to, 0.0f, false));
            g.fillRect(Rectangle<float>::leftTopRightBottom(jmin(xx, to), p.getY(), jmax(xx, to), p.getBottom()));
        };
        side(xx - 150.0f, kSub.withAlpha(0.07f * light));
        side(xx + 150.0f, kTop.withAlpha(0.13f * light));
    }

    if (specReady) {
        // Velvet's look: a calm silver contour over a faint body, and light only where Weld works,
        // here from the crossover up across the bridge's range. It stops at the line, as at Velvet's range
        float x[kSpecPts], smOut[kSpecPts], smTop[kSpecPts], smSub[kSpecPts], yOut[kSpecPts], yTop[kSpecPts], ySub[kSpecPts], yLit[kSpecPts], gain[kSpecPts], act[kSpecPts];
        cua::spec::smoothDisplay(smOut, sOut, kSpecPts);
        cua::spec::smoothDisplay(smTop, sTop, kSpecPts);
        cua::spec::smoothDisplay(smSub, sSub, kSpecPts);
        const float reach = 30.0f + 24.0f * light;
        for (int i = 0; i < kSpecPts; ++i) {
            x[i] = xPt(i);
            yOut[i] = spectrumY(p, smOut[i]);
            yTop[i] = spectrumY(p, smTop[i]);
            ySub[i] = spectrumY(p, smSub[i]);
            gain[i] = 0.0f;
            const float loud = sstep(-84.0f, -36.0f, smOut[i]);
            const float past = jmax(0.0f, x[i] - xx); // full at the line, whose clip below does the cutting
            const float near = sstep(reach, 0.0f, past) * (0.55f + 0.45f * light);
            const float across = (1.0f - sstep(xx, b1, x[i])) * bridgeOn * (0.45f + 0.55f * bridge);
            act[i] = x[i] > xx - 12.0f ? jmax(near, across) * loud : 0.0f;
            // the light hangs from the curve and falls into shadow, deeper with more bridge
            yLit[i] = jmin(p.getBottom(), yOut[i] + act[i] * (26.0f + 34.0f * bridge + 14.0f * light));
        }
        Path body;
        body.startNewSubPath(x[0], p.getBottom());
        v6::smoothLines(body, x, yOut, kSpecPts, false);
        body.lineTo(x[kSpecPts - 1], p.getBottom());
        body.closeSubPath();
        ColourGradient shade(v6::col::rgba(150, 165, 190, 0.16f), 0, p.getY(), v6::col::rgba(120, 135, 160, 0.0f), 0, p.getBottom(), false);
        shade.addColour(0.6, v6::col::rgba(120, 135, 160, 0.05f));
        g.setGradientFill(shade);
        g.fillPath(body);

        const auto lit = p.withLeft(lineX).toNearestInt();
        {
            Graphics::ScopedSaveState cut(g);
            g.reduceClipRegion(lit);
            pocket.paint(g, p, x, yLit, yOut, gain, kSpecPts, p.getX(), p.getRight(), act, 8.5f, true);
        }
        const auto layer = [&](const float* ys, Colour c, float width) {
            int n = kSpecPts;
            while (n > 0 && ys[n - 1] >= p.getBottom() - 0.5f) --n; // stop where the layer sinks below the plot
            if (n < 2) return;
            Path line;
            v6::smoothLines(line, x, ys, n);
            g.setColour(c);
            g.strokePath(line, PathStrokeType(width));
        };
        layer(yTop, kTop.withAlpha(0.60f), 1.05f);
        layer(ySub, kSub.withAlpha(0.60f), 1.05f);
        layer(yOut, kBase, 1.35f);
        Graphics::ScopedSaveState cut(g);
        g.reduceClipRegion(lit);
        v6::strokeGlowCurve(g, p, x, yOut, act, kSpecPts, 1.6f, false);
    }

    if (bridgeOn > 0.005f) { // its range along the floor
        g.setGradientFill(ColourGradient(v6::col::cryoA(0.85f * bridgeOn), lineX, 0.0f, v6::col::cryoA(0.0f), b1, 0.0f, false));
        g.fillRect(Rectangle<float>(lineX, p.getBottom() - 2.0f, b1 - lineX, 2.0f));
    }

    // the crossover: Velvet and Bite's range handle
    const auto beam = v6::col::cryo.interpolatedWith(v6::col::cryoHi, light);
    const Point<float> ring(lineX + 0.5f, p.getBottom() - 13.0f);
    if (light > 0.004f) {
        g.setColour(v6::col::cryoA(0.16f * light));
        g.fillRect(Rectangle<float>(lineX - 2.0f, p.getY(), 5.0f, p.getHeight()));
    }
    g.setColour(beam.withAlpha(0.62f + 0.38f * light));
    g.fillRect(Rectangle<float>(lineX, p.getY(), 1.0f, p.getHeight()));
    if (ripple < 1.0f) {
        g.setColour(v6::col::cryoA(0.55f * (1.0f - ripple)));
        const float d = 11.0f + 26.0f * ripple * (2.0f - ripple);
        g.drawEllipse(Rectangle<float>(d, d).withCentre(ring), 1.4f);
    }
    const float d = 11.0f + 2.5f * light;
    g.setColour(v6::col::cryoA(0.28f * light));
    g.fillEllipse(Rectangle<float>(d + 8.0f, d + 8.0f).withCentre(ring));
    g.setColour(v6::col::well);
    g.fillEllipse(Rectangle<float>(d, d).withCentre(ring));
    g.setColour(beam);
    g.drawEllipse(Rectangle<float>(d, d).withCentre(ring), 1.8f);
    if (light > 0.02f) {
        const auto label = v6::sans(10.5f, 600, 0.1f);
        const float y = p.getBottom() - 20.0f, slide = 6.0f * (1.0f - light);
        v6::text(g, "SUB", { xx - 62.0f + slide, y, 48.0f, 14.0f }, label, kSub.withAlpha(light), Justification::centredRight);
        v6::text(g, "TOP", { xx + 15.0f - slide, y, 48.0f, 14.0f }, label, kTop.withAlpha(light), Justification::centredLeft);
    }
    v6::pill(g, p, "XO " + String(roundToInt(xo)) + " Hz", xx - 8, p.getY() + 6, 1); // on the dark side, clear of the light
}

void FzScope::paintGains(Graphics& g, Rectangle<float> box) {
    const int frames = jmin(filled, framesShown()), total = framesShown();
    if (frames < 2) return;
    const float y0 = gainY(box, 0.0f);
    const auto at = [&](int age) -> const weld::ScopeFrame& { return ring[(size_t) ((head - 1 - age + kCap) % kCap)]; };

    // deepest cuts of the last 0.3 s, over the lane
    float sub = 0.0f, top = 0.0f;
    for (int age = 0; age < jmin(frames, total / 5); ++age) {
        sub = jmin(sub, at(age).subGainDb);
        top = jmin(top, at(age).topGainDb);
    }
    const auto readout = [&](const char* name, float db, Colour c, float right) {
        v6::text(g, name, { right - 98.0f, 343, 40, 16 }, v6::sans(10.5f, 600, 0.1f), c, Justification::centredLeft);
        v6::text(g, String(db > -0.05f ? 0.0f : db, 1) + " dB", { right - 66.0f, 343, 66, 16 }, v6::mono(11, 500), v6::col::ink1, Justification::centredRight);
    };
    readout("SUB", sub, kSub, box.getRight() - 118.0f);
    readout("TOP", top, kTop, box.getRight());

    Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(box.reduced(1).getSmallestIntegerContainer());

    // one point every 3 px, holding the deepest cut in between
    constexpr int kMax = 400;
    float xs[kMax], ySub[kMax], yTop[kMax], yGlue[kMax], act[kMax];
    const int points = jmin(kMax, (int) box.getWidth() / 3 + 1);
    int n = 0;
    for (int i = 0; i < points; ++i) {
        const int f0 = (int) ((double) i / points * total), f1 = jmax(f0 + 1, (int) ((double) (i + 1) / points * total));
        if (total - f1 >= frames) continue;
        float s = 0.0f, t = 0.0f, u = 0.0f;
        for (int k = jmax(f0, total - frames); k < f1; ++k) {
            const auto& f = at(total - 1 - k);
            s = jmin(s, f.subGainDb);
            t = jmin(t, f.topGainDb);
            u = jmin(u, f.glueDb);
        }
        xs[n] = box.getX() + box.getWidth() * (float) i / (float) (points - 1);
        ySub[n] = gainY(box, s);
        yTop[n] = gainY(box, t);
        yGlue[n] = gainY(box, u);
        act[n++] = jlimit(0.0f, 1.0f, -s / 4.5f); // Velvet and Recoil's light: full from 4.5 dB
    }
    if (n < 2) return;

    // the cut hangs from 0 dB and glows at its edge; the curve is silver where nothing happens
    const auto line = [&](const float* ys, Colour c, float width) {
        waveLine.clear();
        v6::smoothLines(waveLine, xs, ys, n);
        g.setColour(c);
        g.strokePath(waveLine, PathStrokeType(width, PathStrokeType::curved));
    };
    wavePath.clear();
    wavePath.startNewSubPath(xs[0], y0);
    v6::smoothLines(wavePath, xs, ySub, n, false);
    wavePath.lineTo(xs[n - 1], y0);
    wavePath.closeSubPath();
    ColourGradient cut(v6::col::cryoA(0.02f), 0, y0, v6::col::rgba(155, 228, 255, 0.42f), 0, gainY(box, -24.0f), false);
    cut.addColour(0.55, v6::col::cryoA(0.17f));
    g.setGradientFill(cut);
    g.fillPath(wavePath);
    line(yGlue, v6::col::ink3.withAlpha(0.55f), 1.0f);
    line(ySub, kBase, 1.1f);
    const float none[kMax] {}; // no pocket of its own, just the soft halo
    gainGlow.paint(g, box, xs, ySub, ySub, none, n, box.getX(), box.getRight(), act, 11.0f, true);
    v6::strokeGlowCurve(g, box, xs, ySub, act, n, 1.4f, false);
    line(yTop, kTop.withAlpha(0.85f), 1.2f);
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

WeldPanel::WeldPanel(WeldAudioProcessor& p)
    : proc(p),
      header(CuaV6Data::weld_svg, CuaV6Data::weld_svgSize,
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
    const String modeTip = "Bus: put Weld on your bass group; it splits sub and top at the crossover.\n"
                           "Layers: put Weld on the sub and send the top bass to its sidechain for phase alignment.";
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

WeldPanel::~WeldPanel() {
    stopTimer();
}

void WeldPanel::updateRotateState() {
    const bool dim = !proc.layersMode() || autoPhaseArmed;
    if (!rotateStateInit || dim != lastRotateDimmed) {
        rotateStateInit = true;
        lastRotateDimmed = dim;
        rotate.setEnabled(!dim);
        rotate.setAlpha(dim ? 0.45f : 1.0f);
    }
}

void WeldPanel::refresh() {
    updateRotateState();
    scope.tick();
    leds.step(0.1f);
    repaint();
}

void WeldPanel::timerCallback() {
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

void WeldPanel::paint(Graphics& g) {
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

void WeldPanel::paintOverChildren(Graphics& g) {
    v6::panelBorder(g, getLocalBounds().toFloat());
}

void WeldPanel::resized() {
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

WeldEditor::WeldEditor(WeldAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    int w = WeldPanel::kWidth, h = WeldPanel::kHeight;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW > 0 && savedH > 0) {
        w = jmax(kMinW, savedW);
        h = cua::heightFor(w, WeldPanel::kWidth, WeldPanel::kHeight);
    }
    cua::lockAspect(*this, WeldPanel::kWidth, WeldPanel::kHeight, kMinW);
    setSize(w, h);
    constructed = true;
}

void WeldEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) WeldPanel::kWidth, (float) getHeight() / (float) WeldPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, WeldPanel::kWidth, WeldPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
