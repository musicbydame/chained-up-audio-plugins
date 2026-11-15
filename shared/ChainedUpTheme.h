#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

// Chained Up Audio's light theme: white surfaces, lavender wells, one purple accent.
//
// Widgets can opt into extras through component properties and colours:
//  - a rotary slider with Slider::rotarySliderFillColourId set draws its arc and pill in that colour
//  - a TextButton with the "tab" property is drawn as a small square tab (band selectors); its
//    "bandOn" property tints it, and TextButton::buttonOnColourId is its colour
namespace Cua {
inline const juce::Colour bg       { 0xffffffff }; // main surfaces
inline const juce::Colour side     { 0xfff7f4ff }; // sidebar
inline const juce::Colour well     { 0xfff1ecfe }; // value pills, fields
inline const juce::Colour line     { 0xffe4dcfa }; // borders
inline const juce::Colour grid     { 0xfff1edfb };
inline const juce::Colour gridMaj  { 0xffe3dbf8 };
inline const juce::Colour track    { 0xffebe5fc }; // knob track
inline const juce::Colour ink      { 0xff1a1530 };
inline const juce::Colour dim      { 0xff6b6585 };
inline const juce::Colour faint    { 0xffb4acd0 };
inline const juce::Colour purple   { 0xff7c3aed }; // brand accent
inline const juce::Colour purpleHi { 0xffa476ff };
inline const juce::Colour purpleLo { 0xff5b21b6 };
inline const juce::Colour shade    { 0xff3b0f86 }; // the cut curve
inline const juce::Colour bass     { 0xffd9cdfb }; // bass spectrum fill
inline const juce::Colour ok       { 0xff12a37a };
inline const juce::Colour warn     { 0xffd97706 };
} // namespace Cua

class ChainedUpLookAndFeel : public juce::LookAndFeel_V4 {
public:
    ChainedUpLookAndFeel();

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

    static juce::Font font(float height, bool bold = false);
    static juce::Font caption(); // small lowercase-tracked captions
};
