#pragma once

// Studio V5 controls shared by every Chained Up editor (docs/mockups/studio-v5): knob with caption
// and value, hardware key, select, footer fader, segmented rocker. Drawing lives in
// ChainedUpLookAndFeel; these only wire parameters and lay out caption + control.

#include "ChainedUpMeter.h"
#include "ChainedUpTheme.h"

#include <juce_audio_processors/juce_audio_processors.h>

namespace cua::ui {

using APVTS = juce::AudioProcessorValueTreeState;

// .knob-wrap: caption (10 px) over the dial, value under it. Hero dials sit in the macro bay.
struct Knob : juce::Component {
    explicit Knob(const juce::String& name, bool hero = false) {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::TextBoxBelow, false, 72, 14);
        slider.setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
        slider.setVelocityBasedMode(false);
        slider.setMouseDragSensitivity(220);
        slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        if (hero) slider.getProperties().set("hero", true);
        setCaption(name, hero);
        label.setJustificationType(juce::Justification::centred);
        label.setBorderSize({});
        label.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(slider);
        addAndMakeVisible(label);
    }
    void setCaption(const juce::String& name, bool hero = false) {
        // .knob-label: 9.5 px Medium, tracked, ink-3 (hero: ink-2, wider tracking)
        label.setText(name.toUpperCase(), juce::dontSendNotification);
        label.setFont(Cua::css(9.5f, 500, hero ? 0.13f : 0.08f));
        label.setColour(juce::Label::textColourId, hero ? Cua::dim : Cua::faint);
    }
    void attach(APVTS& state, const juce::String& id) {
        attachment.reset();
        attachment = std::make_unique<APVTS::SliderAttachment>(state, id, slider);
        if (auto* p = state.getParameter(id))
            slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
    }
    void setAccent(juce::Colour c) {
        slider.setColour(juce::Slider::rotarySliderFillColourId, c);
        slider.repaint();
    }
    // Height for a dial of this size: caption 10 + 4, dial, 4 + value (14, hero 21).
    static int heightFor(int dial, bool hero = false) { return 14 + dial + 4 + (hero ? 21 : 14); }
    void resized() override {
        auto r = getLocalBounds();
        label.setBounds(r.removeFromTop(10));
        r.removeFromTop(4);
        slider.setBounds(r);
    }

    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// .hw-key. primary: satin-silver when on; otherwise a lit slit in buttonOnColourId.
struct Toggle : juce::TextButton {
    explicit Toggle(const juce::String& text, bool primary = false) : juce::TextButton(text) {
        setClickingTogglesState(true);
        if (primary) getProperties().set("primary", true);
    }
    void attach(APVTS& state, const juce::String& id) {
        attachment.reset();
        attachment = std::make_unique<APVTS::ButtonAttachment>(state, id, *this);
    }
    std::unique_ptr<APVTS::ButtonAttachment> attachment;
};

// .hw-select bound to a choice parameter.
struct Choice : juce::Component {
    Choice(const juce::String& name, const juce::StringArray& items) {
        box.addItemList(items, 1);
        box.setTitle(name);
        addAndMakeVisible(box);
    }
    void attach(APVTS& state, const juce::String& id) {
        attachment.reset();
        attachment = std::make_unique<APVTS::ComboBoxAttachment>(state, id, box);
    }
    void resized() override { box.setBounds(getLocalBounds()); }
    juce::ComboBox box;
    std::unique_ptr<APVTS::ComboBoxAttachment> attachment;
};

// Footer output group: caption, micro fader, value ("MIX [---] 100%").
struct Field : juce::Component {
    static constexpr int kFaderW = 116; // 64 px track, 8 px gap, 44 px value
    explicit Field(const juce::String& name) {
        slider.setSliderStyle(juce::Slider::LinearBar);
        slider.setTextBoxStyle(juce::Slider::TextBoxRight, false, 44, 24);
        slider.setColour(juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        // .out-lbl: 9.5 px Bold, 0.1 em, ink-3
        label.setText(name.toUpperCase(), juce::dontSendNotification);
        label.setFont(Cua::css(9.5f, 600, 0.10f));
        label.setColour(juce::Label::textColourId, Cua::faint);
        label.setBorderSize({});
        label.setInterceptsMouseClicks(false, false);
        addAndMakeVisible(slider);
        addAndMakeVisible(label);
    }
    void attach(APVTS& state, const juce::String& id) {
        attachment.reset();
        attachment = std::make_unique<APVTS::SliderAttachment>(state, id, slider);
        if (auto* p = state.getParameter(id))
            slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
    }
    int labelWidth() const {
        return label.getText().isEmpty() ? 0 : juce::roundToInt(juce::GlyphArrangement::getStringWidth(label.getFont(), label.getText()) + 1.0f);
    }
    int preferredWidth() const { return labelWidth() + (labelWidth() > 0 ? 8 : 0) + kFaderW; }
    void resized() override {
        auto r = getLocalBounds();
        label.setBounds(r.removeFromLeft(labelWidth()));
        if (labelWidth() > 0) r.removeFromLeft(8);
        slider.setBounds(r);
    }
    juce::Slider slider;
    juce::Label label;
    std::unique_ptr<APVTS::SliderAttachment> attachment;
};

// .seg-rocker: a recessed rail of tabs bound to a choice parameter (or a plain callback); the chosen
// one is a silver key (quiet: a dark key with an accent underline).
struct Segmented : juce::Component, public juce::SettableTooltipClient {
    Segmented(APVTS& state, const juce::String& id, const juce::StringArray& labels, bool quiet = false) {
        attachment = std::make_unique<juce::ParameterAttachment>(*state.getParameter(id), [this](float v) { select(juce::roundToInt(v)); });
        build(labels, quiet, [this](int i) { attachment->setValueAsCompleteGesture((float) i); });
        attachment->sendInitialUpdate();
    }
    Segmented(const juce::StringArray& labels, int selected, std::function<void(int)> onPick, bool quiet = false) {
        build(labels, quiet, [this, onPick](int i) { select(i); onPick(i); });
        select(selected);
    }
    void select(int i) {
        for (int k = 0; k < tabs.size(); ++k) tabs[k]->setToggleState(k == i, juce::dontSendNotification);
    }
    // natural width: 12 px padding each side (8 when small), 2 px rail padding and gaps
    int preferredWidth(bool small) const {
        float w = 4.0f;
        for (auto* t : tabs) w += tabWidth(*t, small) + 2.0f;
        return juce::roundToInt(w - 2.0f);
    }
    void paint(juce::Graphics& g) override { Cua::studio::paintInset(g, getLocalBounds().toFloat()); }
    void resized() override {
        const bool small = getHeight() <= 24;
        const float extra = ((float) getWidth() - (float) preferredWidth(small)) / (float) juce::jmax(1, tabs.size());
        float x = 3.0f;
        for (auto* t : tabs) {
            const float w = tabWidth(*t, small) + extra;
            t->setBounds(juce::roundToInt(x), 3, juce::roundToInt(x + w) - juce::roundToInt(x), getHeight() - 6);
            x += w + 2.0f;
        }
    }
    juce::OwnedArray<juce::TextButton> tabs;
    std::unique_ptr<juce::ParameterAttachment> attachment;

private:
    void build(const juce::StringArray& labels, bool quiet, std::function<void(int)> pick) {
        for (int i = 0; i < labels.size(); ++i) {
            auto* t = tabs.add(new juce::TextButton(labels[i]));
            t->getProperties().set("seg", quiet ? "quiet" : "silver");
            t->onClick = [pick, i] { pick(i); };
            addAndMakeVisible(t);
        }
    }
    static float tabWidth(const juce::TextButton& t, bool small) {
        return juce::GlyphArrangement::getStringWidth(Cua::css(9.5f, 600, 0.08f), t.getButtonText().toUpperCase()) + (small ? 16.0f : 24.0f);
    }
};

// Footer: keys on the left from x = 16; output groups right-aligned 16 px apart, ending 16 px
// before the LED meter, which sits flush right.
inline void layoutFooter(juce::Component& panel, std::initializer_list<juce::Component*> keys, std::initializer_list<Field*> outputs,
                         OutputLeds* leds) {
    const int y = panel.getHeight() - Cua::studio::kFooterH + 9;
    int x = Cua::studio::kPad;
    for (auto* k : keys) {
        const auto f = Cua::css(10.5f, 600, 0.08f);
        const int w = juce::roundToInt(juce::GlyphArrangement::getStringWidth(f, static_cast<juce::Button*>(k)->getButtonText().toUpperCase()) + 17.0f);
        k->setBounds(x, y, w, 24);
        x += w + 8;
    }
    int right = panel.getWidth() - Cua::studio::kPad;
    if (leds != nullptr) {
        leds->setBounds(right - OutputLeds::kWidth, y + 6, OutputLeds::kWidth, OutputLeds::kHeight);
        right -= OutputLeds::kWidth + 16;
    }
    for (auto it = std::rbegin(outputs); it != std::rend(outputs); ++it) {
        const int w = (*it)->preferredWidth();
        (*it)->setBounds(right - w, y, w, 24);
        right -= w + 16;
    }
}

} // namespace cua::ui
