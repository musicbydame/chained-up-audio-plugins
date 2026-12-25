#pragma once
// Recoil in Studio V6 (design-system/prototype/velvet.html): shared header, deck and footer parts,
// its own display (curve editor, timeline, meter, spectrum) and controls.

#include "ChainedUpLicense.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpTheme.h"
#include "ChainedUpV6.h"
#include "ChainedUpWaveform.h"
#include "RecoilProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>
#include <complex>
#include <deque>

// What the editor's motion runs on, in ms. The preview recorder swaps in its own: it draws slower than real time.
inline double (*uiClock)() = &juce::Time::getMillisecondCounterHiRes;

// JUCE still sends mouse events to disabled components. Sync and the fixed curves switch some
// controls off, so those ignore the mouse here (the tooltip still shows).
template <class Control>
struct Gated : Control {
    using Control::Control;
    void mouseDown(const juce::MouseEvent& e) override { live = this->isEnabled(); if (live) Control::mouseDown(e); }
    void mouseDrag(const juce::MouseEvent& e) override { if (live) Control::mouseDrag(e); }
    void mouseUp(const juce::MouseEvent& e) override { if (live) Control::mouseUp(e); live = false; }
    void mouseDoubleClick(const juce::MouseEvent& e) override { if (this->isEnabled()) Control::mouseDoubleClick(e); }
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override { if (this->isEnabled()) Control::mouseWheelMove(e, w); }
    void setLive(bool on) { this->setEnabled(on); this->setAlpha(on ? 1.0f : 0.4f); } // .knob.off
private:
    bool live = false;
};

// A choice with too many values for a Seg: the preset box's frame, the value and a menu.
class TzMenu : public juce::Component, public juce::SettableTooltipClient {
public:
    TzMenu() { setBufferedToImage(true); }
    void attach(cua::v6::APVTS& s, const juce::String& id, juce::UndoManager* u) { b.bind(s, id, [this] { repaint(); }, u); }
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { if (isEnabled()) hover.highlight(0); }
    void mouseExit(const juce::MouseEvent&) override { hover.highlight(-1); }

private:
    cua::v6::HoverFade hover { *this };
    cua::v6::Binding b;
};

// Header status: a dot (lit while locked to a kick or the host tempo) and a word.
class TzStatus : public juce::Component {
public:
    void set(const juce::String& t, bool lit) { if (t != txt || lit != on) { txt = t; on = lit; repaint(); } }
    void paint(juce::Graphics&) override;

private:
    juce::String txt;
    bool on = false;
};

// The spectrum view's analyser. It reads the processor's tap on the message thread: 8192-point
// FFTs (4096-sample Hann window, zero padded) of the bass in, the bass out and the kick, mapped to
// 384 log-spaced points with meter ballistics, a peak hold, the cut per frequency, and a
// spectrogram of the bass out (one row per 512 samples, newest at the top).
class TzSpectrum {
public:
    static constexpr int kPoints = 384, kRows = 128, kHop = 512, kWin = 4096, kOrder = 13, kFft = 1 << kOrder;
    static constexpr float kMinHz = 20.0f, kMaxHz = 20000.0f;
    explicit TzSpectrum(const RecoilAudioProcessor&);
    bool update(); // true if the spectrogram scrolled visibly
    bool ready() const { return haveFrame; }
    static float pointHz(int i) { return kMinHz * std::pow(kMaxHz / kMinHz, (float) i / (float) (kPoints - 1)); }
    const juce::Image& spectrogram() { return history.image(); } // kPoints x kRows
    float in[kPoints] {}, out[kPoints] {}, kick[kPoints] {}, peak[kPoints] {}, cut[kPoints] {};
    float match[kPoints] {};    // what kick and bass out do to each other here: -1 cancel .. +1 add up, faded out by 300 Hz
    float peakHold[kPoints] {}; // seconds each peak point still hangs before it falls
    float kickLevel = -120.0f;     // loudest point of the kick spectrum

private:
    using Low = std::array<std::complex<float>, 160>; // the bins under 300 Hz (all of them from 16 kHz up)
    void analyse(const std::vector<float>& ring, long long endPos, float* dbOut, Low* low = nullptr);
    void updateMatch(float dt);
    Low lowOut {}, lowKick {};
    float tMatch[kPoints] {};
    void mapPoints(double fs);
    const RecoilAudioProcessor& proc;
    juce::dsp::FFT fft { kOrder };
    std::vector<float> work = std::vector<float>(2 * kFft), window = std::vector<float>(kWin);
    float norm = 1.0f;
    struct Map { int k0 = 0, k1 = 0; float frac = 0; bool interp = true; };
    std::vector<Map> map = std::vector<Map>(kPoints);
    RecoilAudioProcessor::SpectrumTap::Snapshot spectrumHistory;
    int lastLatency = -1;
    double mappedFs = 0.0;
    long long lastPos = -1;
    double lastTime = 0.0;
    bool haveFrame = false;
    float tIn[kPoints] {}, tOut[kPoints] {}, tKick[kPoints] {};
    cua::spec::SpectroImage history { kPoints, kRows };
};

class TzPhaseBar;

// Velvet's light curtain in the clash pink: brightest at a lit edge, falling off towards the base,
// with a soft bleed outside. It is all soft light, so it is worked out on a 3 x 2 px grid and
// smoothed up (0.2 MB, against ~5 MB for v6::PocketGlow at Retina size); the edge itself is stroked sharp.
class ClashGlow {
public:
    // The light between ys (the edge) and base, n points; act 0..1. mirrored: the same below base.
    void paint(juce::Graphics&, juce::Rectangle<float> plot, const float* xs, const float* ys, const float* act, int n, float base, bool mirrored);
    // The lit edge: pink body, white core, as v6::strokeGlowCurve.
    static void edge(juce::Graphics&, juce::Rectangle<float> plot, const float* xs, const float* ys, const float* act, int n);
private:
    juce::Image img;
};

// The waveform view: time runs left to right, one bar (or the chosen length) wide, locked to
// the host's beat while it plays. The kick (lit cryo) and the bass (silver) share one lane, so you
// see the bass dip under each kick.
class RecoilScope : public juce::Component {
public:
    explicit RecoilScope(RecoilAudioProcessor&);
    const TzPhaseBar* phaseBar = nullptr; // the angle as drawn: the clash light follows it
    void paint(juce::Graphics&) override;
    void tick(); // pull new columns from the engine and repaint
    void setBeats(double beatsInWindow);
    float tempo() const { return bpm; } // host tempo, as last reported by the engine
    // Curve: the curve editor (one curve length, the drawn curve over the kick and bass).
    // Timeline: setBeats wide, locked to the host's beat. Meter: Compactor-style level history
    // with the threshold, the cut and level meters.
    // Spectrum: the bass in and out and the kick by frequency, the cut per frequency hanging from
    // the top (as in Velvet), the duck-below split, and a spectrogram of the bass out behind it.
    enum class View { Curve, Timeline, Meter, Spectrum };
    void setView(View v);

    void mouseMove(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;

private:
    enum class Grab { None, Point, Bend, Threshold };
    static constexpr int kBins = 2048;
    struct Bin { float inMin = 0, inMax = 0, outMin = 0, outMax = 0, kickMin = 0, kickMax = 0, cut = 0, hz = 0; bool set = false; recoil::PhaseAlign::Local phase {}; };

    void paintStatic(juce::Graphics&) const; // well, grid, fixed labels and legend of the current view
    void paintHead(juce::Graphics&, float x) const;
    void paintHint(juce::Graphics&, const juce::String&, juce::Point<float> centre) const;
    void beginCurveEdit();
    void endCurveEdit();
    bool audioMode() const;
    void add(const recoil::ScopeFrame&);
    void store(std::vector<Bin>& into, int& last, int bin, const recoil::ScopeFrame& f);
    void paintTimeline(juce::Graphics&);
    void paintCurve(juce::Graphics&);
    void paintWaves(juce::Graphics&, const std::vector<Bin>& from, int last, juce::Rectangle<float> lane, float alpha);
    void paintMeter(juce::Graphics&);
    // the clash light: where the bass takes the kick away, at the angle now drawn
    void paintClash(juce::Graphics&, const std::vector<Bin>& from, juce::Rectangle<float> lane);
    ClashGlow clashGlow;
    void paintMatchPill(juce::Graphics&, juce::Rectangle<float> plot, const recoil::PhaseAlign::Local&) const;
    juce::Point<float> turn() const; // cosine and sine of that angle
    void paintSpectrum(juce::Graphics&);
    TzSpectrum spectrum;
    juce::Point<float> hoverPos { -1.0f, -1.0f };
    void addToHistory(const recoil::ScopeFrame&);
    float yOfDb(float db) const;   // meter view: -60..0 dBFS
    float dbAt(float y) const;
    bool editable() const;   // false in Follow kick (its shape comes from attack/hold/release)
    float xOfT(float t) const;
    float yOfV(float v) const;
    float tAt(float x) const;
    float vAt(float y) const;
    std::pair<Grab, int> grabAt(juce::Point<float>) const;
    void commit();           // hand the edited curve to the processor

    RecoilAudioProcessor& proc;
    std::vector<Bin> bins = std::vector<Bin>(kBins);
    std::array<recoil::ScopeFrame, 256> scratch {}; // the scope is drained in chunks of this
    int lastBin = -1;
    double beats = 4.0;
    float bpm = 120.0f;
    float kickScale = 0.0f, bassScale = 0.0f; // lane zoom, eased so it doesn't jump (0 = not set yet)
    View view = View::Curve;
    // meter view: about 3 s of 5 ms columns, newest on the right
    struct Hist { float in = -120, out = -120, kick = -120, cut = 0; bool set = false; recoil::PhaseAlign::Local phase {}; };
    static constexpr int kHist = 600;
    std::vector<Hist> hist = std::vector<Hist>(kHist);
    int histPos = 0, curSamples = 0;
    Hist cur;
    struct Meter { float level = -120, peak = -120; double peakAt = 0; };
    Meter mIn, mKick, mOut, mCut;
    double lastMeterTime = 0.0, lastZoomTime = 0.0;
    std::vector<Bin> fold = std::vector<Bin>(kBins); // one curve length, by position along the curve
    int lastFold = -1;
    // The curve restarts when the kick is detected, a little after it starts. The newest frames
    // wait here so a trigger can move the kick's start back to 0 instead of the previous curve's end.
    void addToFold(const recoil::ScopeFrame&);
    std::deque<recoil::ScopeFrame> foldWait;
    float foldShift = 0.0f, lastPhase = 2.0f; // phase added since the last trigger (its detection lag)
    recoil::CurveShape shape;
    Grab grab = Grab::None, hover = Grab::None;
    int grabIndex = -1, hoverIndex = -1;
    juce::String curveBefore; // the drawn curve when the edit began, for undo
    juce::Image staticLayer;
    float staticScale = 0.0f;
    int staticKey = -1;
    cua::v6::WaveTrace waveTrace;
    std::vector<float> waveActivity;
    cua::v6::PocketGlow pocket;
    // redraw only when something drawn changed: a stopped host still sends identical frames
    recoil::ScopeFrame lastFrame;
    double lastAngle = 0.0;
    double lastMotion = 0.0; // when the engine's frames last changed (seconds)
    cua::spec::RedrawGate gate;
    cua::AdaptiveRate rate;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

// A v6 button whose lit state fades in and out.
class TzFadeButton : public cua::v6::Button {
public:
    using Button::Button;
    void fade(float to) { if (to != at) { at = to; repaint(); } }
    void paint(juce::Graphics& g) override {
        auto draw = [&](bool on) { isOn = [on] { return on; }; Button::paint(g); };
        if (at < 1.0f) draw(false);
        if (at <= 0.0f) return;
        g.beginTransparencyLayer(at);
        draw(true);
        g.endTransparencyLayer();
    }
private:
    float at = 0.0f;
};

// The bar under the graph: how the low ends of the kick and the bass meet, before and after the duck,
// and the controls that turn the bass. The waves are the last kick and the bass under it: drag the
// bass to turn it. Everything drawn glides, whoever moved it: you, Auto or the host.
class TzPhaseBar : public juce::Component, public juce::TooltipClient {
public:
    explicit TzPhaseBar(RecoilAudioProcessor&);
    ~TzPhaseBar() override { proc.watchPhase(false); }
    void tick();
    double shownAngle() const { return bypassed ? 0.0 : glide.now; } // as heard
    void paint(juce::Graphics&) override;
    void resized() override;
    juce::String getTooltip() override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    using Engine = recoil::PhaseAlign;
    enum class Zone { None, Waves, Slider, Value };
    static constexpr int kShown = Engine::kSnap - Engine::kSnapLead;
    Zone zoneAt(juce::Point<float>) const;
    float angle() const { return phase.value() + (flip.value() > 0.5f ? 180.0f : 0.0f); }
    void begin();              // one undo step; a hand on the controls switches Auto off
    void setFlip(bool on);     // joins begin()'s undo step, as setAngle does
    void setAngle(float deg);  // any angle: sets the flip and the slider
    void paintWaves(juce::Graphics&);
    void paintMatch(juce::Graphics&, float y, const char* label, float match) const;

    RecoilAudioProcessor& proc;
    cua::v6::Binding phase, flip, autoOn;
    TzFadeButton flipButton { "FLIP", { 10.5f, 10, 24 } }, autoButton { "AUTO", { 10.5f, 10, 24, 6, true } };
    cua::v6::ValueEntry entry;
    Zone grab = Zone::None, hover = Zone::None;
    float dragAngle = 0.0f, lastX = 0.0f;
    // as drawn, easing towards the engine
    bool bypassed = false;
    Engine::Glide glide, slider; // the slider takes the same time, but never wraps round
    float aimed = 0.0f, flipAt = 0.0f, autoAt = 0.0f, pulse = 0.0f, stateAt = 0.0f, pre = 0.0f, post = 0.0f, clashAt = 0.0f, live = 0.0f, hoverAt = 0.0f;
    float kick[Engine::kSnap] {}, bass[Engine::kSnap] {};
    bool clash = false, wasAuto = false;
    juce::String state; // as shown: it fades out before it changes
    double lastMs = 0.0;
    cua::spec::RedrawGate gate;
    cua::AdaptiveRate rate;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

// The whole UI at its design size; the editor scales it uniformly.
class RecoilPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = cua::v6::kW, kHeight = cua::v6::kH;
    explicit RecoilPanel(RecoilAudioProcessor&);
    ~RecoilPanel() override;
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void refresh() { scope.tick(); phase.tick(); tick(); repaint(); }

private:
    void timerCallback() override;
    void tick(); // meters, status text and which controls apply in the current mode
    RecoilAudioProcessor& proc;
    juce::TooltipWindow tooltips { this, 600 };
    cua::v6::Header header;
    cua::v6::Footer footer;
    RecoilScope scope;
    TzPhaseBar phase;
    cua::v6::Seg view { { "CURVE", "1 BAR", "2 BARS", "METER", "SPECTRUM" }, { 10, 9, 24 } }; // over the stage, as Velvet's HOLD / FREEZE

    // header right
    TzStatus status;
    cua::v6::LatencyLabel latency;
    Gated<cua::v6::Button> listen { "LISTEN KICK", cua::v6::Button::Style {} };

    // deck left: how deep, what starts it, and its shape
    cua::v6::Knob depth { "DEPTH", 76, true };
    cua::v6::Seg trigger { { "AUDIO", "SYNC" }, { 11.5f, 10, 30 } };
    TzMenu curve;
    Gated<cua::v6::Seg> length { juce::StringArray { "1/16", "1/8", "1/4", "1/2", "1/1" }, cua::v6::Seg::Style { 11.5f, 10, 28 } };
    // deck middle: kick detection, then the Follow kick envelope
    Gated<cua::v6::Knob> threshold { "THRESH", 64.0f }, range { "RANGE", 64.0f }, precision { "PREC", 64.0f };
    Gated<cua::v6::Knob> attack { "ATTACK", 64.0f }, hold { "HOLD", 64.0f }, release { "RELEASE", 64.0f };
    // deck right: the band split and the lookahead
    cua::v6::Button split { "DUCK BELOW", { 11, 9, 26, 6, true } };
    Gated<cua::v6::Knob> splitFreq { "SPLIT", 64.0f };
    Gated<cua::v6::Seg> lookahead { juce::StringArray { "OFF", "2 ms", "5 ms", "10 ms", "20 ms" }, cua::v6::Seg::Style { 11.5f, 10, 28 } };

    // footer
    cua::v6::Button bypass { "BYPASS", { 10.5f, 10, 24 } }, delta { "DELTA", { 10.5f, 10, 24 } };
    cua::v6::FooterBar mix { "MIX", false }, output { "OUT", true };
    cua::v6::Leds leds;

    int viewIndex = 0;
    juce::String lengthMs; // the curve length at the host tempo, as painted
    double lastTickMs = 0.0;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

class RecoilEditor : public juce::AudioProcessorEditor {
public:
    explicit RecoilEditor(RecoilAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); } // for the snapshot tool

private:
    RecoilAudioProcessor& proc;
    RecoilPanel panel;
    cua::LicenseOverlay licenseOverlay { "recoil", "Recoil" };
    bool constructed = false;
};
