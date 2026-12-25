#pragma once
// Studio V6: the look of design-system/prototype/velvet.html (bubb4rd), shared by every plug-in.
//
// Units are the HTML's CSS px at the 1160 x 740 design size; the editor scales the whole panel.
// Frost colours, sizes and timing follow the prototype.
//
// What lives here: tokens, fonts (IBM Plex, embedded), the painting atoms (.seg, .btn, .grp, knob,
// footer bar, LEDs) and the components built from them (Seg, Button, Knob, FooterBar, Leds,
// PresetBox with A/B, Header, Footer). Displays and decks are each plug-in's own.

#include "ChainedUpMeter.h"
#include "ChainedUpPresets.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace cua::v6 {

using APVTS = juce::AudioProcessorValueTreeState;

// ------------------------------------------------------------------------------------------ tokens
inline constexpr int kW = 1160, kH = 740;           // .plugin
inline constexpr int kHeaderH = 56, kFooterH = 40;  // grid rows; the stage and deck share the rest
inline constexpr float kHeaderY = 1, kFooterY = 701; // inside the 1 px border

namespace col {
inline const juce::Colour page { 0xff0b0c10 }, chassis { 0xff0b0d11 }, well { 0xff050608 }, deck { 0xff0c0e12 };
// literals, not Colours::white.withAlpha(): that is another TU's static, maybe unset at our static init
inline const juce::Colour line { 0x16ffffff }, lineHi { 0x29ffffff }; // white .085 / .16
inline const juce::Colour ink1 { 0xffeef2f7 }, ink2 { 0xff9aa3b2 }, ink3 { 0xff626b7b }, ink4 { 0xff3c4350 };
inline const juce::Colour axis { 0xff828c9d };
inline const juce::Colour cryo { 0xff48beff }, cryoHi { 0xffc4ecff };
inline juce::Colour cryoA(float a) { return cryo.withAlpha(a); }
inline juce::Colour white(float a) { return juce::Colours::white.withAlpha(a); }
inline juce::Colour black(float a) { return juce::Colours::black.withAlpha(a); }
inline juce::Colour rgba(int r, int g, int b, float a) { return juce::Colour((juce::uint8) r, (juce::uint8) g, (juce::uint8) b, a); }
} // namespace col

// ------------------------------------------------------------------------------------------- fonts
enum class Face { Sans400, Sans500, Sans600, Mono400, Mono500 };
// CSS font: size in px (the em), weight 400/500/600, letter-spacing in em.
juce::Font sans(float px, int weight = 400, float trackingEm = 0.0f);
juce::Font mono(float px, int weight = 400, float trackingEm = 0.0f);
float textWidth(const juce::Font&, const juce::String&);
// One line of text, vertically centred in r like a CSS line box (line-height: normal).
void text(juce::Graphics&, const juce::String&, juce::Rectangle<float> r, const juce::Font&, juce::Colour,
          juce::Justification = juce::Justification::centred);

// ------------------------------------------------------------------------------------ paint atoms
void roundedFill(juce::Graphics&, juce::Rectangle<float>, float radius, juce::Colour top, juce::Colour bottom);
void segFrame(juce::Graphics&, juce::Rectangle<float>);                                  // .seg
void segItem(juce::Graphics&, juce::Rectangle<float>, const juce::String&, const juce::Font&, bool on, float hover); // .seg button
void btnFrame(juce::Graphics&, juce::Rectangle<float>, bool on, float hover, bool inGroup = false); // .btn
void dot(juce::Graphics&, juce::Point<float> centre, bool on);                          // .dot
void chassis(juce::Graphics&, juce::Rectangle<float> panel);                             // .plugin
void headerBg(juce::Graphics&, juce::Rectangle<float>);                                  // .hdr
void footerBg(juce::Graphics&, juce::Rectangle<float>);                                  // .ftr
// .deck: the 210 px row between stage and footer, with 1 px column dividers at the given x
void deckBg(juce::Graphics&, std::initializer_list<float> dividers);
void panelBorder(juce::Graphics&, juce::Rectangle<float> panel); // .plugin border, paint over children
// The host's title bar above the panel: the header and side borders carried up, so the window buttons sit on the plug-in.
void titleStrip(juce::Graphics&, juce::Rectangle<float> strip, float panelW);
void setPanelInTitleBar(bool); // once it is painted, the panel drops its own top edge and corners
// The graph's key: each item's icon is a small drawing of what the graph shows for it.
enum class LegendIcon { sub, top, spectrum, tamed, cut, range, wave, ducked, kick, duckCurve, riser, hit, clash };
juce::Path legendIcon(LegendIcon, juce::Rectangle<float> box);
struct LegendItem { juce::Colour colour; LegendIcon icon; const char* label; };
void legend(juce::Graphics&, float x, float y, std::initializer_list<LegendItem>);
// A knob face (canvas of drawKnob) for a value 0..1 at `size` px; hero: 25 ticks, majors every 6.
void knobFace(juce::Graphics&, juce::Point<float> topLeft, float size, float norm, bool hero);
juce::Path icon(const char* svgPathData);

// .grm: label and value over a 7 px track (fill 0..1 from the left), scale labels evenly under it.
// box is 273 x 46 in Velvet. hold / ceiling: 0..1 marks, < 0 for none.
void meterBar(juce::Graphics&, juce::Rectangle<float> box, const juce::String& label, const juce::String& value, float fill,
              float hold, float ceiling, const juce::StringArray& scale);

// Keep the same horizontal frequency registration across full and stacked plots.
inline juce::Rectangle<float> stagePlot(float y = 44, float height = 360) {
    return { 48, y, 1068, height };
}

// .stage on a 20 Hz..20 kHz log axis: minor / major frequency lines, labels under the plot,
// decade ticks on its floor. Horizontal lines and side scales are each display's own (stageLine,
// stageScale). Draw into a cached static layer.
void stageFreqGrid(juce::Graphics&, juce::Rectangle<float> plot, const std::function<float(double)>& xOf);
void stageLine(juce::Graphics&, juce::Rectangle<float> plot, float y, bool major);
// mono 10.5 scale text; dim for the right-hand (secondary) scale; baseline at y + 4 like the canvas
void stageScale(juce::Graphics&, const juce::String&, float x, float y, juce::Justification, bool dim = false);
// The lit curve (strokeGlowPasses): wide cryo halo, cyan-white body, white core. With act (0..1 at
// each of the n points xs) each pass fades in along the curve where the display is working;
// without, the whole curve is lit.
void strokeGlow(juce::Graphics&, const juce::Path&, float width, juce::Rectangle<float> plot = {}, const float* xs = nullptr,
                const float* act = nullptr, int n = 0);
// The same over curve points, stroking only where each pass is visible: use this for live curves
// (a glow stroked over its transparent stretches was half of Velvet's paint time).
void strokeGlowCurve(juce::Graphics&, juce::Rectangle<float> plot, const float* xs, const float* ys, const float* act, int n, float width,
                     bool halo = true, float weight = 1.0f); // halo false: the curve already has one from PocketGlow; weight scales halo and core
// One such pass: the curve's stretches where act > floor, in the colours of fn(act).
void strokeActive(juce::Graphics&, juce::Rectangle<float> plot, const float* xs, const float* ys, const float* act, int n, float width,
                  float floor, juce::Colour (*fn)(float));
juce::Colour glowHaloColour(float act);
juce::Colour glowLitColour(float act);
juce::Colour glowCoreColour(float act);
juce::ColourGradient activityGradient(juce::Rectangle<float> plot, const float* xs, const float* act, int n, juce::Colour (*fn)(float));
// .pill readout (marker / hover): mono 11, at y; align > 0 ends at x, 0 centres, < 0 starts at x;
// kept inside the plot.
void pill(juce::Graphics&, juce::Rectangle<float> plot, const juce::String&, float x, float y, int align, float alpha = 1.0f);
// drawPocketGlow(): per 1 px column between xLo and xHi, a gradient from the input down to a cut
// output (pocket) and a waterfall below it (bleed), or a lift above a boosted one. Rendered into a
// bitmap at device resolution, only the touched rows cleared, drawn once. px / yIn / yOut are the
// n curve points in plot coordinates; gainDb (< 0 cut) brightens the pocket.
// With act (0..1 per point) it also lays the 8.5 px halo along yOut here, where light can add up as
// in the prototype ("lighter", which JUCE can't stroke): then call strokeGlowCurve with halo = false.
class PocketGlow {
public:
    void paint(juce::Graphics&, juce::Rectangle<float> plot, const float* px, const float* yIn, const float* yOut,
               const float* gainDb, int n, float xLo, float xHi, const float* act = nullptr, float haloWidth = 8.5f,
               bool feather = false); // feather: halo and lifts fade at their edges, light eases out before a limit inside the plot
private:
    juce::Image img;
    juce::Rectangle<int> dirty;
};
// Velvet's spectrum look for any plug-in (SpectrumDisplay::paint, steps 1-2): a faint body under the
// input, calm silver input / output contours, and light only where the plug-in works: the input's
// crest over a cut, the pocket / lift between input and output with the 8.5 px halo, and the lit
// output curve. Light stays inside [xLo, xHi]. ys in plot coordinates; gainDb = output - input (dB)
// per point; act 0..1 per point. processing false: the output is drawn as Velvet's bypassed line, unlit.
void litSpectrum(juce::Graphics&, juce::Rectangle<float> plot, PocketGlow&, const float* xs, const float* yIn, const float* yOut,
                 const float* gainDb, const float* act, int n, float xLo, float xHi, bool processing = true,
                 float weight = 1.0f); // weight < 1: a thinner lit line (halo, body and core) than Velvet's
// Velvet's activity for a point: cuts light from 0 to 4.5 dB deep (above -84..-60 dB), boosts from 0 to 5 dB high (above -68..-32 dB).
float litActivity(float inDb, float outDb);

// Catmull-Rom through the points, as lines (2 per span): CoreGraphics strokes these far faster.
void smoothLines(juce::Path&, const float* xs, const float* ys, int n, bool startNew = true); // 16 x 16 viewBox
extern const char* const kIconSave;
extern const char* const kIconUndo;
extern const char* const kIconRedo;

// ------------------------------------------------------------------------------------- behaviour
// Binds one parameter: gestures, an undo transaction per gesture, and change callbacks on the
// message thread.
struct Binding {
    juce::RangedAudioParameter* param = nullptr;
    juce::UndoManager* undo = nullptr; // null: this control's changes are not undoable
    APVTS* state = nullptr;
    std::unique_ptr<juce::ParameterAttachment> attach;
    void bind(APVTS&, const juce::String& id, std::function<void()> onChange, juce::UndoManager*);
    float norm() const { return param != nullptr ? param->getValue() : 0.0f; }
    float value() const { return param != nullptr ? param->convertFrom0to1(param->getValue()) : 0.0f; }
    void begin();
    void setNorm(float n);
    void end();
    void setValue(float v) { begin(); setNorm(param->convertTo0to1(v)); end(); }
    void reset() { begin(); setNorm(param->getDefaultValue()); end(); }
};

// ------------------------------------------------------------------------------------- components
#if JUCE_MAC
bool reduceMotion(); // ChainedUpWindowMac.mm
#else
inline bool reduceMotion() { return false; }
#endif

// Hub hover timing. One message-thread timer per active control, including multi-item controls.
class HoverFade : private juce::Timer {
public:
    explicit HoverFade(juce::Component& c, int count = 1) : owner(c), levels((size_t) count) {}
    void highlight(int index); // -1 clears the highlight
    float amount(int index = 0) const { return levels[(size_t) index].value; }
    bool active() const { return isTimerRunning(); }

private:
    void timerCallback() override;
    void update(float t);
    struct Level { float from = 0, value = 0; };
    juce::Component& owner;
    std::vector<Level> levels;
    int target = -1;
    double started = 0;
};

// Decorate plain rows before showing a popup. JUCE still owns input, selection and dismissal.
void animateMenuItems(juce::PopupMenu&, int rowHeight = 0);

class MenuBox : public juce::ComboBox {
public:
    void showPopup() override;
    HoverFade hover { *this };
};

// .seg: one lit button. Bound to a choice / bool parameter (index = value), or driven by callbacks.
// lit(i) decides which button shows on (e.g. none, when a stored value has no button).
class Seg : public juce::Component, public juce::SettableTooltipClient {
public:
    struct Style { float fontPx = 11, padX = 10, height = 28; bool mono = false; float tracking = 0.04f; int weight = 500; };
    Seg(juce::StringArray labels, Style);
    void attach(APVTS&, const juce::String& id, juce::UndoManager*);
    std::function<int()> current;          // lit index, -1 for none
    std::function<bool(int)> lit;          // instead of current: each button lit on its own (HOLD / FREEZE)
    std::function<void(int)> pick;
    float naturalWidth() const;            // .seg sized by its labels
    void setFixedWidth(float w) { fixedW = w; resized(); } // .c1-sel .seg { width } with flex: 1 buttons
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent& e) override { mouseMove(e); }
    void mouseMove(const juce::MouseEvent& e) override { hover.highlight(isEnabled() ? itemAt(e.position) : -1); }
    void mouseExit(const juce::MouseEvent&) override { hover.highlight(-1); }

private:
    void resized() override;
    std::vector<juce::Rectangle<float>> items;
    int itemAt(juce::Point<float>) const;
    juce::StringArray labels;
    HoverFade hover { *this, labels.size() };
    Style style;
    float fixedW = 0;
    Binding b;
};

// .btn: text (optionally with a status dot, .tgl) or an icon. Bound to a bool parameter, or callbacks.
class Button : public juce::Component, public juce::SettableTooltipClient {
public:
    struct Style { float fontPx = 11, padX = 11, height = 28, gap = 7; bool dot = false; bool inGroup = false; };
    Button(juce::String label, Style);
    Button(juce::Path icon, float width = 30, float height = 28, bool inGroup = false);
    void attach(APVTS&, const juce::String& id, juce::UndoManager*);
    std::function<bool()> isOn;
    std::function<void()> onClick;
    float naturalWidth() const;
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override { if (isEnabled()) hover.highlight(0); }
    void mouseExit(const juce::MouseEvent&) override { hover.highlight(-1); }

private:
    juce::String label;
    HoverFade hover { *this };
    juce::Path iconPath;
    Style style;
    float iconW = 0;
    Binding b;
};

// Type a value (V5's value boxes allowed it): hidden until open(), then a text field over the number
// the control draws. Return or clicking away sets it, Escape cancels.
class ValueEntry : public juce::Label {
public:
    ValueEntry(juce::Component& owner, Binding&, juce::Font, juce::Justification);
    void open(juce::Rectangle<float> where);
    std::function<float(float)> limit; // clamp the typed value (its own units)
    void editorShown(juce::TextEditor*) override;
    void editorAboutToBeHidden(juce::TextEditor*) override;

private:
    Binding& b;
};

// .knob: label, face, value. Vertical drag (200 px full travel, Shift 700), wheel (2 %, Shift 0.4 %),
// double-click resets. Click the number to type it.
// Value text is the parameter's own.
class Knob : public juce::Component, public juce::SettableTooltipClient {
public:
    Knob(juce::String label, float size, bool hero = false);
    void attach(APVTS&, const juce::String& id, juce::UndoManager*);
    std::function<juce::String()> valueText; // override the parameter's text
    void setLabel(const juce::String& l) { if (l != label) { label = l; repaint(); } }
    float preferredHeight() const;           // label + gap + face + gap + value
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override { b.reset(); }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    juce::Rectangle<float> valueRect() const;
    juce::String label;
    float size;
    bool hero;
    float dragNorm = 0, lastTotal = 0;
    Binding b;
    ValueEntry entry;
};

// .fbar: label, 72 px track (uni from the left, bi from the centre), value. Click / drag sets;
// click the number to type it.
class FooterBar : public juce::Component, public juce::SettableTooltipClient {
public:
    FooterBar(juce::String label, bool bipolar);
    void attach(APVTS&, const juce::String& id, juce::UndoManager*);
    std::function<juce::String()> valueText;
    float naturalWidth() const;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override { if (!onValue) b.reset(); }

private:
    float trackX() const;
    juce::Rectangle<float> valueRect() const;
    juce::String label;
    bool bipolar, onValue = false;
    Binding b;
    ValueEntry entry;
};

// .leds: 2 x 12, real left / right output (peak), -48..0 dBFS; 10 ms rise, 300 ms fall.
class Leds : public juce::Component {
public:
    explicit Leds(cua::OutputLevel&);
    static constexpr float kWidth = 70, kHeight = 9;
    void paint(juce::Graphics&) override;
    void step(float dt); // call from the editor's frame tick

private:
    cua::OutputLevel& level;
    float lvl[2] { -120.0f, -120.0f };
    int lit[2] {};
};

// A / B compare: two snapshots of every parameter presets touch (so never quality, bypass...).
class ABSlots {
public:
    ABSlots(APVTS&, cua::PresetSource&);
    int current() const { return cur; }
    void select(int slot);

private:
    std::vector<std::pair<juce::String, float>> capture() const;
    APVTS& apvts;
    cua::PresetSource& presets;
    std::vector<std::pair<juce::String, float>> slots[2];
    int cur = 0;
};

// .preset: < NAME * >. Arrows step through factory then your presets; clicking the name opens the list.
class PresetBox : public juce::Component, private juce::Timer {
public:
    explicit PresetBox(cua::PresetSource&);
    ~PresetBox() override { stopTimer(); saveDialog.reset(); }
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent& e) override { mouseMove(e); }
    void mouseMove(const juce::MouseEvent& e) override { hover.highlight(zone(e.position.x)); }
    void mouseExit(const juce::MouseEvent&) override { hover.highlight(-1); }
    void save();

private:
    void timerCallback() override;
    HoverFade hover { *this, 3 };
    int zone(float x) const { return x < 29 ? 0 : x > (float) getWidth() - 29 ? 2 : 1; }
    void step(int delta);
    void showMenu();
    cua::PresetSource& presets;
    juce::String shown;
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

// .hdr: logo + name on the left; preset, A/B, save (only with a PresetSource) and undo/redo centred; the plug-in's own controls
// right-aligned (10 px apart) in `right`. Sizes: give each right component its height first.
class Header : public juce::Component {
public:
    Header(const char* svg, int bytes, cua::PresetSource&, APVTS&, juce::UndoManager&);
    Header(const char* svg, int bytes, juce::UndoManager&); // no presets or A/B
    std::vector<juce::Component*> right; // left to right, ending 16 px from the edge, 10 px apart
    std::vector<float> rightWidths;      // same order; 0 = the component's current width
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

private:
    juce::Rectangle<float> grp;
    std::unique_ptr<juce::Drawable> logo;
    std::unique_ptr<PresetBox> preset; // null without presets, like ab
    std::unique_ptr<ABSlots> ab;
    Seg abSeg;
    Button saveBtn, undoBtn, redoBtn;
    juce::UndoManager& undo;
};

// .ftr: left buttons (6 px apart), CHAINED UP AUDIO, right items (14 px apart) with 1 x 16 separators.
class Footer : public juce::Component {
public:
    // left / right: left to right; give each its size first (setSize)
    std::vector<juce::Component*> left, right;
    void paint(juce::Graphics&) override;
    void resized() override;

private:
    std::vector<float> seps;
};

// Latency text in the header (.lat): mono 11 ink-3, 50 px min width, right aligned.
class LatencyLabel : public juce::Component {
public:
    void set(const juce::String& t) { if (t != txt) { txt = t; repaint(); } }
    void paint(juce::Graphics& g) override { text(g, txt, getLocalBounds().toFloat(), mono(11), col::ink3, juce::Justification::centredRight); }
private:
    juce::String txt;
};

// Low / high range edges, each with an on switch (Velvet's focus, Bite's multiband range).
struct RangeIds { juce::String loOn, lo, hiOn, hi; };
inline constexpr float kMinEdgeRatio = 1.26f;
inline float limitRangeEdge(bool high, float hz, float otherHz) {
    // An inactive edge (0 Hz) must not constrain a single cut.
    if (otherHz > 0)
        hz = high ? juce::jmax(hz, otherHz * kMinEdgeRatio) : juce::jmin(hz, otherHz / kMinEdgeRatio);
    return juce::jlimit(20.f, 20000.f, hz);
}
juce::String hzText(double f);                 // "200 Hz", "1.25 kHz", "18.0 kHz"

// .pb: 274 x 76, the range's weight curve; drag the nearest edge.
class PassbandGraph : public juce::Component {
public:
    PassbandGraph(APVTS&, RangeIds, juce::UndoManager*);
    std::function<double(double f, double lo, double hi)> weight; // 0..1; lo 0 / hi 1e9 = that edge off
    std::function<bool()> active;                                  // lit while it processes
    void repaintOn(APVTS&, const juce::String& id);                // other parameters it draws
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;

private:
    Binding lo, hi, loOn, hiOn;
    std::vector<std::unique_ptr<Binding>> watched;
    int dragging = -1;
};

// .rd: LOW / HIGH label over the frequency; drag (260 px, Shift 900), double-click resets.
class RangeReadout : public juce::Component, public juce::SettableTooltipClient {
public:
    RangeReadout(APVTS&, RangeIds, bool high, juce::UndoManager*);
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override { ++clicks; b.setValue(limited(b.param->convertFrom0to1(b.param->getDefaultValue()))); }

private:
    float limited(float hz) const; // keeps the edges kMinEdgeRatio apart
    bool high;
    Binding b, on, other, otherOn;
    float dragNorm = 0, lastTotal = 0;
    int clicks = 0; // a click opens the entry only if no second one follows
    ValueEntry entry;
};

} // namespace cua::v6
