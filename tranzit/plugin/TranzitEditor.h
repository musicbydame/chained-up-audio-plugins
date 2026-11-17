#pragma once

#include "ChainedUpFrameRate.h"
#include "ChainedUpTheme.h"
#include "TranzitProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <array>

using TzAPVTS = juce::AudioProcessorValueTreeState;

// Caption, dial, value pill.
struct TzKnob : juce::Component {
    TzKnob(const juce::String& caption, TzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::Slider slider;
    juce::Label label;
    TzAPVTS::SliderAttachment attachment;
};

// A draggable value field ("mix 100 %").
struct TzField : juce::Component {
    TzField(const juce::String& caption, TzAPVTS& state, const char* id, const juce::String& tip, int captionWidth = 34);
    void resized() override;
    int captionW = 34;
    juce::Slider slider;
    juce::Label label;
    TzAPVTS::SliderAttachment attachment;
};

// Caption on the left, drop-down on the right ("curve  [Pump ▾]").
struct TzChoice : juce::Component {
    TzChoice(const juce::String& caption, TzAPVTS& state, const char* id, const juce::String& tip);
    void resized() override;
    juce::ComboBox box;
    juce::Label label;
    std::unique_ptr<TzAPVTS::ComboBoxAttachment> attachment;
};

struct TzToggle : juce::TextButton {
    TzToggle(const juce::String& text, TzAPVTS& state, const char* id, const juce::String& tip);
    TzAPVTS::ButtonAttachment attachment;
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
    // Curve: the curve editor (one curve length, the drawn curve over the kick and bass).
    // Timeline: setBeats wide, locked to the host's beat. Meter: Compactor-style level history
    // with the threshold, the cut and level meters.
    enum class View { Curve, Timeline, Meter };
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
    void paintWaves(juce::Graphics&, const std::vector<Bin>& from, int last, juce::Rectangle<float> lane, float alpha);
    void paintMeter(juce::Graphics&);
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
    static constexpr int kShades = 24;
    static int shadeIndex(float hz);
    static juce::Colour shadeColour(int index);
    std::array<juce::RectangleList<float>, kShades + 1> shadeLists; // reused each frame

    TranzitAudioProcessor& proc;
    std::vector<Bin> bins = std::vector<Bin>(kBins);
    std::vector<tranzit::ScopeFrame> scratch = std::vector<tranzit::ScopeFrame>(tranzit::Ducker::kScopeCapacity);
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
    juce::VBlankAttachment vblank { this, cua::capFps([this](double) { tick(); }) };
};

// The whole UI at its design size; the editor scales it uniformly.
class TranzitPanel : public juce::Component, private juce::Timer {
public:
    static constexpr int kWidth = 1000, kHeight = 640;
    explicit TranzitPanel(TranzitAudioProcessor&);
    ~TranzitPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void refresh() { scope.tick(); repaint(); }

private:
    void timerCallback() override; // status pill and which controls apply in the current mode
    TranzitAudioProcessor& proc;
    ChainedUpLookAndFeel lnf;
    juce::TooltipWindow tooltips { this, 600 };
    TzKnob depth, threshold, range, precision, attack, hold, release;
    TzChoice trigger, curve, length;
    TzToggle split;
    TzField splitFreq;
    TranzitScope scope;
    TzToggle bypass, delta, listen;
    TzField mix, output;
    juce::ComboBox view;
    juce::Label viewLabel;
    juce::ComboBox lookahead;
    juce::Label lookaheadLabel;
    std::unique_ptr<TzAPVTS::ComboBoxAttachment> lookaheadAttachment;
};

class TranzitEditor : public juce::AudioProcessorEditor {
public:
    explicit TranzitEditor(TranzitAudioProcessor&);
    void resized() override;
    void refresh() { panel.refresh(); } // for the snapshot tool

private:
    TranzitAudioProcessor& proc;
    TranzitPanel panel;
    bool constructed = false;
};
