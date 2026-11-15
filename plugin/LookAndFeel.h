#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Light theme: white cards on a pale grey window, one saturated colour per band and a
// coral-to-amber ramp for the resonance section.
namespace Palette {
inline const juce::Colour face    { 0xffeef1f7 }; // window background
inline const juce::Colour panel   { 0xffffffff }; // cards
inline const juce::Colour raised  { 0xfff5f7fb }; // inputs, wells
inline const juce::Colour line    { 0xffdce1ea }; // control borders
inline const juce::Colour border  { 0xffe1e5ee }; // card borders
inline const juce::Colour divider { 0xffebeef4 };
inline const juce::Colour track   { 0xffe6eaf1 }; // knob track
inline const juce::Colour grid    { 0xfff1f3f8 };
inline const juce::Colour gridMaj { 0xffe4e8ef };
inline const juce::Colour ink     { 0xff161a23 };
inline const juce::Colour curve   { 0xff1b2030 };
inline const juce::Colour dim     { 0xff5b6476 };
inline const juce::Colour faint   { 0xffb3bbc8 };
inline const juce::Colour blue    { 0xff3b8bff };
inline const juce::Colour coral   { 0xfff0457a };
inline const juce::Colour orange  { 0xffff6a3d };
inline const juce::Colour amber   { 0xffee9a0b };

// One colour per EQ band.
inline juce::Colour band(int i) {
    static const juce::uint32 c[] = { 0xff3b8bff, 0xff12b08c, 0xff6fb01a, 0xffee9a0b,
                                      0xffff6a3d, 0xffec4a92, 0xff8b5cf6, 0xff0aafd1 };
    return juce::Colour(c[i & 7]);
}

// Coral -> amber ramp for the resonance knobs (t = 0..1).
inline juce::Colour resonance(float t) { return coral.interpolatedWith(amber, juce::jlimit(0.0f, 1.0f, t)); }
} // namespace Palette

class UmbraLookAndFeel : public juce::LookAndFeel_V4 {
public:
    UmbraLookAndFeel();

    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    void drawButtonText(juce::Graphics&, juce::TextButton&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    void positionComboBoxText(juce::ComboBox&, juce::Label&) override;
    juce::Font getLabelFont(juce::Label&) override;
    void drawLabel(juce::Graphics&, juce::Label&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;
    juce::Slider::SliderLayout getSliderLayout(juce::Slider&) override;
    void drawPopupMenuBackground(juce::Graphics&, int w, int h) override;

    static juce::Font font(float height, bool bold = false);
    // Small uppercase caption used for knob and field labels.
    static juce::Font caption();
};
