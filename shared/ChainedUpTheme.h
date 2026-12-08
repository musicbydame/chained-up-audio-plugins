#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Chained Up Audio's 2027 theme: dark onyx plates, hairline edges, metal knobs, and one of three
// hardware finishes (Chrome, Frost, Lime) that the user picks in any plug-in's sidebar footer.
//
// The finish is shared by every Chained Up plug-in (saved in ~/Library/Application Support/
// Chained Up Audio/finish.txt) and switches live: the Cua:: colours below are the current
// finish's palette, so code that reads them at paint time follows the switch.
//
// Widgets can opt into extras through component properties and colours:
//  - a rotary slider with Slider::rotarySliderFillColourId set draws its arc in that colour
//  - a TextButton with the "tab" property is drawn as a small square tab (band selectors); its
//    "bandOn" property marks it, and TextButton::buttonOnColourId is its colour
namespace Cua {

enum class Finish { Chrome = 0, Frost, Lime, Sunset }; // Sunset: mock-up only, see CUA_FINISH

// ---- the current palette (set by setFinish; never cache these in static copies)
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
inline juce::Colour purple;    // the finish's accent (purple in Chrome, ice in Frost, lime in Lime)
inline juce::Colour purpleHi;  // lighter accent
inline juce::Colour purpleLo;  // deep accent
inline juce::Colour onAccent;  // text on an accent fill
inline juce::Colour shade;     // cut / reduction curves
inline juce::Colour bass;      // background spectrum fill
inline juce::Colour alt;       // second data series (bass, reference, sub, hit): pink, tuned per finish
inline juce::Colour altPale;   // alt, dimmed for fills
inline juce::Colour refTone;   // reference / sample material: the finish's complement (gold, rose pink, periwinkle)
inline juce::Colour refPale;   // refTone, dimmed for fills
inline juce::Colour knobHi, knobMid, knobLo, knobCap, knobRim;
inline juce::Colour ok;
inline juce::Colour warn;

inline constexpr float kR = 2.0f; // corner radius for cards, wells and buttons

Finish finish();
// Switches the palette. persist: save it as the choice for every Chained Up plug-in.
void setFinish(Finish, bool persist = true);
juce::String finishName(Finish);       // "Chrome"
juce::String finishDetail(Finish);     // "Liquid mercury + UV"
juce::Colour finishSwatch(Finish);     // accent of that finish (for pickers)
int generation();                      // bumps on every finish change (for cached images)

// ---- fonts
juce::Font display(float height);      // headings (Bolden Display, as on musicbydame.com)
juce::Font mono(float height);         // readouts (Apfel Grotezk with equal-width digits)
juce::Font captionFace(float height);  // captions (Apfel Grotezk Mittel, equal-width digits)
bool isMonoFace(const juce::Font&);    // true for the readout / caption faces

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
// Section heading in the display face, uppercase.
void paintHeading(juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification = juce::Justification::centredLeft,
                  float size = 19.0f);

// ---- live switching
// Lets components hear about finish changes (all editors in this process).
struct FinishListener {
    virtual ~FinishListener() = default;
    virtual void finishChanged() = 0;
};
void addListener(FinishListener*);
void removeListener(FinishListener*);
// Re-skins a component tree after a finish change: colours set on components that match the
// old palette are moved to the new one, look-and-feels refresh, everything repaints.
void refreshTree(juce::Component& root);

} // namespace Cua

namespace cua {
// Drop-in for juce::VBlankAttachment capped at 60 fps: on 120 Hz+ displays every animated view
// otherwise redraws on every refresh, doubling UI CPU for no visible gain.
class VBlank60 {
public:
    VBlank60(juce::Component* c, std::function<void(double)> cb)
        : fn(std::move(cb)), vblank(c, [this](double t) {
              if (t + 0.001 < next) return; // 1 ms slack absorbs vblank timestamp jitter
              next = t - next > period ? t + period : next + period; // resync after a stall
              fn(t);
          }) {}
    VBlank60(juce::Component* c, std::function<void()> cb)
        : VBlank60(c, [f = std::move(cb)](double) { f(); }) {}

private:
    static constexpr double period = 1.0 / 60.0;
    std::function<void(double)> fn;
    double next = 0.0;
    juce::VBlankAttachment vblank;
};

// The finish menu. A small button sits at the top-right of the sidebar's brand block (the current
// finish's swatch over a menu glyph); clicking it slides a side menu over the sidebar listing
// Chrome, Frost and Lime. Picking one re-skins every Chained Up plug-in at once. It also follows
// changes made in other Chained Up plug-ins (checks the saved choice once a second).
class FinishPicker : public juce::Component, public juce::TooltipClient, private juce::Timer, private Cua::FinishListener {
public:
    FinishPicker();
    ~FinishPicker() override;
    void paint(juce::Graphics&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    juce::String getTooltip() override;
    // Where it sits: the brand block of a sidebar sideW wide.
    static juce::Rectangle<int> boundsFor(int sideW, int y = 20) { return { sideW - 30, y, 16, 42 }; }

    void showMenu();
    void closeMenu();
    bool isMenuOpen() const { return menu != nullptr; }

private:
    void timerCallback() override;
    void finishChanged() override;
    bool hover = false;
    juce::Time lastSeen;
    std::unique_ptr<juce::Component> menu;
};
} // namespace cua

class ChainedUpLookAndFeel : public juce::LookAndFeel_V4, private Cua::FinishListener {
public:
    ChainedUpLookAndFeel();
    ~ChainedUpLookAndFeel() override;
    void applyColours();

    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawLinearSlider(juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                          juce::Slider::SliderStyle, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override { return font(13.0f); }
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getLabelFont(juce::Label&) override { return font(12.5f); }
    juce::Label* createSliderTextBox(juce::Slider&) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    juce::Slider::SliderLayout getSliderLayout(juce::Slider&) override;
    void drawPopupMenuBackground(juce::Graphics&, int w, int h) override;
    juce::Font getPopupMenuFont() override { return font(13.0f); }
    void drawTooltip(juce::Graphics&, const juce::String&, int w, int h) override;

    juce::Typeface::Ptr getTypefaceForFont(const juce::Font&) override;
    static juce::Font font(float height, bool bold = false); // text (Apfel Grotezk; Mittel when bold)
    static juce::Font caption(); // small uppercase-tracked mono captions

private:
    void finishChanged() override { applyColours(); }
};
