#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Chained Up Audio's 2027 theme: dark onyx plates, hairline edges, metal knobs, and one of three
// hardware finishes (Chrome, Frost, Lime) that the user picks in the Hub.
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

// Studio V5 surfaces (docs/mockups/studio-v5/styles.css tokens, per finish)
inline juce::Colour chassis, deckTop, deckBot, bayTop, bayBot, keyTop, keyBot, keyHover, keyOnTop, keyOnBot;
inline juce::Colour seam, edge;                 // --line-seam, --line-hi (translucent)
inline juce::Colour silverTop, silverMid, silverBot, silverEdge, silverInk; // satin-silver primary keys
inline juce::Colour rimCatch, rimWarm, horizonDeep;

inline constexpr float kR = 2.0f; // corner radius for cards, wells and buttons

Finish finish();
void setFinish(Finish);
juce::String finishName(Finish);       // "Chrome"
int generation();                      // bumps on every finish change (for cached images)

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

// ---- Studio V5 chassis (1160 x 740 design: 48 px header, visual stage, control deck, 40 px footer)
namespace studio {
inline constexpr int kW = 1160, kH = 740, kHeaderH = 48, kFooterH = 40, kPad = 16;
// Atmosphere, header rail, the control deck from deckY down to the footer, and the footer.
void paintChassis(juce::Graphics&, juce::Rectangle<int> bounds, int deckY);
// The host's title bar above a W x H chassis (strip has y < 0): atmosphere continued, top rim on top.
void paintTitleStrip(juce::Graphics&, juce::Rectangle<float> strip, float W, float H);
// On: the title bar carries the top rim, so paintChassis leaves it off (no line at the seam).
void setChassisInTitleBar(bool);
inline juce::Rectangle<float> brandTileBounds() { return { 16.0f, 7.0f, 34.0f, 34.0f }; }
// Brand tile and Bolden wordmark at the header's left.
void paintBrand(juce::Graphics&, const juce::String& name);
// "CHAINED UP AUDIO" + star, centred in the footer.
void paintFooterBrand(juce::Graphics&, juce::Rectangle<int> bounds);
// Deck module title (11 px, 600, 0.08 em). Returns its right edge.
float paintModuleTitle(juce::Graphics&, const juce::String&, float x, float y, float h = 24.0f);
// Small tabular telemetry text (10.5 px, ink-3 or ok-green when live).
void paintTelemetry(juce::Graphics&, const juce::String&, juce::Rectangle<float>, juce::Justification, bool live = false);
// The two-tone 2 px etched seam between deck modules (vertical).
void paintSeam(juce::Graphics&, juce::Rectangle<float>);
// Recessed bay behind a hero dial.
void paintMacroBay(juce::Graphics&, juce::Rectangle<float>);
// Recessed readout box (hero value, preset slot, selector rails).
void paintInset(juce::Graphics&, juce::Rectangle<float>, float radius = 4.0f);
// "MAX CUT [rail] -7.7 dB" style meter; r spans label to value.
void paintBarMeter(juce::Graphics&, juce::Rectangle<float>, const juce::String& label, float frac, const juce::String& value);
// Two rows of 12 LEDs at (x, y), separated from the left by a seam.
void paintLedMeter(juce::Graphics&, float x, float y, int litL, int litR);
// Vertical live-gain rail (8 x 48), bar from the centre by frac (-1..1).
void paintGainRail(juce::Graphics&, juce::Rectangle<float>, float frac, juce::Colour);
// The mock-up's stroked line icons, drawn into box (12 x 12 or 14 x 14).
enum class Icon { Prev, Next, Save, Undo, Redo, Chevron };
void paintIcon(juce::Graphics&, Icon, juce::Rectangle<float> box, juce::Colour);
} // namespace studio

// ---- live switching
// Lets components hear about finish changes (all editors in this process).
struct FinishListener {
    virtual ~FinishListener() = default;
    virtual void finishChanging() {}
    virtual void finishChanged() = 0;
};
void addListener(FinishListener*);
void removeListener(FinishListener*);
// Re-skins a component tree after a finish change: colours set on components that match the
// old palette are moved to the new one, look-and-feels refresh, everything repaints.
void refreshTree(juce::Component& root);

} // namespace Cua

namespace cua {
// Paints a component's static chrome (plates, wells, captions) once into an image at the screen's
// pixel density and reuses it until the area, scale or finish changes; paint() then only blits it.
class ChromeCache {
public:
    template <typename Draw>
    void paint(juce::Graphics& g, juce::Rectangle<int> area, Draw&& draw) {
        const float s = g.getInternalContext().getPhysicalPixelScaleFactor();
        if (image.isNull() || area != drawn || s != scale || gen != Cua::generation()) {
            drawn = area;
            scale = s;
            gen = Cua::generation();
            image = juce::Image(juce::Image::ARGB, juce::jmax(1, juce::roundToInt((float) area.getWidth() * s)),
                                juce::jmax(1, juce::roundToInt((float) area.getHeight() * s)), true);
            juce::Graphics ig(image);
            ig.addTransform(juce::AffineTransform::translation((float) -area.getX(), (float) -area.getY()).scaled(s));
            draw(ig);
        }
        // The cache already contains antialiased device pixels. A second filter softens fine type.
        juce::Graphics::ScopedSaveState state(g);
        g.setImageResamplingQuality(juce::Graphics::lowResamplingQuality);
        g.drawImageTransformed(image, juce::AffineTransform::scale(1.0f / s).translated((float) area.getX(), (float) area.getY()));
    }

private:
    juce::Image image;
    juce::Rectangle<int> drawn;
    float scale = 0.0f;
    int gen = -1;
};

// Drop-in for juce::VBlankAttachment capped at 60 fps: on 120 Hz+ displays every animated view
// otherwise redraws on every refresh, doubling UI CPU for no visible gain. setFps() lowers the
// cap (adaptive displays drop to 30 when nothing moves fast), and while the host app is not in
// front the cap halves on its own: nobody is watching closely.
class VBlank60 {
public:
    VBlank60(juce::Component* c, std::function<void(double)> cb)
        : fn(std::move(cb)), vblank(c, [this](double t) {
              // Fire on a shared time grid (slots of 1 / fps on the display clock), not a private
              // phase: every view at the same rate then updates on the same refresh and the window
              // sends one update to the compositor, instead of one per view on different refreshes.
              const double fps = juce::Process::isForegroundProcess() ? wanted : juce::jmin(wanted, 30.0);
              const auto slot = (juce::int64) std::floor(t * fps + 0.25); // + 0.25: vblank timestamp jitter
              if (slot == lastSlot) return;
              lastSlot = slot;
              fn(t);
          }) {}
    VBlank60(juce::Component* c, std::function<void()> cb)
        : VBlank60(c, [f = std::move(cb)](double) { f(); }) {}

    void setFps(double fps) { wanted = juce::jlimit(1.0, 60.0, fps); }

private:
    std::function<void(double)> fn;
    double wanted = 60.0;
    juce::int64 lastSlot = -1;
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

// One file reader per loaded plug-in, shared by its open editors.
class HubFinishWatcher : private juce::Timer {
public:
    HubFinishWatcher();
private:
    void timerCallback() override;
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

private:
    void finishChanged() override { applyColours(); }
};
