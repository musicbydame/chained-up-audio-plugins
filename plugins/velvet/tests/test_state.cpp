// Old sessions must open as they were saved; fresh instances open the V6 way.
#include "ChainedUpState.h"
#include "ChainedUpSpectrum.h"
#include "ChainedUpV6.h"
#include "ChainedUpWaveform.h"
#include "../plugin/PluginProcessor.h"
#include "TestHarness.h"

#include <juce_events/juce_events.h>

namespace {
// JUCE must start after static init; left running until exit (no teardown-order surprises)
struct Juce { Juce() { static auto* i = new juce::ScopedJuceInitialiser_GUI(); (void) i; } };

float raw(VelvetAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }

// A V5 (2.0.7) session: every V5 parameter, no focus_skirt.
juce::MemoryBlock v5Session(float resOn, int stereo, int quality = 2) {
    juce::XmlElement xml("EarlierName"); // sessions from before the rename have another root tag
    auto add = [&xml](const char* id, float v) {
        auto* c = xml.createNewChildElement("PARAM");
        c->setAttribute("id", id);
        c->setAttribute("value", v);
    };
    add("res_on", resOn); add("depth", 11); add("sharpness", 5); add("selectivity", 6); add("attack", 5);
    add("release", 100); add("mode", 1); add("focus_lo_on", 1); add("focus_lo", 300); add("focus_hi_on", 1);
    add("focus_hi", 9000); add("mix", 80); add("delta", 0); add("output", 0); add("stereo", (float) stereo);
    add("link", 100); add("sidechain", 0);
    if (quality >= 0) add("quality", (float) quality);
    add("bypass", 0);
    juce::MemoryBlock mb;
    juce::AudioProcessor::copyXmlToBinary(xml, mb);
    return mb;
}
} // namespace

TEST(slow_lanes_share_refreshes_with_fast_spectra) {
    for (int hz : { 60, 90, 120, 144, 180, 240 }) {
        cua::FrameClock fast, slow;
        int spectra = 0, lanes = 0, redraws = 0;
        fast.due(10.0, 60);
        slow.due(10.0, 30);
        for (int i = 1; i <= hz; ++i) {
            const double t = 10.0 + (double) i / hz;
            const bool a = fast.due(t, 60), b = slow.due(t, 30);
            spectra += a;
            lanes += b;
            redraws += a || b;
        }
        CHECK(spectra == 60);
        CHECK(lanes == 30);
        CHECK(redraws == 60);
    }
}

TEST(spectrum_motion_tracks_elapsed_time) {
    const float target[] = { -12, -84 };
    float slow[] = { -70, -20 }, fast[] = { -70, -20 };
    cua::spec::SpectrumEase(1.0f / 30, false).apply(slow, target, 2);
    for (int i = 0; i < 2; ++i) cua::spec::SpectrumEase(1.0f / 60, false).apply(fast, target, 2);
    CHECK(std::abs(slow[0] - fast[0]) < 0.001f);
    CHECK(std::abs(slow[1] - fast[1]) < 0.001f);
    CHECK(slow[0] > -30 && slow[1] < -30);
    cua::spec::SpectrumEase(0, true).apply(fast, target, 2);
    CHECK(fast[0] == target[0] && fast[1] == target[1]);
}

TEST(spectrogram_stops_redrawing_once_silence_fills_the_history) {
    Juce j;
    cua::spec::SpectroImage image(2, 2);
    const float silent[] = { -140, -140 }, pulse[] = { -10, -140 };
    CHECK(!image.push(silent, 2));
    CHECK(image.push(pulse, 2));
    CHECK(image.image().getPixelAt(0, 0).getAlpha() > 230);
    CHECK(image.push(silent, 2));
    CHECK(image.image().getPixelAt(0, 1).getAlpha() > 230);
    CHECK(image.push(silent, 2));
    CHECK(!image.push(silent, 2));
    CHECK(image.image().getPixelAt(0, 1).getAlpha() == 0);
}

TEST(waveform_layers_keep_signal_roles_and_clear_old_geometry) {
    Juce j;
    using namespace cua::v6;
    WaveTrace wave;
    auto render = [&](WaveRole role) {
        juce::Image frame(juce::Image::ARGB, 32, 24, true);
        juce::Graphics g(frame);
        wave.paint(g, frame.getBounds().toFloat(), role);
        return frame.getPixelAt(16, 6);
    };
    wave.add(2, 3, 21);
    wave.add(30, 3, 21);
    const auto active = render(WaveRole::active);
    CHECK(active.getBlue() > active.getRed());
    CHECK(active.getAlpha() > render(WaveRole::output).getAlpha());
    CHECK(render(WaveRole::output).getAlpha() > render(WaveRole::input).getAlpha());
    wave.clear();
    CHECK(render(WaveRole::active).isTransparent());
}

TEST(fresh_instance_processes_with_v6_defaults) {
    Juce j;
    VelvetAudioProcessor p;
    CHECK(raw(p, ParamIDs::resOn) > 0.5f);
    CHECK(raw(p, ParamIDs::skirt) > 0.5f); // 24
}

TEST(legacy_au_parameter_order_is_stable) {
    Juce j;
    VelvetAudioProcessor p;
    // JUCE AU sorts by version hint, then by the positive parameter ID hash.
    std::vector<std::pair<int, juce::String>> ids;
    for (auto* param : p.getParameters()) {
        auto id = dynamic_cast<juce::AudioProcessorParameterWithID*>(param)->getParameterID();
        CHECK(param->getVersionHint() == 1);
        if (id == "quality") CHECK(!param->isAutomatable());
        ids.emplace_back(id.hashCode() & 0x7fffffff, id);
    }
    std::sort(ids.begin(), ids.end());
    juce::StringArray order;
    for (const auto& id : ids) order.add(id.second);
    CHECK(order.joinIntoString(" ") == "mix link mode focus_hi focus_lo delta depth selectivity sidechain "
                                       "sharpness quality attack bypass release output res_on stereo focus_hi_on focus_lo_on focus_skirt");
}

TEST(legacy_quality_restores_before_and_after_prepare) {
    Juce j;
    VelvetAudioProcessor p;
    p.prepareToPlay(48000, 128);
    CHECK(p.getLatencySamples() == 2048);
    for (int q : { 2, 0, -1 }) {
        const auto mb = v5Session(1, 0, q);
        p.setStateInformation(mb.getData(), (int) mb.getSize());
        const int expected = q == 2 ? 4096 : q == 0 ? 1024 : 2048; // absent means Standard
        juce::AudioBuffer<float> audio(p.getTotalNumInputChannels(), 128);
        audio.clear();
        juce::MidiBuffer midi;
        p.processBlockBypassed(audio, midi);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
        CHECK(p.getLatencySamples() == expected);

        juce::MemoryBlock saved;
        p.getStateInformation(saved);
        VelvetAudioProcessor reopened;
        reopened.setStateInformation(saved.getData(), (int) saved.getSize());
        reopened.prepareToPlay(48000, 128);
        CHECK(reopened.getLatencySamples() == expected);
    }
}

TEST(v5_session_with_resonance_off_stays_off) {
    Juce j;
    VelvetAudioProcessor p;
    const auto mb = v5Session(0, 0);
    p.setStateInformation(mb.getData(), (int) mb.getSize());
    CHECK(raw(p, ParamIDs::resOn) < 0.5f);   // toggle off: not processing
    CHECK(raw(p, ParamIDs::bypass) < 0.5f);  // BYPASS is its own control
    CHECK(std::abs(raw(p, ParamIDs::depth) - 11.0f) < 1e-4f);
    CHECK(raw(p, ParamIDs::skirt) > 0.5f);   // missing: default 24
}

TEST(v5_session_mid_side_modes_are_kept) {
    for (int mode : { 2, 3 }) {
        Juce j;
        VelvetAudioProcessor p;
        const auto mb = v5Session(1, mode);
        p.setStateInformation(mb.getData(), (int) mb.getSize());
        CHECK(juce::roundToInt(raw(p, ParamIDs::stereo)) == mode);
        CHECK(raw(p, ParamIDs::resOn) > 0.5f);
    }
}

TEST(state_round_trips_including_skirt) {
    Juce j;
    VelvetAudioProcessor a, b;
    auto* sk = a.apvts.getParameter(ParamIDs::skirt);
    sk->setValueNotifyingHost(0.0f); // 12
    juce::MemoryBlock mb;
    a.getStateInformation(mb);
    b.setStateInformation(mb.getData(), (int) mb.getSize());
    CHECK(raw(b, ParamIDs::skirt) < 0.5f);
}

TEST(ab_compare_swaps_settings_but_not_routing) {
    Juce juce;
    VelvetAudioProcessor p;
    auto& presets = p.presetManager();
    juce::String extra = "a"; // stands in for sound state that is not a parameter (Recoil's curve)
    presets.getExtra = [&] { return extra; };
    presets.setExtra = [&](const juce::String& t) { extra = t; };
    cua::v6::ABSlots ab(p.apvts, presets);
    auto value = [&](const char* id) { return p.apvts.getRawParameterValue(id)->load(); };
    auto set = [&](const char* id, float v) { auto* r = p.apvts.getParameter(id); r->setValueNotifyingHost(r->convertTo0to1(v)); };

    set(ParamIDs::depth, 5.0f);
    ab.select(1); // B starts as a copy of A
    CHECK(std::abs(value(ParamIDs::depth) - 5.0f) < 0.01f);
    set(ParamIDs::depth, 12.0f);
    set(ParamIDs::sidechain, 1.0f);
    set(ParamIDs::quality, 2.0f);
    extra = "b";
    ab.select(0);
    CHECK(std::abs(value(ParamIDs::depth) - 5.0f) < 0.01f);
    CHECK(value(ParamIDs::sidechain) > 0.5f); // routing is not part of A/B
    CHECK(value(ParamIDs::quality) == 2.0f);
    CHECK(extra == "a");
    ab.select(1);
    CHECK(std::abs(value(ParamIDs::depth) - 12.0f) < 0.01f);
    CHECK(extra == "b");
}

namespace {
// press and release at p, then type into the field that opened and press Return
bool clickAndType(juce::Component& c, juce::Point<float> p, const juce::String& text) {
    const auto now = juce::Time::getCurrentTime();
    const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), p, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, &c, &c, now, p, now, 1, false);
    c.mouseDown(e);
    c.mouseUp(e);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(juce::MouseEvent::getDoubleClickTimeout() + 100);
    for (auto* child : c.getChildren())
        if (auto* label = dynamic_cast<juce::Label*>(child))
            if (auto* ed = label->getCurrentTextEditor()) {
                ed->setText(text);
                ed->keyPressed(juce::KeyPress(juce::KeyPress::returnKey));
                juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
                return !label->isVisible();
            }
    return false;
}
} // namespace

TEST(values_can_be_typed) {
    Juce juce;
    VelvetAudioProcessor p;
    juce::Component window; // an editor takes keyboard focus, so it has to be on the desktop
    window.setSize(400, 200);
    cua::v6::Knob depth("DEPTH", 76, true);
    cua::v6::FooterBar out("OUT", true);
    cua::v6::RangeReadout lo(p.apvts, { ParamIDs::focusLoOn, ParamIDs::focusLo, ParamIDs::focusHiOn, ParamIDs::focusHi }, false, &p.undo);
    depth.attach(p.apvts, ParamIDs::depth, &p.undo);
    out.attach(p.apvts, ParamIDs::output, &p.undo);
    depth.setBounds(0, 0, 76, 116);
    out.setBounds(100, 0, 180, 15);
    lo.setBounds(100, 50, 137, 31);
    for (auto* c : std::initializer_list<juce::Component*> { &depth, &out, &lo }) window.addAndMakeVisible(c);
    window.addToDesktop(0);
    window.setVisible(true);

    CHECK(clickAndType(depth, { 38, 108 }, "12.5"));
    CHECK(std::abs(raw(p, ParamIDs::depth) - 12.5f) < 0.01f);
    CHECK(clickAndType(out, { out.naturalWidth() - 20, 7 }, "-3.5 dB"));
    CHECK(std::abs(raw(p, ParamIDs::output) + 3.5f) < 0.06f);
    CHECK(clickAndType(lo, { 68, 24 }, "450"));
    CHECK(std::abs(raw(p, ParamIDs::focusLo) - 450.0f) < 1.0f);
    CHECK(clickAndType(lo, { 68, 24 }, "19000")); // stays 1.26x below HIGH
    CHECK(raw(p, ParamIDs::focusLo) * 1.25f < raw(p, ParamIDs::focusHi));
    CHECK(clickAndType(depth, { 38, 108 }, "abc"));
    CHECK(std::abs(raw(p, ParamIDs::depth) - 12.5f) < 0.01f);
}

TEST(latency_changes_are_deferred_coalesced_and_reset_on_prepare) {
    Juce j;
    VelvetAudioProcessor p;
    cua::LatencyReporter latency(p);
    latency.prepare(64);
    latency.request(128);
    latency.request(256);
    CHECK(p.getLatencySamples() == 64);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    CHECK(p.getLatencySamples() == 256);
    latency.request(512);
    latency.release();
    latency.prepare(32);
    juce::MessageManager::getInstance()->runDispatchLoopUntil(100);
    CHECK(p.getLatencySamples() == 32);
}

// One bad sample from a plug-in upstream must not stay in the DSP's memory.
TEST(input_guard_drops_non_finite_samples_only) {
    juce::AudioBuffer<float> b(2, 64);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 64; ++i) b.setSample(c, i, 0.5f);
    b.setSample(0, 3, std::numeric_limits<float>::quiet_NaN());
    b.setSample(1, 63, -std::numeric_limits<float>::infinity());
    b.setSample(1, 0, 1e30f);
    cua::dropNonFinite(b);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 64; ++i) {
            const bool bad = (c == 0 && i == 3) || (c == 1 && (i == 63 || i == 0));
            CHECK(b.getSample(c, i) == (bad ? 0.0f : 0.5f));
        }
}

// A sidechain may be host-owned read-only memory: cleaning must copy, never write the source.
TEST(sidechain_guard_cleans_a_copy_and_leaves_the_source_alone) {
    std::array<float, 67> left {}, right {};
    left.fill(0.5f);
    right.fill(0.25f);
    left[7] = std::numeric_limits<float>::quiet_NaN();
    right[32] = std::numeric_limits<float>::infinity();
    left[66] = -1001.0f;
    const float* sc[2] = { left.data(), right.data() };
    cua::CleanSidechain guard;
    guard.prepare(32);
    int processed = 0;
    guard.forEachChunk(sc, 2, 67, [&](int start, int len, const float* const* clean) {
        CHECK(start == processed);
        CHECK(len == (start == 64 ? 3 : 32));
        CHECK((clean[0] == left.data() + start) == (start == 32));
        CHECK((clean[1] == right.data() + start) == (start != 32));
        for (int i = 0; i < len; ++i) {
            CHECK(clean[0][i] == (start + i == 7 || start + i == 66 ? 0.0f : 0.5f));
            CHECK(clean[1][i] == (start + i == 32 ? 0.0f : 0.25f));
        }
        processed += len;
    });
    CHECK(processed == 67);
    CHECK(std::isnan(left[7]));
    CHECK(std::isinf(right[32]));
    CHECK(left[66] == -1001.0f);
}

TEST(hover_fades_settle_and_stop) {
    Juce j;
    juce::Component control;
    cua::v6::HoverFade hover(control, 2);
    hover.highlight(0); // hidden controls never start timers
    CHECK(!hover.active());
    CHECK(hover.amount(0) == 1.0f);
    control.setSize(100, 28);
    control.addToDesktop(0);
    control.setVisible(true);
    auto settle = [&] {
        const auto deadline = juce::Time::getMillisecondCounterHiRes() + 500;
        while (hover.active() && juce::Time::getMillisecondCounterHiRes() < deadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
        CHECK(!hover.active());
    };
    hover.highlight(-1);
    hover.highlight(1); // change direction before the next frame
    settle();
    CHECK(hover.amount(0) == 0.0f);
    CHECK(hover.amount(1) == 1.0f);
    hover.highlight(1);
    CHECK(!hover.active());
    hover.highlight(-1);
    settle();
    CHECK(hover.amount(1) == 0.0f);
}

TEST(animated_menu_keeps_keyboard_selection_and_cancel) {
    Juce j;
    cua::v6::MenuBox box;
    box.setSize(160, 28);
    box.addItem("First", 10);
    box.addItem("Disabled", 20);
    box.setItemEnabled(20, false);
    box.addItem("Last", 30);
    box.setSelectedId(10, juce::dontSendNotification);
    box.addToDesktop(0);
    box.setVisible(true);
    auto choose = [&](int key) {
        box.showPopup();
        auto* menu = juce::Component::getCurrentlyModalComponent();
        CHECK(menu != nullptr);
        if (menu == nullptr) return;
        menu->keyPressed(juce::KeyPress(juce::KeyPress::downKey));
        menu->keyPressed(juce::KeyPress(key));
        juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
        CHECK(!box.isPopupActive());
    };
    choose(juce::KeyPress::returnKey);
    CHECK(box.getSelectedId() == 30);
    choose(juce::KeyPress::escapeKey);
    CHECK(box.getSelectedId() == 30);
}

TEST(hover_changes_button_fill_without_delaying_clicks) {
    Juce j;
    cua::v6::Button button("SAVE", {});
    int clicks = 0;
    button.onClick = [&] { ++clicks; };
    button.setSize(90, 28);
    button.addToDesktop(0);
    button.setVisible(true);
    const auto now = juce::Time::getCurrentTime();
    const juce::Point<float> p(10, 14);
    const juce::MouseEvent e(juce::Desktop::getInstance().getMainMouseSource(), p, {}, 0, 0, 0, 0, 0,
                             &button, &button, now, p, now, 1, false);
    auto fill = [&] {
        return button.createComponentSnapshot(button.getLocalBounds()).getPixelAt(8, 14);
    };
    const auto idle = fill();
    button.mouseEnter(e);
    CHECK(clicks == 0);
    button.mouseUp(e);
    CHECK(clicks == 1);
    const auto deadline = juce::Time::getMillisecondCounterHiRes() + 500;
    while (fill() == idle && juce::Time::getMillisecondCounterHiRes() < deadline)
        juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
    CHECK(fill() != idle);
    button.mouseExit(e);
}
