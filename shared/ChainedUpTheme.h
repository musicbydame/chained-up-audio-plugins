#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Frost palette shared by all editors.
// Widgets can opt into extras through component properties and colours:
//  - a rotary slider with Slider::rotarySliderFillColourId set draws its arc in that colour
//  - a TextButton with the "tab" property is drawn as a small square tab (band selectors); its
//    "bandOn" property marks it, and TextButton::buttonOnColourId is its colour
namespace Cua {

inline juce::Colour bg;        // plate / card surface
inline juce::Colour side;      // sidebar
inline juce::Colour well;      // recessed value wells, displays
inline juce::Colour raised;    // raised plate (buttons, top of gradients)
inline juce::Colour line;      // hairline edge
inline juce::Colour lineHi;    // brighter edge (wells, buttons)
inline juce::Colour grid;      // display grid
inline juce::Colour gridMaj;   // display grid, major lines
inline juce::Colour track;     // knob track
inline juce::Colour ink;       // text ("bone")
inline juce::Colour dim;       // secondary text ("steel")
inline juce::Colour faint;     // disabled text, minor labels
inline juce::Colour purple;    // ice accent
inline juce::Colour purpleHi;  // lighter accent
inline juce::Colour purpleLo;  // deep accent
inline juce::Colour onAccent;  // text on an accent fill
inline juce::Colour shade;     // cut / reduction curves
inline juce::Colour bass;      // background spectrum fill
inline juce::Colour alt;       // second data series (bass, reference, sub, hit): pink
inline juce::Colour altPale;   // alt, dimmed for fills
inline juce::Colour refTone;   // reference / sample material: gold
inline juce::Colour refPale;   // refTone, dimmed for fills
inline juce::Colour knobHi, knobMid, knobLo, knobCap, knobRim;
inline juce::Colour ok;
inline juce::Colour warn;

// Studio V5 surfaces (docs/mockups/studio-v5/styles.css tokens)
inline juce::Colour chassis, deckTop, deckBot, bayTop, bayBot, keyTop, keyBot, keyHover, keyOnTop, keyOnBot;
inline juce::Colour seam, edge;                 // --line-seam, --line-hi (translucent)
inline juce::Colour silverTop, silverMid, silverBot, silverEdge, silverInk; // satin-silver primary keys
inline juce::Colour rimCatch, rimWarm, horizonDeep;

inline constexpr float kR = 2.0f; // corner radius for cards, wells and buttons

// ---- fonts (built once and cached: cheap to call from paint)
juce::Font display(float height);      // wordmarks (Bolden Display, as on musicbydame.com)
juce::Font mono(float height);         // readouts (Helvetica Neue, tabular figures)
juce::Font captionFace(float height);  // captions (Helvetica Neue Medium)
juce::Font label(float height, float tracking = 0.1f); // uppercase-tracked labels (Helvetica Neue Medium)
bool isMonoFace(const juce::Font&);    // true for the caption face
// Helvetica Neue sized like CSS (px = em size), weight 400/500/600 as in the V5 mock-up, tracking in em.
juce::Font css(float px, int weight = 400, float trackingEm = 0.0f);

// ---- painting helpers, shared by every editor
// Plate background, sidebar of width sideW, its edge, and corner rivets.
void paintChassis(juce::Graphics&, juce::Rectangle<int> bounds, int sideW);
// The plug-in's icon (looked up by name; the CU monogram if it has none), name and subtitle at the
// top of the sidebar.
void paintBrand(juce::Graphics&, const juce::String& name, const juce::String& subtitle, float y = 20.0f, int sideW = 250);
// The plug-in's icon (UMBRA, TRANZIT, ...), or the CU monogram for an unknown name.
juce::Image pluginIcon(const juce::String& name);
// "CHAINED UP AUDIO" (Bolden Display) x the DAME star, centred in the free stretch of a bottom bar;
// the words are dropped if the stretch is too narrow.
void paintMakerMark(juce::Graphics&, juce::Rectangle<float> gap);
// Section card: raised plate, hairline edge and the accent tick on its top-left corner.
void paintCard(juce::Graphics&, juce::Rectangle<float>, bool tick = true);
// Recessed well (displays, readouts) with its frame.
void paintWell(juce::Graphics&, juce::Rectangle<float>);
// Status chip: well with a coloured dot and text.
void paintChip(juce::Graphics&, juce::Rectangle<float>, juce::Colour dot, const juce::String& text);
// The refresh display aperture: rounded glass well, deep inner shade, accent glow rising from the bottom.
void paintDisplayWell(juce::Graphics&, juce::Rectangle<float>);
// A glass legend pill at (x, y): one swatch colour + label per item. Returns the pill's bounds.
juce::Rectangle<float> paintLegend(juce::Graphics&, float x, float y,
                                   std::initializer_list<std::pair<juce::Colour, juce::String>> items);
// Section heading: uppercase, tracked Helvetica Neue Medium.
void paintHeading(juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification = juce::Justification::centredLeft,
                  float size = 19.0f);

// ---- Shared legacy title bar and menu styling
namespace studio {
inline constexpr int kW = 1160, kH = 740;
// Recessed readout box (hero value, preset slot, selector rails).
void paintInset(juce::Graphics&, juce::Rectangle<float>, float radius = 4.0f);
// The mock-up's stroked line icons, drawn into box (12 x 12 or 14 x 14).
enum class Icon { Prev, Next, Save, Undo, Redo, Chevron };
void paintIcon(juce::Graphics&, Icon, juce::Rectangle<float> box, juce::Colour);
} // namespace studio

} // namespace Cua

namespace cua {
// Quantise once at 60 Hz, including the timestamp jitter allowance. Otherwise
// a 30 Hz lane can wake the compositor between two 60 Hz spectrum paints.
struct FrameClock {
    bool due(double t, double fps) {
        const auto frame = (juce::int64) std::floor(t * 60.0 + 0.25);
        if (frame == lastFrame) return false;
        if (lastFrame >= 0 && fps < 60.0 && std::floor((double) lastFrame * fps / 60.0) == std::floor((double) frame * fps / 60.0))
            return false;
        lastFrame = frame;
        return true;
    }
private:
    juce::int64 lastFrame = -1;
};

// Drop-in for juce::VBlankAttachment capped at 60 fps: on 120 Hz+ displays every animated view
// otherwise redraws on every refresh, doubling UI CPU for no visible gain. setFps() lowers the
// cap (adaptive displays drop to 30 when nothing moves fast), and while the host app is not in
// front the cap halves on its own: nobody is watching closely.
class VBlank60 {
public:
    VBlank60(juce::Component* c, std::function<void(double)> cb)
        : fn(std::move(cb)), vblank(c, [this, c](double t) {
              if (!c->isShowing()) return;
              const double fps = (wanted <= 30.0 || juce::Process::isForegroundProcess()) ? wanted : 30.0;
              if (!clock.due(t, fps)) return;
              fn(t);
          }) {}
    VBlank60(juce::Component* c, std::function<void()> cb)
        : VBlank60(c, [f = std::move(cb)](double) { f(); }) {}

    void setFps(double fps) { wanted = juce::jlimit(1.0, 60.0, fps); }

private:
    std::function<void(double)> fn;
    double wanted = 60.0;
    FrameClock clock;
    juce::VBlankAttachment vblank;
};

// Picks 60 or 30 fps for an animated display each frame: 60 while its contents move fast or
// the user is working in it, held a moment after, else 30. (Motion is eased by elapsed time, so
// slow movement looks the same at 30.)
struct AdaptiveRate {
    double fps(double now, bool fast) {
        if (fast) until = now + 0.4;
        return now < until ? 60.0 : 30.0;
    }
    double until = 0.0;
};

} // namespace cua

class ChainedUpLookAndFeel : public juce::LookAndFeel_V4 {
public:
    ChainedUpLookAndFeel();
    void applyColours();

    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override { return Cua::css(9.5f, 600, 0.06f); }
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getLabelFont(juce::Label&) override { return font(12.5f); }
    juce::Label* createSliderTextBox(juce::Slider&) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    juce::Slider::SliderLayout getSliderLayout(juce::Slider&) override;
    void drawPopupMenuBackground(juce::Graphics&, int w, int h) override;
    juce::Font getPopupMenuFont() override { return font(13.0f); }
    void drawTooltip(juce::Graphics&, const juce::String&, int w, int h) override;

    static juce::Font font(float height, bool bold = false); // text (Apfel Grotezk; Mittel when bold)
    static juce::Font caption(); // small uppercase-tracked captions

};
