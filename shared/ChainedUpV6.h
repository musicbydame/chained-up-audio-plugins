#pragma once
// Studio V6: the look of design-system/prototype/umbra.html (bubb4rd), shared by every plug-in.
//
// Units are the HTML's CSS px at the 1160 x 740 design size; the editor scales the whole panel.
// Every colour, alpha, size and timing below is copied from the prototype's CSS / JS. Frost is the
// only finish designed for V6: other finishes switch without error but keep these colours.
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
void segItem(juce::Graphics&, juce::Rectangle<float>, const juce::String&, const juce::Font&, bool on, bool hover); // .seg button
void btnFrame(juce::Graphics&, juce::Rectangle<float>, bool on, bool hover, bool inGroup = false); // .btn
void dot(juce::Graphics&, juce::Point<float> centre, bool on);                          // .dot
void chassis(juce::Graphics&, juce::Rectangle<float> panel);                             // .plugin
void headerBg(juce::Graphics&, juce::Rectangle<float>);                                  // .hdr
void footerBg(juce::Graphics&, juce::Rectangle<float>);                                  // .ftr
void legend(juce::Graphics&, float x, float y, std::initializer_list<std::pair<juce::Colour, const char*>>); // .legend
// A knob face (canvas of drawKnob) for a value 0..1 at `size` px; hero: 25 ticks, majors every 6.
void knobFace(juce::Graphics&, juce::Point<float> topLeft, float size, float norm, bool hero);
juce::Path icon(const char* svgPathData); // 16 x 16 viewBox
extern const char* const kIconSave;
extern const char* const kIconUndo;
extern const char* const kIconRedo;

// ------------------------------------------------------------------------------------- behaviour
// Binds one parameter: gestures, an undo transaction per gesture, and change callbacks on the
// message thread.
struct Binding {
    juce::RangedAudioParameter* param = nullptr;
    juce::UndoManager* undo = nullptr;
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
    void setFixedWidth(float w) { fixedW = w; } // .c1-sel .seg { width } with flex: 1 buttons
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    juce::Rectangle<float> item(int i) const;
    int itemAt(juce::Point<float>) const;
    juce::StringArray labels;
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
    void mouseEnter(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }

private:
    juce::String label;
    juce::Path iconPath;
    Style style;
    float iconW = 0;
    Binding b;
};

// .knob: label, face, value. Vertical drag (200 px full travel, Shift 700), wheel (2 %, Shift 0.4 %),
// double-click resets. Value text is the parameter's own.
class Knob : public juce::Component, public juce::SettableTooltipClient {
public:
    Knob(juce::String label, float size, bool hero = false);
    void attach(APVTS&, const juce::String& id, juce::UndoManager*);
    std::function<juce::String()> valueText; // override the parameter's text
    float preferredHeight() const;           // label + gap + face + gap + value
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override { b.reset(); }
    void mouseWheelMove(const juce::MouseEvent&, const juce::MouseWheelDetails&) override;

private:
    juce::String label;
    float size;
    bool hero;
    float dragNorm = 0, lastTotal = 0;
    Binding b;
};

// .fbar: label, 72 px track (uni from the left, bi from the centre), value. Click / drag sets.
class FooterBar : public juce::Component, public juce::SettableTooltipClient {
public:
    FooterBar(juce::String label, bool bipolar);
    void attach(APVTS&, const juce::String& id, juce::UndoManager*);
    std::function<juce::String()> valueText;
    float naturalWidth() const;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override { b.end(); }
    void mouseDoubleClick(const juce::MouseEvent&) override { b.reset(); }

private:
    float trackX() const;
    juce::String label;
    bool bipolar;
    Binding b;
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
    ABSlots(APVTS&, cua::PresetManager&, juce::UndoManager*);
    int current() const { return cur; }
    void select(int slot);

private:
    std::vector<std::pair<juce::String, float>> capture() const;
    APVTS& apvts;
    cua::PresetManager& presets;
    juce::UndoManager* undo;
    std::vector<std::pair<juce::String, float>> slots[2];
    int cur = 0;
};

// .preset: < NAME * >. Arrows step through factory then your presets; clicking the name opens the list.
class PresetBox : public juce::Component, private juce::Timer {
public:
    explicit PresetBox(cua::PresetManager&);
    ~PresetBox() override { stopTimer(); saveDialog.reset(); }
    void paint(juce::Graphics&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseMove(const juce::MouseEvent&) override { repaint(); }
    void mouseExit(const juce::MouseEvent&) override { repaint(); }
    void save();

private:
    void timerCallback() override;
    void step(int delta);
    void showMenu();
    cua::PresetManager& presets;
    juce::String shown;
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

// .hdr: logo + name on the left; preset, A/B, save, undo/redo centred; the plug-in's own controls
// right-aligned (10 px apart) in `right`. Sizes: give each right component its height first.
class Header : public juce::Component {
public:
    Header(juce::String name, juce::Image logo, cua::PresetManager&, APVTS&, juce::UndoManager&);
    std::vector<juce::Component*> right; // left to right, ending 16 px from the edge, 10 px apart
    std::vector<float> rightWidths;      // same order; 0 = the component's current width
    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;

private:
    juce::Rectangle<float> grp;
    juce::String name;
    juce::Image logo, logoGlow;
    float glowScale = 0;
    PresetBox preset;
    ABSlots ab;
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

// The Borealis / plug-in mark for the header, from an embedded PNG.
juce::Image loadImage(const void* data, int size);

} // namespace cua::v6
