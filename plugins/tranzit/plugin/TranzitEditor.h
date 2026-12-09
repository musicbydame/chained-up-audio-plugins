#pragma once
#include "ChainedUpLicense.h"

#include "ChainedUpSpectrum.h"
#include "ChainedUpTheme.h"
#include "ChainedUpWidgets.h"
#include "TranzitProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>

#include <array>

using TzAPVTS = juce::AudioProcessorValueTreeState;

// The shared V5 widgets, constructed and attached in one go.
struct TzKnob : cua::ui::Knob {
    TzKnob(const juce::String& caption, TzAPVTS& state, const char* id, const juce::String& tip, bool hero = false)
        : Knob(caption, hero) { attach(state, id); slider.setTooltip(tip); }
};

struct TzField : cua::ui::Field {
    TzField(const juce::String& caption, TzAPVTS& state, const char* id, const juce::String& tip) : Field(caption) {
        attach(state, id);
        slider.setTooltip(tip);
    }
};

struct TzChoice : cua::ui::Choice {
    TzChoice(const juce::String& caption, TzAPVTS& state, const char* id, const juce::String& tip)
        : Choice(caption, state.getParameter(id)->getAllValueStrings()) { attach(state, id); box.setTooltip(tip); }
};

struct TzToggle : cua::ui::Toggle {
    TzToggle(const juce::String& text, TzAPVTS& state, const char* id, const juce::String& tip) : Toggle(text) {
        attach(state, id);
        setTooltip(tip);
    }
};

// The spectrum view's analyser. It reads the processor's tap on the message thread: 8192-point
// FFTs (4096-sample Hann window, zero padded) of the bass in, the bass out and the kick, mapped to
// 384 log-spaced points with meter ballistics, a peak hold, the cut per frequency, and a
// spectrogram of the bass out (one row per 512 samples, newest at the top).
class TzSpectrum {
public:
    static constexpr int kPoints = 384, kRows = 128, kHop = 512, kWin = 4096, kOrder = 13, kFft = 1 << kOrder;
    static constexpr float kMinHz = 20.0f, kMaxHz = 20000.0f;
    explicit TzSpectrum(const TranzitAudioProcessor&);
    void update();                 // pull new audio, advance the ballistics and the spectrogram
    bool ready() const { return haveFrame; }
    static float pointHz(int i) { return kMinHz * std::pow(kMaxHz / kMinHz, (float) i / (float) (kPoints - 1)); }
    const juce::Image& spectrogram(); // kPoints x kRows
    float in[kPoints] {}, out[kPoints] {}, kick[kPoints] {}, peak[kPoints] {}, cut[kPoints] {};
    float peakHold[kPoints] {}; // seconds each peak point still hangs before it falls
    float kickLevel = -120.0f;     // loudest point of the kick spectrum

private:
    void analyse(const std::vector<float>& ring, long long endPos, float* dbOut);
    void mapPoints(double fs);
    const TranzitAudioProcessor& proc;
    juce::dsp::FFT fft { kOrder };
    std::vector<float> work = std::vector<float>(2 * kFft), window = std::vector<float>(kWin);
    float norm = 1.0f;
    struct Map { int k0 = 0, k1 = 0; float frac = 0; bool interp = true; };
    std::vector<Map> map = std::vector<Map>(kPoints);
    double mappedFs = 0.0;
    long long lastPos = -1;
    double lastTime = 0.0;
    bool haveFrame = false;
    float tIn[kPoints] {}, tOut[kPoints] {}, tKick[kPoints] {};
    std::vector<juce::uint8> rows = std::vector<juce::uint8>(kPoints * kRows);
    int rowHead = 0;
    bool rowsDirty = true;
    int imageGen = -1;
    juce::Image image;
    juce::PixelARGB lut[256];
};

// The waveform view: time runs left to right, one bar (or the chosen length) wide, locked to
// the host's beat while it plays. Two lanes: how deep the cut is, and the kick (purple) with the
// bass (pink) in one lane, so you see the bass dip under each kick. The bass is shaded by pitch:
// darker for low notes, lighter for higher ones.
class TranzitScope : public juce::Component {
public:
    explicit TranzitScope(TranzitAudioProcessor&);
    void paint(juce::Graphics&) override;
    void tick(); // pull new columns from the engine and repaint
    void setBeats(double beatsInWindow);
    float tempo() const { return bpm; } // host tempo, as last reported by the engine
    // Curve: the curve editor (one curve length, the drawn curve over the kick and bass).
    // Timeline: setBeats wide, locked to the host's beat. Meter: Compactor-style level history
    // with the threshold, the cut and level meters.
    // Spectrum: the bass in and out and the kick by frequency, the cut per frequency hanging from
    // the top (as in UMBRA), the duck-below split, and a spectrogram of the bass out behind it.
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
    struct Bin { float inMin = 0, inMax = 0, outMin = 0, outMax = 0, kickMin = 0, kickMax = 0, cut = 0, hz = 0; bool set = false; };

    juce::Rectangle<float> plot() const;
    void add(const tranzit::ScopeFrame&);
    void store(std::vector<Bin>& into, int& last, int bin, const tranzit::ScopeFrame& f);
    void paintTimeline(juce::Graphics&);
    void paintCurve(juce::Graphics&);
    void paintWaves(juce::Graphics&, const std::vector<Bin>& from, int last, juce::Rectangle<float> lane, float alpha, float msPerBin);
    void paintMeter(juce::Graphics&);
    void paintSpectrum(juce::Graphics&);
    TzSpectrum spectrum;
    juce::Point<float> hoverPos { -1.0f, -1.0f };
    void addToHistory(const tranzit::ScopeFrame&);
    juce::Rectangle<float> meterPlot() const;
    float yOfDb(float db) const;   // meter view: -60..0 dBFS
    float dbAt(float y) const;
    bool editable() const;   // false in Follow kick (its shape comes from attack/hold/release)
    float xOfT(float t) const;
    float yOfV(float v) const;
    float tAt(float x) const;
    float vAt(float y) const;
    std::pair<Grab, int> grabAt(juce::Point<float>) const;
    void commit();           // hand the edited curve to the processor

    TranzitAudioProcessor& proc;
    std::vector<Bin> bins = std::vector<Bin>(kBins);
    std::array<tranzit::ScopeFrame, 256> scratch {}; // the scope is drained in chunks of this
    int lastBin = -1;
    double beats = 4.0;
    float bpm = 120.0f;
    float kickScale = 0.0f, bassScale = 0.0f; // lane zoom, eased so it doesn't jump (0 = not set yet)
    View view = View::Curve;
    // meter view: about 3 s of 5 ms columns, newest on the right
    struct Hist { float in = -120, out = -120, kick = -120, cut = 0; bool set = false; };
    static constexpr int kHist = 600;
    std::vector<Hist> hist = std::vector<Hist>(kHist);
    int histPos = 0, curSamples = 0;
    Hist cur;
    struct Meter { float level = -120, peak = -120; double peakAt = 0; };
    Meter mIn, mKick, mOut, mCut;
    double lastMeterTime = 0.0, lastZoomTime = 0.0;
    std::vector<Bin> fold = std::vector<Bin>(kBins); // one curve length, by position along the curve
    int lastFold = -1;
    tranzit::CurveShape shape;
    Grab grab = Grab::None, hover = Grab::None;
    int grabIndex = -1, hoverIndex = -1;
    cua::ChromeCache bgCache;
    // redraw only when something drawn changed: a stopped host still sends identical frames
    tranzit::ScopeFrame lastFrame;
    double lastMotion = 0.0; // when the engine's frames last changed (seconds)
    cua::spec::RedrawGate gate;
    cua::VBlank60 vblank { this, [this](double) { tick(); } };
};

// The whole UI at its design size; the editor scales it uniformly.
class TranzitPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = Cua::studio::kW, kHeight = Cua::studio::kH;
    explicit TranzitPanel(TranzitAudioProcessor&);
    ~TranzitPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh() { scope.tick(); repaint(); }

private:
    void timerCallback() override; // status text and which controls apply in the current mode
    juce::Rectangle<int> statusArea() const;
    juce::String lengthText() const;
    TranzitAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    cua::ChromeCache chrome;
    juce::TooltipWindow tooltips { this, 600 };
    TzKnob depth, threshold, range, precision, attack, hold, release;
    TzChoice trigger, curve, length;
    TzToggle split;
    TzField splitFreq;
    TranzitScope scope;
    TzToggle bypass, delta, listen;
    TzField mix, output;
    TzChoice lookahead;
    std::unique_ptr<cua::ui::Segmented> view;
    cua::OutputLeds leds;
    juce::Rectangle<int> aperture;
    int lastStatusCode = -1;
};

class TranzitEditor : public juce::AudioProcessorEditor {
public:
    explicit TranzitEditor(TranzitAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); } // for the snapshot tool

private:
    TranzitAudioProcessor& proc;
    TranzitPanel panel;
    cua::LicenseOverlay licenseOverlay { "tranzit", "TRANZIT" };
    bool constructed = false;
};
