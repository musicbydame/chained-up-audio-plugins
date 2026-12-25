#include "RecoilEditor.h"
#include "ChainedUpWindow.h"
#include "CuaV6Data.h"

using namespace juce;
using recoil::Ducker;
namespace v6 = cua::v6;
namespace col = cua::v6::col;

// ------------------------------------------------------------------------------------ waveform view

namespace {
const Identifier kViewProp { "scopeView2" }; // 0 curve editor, 1 one bar, 2 two bars, 3 meter, 4 spectrum
const auto kPlot = v6::stagePlot(44, 310); // the phase bar takes the 50 px below
const Rectangle<float> kMeterPlot = kPlot.withTrimmedRight(170);
const Rectangle<float> kCurvePlot = kPlot.reduced(0, 8);  // end points stay easy to grab
const Rectangle<float> kWaveLane = kPlot.reduced(0, 10);
// Velvet's signal colours: output white, input grey, what is taken out cryo. The kick is the one
// signal Velvet doesn't have: the amber of the V6 LEDs.
const Colour kClash { 0xffff5cb8 }; // kick and bass cancelling
const Colour kOut { 0xffeef2f7 }, kIn { 0xff7c8596 }, kKick { 0xfff2c14e }, kBase = col::rgba(162, 174, 192, 0.58f);
// the waveforms' bass: silver, the spectrum's calm contours (input dimmer than output)
const Colour kWaveIn = col::rgba(154, 166, 186, 1.0f), kWaveOut = col::rgba(214, 222, 234, 1.0f);
float ease01(float a, float b, float x) { const float t = jlimit(0.0f, 1.0f, (x - a) / (b - a)); return t * t * (3 - 2 * t); }
// what a match does to the low end: the energy of kick + bass against the two on their own
String matchDb(float m) { const float d = jmax(-24.0f, 10.0f * std::log10(jmax(1e-3f, 1.0f + m))); return (d > 0.05f ? "+" : "") + String(std::abs(d) < 0.05f ? 0.0f : d, 1) + " dB"; }
float activityOf(float cutDb) { return jlimit(0.0f, 1.0f, cutDb / 4.5f); }
Font labelFont() { return v6::sans(10.5f, 500, 0.1f); }
} // namespace

void ClashGlow::paint(Graphics& g, Rectangle<float> p, const float* xs, const float* ys, const float* act, int n, float base, bool mirrored) {
    constexpr float dx = 3.0f, dy = 2.0f, bleed = 16.0f; // px
    const int W = (int) std::ceil(p.getWidth() / dx), H = (int) std::ceil((base - p.getY()) / dy);
    if (n < 2 || W < 1 || H < 1) return;
    if (img.getWidth() != W || img.getHeight() != H) img = Image(Image::ARGB, W, H, false);
    img.clear(img.getBounds());
    // from the edge down: the pocket strip of Velvet's light, pink
    struct Stop { float t, r, g, b, a; };
    static constexpr Stop stops[] = { { 0, 255, 178, 226, 0.90f }, { 0.10f, 255, 118, 200, 0.72f }, { 0.38f, 236, 62, 160, 0.38f }, { 0.72f, 150, 32, 128, 0.14f }, { 1, 90, 20, 100, 0.0f } };
    {
        Image::BitmapData bits(img, Image::BitmapData::writeOnly);
        for (int c = 0, k = 0; c < W; ++c) {
            const float x = p.getX() + ((float) c + 0.5f) * dx;
            while (k < n - 2 && xs[k + 1] < x) ++k;
            const float f = jlimit(0.0f, 1.0f, (x - xs[k]) / jmax(1e-3f, xs[k + 1] - xs[k]));
            const float lit = ease01(0.04f, 0.6f, act[k] + (act[k + 1] - act[k]) * f);
            const float y = ys[k] + (ys[k + 1] - ys[k]) * f, len = base - y;
            if (lit <= 0.0f || len < 0.5f) continue;
            for (int r = jmax(0, (int) ((y - bleed - p.getY()) / dy)); r < H; ++r) {
                const float d = p.getY() + ((float) r + 0.5f) * dy - y;
                Colour col;
                if (d < 0.0f) {
                    const float out = 1.0f + d / bleed;
                    if (out <= 0.0f) continue;
                    col = kClash.withAlpha(0.42f * out * out * lit * jmin(1.0f, len / 12.0f));
                } else {
                    const float t = jmin(1.0f, d / len);
                    int s = 0;
                    while (s < 3 && t > stops[s + 1].t) ++s;
                    const auto &a = stops[s], &b = stops[s + 1];
                    const float u = (t - a.t) / (b.t - a.t);
                    auto mix = [u](float v0, float v1) { return v0 + (v1 - v0) * u; };
                    col = Colour((uint8) mix(a.r, b.r), (uint8) mix(a.g, b.g), (uint8) mix(a.b, b.b), mix(a.a, b.a) * lit * 0.85f);
                }
                reinterpret_cast<PixelARGB*>(bits.getPixelPointer(c, r))->set(col.getPixelARGB());
            }
        }
    }
    Graphics::ScopedSaveState ss(g);
    g.reduceClipRegion(p.toNearestInt());
    g.setImageResamplingQuality(Graphics::highResamplingQuality);
    g.setOpacity(1.0f);
    g.drawImageTransformed(img, AffineTransform::scale(dx, dy).translated(p.getX(), p.getY()));
    if (mirrored) g.drawImageTransformed(img, AffineTransform::scale(dx, -dy).translated(p.getX(), 2.0f * base - p.getY()));
}

void ClashGlow::edge(Graphics& g, Rectangle<float> p, const float* xs, const float* ys, const float* act, int n) {
    v6::strokeActive(g, p, xs, ys, act, n, 2.2f, 0.03f, [](float a) {
        return kClash.interpolatedWith(Colour(0xffffeef8), a * a).withAlpha(ease01(0.03f, 0.28f, a)); });
    v6::strokeActive(g, p, xs, ys, act, n, 1.2f, 0.30f, [](float a) { return Colour(0xffffffff).withAlpha(0.95f * ease01(0.30f, 0.82f, a)); });
}

RecoilScope::RecoilScope(RecoilAudioProcessor& p) : spectrum(p), proc(p) { setOpaque(true); }

bool RecoilScope::audioMode() const { return proc.apvts.getRawParameterValue(TzIds::trigger)->load() < 0.5f; }

void RecoilScope::setBeats(double b) {
    if (std::abs(b - beats) < 1e-9) return;
    beats = b;
    for (auto& bin : bins) bin = {};
    lastBin = -1;
    repaint();
}

void RecoilScope::store(std::vector<Bin>& into, int& last, int bin, const recoil::ScopeFrame& f) {
    if (bin == last && into[(size_t) bin].set) { // several columns land in one bin: merge them
        auto& b = into[(size_t) bin];
        b.inMin = jmin(b.inMin, f.inMin); b.inMax = jmax(b.inMax, f.inMax);
        b.outMin = jmin(b.outMin, f.outMin); b.outMax = jmax(b.outMax, f.outMax);
        b.kickMin = jmin(b.kickMin, f.kickMin); b.kickMax = jmax(b.kickMax, f.kickMax);
        b.cut = jmin(b.cut, f.cutDb);
        if (f.bassHz > 0.0f) b.hz = f.bassHz;
        b.phase = f.phase;
        return;
    }
    const Bin fresh { f.inMin, f.inMax, f.outMin, f.outMax, f.kickMin, f.kickMax, f.cutDb, f.bassHz, true, f.phase };
    // a column wider than a bin: repeat it so the trace stays continuous
    if (last >= 0) {
        const int gap = (bin - last + kBins) % kBins;
        if (gap > 1 && gap < kBins / 8)
            for (int k = 1; k < gap; ++k) {
                // Never smear the next downbeat into the tail of the previous cycle.
                const int next = (last + k) % kBins;
                into[(size_t) next] = next > bin ? into[(size_t) last] : fresh;
            }
    }
    into[(size_t) bin] = fresh;
    last = bin;
}

void RecoilScope::add(const recoil::ScopeFrame& f) {
    bpm = f.bpm;
    double pos = std::fmod(f.ppq, beats);
    if (pos < 0.0) pos += beats;
    store(bins, lastBin, jlimit(0, kBins - 1, (int) (pos / beats * kBins)), f);
    addToFold(f);
    addToHistory(f);
}

void RecoilScope::addToFold(const recoil::ScopeFrame& in) {
    auto level = [](const recoil::ScopeFrame& f) { return jmax(-f.kickMin, f.kickMax); };
    auto file = [this](const recoil::ScopeFrame& f) {
        if (f.curvePhase >= 0.0f && f.curvePhase < 1.0f)
            store(fold, lastFold, jlimit(0, kBins - 1, (int) (f.curvePhase * kBins)), f);
    };
    // A host-synced downbeat is already the origin. Do not pull it
    // backwards into the previous kick's tail.
    if (!audioMode()) {
        foldWait.clear();
        foldShift = 0.0f;
        lastPhase = 2.0f;
        file(in);
        return;
    }
    const int stride = recoil::Ducker::kScopeStride;
    const double fs = jmax(1.0, proc.currentSampleRate());
    const int maxLag = jmax(1, (int) (0.01 * fs / stride)); // look back at most 10 ms for the kick's start

    auto f = in;
    const bool trigger = f.curvePhase < lastPhase && f.curvePhase < 0.5f; // the curve restarted
    lastPhase = in.curvePhase;
    if (trigger) {
        // the kick's start: walk back while it is still at least a tenth of its level at detection
        size_t onset = foldWait.size();
        const float floor = 0.1f * level(f);
        while (onset > 0 && foldWait.size() - onset < (size_t) maxLag && floor > 0.0f && level(foldWait[onset - 1]) >= floor) --onset;
        for (size_t i = 0; i < onset; ++i) file(foldWait[i]);
        const float lenBeats = RecoilAudioProcessor::kLengths[jlimit(0, 4, roundToInt(proc.apvts.getRawParameterValue(TzIds::length)->load()))];
        const double lenFrames = jmax(1.0, lenBeats * 60.0 / jmax(20.0f, f.bpm) * fs / stride);
        for (size_t i = onset; i < foldWait.size(); ++i) {
            foldWait[i].curvePhase = (float) ((double) (i - onset) / lenFrames);
            file(foldWait[i]);
        }
        foldShift = (float) ((double) (foldWait.size() - onset) / lenFrames);
        foldWait.clear();
    }
    if (f.curvePhase < 1.0f) f.curvePhase += foldShift;
    foldWait.push_back(f);
    while ((int) foldWait.size() > maxLag) {
        file(foldWait.front());
        foldWait.pop_front();
    }
}

namespace {
float levelDb(float lo, float hi) { return 20.0f * std::log10(jmax(1e-6f, jmax(-lo, hi))); }
} // namespace

void RecoilScope::addToHistory(const recoil::ScopeFrame& f) {
    cur.in = jmax(cur.in, levelDb(f.inMin, f.inMax));
    cur.out = jmax(cur.out, levelDb(f.outMin, f.outMax));
    cur.kick = jmax(cur.kick, f.kickDetDb);
    cur.cut = jmin(cur.cut, f.cutDb);
    cur.phase = f.phase;
    curSamples += recoil::Ducker::kScopeStride;
    if (curSamples >= (int) (proc.currentSampleRate() * 0.005)) {
        cur.set = true;
        hist[(size_t) histPos] = cur;
        histPos = (histPos + 1) % kHist;
        cur = {};
        curSamples = 0;
    }
}

void RecoilScope::setView(View v) {
    if (view != v) gate.invalidate();
    view = v;
    grab = hover = Grab::None;
    repaint();
}

void RecoilScope::tick() {
    float inPk = -120, outPk = -120, kickPk = -120, cutPk = 0;
    // ppq only shows in the timeline (its write head); the engine's clock runs while the host is stopped
    auto same = [timeline = view == View::Timeline](const recoil::ScopeFrame& a, const recoil::ScopeFrame& b) {
        const float x[] = { a.inMin - b.inMin, a.inMax - b.inMax, a.outMin - b.outMin, a.outMax - b.outMax, a.kickMin - b.kickMin,
                            a.kickMax - b.kickMax, a.cutDb - b.cutDb, a.bpm - b.bpm, a.bassHz - b.bassHz, a.curvePhase - b.curvePhase,
                            a.kickDetDb - b.kickDetDb };
        for (float d : x) if (std::abs(d) > 1e-5f) return false;
        return !timeline || a.ppq == b.ppq;
    };
    bool framesMoved = false;
    for (int n; (n = proc.popScope(scratch.data(), (int) scratch.size())) > 0;) {
        for (int i = 0; i < n; ++i) {
            const auto& f = scratch[(size_t) i];
            // Stopped hosts can still deliver silent buffers and a free-running
            // clock. Keep the last waveform still while the meters decay.
            if (!f.playing && f.inMin == 0 && f.inMax == 0 && f.outMin == 0 && f.outMax == 0
                && f.kickMin == 0 && f.kickMax == 0 && f.bpm == bpm && view != View::Meter)
                continue;
            if (!same(f, lastFrame)) { framesMoved = true; lastFrame = f; }
            add(f);
            inPk = jmax(inPk, levelDb(f.inMin, f.inMax));
            outPk = jmax(outPk, levelDb(f.outMin, f.outMax));
            kickPk = jmax(kickPk, f.kickDetDb);
            cutPk = jmin(cutPk, f.cutDb);
        }
        if (n < (int) scratch.size()) break;
    }
    // meters: jump up at once, fall 24 dB/s; peaks hold for 1.5 s
    {
        const double now = uiClock() / 1000.0;
        const float fall = lastMeterTime > 0.0 ? (float) jlimit(0.0, 0.1, now - lastMeterTime) * 24.0f : 0.0f;
        lastMeterTime = now;
        auto meter = [&](Meter& m, float v) {
            m.level = jmax(v, m.level - fall);
            if (v >= m.peak || now - m.peakAt > 1.5) { m.peak = v; m.peakAt = now; }
        };
        meter(mIn, inPk); meter(mOut, outPk); meter(mKick, kickPk); meter(mCut, -cutPk);
    }
    if (grab == Grab::None) shape = proc.shapeForDisplay();
    const bool heatMoved = view == View::Spectrum && spectrum.update();

    // lane zoom: the loudest peak in view fills most of its lane; grows at once, shrinks slowly
    // shrink-back eases by elapsed time (tau 0.8 s), so it's the same speed at 60, 120 or 180 Hz
    const double nowZ = uiClock() / 1000.0;
    const float dtZ = lastZoomTime > 0.0 ? (float) jlimit(0.0, 0.1, nowZ - lastZoomTime) : 0.0f;
    lastZoomTime = nowZ;
    const bool waves = view == View::Curve || view == View::Timeline;
    if (waves) {
        float kickPeak = 0.0f, bassPeak = 0.0f;
        for (const auto& b : view == View::Curve ? fold : bins)
            if (b.set) {
                kickPeak = jmax(kickPeak, -b.kickMin, b.kickMax);
                bassPeak = jmax(jmax(bassPeak, -b.inMin, b.inMax), jmax(-b.outMin, b.outMax));
            }
        const float grow = 1.0f - std::exp(-dtZ / 0.8f);
        auto zoom = [grow](float& scale, float peak, float fill) {
            const float want = fill / jmax(peak, 0.01f);
            scale = (scale <= 0.0f || want < scale) ? want : scale + (want - scale) * grow; // 0 = not set yet
        };
        zoom(kickScale, kickPeak, 0.95f);
        zoom(bassScale, bassPeak, 0.8f); // a little smaller than the kick, so the kick reads around it
    }

    // Identical frames land in the same bins (the playhead isn't moving), so the curve and
    // timeline views only change with new frames. The meter history (3 s) keeps scrolling a while after the last change.
    if (framesMoved) lastMotion = nowZ;
    const double still = nowZ - lastMotion;
    double params = 0.0;
    int k = 0;
    for (auto* prm : proc.getParameters()) params += (double) prm->getValue() * (double) ++k;
    const float meters[] = { mIn.level, mIn.peak, mOut.level, mOut.peak, mKick.level, mKick.peak, mCut.level, mCut.peak };
    static_assert(sizeof(recoil::CurvePoint) == 3 * sizeof(float));
    gate.begin();
    if (view == View::Meter) gate.track(meters, 8, 0.05f, -100.0f);
    if (waves) {
        gate.track(&kickScale, 1, 1e-3f * kickScale);
        gate.track(&bassScale, 1, 1e-3f * bassScale);
    }
    if (view == View::Curve) {
        gate.track(&shape.pts[0].t, 3 * shape.count, 1e-5f);
        gate.value(shape.count);
    }
    gate.value(params);
    gate.value((int) view);
    gate.value(proc.sidechainConnected()); // legend and hints
    gate.value(proc.engine().sidechainActive());
    gate.value(hoverPos.x); // the readouts follow the mouse
    gate.value(hoverPos.y);
    const double angle = phaseBar != nullptr ? phaseBar->shownAngle() : 0.0;
    gate.value(angle);
    const bool turning = angle != lastAngle;
    lastAngle = angle;
    if (view == View::Spectrum)
        for (const float* a : { spectrum.in, spectrum.out, spectrum.kick, spectrum.peak, spectrum.cut })
            gate.track(a, TzSpectrum::kPoints, 0.05f, -97.0f);
    if (view == View::Spectrum) gate.track(spectrum.match, TzSpectrum::kPoints, 0.005f);
    const bool scrolling = (view == View::Meter && still < 3.2) || heatMoved;
    const bool scopeMoved = framesMoved && view != View::Spectrum;
    // Velvet's frame rate: 60 fps while something moves fast or the mouse is in, else 30 (easing is time-based)
    vblank.setFps(rate.fps(nowZ, scopeMoved || turning || gate.motion() > 10.0f || hoverPos.x >= 0.0f || grab != Grab::None));
    if (gate.end() || scopeMoved || scrolling) repaint();
}

// ------------------------------------------------------------------------------------ paint

void RecoilScope::paint(Graphics& g) {
    const float scale = jlimit(0.5f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int key = (int) view * 8 + (beats > 4.0 ? 4 : 0) + (audioMode() ? 2 : 0) + (proc.sidechainConnected() ? 1 : 0);
    if (staticLayer.isNull() || key != staticKey || std::abs(staticScale - scale) > 1e-3f) {
        staticLayer = Image(Image::RGB, jmax(1, roundToInt((float) getWidth() * scale)), jmax(1, roundToInt((float) getHeight() * scale)), false);
        Graphics sg(staticLayer);
        sg.addTransform(AffineTransform::scale(scale));
        paintStatic(sg);
        staticScale = scale;
        staticKey = key;
    }
    g.drawImageTransformed(staticLayer, AffineTransform::scale(1.0f / staticScale));
    if (view == View::Curve) paintCurve(g);
    else if (view == View::Meter) paintMeter(g);
    else if (view == View::Spectrum) paintSpectrum(g);
    else paintTimeline(g);
}

void RecoilScope::paintStatic(Graphics& g) const {
    using Icon = v6::LegendIcon;
    g.fillAll(col::well);
    g.setColour(col::line);
    g.fillRect(0.0f, (float) getHeight() - 1.0f, (float) getWidth(), 1.0f); // .stage border-bottom
    const auto p = kPlot;
    const bool audio = audioMode();
    auto vline = [&](float x, bool major, Rectangle<float> r) {
        v6::timeGridLine(g, x, r.getY(), r.getBottom(), major);
    };
    if (view == View::Curve) {
        for (int k = 0; k <= 16; ++k) vline(xOfT((float) k / 16.0f), k % 4 == 0, p);
        for (int k = 0; k <= 4; ++k) v6::stageLine(g, p, yOfV((float) k / 4.0f), k % 2 == 0);
        const char* frac[] = { "0", "1/4", "1/2", "3/4" };
        for (int k = 0; k < 4; ++k) v6::stageScale(g, frac[k], xOfT((float) k / 4.0f), p.getBottom() + 15, Justification::horizontallyCentred);
        v6::legend(g, 18, 13, { { kWaveOut, Icon::ducked, "OUTPUT" }, { kWaveIn, Icon::wave, "INPUT" }, { col::cryo, Icon::kick, "KICK" }, { col::cryoHi, Icon::duckCurve, "CURVE" }, { kClash, Icon::clash, "CLASH" } });
    } else if (view == View::Timeline) {
        const int sixteenths = roundToInt(beats * 4.0);
        for (int k = 0; k <= sixteenths; ++k) {
            const float x = p.getX() + p.getWidth() * (float) k / (float) sixteenths;
            vline(x, k % 4 == 0, p);
            if (k % 4 != 0 || k == sixteenths) continue;
            const int beat = k / 4;
            v6::stageScale(g, beats > 4.0 ? String(beat / 4 + 1) + "." + String(beat % 4 + 1) : String(beat + 1), x, p.getBottom() + 15,
                           Justification::horizontallyCentred);
        }
        v6::stageLine(g, p, kWaveLane.getCentreY(), true);
        v6::legend(g, 18, 13, { { kWaveOut, Icon::ducked, "OUTPUT" }, { kWaveIn, Icon::wave, "INPUT" }, { col::cryo, Icon::kick, "KICK" }, { kClash, Icon::clash, "CLASH" } });
    } else if (view == View::Meter) {
        const auto m = kMeterPlot;
        for (int db = 0; db >= -60; db -= 12) {
            v6::stageLine(g, m, yOfDb((float) db), db == 0 || db == -36);
            v6::stageScale(g, db == 0 ? String("dB") : String(db), m.getX() - 10, yOfDb((float) db), Justification::right);
        }
        for (int k = 1; k < 6; ++k) vline(m.getRight() - m.getWidth() * (float) k / 6.0f, k % 2 == 0, m); // half seconds
        for (int k = 1; k <= 3; ++k)
            v6::stageScale(g, "-" + String(k) + " s", m.getRight() - m.getWidth() * (float) k / 3.0f, m.getBottom() + 15, Justification::horizontallyCentred);
        v6::stageScale(g, "NOW", m.getRight(), m.getBottom() + 15, Justification::horizontallyCentred);
        if (audio) v6::legend(g, 18, 13, { { kOut, Icon::ducked, "OUTPUT" }, { kIn, Icon::wave, "INPUT" }, { kKick, Icon::kick, "KICK AT THE THRESHOLD" }, { col::cryo, Icon::cut, "CUT" }, { kClash, Icon::clash, "CLASH" } });
        else v6::legend(g, 18, 13, { { kOut, Icon::ducked, "OUTPUT" }, { kIn, Icon::wave, "INPUT" }, { col::cryo, Icon::cut, "CUT" } });
    } else {
        for (int db = -12; db >= -84; db -= 12) {
            const float y = p.getY() + p.getHeight() * (-6.0f - (float) db) / 90.0f;
            v6::stageLine(g, p, y, false);
            v6::stageScale(g, String(db), p.getRight() + 10, y, Justification::left, true);
        }
        v6::stageFreqGrid(g, p, [&](double f) { return p.getX() + (float) (std::log(f / 20.0) / std::log(1000.0)) * p.getWidth(); });
        v6::stageScale(g, "CUT", p.getX() - 10, p.getY(), Justification::right);
        for (int c : { 6, 12, 18, 24 }) v6::stageScale(g, String(-c), p.getX() - 10, p.getY() + p.getHeight() * 0.3f * (float) c / 24.0f, Justification::right);
        if (proc.sidechainConnected()) v6::legend(g, 18, 13, { { kOut, Icon::tamed, "OUTPUT" }, { kIn, Icon::spectrum, "INPUT" }, { kKick, Icon::kick, "KICK" }, { col::cryo, Icon::cut, "CUT" }, { kClash, Icon::clash, "CLASH" } });
        else v6::legend(g, 18, 13, { { kOut, Icon::tamed, "OUTPUT" }, { kIn, Icon::spectrum, "INPUT" }, { col::cryo, Icon::cut, "CUT" } });
    }
}

Point<float> RecoilScope::turn() const {
    const float a = degreesToRadians((float) (phaseBar != nullptr ? phaseBar->shownAngle() : 0.0));
    return { std::cos(a), std::sin(a) };
}

// A light around the centre line, as tall as the loss there: it grows out of each kick the bass
// takes away from and melts as the phase turns, without waiting for the next kick.
void RecoilScope::paintClash(Graphics& g, const std::vector<Bin>& from, Rectangle<float> lane) {
    constexpr int kStep = 8, kN = kBins / kStep; // 4 px
    const auto to = turn();
    float xs[kN], act[kN];
    float most = 0.0f;
    for (int i = 0; i < kN; ++i) {
        float loss = 0.0f;
        for (int k = 0; k < kStep; ++k)
            if (const auto& b = from[(size_t) (i * kStep + k)]; b.set) loss += std::sqrt(jmax(0.0f, -b.phase.match(to.x, to.y))) * b.phase.level();
        xs[i] = lane.getX() + lane.getWidth() * ((float) i + 0.5f) / (float) kN;
        act[i] = loss / (float) kStep;
        most = jmax(most, act[i]);
    }
    if (most < 0.12f) return;
    for (int pass = 0; pass < 8; ++pass) { // no ripple, and no corners where a kick starts
        float prev = act[0];
        for (int i = 0; i < kN; ++i) {
            const float here = act[i];
            act[i] = (prev + 2.0f * here + act[jmin(kN - 1, i + 1)]) * 0.25f;
            prev = here;
        }
    }
    float top[kN], bottom[kN];
    const float mid = lane.getCentreY(), half = lane.getHeight() * 0.5f;
    for (int i = 0; i < kN; ++i) { top[i] = mid - half * act[i]; bottom[i] = mid + half * act[i]; }
    clashGlow.paint(g, lane, xs, top, act, kN, mid, true);
    ClashGlow::edge(g, lane, xs, top, act, kN);
    ClashGlow::edge(g, lane, xs, bottom, act, kN);
}

void RecoilScope::paintMatchPill(Graphics& g, Rectangle<float> p, const recoil::PhaseAlign::Local& at) const {
    if (grab != Grab::None || hover != Grab::None || at.level() < 0.08f) return;
    const auto to = turn();
    const float m = at.match(to.x, to.y);
    g.setColour(col::white(0.14f));
    g.fillRect(std::round(hoverPos.x), p.getY(), 1.0f, p.getHeight());
    const bool flip = hoverPos.x > p.getX() + p.getWidth() * 0.7f;
    v6::pill(g, p, (m < -0.1f ? "CLASH " : m > 0.1f ? "ADDS UP " : "NEUTRAL ") + matchDb(m), hoverPos.x + (flip ? -12.0f : 12.0f),
             jlimit(p.getY() + 4, p.getBottom() - 26, hoverPos.y - 28), flip ? 1 : -1);
}

// where the host (or the curve) is right now: a hairline with a short trail
void RecoilScope::paintHead(Graphics& g, float x) const {
    v6::playhead(g, x, kPlot.getY(), kPlot.getBottom());
}

void RecoilScope::paintHint(Graphics& g, const String& t, Point<float> centre) const {
    const auto box = Rectangle<float>(0, 0, 184, 32).withCentre(centre);
    g.setColour(col::rgba(9, 11, 15, 0.92f));
    g.fillRoundedRectangle(box, 4);
    g.setColour(col::white(0.15f));
    g.drawRoundedRectangle(box, 4, 1);
    v6::text(g, t, box, v6::sans(11, 500, 0.1f), col::ink1);
}

void RecoilScope::paintTimeline(Graphics& g) {
    auto xOf = [](int i) { return kPlot.getX() + kPlot.getWidth() * ((float) i + 0.5f) / (float) kBins; };
    paintWaves(g, bins, lastBin, kWaveLane, 1.0f);
    paintClash(g, bins, kWaveLane);
    if (lastBin >= 0) paintHead(g, xOf(lastBin));
    if (kPlot.contains(hoverPos)) paintMatchPill(g, kPlot, bins[(size_t) jlimit(0, kBins - 1, (int) (tAt(hoverPos.x) * kBins))].phase);

    // sidechain hint (Audio mode only: Sync needs no sidechain)
    if (audioMode() && !proc.sidechainConnected()) paintHint(g, "NO SIDECHAIN", kWaveLane.getCentre());
    else if (audioMode() && !proc.engine().sidechainActive()) paintHint(g, "WAITING FOR KICK", kWaveLane.getCentre());
}

// ------------------------------------------------------------------------------------ curve editor

bool RecoilScope::editable() const {
    const bool sync = proc.apvts.getRawParameterValue(TzIds::trigger)->load() > 0.5f;
    return sync || proc.selectedCurve() != recoil::Curve::Follow;
}

float RecoilScope::xOfT(float t) const { return kPlot.getX() + kPlot.getWidth() * t; }
float RecoilScope::tAt(float x) const { return jlimit(0.0f, 1.0f, (x - kPlot.getX()) / kPlot.getWidth()); }
// v = 0 (untouched) at the top, v = 1 (full depth) at the bottom
float RecoilScope::yOfV(float v) const { return kCurvePlot.getY() + kCurvePlot.getHeight() * v; }
float RecoilScope::vAt(float y) const { return jlimit(0.0f, 1.0f, (y - kCurvePlot.getY()) / kCurvePlot.getHeight()); }

std::pair<RecoilScope::Grab, int> RecoilScope::grabAt(Point<float> m) const {
    if (view == View::Meter) {
        const bool audio = proc.apvts.getRawParameterValue(TzIds::trigger)->load() < 0.5f;
        const float ty = yOfDb(proc.apvts.getRawParameterValue(TzIds::threshold)->load());
        if (audio && kMeterPlot.contains(m) && std::abs(m.y - ty) < 7.0f) return { Grab::Threshold, 0 };
        return { Grab::None, -1 };
    }
    if (view != View::Curve || !editable()) return { Grab::None, -1 };
    for (int i = 0; i < shape.count; ++i)
        if (m.getDistanceFrom({ xOfT(shape.pts[(size_t) i].t), yOfV(shape.pts[(size_t) i].v) }) < 10.0f) return { Grab::Point, i };
    for (int i = 0; i + 1 < shape.count; ++i) {
        const auto& a = shape.pts[(size_t) i];
        const auto& b = shape.pts[(size_t) i + 1];
        if (std::abs(b.v - a.v) < 0.01f) continue; // a flat segment has nothing to bend
        const float tm = 0.5f * (a.t + b.t);
        if (m.getDistanceFrom({ xOfT(tm), yOfV(shape.eval(tm)) }) < 9.0f) return { Grab::Bend, i };
    }
    return { Grab::None, -1 };
}

// One undo step per edit: the old drawn curve, and the curve choice the edit may have switched to Custom.
void RecoilScope::beginCurveEdit() {
    curveBefore = proc.drawnCurve();
    proc.undo.beginNewTransaction("Draw curve");
    proc.apvts.getParameter(TzIds::curve)->beginChangeGesture();
}

void RecoilScope::endCurveEdit() {
    proc.apvts.getParameter(TzIds::curve)->endChangeGesture();
    proc.recordCurveEdit(curveBefore);
    curveBefore = proc.drawnCurve();
}

void RecoilScope::commit() { proc.editCurve(shape); repaint(); }

void RecoilScope::mouseMove(const MouseEvent& e) {
    hoverPos = e.position;
    if (view == View::Spectrum) { setMouseCursor(MouseCursor::CrosshairCursor); return; } // repainted every frame
    const auto [g, i] = grabAt(e.position);
    if (g != hover || i != hoverIndex) { hover = g; hoverIndex = i; repaint(); }
    setMouseCursor(g == Grab::Point ? MouseCursor::DraggingHandCursor
                   : (g == Grab::Bend || g == Grab::Threshold) ? MouseCursor::UpDownResizeCursor
                   : (view == View::Curve && editable()) ? MouseCursor::CrosshairCursor : MouseCursor::NormalCursor);
}

void RecoilScope::mouseExit(const MouseEvent&) { hover = Grab::None; hoverIndex = -1; hoverPos = { -1.0f, -1.0f }; repaint(); }

void RecoilScope::mouseDown(const MouseEvent& e) {
    std::tie(grab, grabIndex) = grabAt(e.position);
    if (grab == Grab::Threshold) {
        proc.undo.beginNewTransaction("Threshold");
        proc.apvts.getParameter(TzIds::threshold)->beginChangeGesture();
    } else if (grab != Grab::None) {
        beginCurveEdit();
    }
}

void RecoilScope::mouseDrag(const MouseEvent& e) {
    if (grab == Grab::Threshold) {
        auto* prm = proc.apvts.getParameter(TzIds::threshold);
        prm->setValueNotifyingHost(prm->convertTo0to1(jlimit(-60.0f, 0.0f, dbAt(e.position.y))));
        repaint();
        return;
    }
    if (grab == Grab::Point) {
        shape.move(grabIndex, tAt(e.position.x), vAt(e.position.y));
    } else if (grab == Grab::Bend) {
        const auto& a = shape.pts[(size_t) grabIndex];
        const auto& b = shape.pts[(size_t) grabIndex + 1];
        shape.setTension(grabIndex, recoil::CurveShape::tensionThrough(a.v, b.v, vAt(e.position.y)));
    } else {
        return;
    }
    commit();
}

void RecoilScope::mouseUp(const MouseEvent&) {
    if (grab == Grab::Threshold) proc.apvts.getParameter(TzIds::threshold)->endChangeGesture();
    else if (grab != Grab::None) endCurveEdit();
    grab = Grab::None;
    grabIndex = -1;
}

void RecoilScope::mouseDoubleClick(const MouseEvent& e) {
    if (view != View::Curve || !editable()) return;
    const auto [g, i] = grabAt(e.position);
    // the second press on a point already began an edit, which mouseUp ends
    const bool editing = grab == Grab::Point || grab == Grab::Bend;
    if (!editing) beginCurveEdit();
    if (g == Grab::Point) shape.remove(i);                       // the end points stay
    else if (g == Grab::None) shape.add(tAt(e.position.x), vAt(e.position.y));
    commit();
    if (!editing) endCurveEdit();
}

// Each signal as a peak waveform in the spectrum's look: a faint body and a clean contour. The bass
// is silver (the input a ghost behind what is left of it); the kick is lit cryo, glowing where loud.
void RecoilScope::paintWaves(Graphics& g, const std::vector<Bin>& from, int last, Rectangle<float> lane, float alpha) {
    constexpr int kStep = 3; // 1.5 px, on a fixed grid: it must not shift as the write head moves the run's start
    auto xOf = [](int i) { return kPlot.getX() + kPlot.getWidth() * ((float) i + 0.5f) / (float) kBins; };
    const float mid = lane.getCentreY(), half = lane.getHeight() * 0.5f;
    auto& act = waveActivity;
    auto layer = [&](int a, int b, float scale, float Bin::* lo, float Bin::* hi, v6::WaveRole role) {
        const bool lit = role == v6::WaveRole::active;
        waveTrace.clear();
        act.clear();
        for (int i = a, next; i < b; i = next) {
            next = (i / kStep + 1) * kStep;
            float mn = from[(size_t) i].*lo, mx = from[(size_t) i].*hi;
            for (int k = i + 1; k < jmin(b, next); ++k) {
                mn = jmin(mn, from[(size_t) k].*lo);
                mx = jmax(mx, from[(size_t) k].*hi);
            }
            const float vTop = jlimit(-1.0f, 1.0f, mx * scale), vBot = jlimit(-1.0f, 1.0f, mn * scale);
            waveTrace.add(xOf(i), mid - half * vTop, mid - half * vBot);
            if (lit)
                act.push_back(alpha * alpha * 0.55f * jlimit(0.0f, 1.0f, (vTop - vBot) * 1.2f)); // a soft light, only where the kick is loud
        }
        const int n = (int) act.size();
        for (int pass = 0; n > 1 && pass < 2; ++pass) { // 1-2-1 blur: the light swells along the kick instead of flickering per bin
            float prev = act[0];
            for (int k = 0; k < n; ++k) {
                const float here = act[(size_t) k];
                act[(size_t) k] = (prev + 2 * here + act[(size_t) jmin(n - 1, k + 1)]) * 0.25f;
                prev = here;
            }
        }
        waveTrace.paint(g, lane, role, alpha, lit ? act.data() : nullptr);
    };
    for (int i = 0; i < kBins;) { // runs of filled bins, split at the write head
        while (i < kBins && !from[(size_t) i].set) ++i;
        const int a = i;
        while (i < kBins && from[(size_t) i].set && !(i > a && i - 1 == last)) ++i;
        if (i <= a) continue;
        layer(a, i, bassScale, &Bin::inMin, &Bin::inMax, v6::WaveRole::input);
        layer(a, i, kickScale, &Bin::kickMin, &Bin::kickMax, v6::WaveRole::active);
        layer(a, i, bassScale, &Bin::outMin, &Bin::outMax, v6::WaveRole::output);
    }
}

void RecoilScope::paintCurve(Graphics& g) {
    const auto p = kPlot;
    const bool canEdit = editable();
    const float depth = proc.apvts.getRawParameterValue(TzIds::depth)->load();
    const float lenBeats = RecoilAudioProcessor::kLengths[jlimit(0, 4, roundToInt(proc.apvts.getRawParameterValue(TzIds::length)->load()))];
    const double lenMs = lenBeats * 60000.0 / jmax(20.0f, bpm);

    // ---- the kick and bass of the last few triggers, behind the curve
    paintWaves(g, fold, lastFold, p.reduced(0, 10), 0.75f);
    paintClash(g, fold, p.reduced(0, 10));

    // ---- the curve, hanging from the top: the filled area is what is taken out at each moment
    const float att = proc.apvts.getRawParameterValue(TzIds::attack)->load();
    const float hold = proc.apvts.getRawParameterValue(TzIds::hold)->load();
    const float rel = proc.apvts.getRawParameterValue(TzIds::release)->load();
    auto vAtT = [&](float t) {
        if (canEdit) return shape.eval(t);
        // Follow kick: preview of attack / hold / release over the curve length
        const float ms = t * (float) lenMs;
        if (ms < att) return 1.0f - std::exp(-3.0f * ms / jmax(0.1f, att));
        if (ms < att + hold) return 1.0f;
        return std::exp(-(ms - att - hold) / jmax(1.0f, rel));
    };
    constexpr int kN = 357; // 3 px apart
    float xs[kN], ys[kN], act[kN];
    const float lit = jmin(1.0f, depth / 4.5f); // at depth 0 the curve does nothing
    Path line, fill;
    fill.startNewSubPath(p.getX(), yOfV(0));
    for (int i = 0; i < kN; ++i) {
        const float t = (float) i / (float) (kN - 1), x = xOfT(t), v = vAtT(t), y = yOfV(v);
        if (i == 0) line.startNewSubPath(x, y); else line.lineTo(x, y);
        fill.lineTo(x, y);
        xs[i] = x; ys[i] = y; act[i] = v * lit;
    }
    fill.lineTo(p.getRight(), yOfV(0));
    fill.closeSubPath();
    g.setGradientFill(ColourGradient(col::cryoA(0.015f), 0, yOfV(0), col::cryoA(0.17f * lit + 0.02f), 0, yOfV(1), false));
    g.fillPath(fill);
    if (canEdit) {
        g.setColour(kBase);
        g.strokePath(line, PathStrokeType(1.35f));
        v6::strokeGlowCurve(g, p, xs, ys, act, kN, 1.6f);
    } else { // dashed: a preview, not a shape you can drag
        Path dashed;
        const float dash[] = { 7.0f, 5.0f };
        PathStrokeType(1.8f).createDashedStroke(dashed, line, dash, 2);
        g.setColour(col::cryo);
        g.fillPath(dashed);
    }

    // ---- where the curve is right now
    if (lastFold >= 0) {
        const float t = ((float) lastFold + 0.5f) / (float) kBins;
        paintHead(g, xOfT(t));
        const Point<float> c { xOfT(t) + 0.5f, yOfV(vAtT(t)) };
        g.setColour(col::cryoA(0.35f));
        g.fillEllipse(Rectangle<float>(14, 14).withCentre(c));
        g.setColour(Colours::white);
        g.fillEllipse(Rectangle<float>(7, 7).withCentre(c));
    }

    // ---- handles: points (drag), bend dots between them (drag up / down)
    if (canEdit) {
        for (int i = 0; i + 1 < shape.count; ++i) {
            const auto& a = shape.pts[(size_t) i];
            const auto& b = shape.pts[(size_t) i + 1];
            if (std::abs(b.v - a.v) < 0.01f) continue;
            const float tm = 0.5f * (a.t + b.t);
            const bool hot = (hover == Grab::Bend && hoverIndex == i) || (grab == Grab::Bend && grabIndex == i);
            const float d = hot ? 9.0f : 6.0f;
            g.setColour(hot ? col::cryoHi : col::cryo);
            g.fillEllipse(Rectangle<float>(d, d).withCentre({ xOfT(tm), yOfV(shape.eval(tm)) }));
        }
        for (int i = 0; i < shape.count; ++i) { // drawn like the range handles
            const auto& pt = shape.pts[(size_t) i];
            const bool hot = (hover == Grab::Point && hoverIndex == i) || (grab == Grab::Point && grabIndex == i);
            const float d = hot ? 13.0f : 11.0f;
            const auto r = Rectangle<float>(d, d).withCentre({ xOfT(pt.t), yOfV(pt.v) });
            g.setColour(col::well);
            g.fillEllipse(r);
            g.setColour(hot ? col::cryoHi : col::cryo);
            g.drawEllipse(r, 1.8f);
        }
    }

    // ---- cut depth on the left, the curve's length under it
    for (int k = 0; k <= 4; ++k)
        v6::stageScale(g, k == 0 ? String("dB") : String(-depth * (float) k / 4.0f, 1), p.getX() - 10, yOfV((float) k / 4.0f), Justification::right);
    v6::stageScale(g, proc.apvts.getParameter(TzIds::length)->getCurrentValueAsText() + " note" + String::fromUTF8(" \xc2\xb7 ") + String(roundToInt(lenMs)) + " ms",
                   p.getRight(), p.getBottom() + 15, Justification::right);

    if (p.contains(hoverPos)) paintMatchPill(g, p, fold[(size_t) jlimit(0, kBins - 1, (int) (tAt(hoverPos.x) * kBins))].phase);
    if (audioMode() && !proc.sidechainConnected()) paintHint(g, "NO SIDECHAIN", p.getCentre().translated(0, p.getHeight() * 0.25f));
}

// ------------------------------------------------------------------------------------ meter view

float RecoilScope::yOfDb(float db) const { return kMeterPlot.getY() + kMeterPlot.getHeight() * jlimit(0.0f, 1.0f, -db / 60.0f); }
float RecoilScope::dbAt(float y) const { return -60.0f * jlimit(0.0f, 1.0f, (y - kMeterPlot.getY()) / kMeterPlot.getHeight()); }

void RecoilScope::paintMeter(Graphics& g) {
    const auto p = kMeterPlot;
    const bool audio = audioMode();
    const float thr = proc.apvts.getRawParameterValue(TzIds::threshold)->load();
    const float rng = proc.apvts.getRawParameterValue(TzIds::range)->load();
    const float cutLane = p.getHeight() * 0.35f;

    // ---- threshold and range (Audio mode): ducking starts in the shaded range, full at the line
    if (audio) {
        const float y0 = yOfDb(thr), y1 = yOfDb(thr - rng);
        g.setGradientFill(ColourGradient(col::cryoA(0.13f), 0, y0, col::cryoA(0.0f), 0, y1, false));
        g.fillRect(Rectangle<float>(p.getX(), y0, p.getWidth(), y1 - y0));
    }

    // ---- history: bass in and out as levels, the kick (after the sidechain filter) as a line, the
    //      cut hanging from the top
    auto xOf = [&](int k) { return p.getX() + p.getWidth() * ((float) k + 0.5f) / (float) kHist; };
    Path inLine, outLine, kickLine, cutLine;
    std::vector<float> xs, ys, act, clash, both;
    const auto angle = turn();
    float mostClash = 0.0f;
    float x0 = 0.0f, x1 = 0.0f;
    bool started = false, kickStarted = false;
    for (int k = 0; k < kHist; ++k) {
        const auto& h = hist[(size_t) ((histPos + k) % kHist)];
        if (!h.set) continue;
        const float x = x1 = xOf(k);
        auto to = [x](Path& path, bool first, float y) { if (first) path.startNewSubPath(x, y); else path.lineTo(x, y); };
        if (!started) x0 = x;
        to(inLine, !started, yOfDb(h.in));
        to(outLine, !started, yOfDb(h.out));
        to(cutLine, !started, p.getY() + cutLane * jlimit(0.0f, 1.0f, -h.cut / 24.0f));
        both.push_back(yOfDb(jmin(h.out, h.kick)));
        clash.push_back(std::sqrt(jmax(0.0f, -h.phase.match(angle.x, angle.y))) * h.phase.level());
        mostClash = jmax(mostClash, clash.back());
        started = true;
        if (h.kick > -100.0f) { to(kickLine, !kickStarted, yOfDb(h.kick)); kickStarted = true; }
        xs.push_back(x); ys.push_back(p.getY() + cutLane * jlimit(0.0f, 1.0f, -h.cut / 24.0f)); act.push_back(activityOf(-h.cut));
    }
    if (started) {
        auto closed = [&](const Path& line, float y) {
            Path a = line;
            a.lineTo(x1, y);
            a.lineTo(x0, y);
            a.closeSubPath();
            return a;
        };
        g.setColour(kIn.withAlpha(0.10f));
        g.fillPath(closed(inLine, p.getBottom()));
        g.setGradientFill(ColourGradient(kOut.withAlpha(0.22f), 0, p.getY(), kOut.withAlpha(0.02f), 0, p.getBottom(), false));
        g.fillPath(closed(outLine, p.getBottom()));
        g.setGradientFill(ColourGradient(col::cryoA(0.04f), 0, p.getY(), col::rgba(155, 228, 255, 0.30f), 0, p.getY() + cutLane, false));
        g.fillPath(closed(cutLine, p.getY()));
        const bool clashing = mostClash > 0.12f; // under both the kick and the bass: what they share and lose
        if (clashing) clashGlow.paint(g, p, xs.data(), both.data(), clash.data(), (int) xs.size(), p.getBottom(), false);
        g.setColour(kIn.withAlpha(0.8f));
        g.strokePath(inLine, PathStrokeType(1.05f));
        g.setColour(kOut.withAlpha(0.85f));
        g.strokePath(outLine, PathStrokeType(1.2f));
        if (audio) {
            g.setColour(kKick.withAlpha(0.85f));
            g.strokePath(kickLine, PathStrokeType(1.2f));
        }
        if (clashing) ClashGlow::edge(g, p, xs.data(), both.data(), clash.data(), (int) xs.size());
        g.setColour(kBase);
        g.strokePath(cutLine, PathStrokeType(1.1f));
        v6::strokeGlowCurve(g, p, xs.data(), ys.data(), act.data(), (int) xs.size(), 1.4f);
    }

    // ---- threshold line, draggable
    if (audio) {
        const float y = yOfDb(thr);
        const bool hot = hover == Grab::Threshold || grab == Grab::Threshold;
        g.setColour(hot ? col::cryoHi : col::cryo);
        for (float x = p.getX(); x < p.getRight(); x += 10.0f) g.fillRect(Rectangle<float>(x, y - (hot ? 1.0f : 0.6f), jmin(6.0f, p.getRight() - x), hot ? 2.0f : 1.2f));
        v6::pill(g, p, "THRESHOLD " + String(thr, 1) + " dB", p.getX() + 8, y > p.getY() + 30 ? y - 27 : y + 5, -1);
    }

    if (p.contains(hoverPos))
        paintMatchPill(g, p, hist[(size_t) ((histPos + jlimit(0, kHist - 1, (int) ((hoverPos.x - p.getX()) / p.getWidth() * kHist))) % kHist)].phase);

    // ---- meters: in, kick, out, cut. Peak text under each
    const struct { const char* name; const Meter* m; Colour c; bool cut; } ms[] = {
        { "IN", &mIn, kIn, false }, { "KICK", &mKick, kKick, false }, { "OUT", &mOut, kOut, false }, { "CUT", &mCut, col::cryo, true } };
    for (int i = 0; i < 4; ++i) {
        const auto& it = ms[i];
        if (i == 1 && !audio) continue;
        const Rectangle<float> bar(p.getRight() + 38.0f + (float) i * 38.0f, p.getY(), 18, p.getHeight());
        g.setColour(Colour(0xff040507));
        g.fillRoundedRectangle(bar, 4);
        g.setColour(col::white(0.07f));
        g.drawRoundedRectangle(bar.reduced(0.5f), 3.5f, 1);
        const auto in = bar.reduced(1);
        auto yOf = [&](float v) { return in.getY() + in.getHeight() * jlimit(0.0f, 1.0f, it.cut ? v / 24.0f : -v / 60.0f); };
        const float lead = yOf(it.m->level), tail = it.cut ? in.getY() : in.getBottom(), pk = yOf(it.m->peak);
        if (std::abs(tail - lead) > 0.5f) {
            g.setGradientFill(ColourGradient(it.c.withAlpha(0.9f), 0, lead, it.c.withAlpha(0.2f), 0, tail, false));
            g.fillRoundedRectangle(in.withY(jmin(lead, tail)).withHeight(std::abs(tail - lead)), 3);
        }
        if (std::abs(tail - pk) > 0.5f) { // the peak, as the meter bar's tip
            const Rectangle<float> tip(bar.getX() - 1, pk - 1, bar.getWidth() + 2, 2);
            g.setColour(col::rgba(200, 236, 255, 0.25f));
            g.fillRoundedRectangle(tip.expanded(2), 3);
            g.setColour(Colours::white);
            g.fillRoundedRectangle(tip, 1);
        }
        const auto under = Rectangle<float>(bar.getCentreX() - 22, p.getBottom() + 2, 44, 13);
        v6::text(g, it.name, under, labelFont(), col::ink2);
        const float v = it.cut ? -it.m->peak : it.m->peak;
        v6::text(g, v <= -100.0f ? String("-inf") : String(std::abs(v) < 0.05f ? 0.0f : v, 1), under.translated(0, 13), v6::mono(10.5f, 500), col::ink1);
    }
}

// ------------------------------------------------------------------------------------ spectrum view

TzSpectrum::TzSpectrum(const RecoilAudioProcessor& p) : proc(p) {
    double sum = 0.0;
    for (int i = 0; i < kWin; ++i) {
        window[(size_t) i] = 0.5f - 0.5f * std::cos(MathConstants<float>::twoPi * (float) i / (float) kWin);
        sum += window[(size_t) i];
    }
    norm = (float) (2.0 / sum); // a full-scale sine reads 0 dB
    for (int i = 0; i < kPoints; ++i) in[i] = out[i] = kick[i] = peak[i] = tIn[i] = tOut[i] = tKick[i] = -120.0f;
}

void TzSpectrum::mapPoints(double fs) {
    mappedFs = fs;
    const double binHz = fs / kFft;
    for (int i = 0; i < kPoints; ++i) {
        // each point covers the band halfway to its neighbours; where that holds less than two
        // bins, interpolate between the two nearest bins instead (the low end at this FFT size)
        const double f = pointHz(i), ratio = std::pow((double) kMaxHz / kMinHz, 0.5 / (kPoints - 1));
        const double lo = f / ratio / binHz, hi = f * ratio / binHz;
        auto& m = map[(size_t) i];
        if (hi - lo < 2.0) {
            const double b = f / binHz;
            m.interp = true;
            m.k0 = jlimit(0, kFft / 2 - 1, (int) b);
            m.k1 = jmin(kFft / 2, m.k0 + 1);
            m.frac = (float) (b - (double) m.k0);
        } else {
            m.interp = false;
            m.k0 = jlimit(0, kFft / 2, (int) std::ceil(lo));
            m.k1 = jlimit(m.k0, kFft / 2, (int) std::floor(hi));
        }
    }
}

void TzSpectrum::analyse(const std::vector<float>& ring, long long endPos, float* db, Low* low) {
    using Tap = RecoilAudioProcessor::SpectrumTap;
    const long long start = endPos - kWin;
    for (int i = 0; i < kWin; ++i)
        work[(size_t) i] = ring[(size_t) ((start + i) & Tap::kMask)] * window[(size_t) i];
    if (std::all_of(work.begin(), work.begin() + kWin, [](float x) { return x == 0.0f; })) {
        std::fill_n(db, kPoints, -140.0f);
        if (low != nullptr) low->fill({});
        return;
    }
    std::fill(work.begin() + kWin, work.end(), 0.0f);
    fft.performRealOnlyForwardTransform(work.data(), true);
    const auto* bins = reinterpret_cast<const std::complex<float>*>(work.data());
    if (low != nullptr) std::copy_n(bins, low->size(), low->begin());
    for (int k = 0; k <= kFft / 2; ++k) work[(size_t) k] = std::abs(bins[k]); // k <= 2k: never over a bin still to read
    for (int i = 0; i < kPoints; ++i) {
        const auto& m = map[(size_t) i];
        float mag;
        if (m.interp) mag = work[(size_t) m.k0] * (1.0f - m.frac) + work[(size_t) m.k1] * m.frac;
        else {
            mag = 0.0f;
            for (int k = m.k0; k <= m.k1; ++k) mag = jmax(mag, work[(size_t) k]);
        }
        db[i] = 20.0f * std::log10(mag * norm + 1e-7f);
    }
}

// Per frequency, the match the engine measures per moment: 2 Re(K conj O) / (|K|^2 + |O|^2), over the
// few bins one window can tell apart.
void TzSpectrum::updateMatch(float dt) {
    // Listen and Delta put something else than the bass in the output
    auto on = [&](const char* id) { return proc.apvts.getRawParameterValue(id)->load() > 0.5f; };
    const bool bassOut = !on(TzIds::listen) && !on(TzIds::delta);
    for (int i = 0; i < kPoints; ++i) {
        const float hz = pointHz(i), at = hz * (float) (kFft / mappedFs);
        const float fade = jlimit(0.0f, 1.0f, std::log2(300.0f / hz)); // full to 150 Hz
        float to = 0.0f;
        if (const int mid = roundToInt(at); bassOut && fade > 0.0f && mid + 2 < (int) lowOut.size()) {
            float both = 0.0f, power = 1e-9f;
            for (int k = jmax(1, mid - 2); k <= mid + 2; ++k) {
                both += (lowKick[(size_t) k] * std::conj(lowOut[(size_t) k])).real();
                power += std::norm(lowKick[(size_t) k]) + std::norm(lowOut[(size_t) k]);
            }
            const float heard = jlimit(0.0f, 1.0f, (jmin(tKick[i], tOut[i]) - kickLevel + 36.0f) / 24.0f); // not in the noise under the kick
            to = 2.0f * both / power * fade * heard;
        }
        match[i] += (to - match[i]) * (1.0f - std::exp(-dt / 0.12f));
    }
}

bool TzSpectrum::update() {
    using Tap = RecoilAudioProcessor::SpectrumTap;
    const auto& tap = proc.spectrumTap();
    const double fs = proc.currentSampleRate();
    const bool rateChanged = std::abs(fs - mappedFs) > 1e-6;
    if (rateChanged) mapPoints(fs);
    const long long now = tap.read(spectrumHistory);
    const int lat = jmax(0, proc.getLatencySamples());
    const long long oldest = now - Tap::kSize + kWin + ((lat + kHop - 1) / kHop + 1) * kHop;
    if (now < kWin + lat) return false;
    // first time, or fell far behind: start a spectrogram's worth back (seeds it from the ring)
    if (lastPos < 0 || lastPos < oldest || lastPos > now) lastPos = jmax(oldest, now - (long long) kRows * kHop);

    // spectrogram rows: the bass out, once per hop
    bool heatMoved = false;
    int added = 0;
    while (lastPos + kHop <= now) {
        lastPos += kHop;
        if (now - lastPos >= (long long) kRows * kHop) continue; // would scroll off at once
        analyse(spectrumHistory.audio[1], lastPos, tOut, &lowOut);
        heatMoved = history.push(tOut, kPoints) || heatMoved;
        ++added;
    }

    // the current spectra: in and kick lined up with the (delayed) out
    if (added == 0 && rateChanged) analyse(spectrumHistory.audio[1], lastPos, tOut, &lowOut);
    if (added > 0 || rateChanged || lastLatency != lat) {
        analyse(spectrumHistory.audio[0], lastPos - lat, tIn);
        analyse(spectrumHistory.audio[2], lastPos - lat, tKick, &lowKick);
        lastLatency = lat;
    }

    // ballistics by elapsed time: fast attack, slower release; peak hold hangs 0.7 s, then falls 18 dB/s
    const double t = uiClock() / 1000.0;
    const float dt = lastTime > 0.0 ? (float) jlimit(0.0, 0.1, t - lastTime) : 0.0f;
    lastTime = t;
    // Velvet's: spectra 25 ms / 140 ms, the cut (its GR) 20 ms / 120 ms
    const cua::spec::SpectrumEase ease(dt, !haveFrame);
    ease.apply(in, tIn, kPoints);
    ease.apply(out, tOut, kPoints);
    ease.apply(kick, tKick, kPoints);
    const float cutAtt = 1.0f - std::exp(-dt / 0.02f), cutRel = 1.0f - std::exp(-dt / 0.12f);
    kickLevel = -120.0f;
    const float maxCut = proc.apvts.getRawParameterValue(TzIds::depth)->load(); // Recoil never cuts deeper
    for (int i = 0; i < kPoints; ++i) {
        if (!haveFrame || in[i] >= peak[i]) { peak[i] = in[i]; peakHold[i] = 0.7f; }
        else if (peakHold[i] > 0.0f) peakHold[i] -= dt;
        else peak[i] = jmax(peak[i] - 18.0f * dt, in[i]);
        // the cut: how far the out sits under the in, where there is bass to cut (not the noise floor)
        const float c = in[i] > -80.0f ? jlimit(0.0f, maxCut, in[i] - jmax(out[i], -100.0f)) : 0.0f;
        cut[i] = !haveFrame ? c : cut[i] + (c - cut[i]) * (c > cut[i] ? cutAtt : cutRel);
        kickLevel = jmax(kickLevel, kick[i]);
    }
    updateMatch(haveFrame ? dt : 10.0f);
    haveFrame = true;
    return heatMoved;
}

void RecoilScope::paintSpectrum(Graphics& g) {
    const auto p = kPlot;
    const auto& sp = spectrum;
    constexpr int N = TzSpectrum::kPoints;
    constexpr float kTop = -6.0f, kBottom = -96.0f, kGrMax = 24.0f;
    const float lmin = std::log(TzSpectrum::kMinHz), lspan = std::log(TzSpectrum::kMaxHz) - lmin;
    auto yOf = [&](float db) { return p.getY() + (kTop - jlimit(kBottom, kTop, db)) / (kTop - kBottom) * p.getHeight(); };
    const float grH = p.getHeight() * 0.3f;
    const bool splitOn = proc.apvts.getRawParameterValue(TzIds::split)->load() > 0.5f;
    const float splitHz = proc.apvts.getRawParameterValue(TzIds::splitFreq)->load();
    const float sx = splitOn ? p.getX() + (std::log(splitHz) - lmin) / lspan * p.getWidth() : p.getRight();
    const String dotSep = String::fromUTF8(" \xc2\xb7 ");

    if (sp.ready()) {
        Graphics::ScopedSaveState ss(g);
        g.reduceClipRegion(p.toNearestInt());
        // the bass out's spectrogram behind everything, a faint texture
        g.setOpacity(cua::spec::heatOpacity);
        g.drawImage(spectrum.spectrogram(), p);
        g.setOpacity(1.0f);

        // Velvet's ERB smoothing (display only; readouts keep the raw values)
        float smIn[N], smOut[N], smKick[N], smPeak[N], smCut[N];
        cua::spec::smoothDisplay(smIn, sp.in, N);
        cua::spec::smoothDisplay(smOut, sp.out, N);
        cua::spec::smoothDisplay(smKick, sp.kick, N);
        cua::spec::smoothDisplay(smPeak, sp.peak, N);
        cua::spec::smoothERB(smCut, sp.cut, N, 1.25f * (float) N / 256.0f); // Velvet's GR radius
        float xs[N], yIn[N], yOut[N], yKick[N], yPeak[N], yCut[N], gain[N], act[N];
        for (int i = 0; i < N; ++i) {
            xs[i] = p.getX() + (float) i / (float) (N - 1) * p.getWidth();
            yIn[i] = yOf(smIn[i]);
            yOut[i] = yOf(jmin(smOut[i], smIn[i]));
            yKick[i] = yOf(smKick[i]);
            yPeak[i] = yOf(smPeak[i]);
            yCut[i] = p.getY() + jlimit(0.0f, kGrMax, smCut[i]) / kGrMax * grH;
            gain[i] = -smCut[i];
            act[i] = activityOf(smCut[i]);
        }
        Path kick, peak, cut;
        v6::smoothLines(peak, xs, yPeak, N);
        v6::smoothLines(cut, xs, yCut, N);
        auto closed = [&](const Path& line, float y) {
            Path a = line;
            a.lineTo(p.getRight(), y);
            a.lineTo(p.getX(), y);
            a.closeSubPath();
            return a;
        };
        if (sp.kickLevel > -90.0f) { // the kick on the sidechain
            v6::smoothLines(kick, xs, yKick, N);
            g.setGradientFill(ColourGradient(kKick.withAlpha(0.14f), 0, p.getY(), kKick.withAlpha(0.0f), 0, p.getBottom(), false));
            g.fillPath(closed(kick, p.getBottom()));
            g.setColour(kKick.withAlpha(0.75f));
            g.strokePath(kick, PathStrokeType(1.2f));
        }
        { // the frequencies where the bass takes the kick away, under both
            float both[N], loss[N], most = 0.0f;
            for (int i = 0; i < N; ++i) {
                both[i] = jmax(yKick[i], yOut[i]);
                loss[i] = jlimit(0.0f, 1.0f, -1.6f * sp.match[i]);
                most = jmax(most, loss[i]);
            }
            if (most > 0.12f) clashGlow.paint(g, p, xs, both, loss, N, p.getBottom(), false); // its edge is the lit output
        }
        g.setColour(col::white(0.12f));
        g.strokePath(peak, PathStrokeType(1.0f));
        v6::litSpectrum(g, p, pocket, xs, yIn, yOut, gain, act, N, p.getX(), sx);

        // cut per frequency, hanging from the top
        ColourGradient cg(col::cryoA(0.02f), 0, p.getY(), col::rgba(155, 228, 255, 0.28f), 0, p.getY() + grH, false);
        cg.addColour(0.55, col::rgba(120, 210, 255, 0.10f)); // eases in instead of a straight ramp to a bright rim
        g.setGradientFill(cg);
        g.fillPath(closed(cut, p.getY()));
        v6::strokeGlowCurve(g, p, xs, yCut, act, N, 1.15f);

        // above the split nothing is touched: veiled, as Velvet outside its range
        g.setColour(col::rgba(1, 2, 4, 0.58f));
        g.fillRect(p.withLeft(sx));
    }
    if (splitOn) {
        g.setColour(col::cryoA(0.55f));
        g.fillRect(Rectangle<float>(std::round(sx), p.getY(), 1.2f, p.getHeight()));
        v6::pill(g, p, "DUCK < " + String(roundToInt(splitHz)) + " Hz", sx + 8, p.getBottom() - 30, -1);
    }

    // ---- the deepest cut right now, beside the legend
    int worst = 0;
    for (int i = 1; i < N; ++i) if (sp.cut[i] > sp.cut[worst]) worst = i;
    v6::text(g, sp.cut[worst] > 0.5f ? "CUT -" + String(sp.cut[worst], 1) + " dB @ " + v6::hzText(TzSpectrum::pointHz(worst)) : String("NO CUT RIGHT NOW"),
             { 560, 13, 240, 14 }, v6::mono(10.5f, 500), col::ink1, Justification::centredRight);

    // ---- hover: frequency, note and the levels there
    if (sp.ready() && p.contains(hoverPos)) {
        const float hz = std::exp(lmin + (hoverPos.x - p.getX()) / p.getWidth() * lspan);
        const int i = jlimit(0, N - 1, roundToInt((hoverPos.x - p.getX()) / p.getWidth() * (N - 1)));
        g.setColour(col::white(0.14f));
        g.fillRect(std::round(hoverPos.x), p.getY(), 1.0f, p.getHeight());
        static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        const float midi = 69.0f + 12.0f * std::log2(hz / 440.0f);
        const int note = roundToInt(midi), cents = roundToInt((midi - (float) note) * 100.0f);
        const String t = v6::hzText(hz) + dotSep + names[((note % 12) + 12) % 12] + String(note / 12 - 1) + (cents >= 0 ? " +" : " ") + String(cents) + "ct"
                         + dotSep + "IN " + String(sp.in[i], 1) + dotSep + "OUT " + String(sp.out[i], 1)
                         + (sp.kickLevel > -90.0f ? dotSep + "KICK " + String(sp.kick[i], 1) : String()) + " dB"
                         + (std::abs(sp.match[i]) > 0.1f ? dotSep + (sp.match[i] < 0.0f ? "CLASH " : "ADDS UP ") + matchDb(sp.match[i]) : String());
        const bool flip = hoverPos.x > p.getX() + p.getWidth() * 0.62f;
        v6::pill(g, p, t, hoverPos.x + (flip ? -12.0f : 12.0f), jmax(p.getY() + grH + 4, hoverPos.y - 28), flip ? 1 : -1);
    }
}

// ------------------------------------------------------------------------------------ small controls

void TzMenu::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    v6::segFrame(g, r);
    v6::text(g, b.param->getCurrentValueAsText().toUpperCase(), r.withTrimmedLeft(13).withTrimmedRight(26), v6::sans(11.5f, 500, 0.04f), col::ink1, Justification::centredLeft);
    Path chevron;
    const float cx = r.getRight() - 15, cy = r.getCentreY();
    chevron.startNewSubPath(cx - 3.5f, cy - 1.75f);
    chevron.lineTo(cx, cy + 1.75f);
    chevron.lineTo(cx + 3.5f, cy - 1.75f);
    g.setColour(col::ink3.interpolatedWith(col::ink1, hover.amount()));
    g.strokePath(chevron, PathStrokeType(1.25f));
}

void TzMenu::mouseUp(const MouseEvent& e) {
    if (!getLocalBounds().toFloat().contains(e.position)) return;
    PopupMenu m;
    const auto values = b.param->getAllValueStrings();
    for (int i = 0; i < values.size(); ++i) m.addItem(i + 1, values[i], true, roundToInt(b.value()) == i);
    v6::animateMenuItems(m);
    m.showMenuAsync(PopupMenu::Options().withTargetComponent(this).withMinimumWidth(getWidth()), [safe = SafePointer<TzMenu>(this)](int r) {
        if (safe != nullptr && r > 0) safe->b.setValue((float) (r - 1));
    });
}

void TzStatus::paint(Graphics& g) {
    const auto r = getLocalBounds().toFloat();
    const auto f = v6::sans(10.5f, 500, 0.1f);
    const float w = v6::textWidth(f, txt);
    v6::text(g, txt, r, f, on ? col::cryoHi : col::ink3, Justification::centredRight);
    v6::dot(g, { r.getRight() - w - 12, r.getCentreY() }, on);
}

// ------------------------------------------------------------------------------------ phase bar

namespace {
const Rectangle<float> kPhaseWaves { 122, 5, 430, 39 }, kPhaseTrack { 850, 22, 120, 6 }, kPhaseValue { 980, 17, 40, 15 };
} // namespace

TzPhaseBar::TzPhaseBar(RecoilAudioProcessor& p) : proc(p), entry(*this, phase, v6::mono(11.5f, 500), Justification::centredLeft) {
    setOpaque(true);
    proc.watchPhase(true);
    phase.bind(p.apvts, TzIds::phase, nullptr, &p.undo);
    flip.bind(p.apvts, TzIds::phaseFlip, nullptr, &p.undo);
    autoOn.bind(p.apvts, TzIds::phaseAuto, nullptr, &p.undo);
    flipButton.onClick = [this] { begin(); setFlip(flip.value() < 0.5f); phase.end(); };
    flipButton.setTooltip("Turn the bass upside down (180 degrees)");
    autoButton.attach(p.apvts, TzIds::phaseAuto, &p.undo);
    autoButton.setTooltip("Glides the bass to the phase that adds up best with the kick, then holds it. It needs to hear four kicks first. "
                          "It moves again only if the low end gets clearly worse. Moving FLIP or PHASE yourself switches it off");
    addAndMakeVisible(flipButton);
    addAndMakeVisible(autoButton);
}

void TzPhaseBar::resized() {
    const int aw = roundToInt(autoButton.naturalWidth()), fw = roundToInt(flipButton.naturalWidth());
    autoButton.setBounds(getWidth() - 16 - aw, 13, aw, 24);
    flipButton.setBounds(autoButton.getX() - 6 - fw, 13, fw, 24);
}

TzPhaseBar::Zone TzPhaseBar::zoneAt(Point<float> m) const {
    return kPhaseWaves.contains(m) ? Zone::Waves : kPhaseTrack.expanded(6, 10).contains(m) ? Zone::Slider
         : kPhaseValue.contains(m) ? Zone::Value : Zone::None;
}

String TzPhaseBar::getTooltip() {
    switch (zoneAt(getMouseXYRelative().toFloat())) {
        case Zone::Waves: return "The kick (blue) and the bass under it (silver). Drag the bass to line it up; Shift is finer, double-click resets";
        case Zone::Slider: case Zone::Value: return "Turns the bass against the kick, in degrees at 60 Hz. Adds no latency";
        case Zone::None: break;
    }
    if (getMouseXYRelative().x > 560 && getMouseXYRelative().x < 800)
        return "What kick and bass do to each other below 150 Hz: above 0 dB they add up, below they cancel. PRE is the bass as it comes in, POST is what you hear";
    return {};
}

void TzPhaseBar::begin() {
    phase.begin(); // starts the undo step the rest joins
    if (autoOn.value() < 0.5f) return;
    autoOn.param->beginChangeGesture();
    autoOn.setNorm(0.0f);
    autoOn.param->endChangeGesture();
}

void TzPhaseBar::setFlip(bool on) {
    if (on == (flip.value() > 0.5f)) return;
    flip.param->beginChangeGesture();
    flip.setNorm(on ? 1.0f : 0.0f);
    flip.param->endChangeGesture();
}

void TzPhaseBar::setAngle(float deg) {
    deg = std::fmod(std::fmod(std::round(deg), 360.0f) + 360.0f, 360.0f);
    const bool flipped = deg >= 180.0f;
    setFlip(flipped);
    phase.setNorm((flipped ? deg - 180.0f : deg) / 180.0f);
}

void TzPhaseBar::mouseMove(const MouseEvent& e) {
    hover = zoneAt(e.position);
    setMouseCursor(hover == Zone::Waves ? MouseCursor::DraggingHandCursor : hover == Zone::Slider ? MouseCursor::LeftRightResizeCursor
                   : hover == Zone::Value ? MouseCursor::IBeamCursor : MouseCursor::NormalCursor);
}
void TzPhaseBar::mouseExit(const MouseEvent&) { hover = Zone::None; }

void TzPhaseBar::mouseDown(const MouseEvent& e) {
    grab = zoneAt(e.position);
    if (grab != Zone::Waves && grab != Zone::Slider) return;
    begin();
    dragAngle = angle();
    lastX = e.position.x;
    if (grab == Zone::Slider) mouseDrag(e);
}

void TzPhaseBar::mouseDrag(const MouseEvent& e) {
    if (grab == Zone::Slider) {
        phase.setNorm((e.position.x - kPhaseTrack.getX()) / kPhaseTrack.getWidth());
    } else if (grab == Zone::Waves) {
        // one 60 Hz cycle is 360 degrees, so the wave stays under the pointer
        const float perPx = 360.0f * (float) (kShown / Engine::kSnapRate * Engine::kRefHz) / kPhaseWaves.getWidth();
        dragAngle += (e.position.x - lastX) * perPx * (e.mods.isShiftDown() ? 0.25f : 1.0f);
        lastX = e.position.x;
        setAngle(dragAngle);
    }
}

void TzPhaseBar::mouseUp(const MouseEvent& e) {
    if (grab == Zone::Waves || grab == Zone::Slider) phase.end();
    else if (grab == Zone::Value && zoneAt(e.position) == Zone::Value) {
        if (autoOn.value() > 0.5f) autoOn.setValue(0.0f);
        entry.open(kPhaseValue);
    }
    grab = Zone::None;
}

void TzPhaseBar::mouseDoubleClick(const MouseEvent& e) { // comes after the second mouseUp
    const auto z = zoneAt(e.position);
    if (z != Zone::Waves && z != Zone::Slider) return;
    begin();
    if (z == Zone::Waves) setAngle(0.0f);
    else phase.setNorm(0.0f);
    phase.end();
}

void TzPhaseBar::mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) {
    const auto z = zoneAt(e.position);
    if (grab != Zone::None || z == Zone::None || w.deltaY == 0.0f) return;
    const float by = (w.deltaY > 0.0f ? 1.0f : -1.0f) * (e.mods.isShiftDown() ? 1.0f : 3.0f);
    begin();
    if (z == Zone::Waves) setAngle(angle() + by);
    else phase.setNorm((phase.value() + by) / 180.0f);
    phase.end();
}

void TzPhaseBar::tick() {
    const double now = uiClock();
    const bool jump = lastMs <= 0.0 || v6::reduceMotion();
    const double dt = jlimit(0.0, 0.1, (now - lastMs) / 1000.0);
    lastMs = now;
    auto ease = [&](float& v, float to, double tau) {
        v = jump || std::abs(to - v) < 1e-4f ? to : v + (to - v) * (float) (1.0 - std::exp(-dt / tau));
    };

    const auto& e = proc.engine().phase();
    const bool heard = proc.sidechainConnected() && e.hearsKick(), automatic = autoOn.value() > 0.5f;
    if (angle() != aimed) { aimed = angle(); glide.aim(aimed); }
    if (jump || grab == Zone::Waves) glide.snap(aimed); // the wave stays under the pointer
    else glide.step(dt, automatic);
    slider.goal = phase.value();
    if (jump || grab == Zone::Slider) slider.snap(slider.goal);
    else slider.step(dt, automatic);

    // the buttons light up softly; AUTO gives off a pulse when it starts and breathes while it listens
    ease(flipAt, flip.value() > 0.5f ? 1.0f : 0.0f, 0.09);
    ease(autoAt, automatic ? 1.0f : 0.0f, 0.09);
    flipButton.fade(flipAt);
    autoButton.fade(autoAt);
    if (automatic && !wasAuto && !jump) pulse = 1.0f;
    wasAuto = automatic;
    const bool listening = automatic && heard && e.listening();
    ease(pulse, listening && !jump ? 0.35f + 0.25f * (float) std::sin(now * 0.005) : 0.0f, listening ? 0.12 : 0.35);

    // the reading at the angle now drawn, so it turns with the wave instead of a kick later
    bypassed = proc.apvts.getRawParameterValue(TzIds::bypass)->load() > 0.5f;
    const float m = heard ? e.postMatch(shownAngle()) : 0.0f;
    clash = m < (clash ? -0.08f : -0.15f);
    ease(pre, heard ? e.preMatch() : 0.0f, 0.12);
    ease(post, m, glide.moving() ? 0.03 : 0.12);
    ease(clashAt, clash ? 1.0f : 0.0f, 0.15);
    ease(live, heard ? 1.0f : 0.0f, 0.15);
    ease(hoverAt, hover == Zone::Waves || grab == Zone::Waves ? 1.0f : 0.0f, 0.06);
    float k[Engine::kSnap], b[Engine::kSnap];
    e.snapshot(k, b);
    for (int i = 0; i < Engine::kSnap; ++i) { ease(kick[i], k[i], 0.1); ease(bass[i], b[i], 0.1); }
    const String word = !heard ? "NO KICK" : listening ? "LISTENING" : clash ? "CLASH" : m > 0.15f ? "IN PHASE" : "NO CLASH";
    if (word != state) {
        ease(stateAt, 0.0f, 0.05);
        if (jump || stateAt < 0.06f) state = word;
    }
    if (word == state) ease(stateAt, 1.0f, 0.08);

    gate.begin();
    for (double v : { glide.now, slider.now, (double) pulse, (double) stateAt, (double) pre, (double) post, (double) clashAt, (double) live, (double) hoverAt,
                      (double) phase.value(), (double) state.hashCode() }) gate.value(v);
    gate.track(kick, Engine::kSnap, 5e-4f);
    gate.track(bass, Engine::kSnap, 5e-4f);
    vblank.setFps(rate.fps(now / 1000.0, glide.moving() || pulse > 0.01f || grab != Zone::None)); // between turns the waves only drift: 30 fps
    if (gate.end()) repaint();
}

namespace {
// the V6 meter's sunken track (v6::meterBar), also right for the wave window
void sunkenWell(Graphics& g, Rectangle<float> r, float radius) {
    g.setColour(Colour(0xff040507));
    g.fillRoundedRectangle(r, radius);
    g.setGradientFill(ColourGradient(col::black(0.8f), 0, r.getY(), col::black(0), 0, r.getY() + 4, false));
    g.fillRoundedRectangle(r, radius);
    g.setColour(col::white(0.08f));
    g.drawRoundedRectangle(r.reduced(0.5f), radius - 0.5f, 1);
}
void glowTip(Graphics& g, Rectangle<float> tip, Colour halo) {
    g.setColour(halo.withAlpha(0.25f));
    g.fillRoundedRectangle(tip.expanded(2.5f), 3);
    g.setColour(Colour(0xffffffff));
    g.fillRoundedRectangle(tip, 1);
}
// a line with Velvet's light: wide faint halo, tighter halo, body
void litLine(Graphics& g, const Path& p, Colour halo, Colour body, float width, float light) {
    const auto j = PathStrokeType::curved;
    g.setColour(halo.withAlpha(0.13f * light));
    g.strokePath(p, PathStrokeType(width + 7.0f, j));
    g.setColour(halo.withAlpha(0.28f * light));
    g.strokePath(p, PathStrokeType(width + 2.8f, j));
    g.setColour(body);
    g.strokePath(p, PathStrokeType(width, j));
}
} // namespace

void TzPhaseBar::paintWaves(Graphics& g) {
    const auto r = kPhaseWaves;
    sunkenWell(g, r, 4);
    g.setColour(col::line.interpolatedWith(kClash.withAlpha(0.45f), clashAt).interpolatedWith(col::lineHi, hoverAt * (1.0f - clashAt)));
    g.drawRoundedRectangle(r.reduced(0.5f), 4, 1);

    float turned[Engine::kSnap];
    Engine::turn(bass, turned, Engine::kSnap, glide.now, Engine::kSnapRate);
    float kPk = 1e-4f, bPk = 1e-4f;
    for (int i = 0; i < Engine::kSnap; ++i) { kPk = jmax(kPk, std::abs(kick[i])); bPk = jmax(bPk, std::abs(bass[i])); }
    const auto in = r.reduced(1, 4);
    const float mid = in.getCentreY(), half = in.getHeight() * 0.5f;
    constexpr int kN = kShown / 2; // nothing here is above 150 Hz: every other sample draws the same curve
    float xs[kN], yk[kN], yb[kN], ys[kN];
    for (int i = 0; i < kN; ++i) {
        const int at = 2 * i + Engine::kSnapLead;
        xs[i] = in.getX() + in.getWidth() * (float) i / (float) (kN - 1);
        yk[i] = mid - half * kick[at] / kPk;
        yb[i] = mid - half * jlimit(-1.0f, 1.0f, turned[at] / bPk);
        ys[i] = mid - half * jlimit(-1.0f, 1.0f, (kick[at] + turned[at]) / (kPk + bPk));
    }
    Graphics::ScopedSaveState clip(g);
    g.reduceClipRegion(r.reduced(1).toNearestInt());
    g.setColour(col::white(0.07f));
    g.fillRect(in.getX(), mid - 0.5f, in.getWidth(), 1.0f);
    // the two together: this body swells as they line up and collapses as they cancel
    Path sum, kickLine, bassLine;
    sum.startNewSubPath(xs[0], mid);
    for (int i = 0; i < kN; ++i) sum.lineTo(xs[i], ys[i]);
    sum.lineTo(xs[kN - 1], mid);
    sum.closeSubPath();
    const float a = 0.35f + 0.65f * live;
    const auto light = col::cryo.interpolatedWith(kClash, clashAt);
    ColourGradient curtain(light.withAlpha(0.62f * a), 0, in.getY(), light.withAlpha(0.62f * a), 0, in.getBottom(), false); // bright at the crests, dark at the centre
    curtain.addColour(0.5, light.withAlpha(0.05f * a));
    g.setGradientFill(curtain);
    g.fillPath(sum);
    v6::smoothLines(kickLine, xs, yk, kN);
    litLine(g, kickLine, col::cryo, col::cryoHi.withAlpha(a), 1.2f, live);
    v6::smoothLines(bassLine, xs, yb, kN);
    litLine(g, bassLine, kWaveOut.interpolatedWith(kClash, clashAt), kWaveOut.interpolatedWith(Colour(0xffffffff), jmax(hoverAt, clashAt)).withAlpha(a),
            1.3f + 0.5f * hoverAt, jmax(clashAt, 0.6f * hoverAt) * live);
}

void TzPhaseBar::paintMatch(Graphics& g, float y, const char* label, float m) const {
    v6::text(g, label, { 572, y - 7, 34, 14 }, labelFont(), col::ink3, Justification::centredLeft);
    const Rectangle<float> track(610, y - 3, 110, 6);
    sunkenWell(g, track, 3);
    const auto in = track.reduced(1);
    const float c = in.getCentreX(), x = c + jlimit(-1.0f, 1.0f, m) * in.getWidth() * 0.5f;
    const auto light = m < 0.0f ? kClash : col::cryo;
    if (std::abs(x - c) > 0.5f) {
        g.setGradientFill(ColourGradient(light.withAlpha(0.3f), c, 0, light, x, 0, false));
        g.fillRect(Rectangle<float>::leftTopRightBottom(jmin(c, x), in.getY(), jmax(c, x), in.getBottom()));
    }
    g.setColour(col::white(0.22f));
    g.fillRect(std::round(c), y - 5, 1.0f, 10.0f);
    if (live > 0.5f) glowTip(g, { x - 1, y - 4, 2, 8 }, light);
    v6::text(g, live > 0.5f ? matchDb(m) : String("--"), { 726, y - 7, 62, 14 }, v6::mono(10.5f, 500), live > 0.5f ? col::ink1 : col::ink3, Justification::centredRight);
}

void TzPhaseBar::paint(Graphics& g) {
    g.fillAll(col::well);
    if (clashAt > 0.0f) { // light spilling from the wave window
        g.setGradientFill(ColourGradient(kClash.withAlpha(0.11f * clashAt), kPhaseWaves.getCentreX(), (float) getHeight() * 0.5f,
                                         kClash.withAlpha(0.0f), kPhaseWaves.getCentreX() + 420.0f, (float) getHeight() * 0.5f, true));
        g.fillAll();
    }
    g.setColour(col::line);
    g.fillRect(0.0f, (float) getHeight() - 1.0f, (float) getWidth(), 1.0f);

    const auto lit = col::cryoHi.interpolatedWith(kClash, clashAt);
    g.setColour(col::ink4.interpolatedWith(lit, live).withMultipliedAlpha(stateAt));
    const auto icon = v6::legendIcon(state == "CLASH" ? v6::LegendIcon::clash : v6::LegendIcon::sub, { 18, 19, 20, 11 });
    g.strokePath(icon, PathStrokeType(1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    v6::text(g, state, { 45, 17.5f, 76, 14 }, labelFont(), col::ink3.interpolatedWith(lit, live).withMultipliedAlpha(stateAt), Justification::centredLeft);

    paintWaves(g);
    paintMatch(g, 15.0f, "PRE", pre);
    paintMatch(g, 34.0f, "POST", post);

    if (pulse > 0.0f) { // light around AUTO, spreading as it fades
        const auto b = autoButton.getBounds().toFloat();
        for (int i = 1; i <= 4; ++i) {
            g.setColour(col::cryoA(0.16f * pulse));
            g.fillRoundedRectangle(b.expanded((float) i * (2.0f + 1.5f * (1.0f - pulse))), 5.0f + (float) i * 2.0f);
        }
    }

    v6::text(g, "PHASE", { 804, 17.5f, 44, 14 }, labelFont(), col::ink2, Justification::centredLeft);
    sunkenWell(g, kPhaseTrack, 3);
    const auto in = kPhaseTrack.reduced(1);
    const float sliderAt = (float) slider.now / 180.0f, x = in.getX() + in.getWidth() * sliderAt;
    if (sliderAt > 0.0f) {
        g.setGradientFill(ColourGradient(col::cryoA(0.35f), in.getX(), 0, col::cryo, x, 0, false));
        g.fillRoundedRectangle(in.withRight(x), jmin(2.0f, (x - in.getX()) * 0.5f));
    }
    glowTip(g, { x - 1, in.getY() - 3, 2, 10 }, col::cryoHi);
    if (!entry.isBeingEdited())
        v6::text(g, String(roundToInt(sliderAt * 180.0f)) + String::charToString((juce_wchar) 0xb0), kPhaseValue, v6::mono(11.5f, 500), col::ink1, Justification::centredLeft);
}

// ------------------------------------------------------------------------------------ panel

namespace {
const Rectangle<float> kLengthText { 21, 636, 273, 14 }, kLookaheadText { 865, 636, 274, 14 };
String signedDb(float v) { return (std::abs(v) < 0.05f ? String("0.0") : (v > 0 ? "+" : "-") + String(std::abs(v), 1)) + " dB"; }
} // namespace

RecoilPanel::RecoilPanel(RecoilAudioProcessor& p)
    : proc(p),
      header(CuaV6Data::recoil_svg, CuaV6Data::recoil_svgSize, p.undo),
      scope(p), phase(p), leds(p.outLevel) {
    auto& s = proc.apvts;
    auto* u = &proc.undo;
    auto bind = [&](auto& c, const char* id, const char* tip) { c.attach(s, id, u); c.setTooltip(tip); };

    listen.attach(s, TzIds::listen, nullptr);
    listen.setTooltip("Hear the sidechain, to check the routing");
    header.right = { &status, &latency, &listen };
    status.setSize(112, 18);
    latency.setSize(50, 14);
    listen.setSize(roundToInt(listen.naturalWidth()), 28);

    bind(depth, TzIds::depth, "The deepest cut, reached where the kick is at or above the threshold");
    bind(trigger, TzIds::trigger, "Audio: duck on each kick from the sidechain input. Sync: duck on the beat from the host tempo, no sidechain needed");
    bind(curve, TzIds::curve, "Follow kick tracks the kick band by band. The others play a fixed ducking shape on each trigger");
    bind(length, TzIds::length, "How long the curve lasts (a quarter is one beat). In Sync mode it also sets how often it repeats");
    bind(threshold, TzIds::threshold, "Kick level that gives the full depth");
    bind(range, TzIds::range, "How far below the threshold the cut starts. Lower is more on/off");
    bind(precision, TzIds::precision, "How strictly the cut follows the kick's own spectrum. Higher spares more of the bass");
    bind(attack, TzIds::attack, "How fast the cut closes in");
    bind(hold, TzIds::hold, "How long the cut stays after the kick drops");
    bind(release, TzIds::release, "How fast the bass comes back");
    bind(split, TzIds::split, "On: only frequencies below this are ducked; everything above passes untouched. Off: the whole signal is ducked");
    bind(splitFreq, TzIds::splitFreq, "Frequencies below this are ducked, above it they pass (Kickstart's default is 320 Hz)");
    // changes the latency: not automatable, so not in undo
    lookahead.attach(s, TzIds::lookahead, nullptr);
    lookahead.setTooltip("Starts the cut before the kick lands. Adds this much latency; Live compensates it");
    trigger.setFixedWidth(140);
    length.setFixedWidth(273);
    lookahead.setFixedWidth(274);

    bypass.attach(s, TzIds::bypass, nullptr);
    bypass.setTooltip("Bypass, keeping the lookahead delay so timing doesn't jump");
    delta.attach(s, TzIds::delta, nullptr);
    delta.setTooltip("Hear only what is being removed");
    bind(mix, TzIds::mix, "Blend of ducked and dry");
    bind(output, TzIds::output, "Output gain");
    output.valueText = [this] { return signedDb(proc.apvts.getRawParameterValue(TzIds::output)->load()); };
    for (auto* b : { &bypass, &delta }) b->setSize(roundToInt(b->naturalWidth()), 24);
    for (auto* b : { &mix, &output }) b->setSize(roundToInt(b->naturalWidth()), 15);
    leds.setSize(70, 9);
    footer.left = { &bypass, &delta };
    footer.right = { &mix, &output, &leds };

    // view (a UI setting, saved with the plug-in state)
    auto applyView = [this](int i) {
        scope.setView(i == 0 ? RecoilScope::View::Curve : i == 3 ? RecoilScope::View::Meter : i == 4 ? RecoilScope::View::Spectrum
                                                                                          : RecoilScope::View::Timeline);
        scope.setBeats(i == 2 ? 8.0 : 4.0);
    };
    viewIndex = jlimit(0, 4, (int) proc.apvts.state.getProperty(kViewProp, 0));
    view.current = [this] { return viewIndex; };
    view.pick = [this, applyView](int i) {
        viewIndex = i;
        proc.apvts.state.setProperty(kViewProp, i, nullptr);
        applyView(i);
    };
    applyView(viewIndex);
    view.setTooltip("Curve: the curve you can drag over the kick and bass. 1 bar / 2 bars: a timeline locked to the beat. "
                    "Meter: levels, the threshold and the cut over the last 3 seconds. "
                    "Spectrum: the bass in and out and the kick by frequency, with the cut and a spectrogram");

    scope.phaseBar = &phase;
    for (Component* c : std::initializer_list<Component*> { &header, &scope, &phase, &view, &footer, &depth, &trigger, &curve, &length, &threshold, &range,
                                                            &precision, &attack, &hold, &release, &split, &splitFreq, &lookahead })
        addAndMakeVisible(c);

    setSize(kWidth, kHeight);
    vblank.setFps(30.0); // meters and readouts: their easing is time-based, 30 fps looks the same
    tick();
    startTimerHz(10);
}

RecoilPanel::~RecoilPanel() { stopTimer(); }

void RecoilPanel::timerCallback() {
    if (uiClock() - lastTickMs > 100.0) tick(); // the vblank stops while hidden
}

void RecoilPanel::tick() {
    const double now = uiClock();
    const float dt = lastTickMs > 0.0 ? (float) jlimit(0.0, 0.1, (now - lastTickMs) / 1000.0) : 1.0f;
    lastTickMs = now;
    leds.step(dt);
    latency.set(String(1000.0 * proc.getLatencySamples() / proc.currentSampleRate(), 1) + " ms");

    auto raw = [this](const char* id) { return proc.apvts.getRawParameterValue(id)->load(); };
    const bool sync = raw(TzIds::trigger) > 0.5f;
    const bool follow = !sync && roundToInt(raw(TzIds::curve)) == 0;
    // Sync needs no detection: threshold, range, precision, lookahead and listen don't apply.
    threshold.setLive(!sync);
    range.setLive(!sync);
    precision.setLive(!sync);
    lookahead.setLive(!sync);
    listen.setLive(!sync);
    splitFreq.setLive(raw(TzIds::split) > 0.5f);
    attack.setLive(follow);
    hold.setLive(follow);
    release.setLive(follow);
    length.setLive(!follow);

    const bool connected = proc.sidechainConnected(), active = connected && proc.engine().sidechainActive();
    status.set(sync ? "SYNCED" : active ? "LOCKED" : connected ? "SILENT" : "NO SIDECHAIN", sync || active);

    const int i = jlimit(0, 4, roundToInt(raw(TzIds::length)));
    const String ms = String(roundToInt(RecoilAudioProcessor::kLengths[i] * 60000.0f / jmax(20.0f, scope.tempo()))) + " ms";
    if (ms != lengthMs) { lengthMs = ms; repaint(kLengthText.toNearestInt()); }
}

void RecoilPanel::paint(Graphics& g) {
    v6::chassis(g, getLocalBounds().toFloat());
    v6::deckBg(g, { 314, 844 });
    v6::text(g, "LENGTH", kLengthText, labelFont(), col::ink2, Justification::centredLeft);
    v6::text(g, lengthMs, kLengthText, v6::mono(10.5f, 500), col::ink1, Justification::centredRight);
    v6::text(g, "LOOKAHEAD", kLookaheadText, labelFont(), col::ink2, Justification::centredLeft);
}

void RecoilPanel::paintOverChildren(Graphics& g) { v6::panelBorder(g, getLocalBounds().toFloat()); }

void RecoilPanel::resized() {
    header.setBounds(1, 1, 1158, 56);
    scope.setBounds(1, 57, 1158, 384);
    phase.setBounds(1, 441, 1158, 50);
    const int vw = roundToInt(view.naturalWidth());
    view.setBounds(1143 - vw, 66, vw, 24); // .stage .util
    footer.setBounds(1, 701, 1158, 40);

    // deck left (Velvet's .c1, the length where its meter is)
    depth.setBounds(21, 511, 76, 116);
    trigger.setBounds(119, 534, 140, 30);
    curve.setBounds(119, 574, 140, 30);
    length.setBounds(21, 654, 273, 28);

    // deck middle: three detection knobs, a gap, three envelope knobs
    Component* knobs[] = { &threshold, &range, &precision, &attack, &hold, &release };
    for (int i = 0; i < 6; ++i)
        knobs[i]->setBounds(Rectangle<float>(375.5f + 78.0f * (float) i + (i >= 3 ? 18.0f : 0.0f) - 32.0f, 546.5f, 64, 103).toNearestInt());

    // deck right
    splitFreq.setBounds(865, 516, 64, 103);
    split.setBounds(951, 554, roundToInt(split.naturalWidth()), 26);
    lookahead.setBounds(865, 654, 274, 28);
}

// ------------------------------------------------------------------------------------ editor

namespace {
const Identifier kUiWidth { "uiWidth" }, kUiHeight { "uiHeight" };
constexpr int kMinW = 960; // the height follows the design proportions
} // namespace

// The panel keeps its design size and scales as a whole. The size is saved with the plug-in state
// and restored next time.
RecoilEditor::RecoilEditor(RecoilAudioProcessor& p) : AudioProcessorEditor(p), proc(p), panel(p) {
    addAndMakeVisible(panel);
    addChildComponent(licenseOverlay);
    licenseOverlay.refresh(true);
    // Read the saved size before setResizeLimits: that call resizes the empty editor, which would overwrite it.
    int w = RecoilPanel::kWidth;
    const int savedW = (int) proc.apvts.state.getProperty(kUiWidth, 0), savedH = (int) proc.apvts.state.getProperty(kUiHeight, 0);
    if (savedW > 0 && savedH > 0) w = jmax(kMinW, savedW); // V5 went down to 800
    cua::lockAspect(*this, RecoilPanel::kWidth, RecoilPanel::kHeight, kMinW);
    setSize(w, cua::heightFor(w, RecoilPanel::kWidth, RecoilPanel::kHeight));
    constructed = true;
}

void RecoilEditor::resized() {
    const float scale = jmin((float) getWidth() / (float) RecoilPanel::kWidth, (float) getHeight() / (float) RecoilPanel::kHeight);
    panel.setTransform({});
    panel.setBounds(0, 0, RecoilPanel::kWidth, RecoilPanel::kHeight);
    panel.setTransform(AffineTransform::scale(scale));
    licenseOverlay.setBounds(getLocalBounds());
    if (constructed) {
        proc.apvts.state.setProperty(kUiWidth, getWidth(), nullptr);
        proc.apvts.state.setProperty(kUiHeight, getHeight(), nullptr);
    }
}
