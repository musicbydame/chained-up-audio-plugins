#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Palette {
inline const juce::Colour face   { 0xff141413 };
inline const juce::Colour panel  { 0xff0c0c0b };
inline const juce::Colour raised { 0xff1d1d1b };
inline const juce::Colour line   { 0xff2a2a28 };
inline const juce::Colour grid   { 0xff1f1f1d };
inline const juce::Colour ink    { 0xffe9e8e3 };
inline const juce::Colour dim    { 0xff8d8b84 };
inline const juce::Colour blue   { 0xff3987e5 };
inline const juce::Colour orange { 0xffd95926 };

// One colour per EQ band.
inline juce::Colour band(int i) {
    static const juce::uint32 c[] = { 0xff6da7ec, 0xff4fc1a6, 0xffa5c94f, 0xffe7c04a,
                                      0xffec8f5a, 0xffe86f9a, 0xffb48af0, 0xff7a9cf5 };
    return juce::Colour(c[i & 7]);
}
} // namespace Palette

class QuellLookAndFeel : public juce::LookAndFeel_V4 {
public:
    QuellLookAndFeel();

    void drawRotarySlider(juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground(juce::Graphics&, juce::Button&, const juce::Colour&, bool highlighted, bool down) override;
    juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
    void drawComboBox(juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont(juce::ComboBox&) override;
    juce::Font getLabelFont(juce::Label&) override;
    juce::Label* createSliderTextBox(juce::Slider&) override;

    static juce::Font font(float height, bool bold = false);
};
