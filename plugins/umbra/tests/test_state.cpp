// Old sessions must open as they were saved; fresh instances open the V6 way.
#include "../plugin/PluginProcessor.h"
#include "TestHarness.h"

#include <juce_events/juce_events.h>

namespace {
// JUCE must start after static init; left running until exit (no teardown-order surprises)
struct Juce { Juce() { static auto* i = new juce::ScopedJuceInitialiser_GUI(); (void) i; } };

float raw(UmbraAudioProcessor& p, const char* id) { return p.apvts.getRawParameterValue(id)->load(); }

// A V5 (2.0.7) session: every V5 parameter, no focus_skirt.
juce::MemoryBlock v5Session(float resOn, int stereo) {
    juce::XmlElement xml("Umbra");
    auto add = [&xml](const char* id, float v) {
        auto* c = xml.createNewChildElement("PARAM");
        c->setAttribute("id", id);
        c->setAttribute("value", v);
    };
    add("res_on", resOn); add("depth", 11); add("sharpness", 5); add("selectivity", 6); add("attack", 5);
    add("release", 100); add("mode", 1); add("focus_lo_on", 1); add("focus_lo", 300); add("focus_hi_on", 1);
    add("focus_hi", 9000); add("mix", 80); add("delta", 0); add("output", 0); add("stereo", (float) stereo);
    add("link", 100); add("sidechain", 0); add("quality", 1); add("bypass", 0);
    juce::MemoryBlock mb;
    juce::AudioProcessor::copyXmlToBinary(xml, mb);
    return mb;
}
} // namespace

TEST(fresh_instance_processes_with_v6_defaults) {
    Juce j;
    UmbraAudioProcessor p;
    CHECK(raw(p, ParamIDs::resOn) > 0.5f);
    CHECK(raw(p, ParamIDs::skirt) > 0.5f); // 24
    CHECK(!p.bypassLit());
}

TEST(v5_session_with_resonance_off_stays_neutral) {
    Juce j;
    UmbraAudioProcessor p;
    const auto mb = v5Session(0, 0);
    p.setStateInformation(mb.getData(), (int) mb.getSize());
    CHECK(raw(p, ParamIDs::resOn) < 0.5f);   // still not processing
    CHECK(raw(p, ParamIDs::bypass) < 0.5f);
    CHECK(p.bypassLit());                    // shows as bypassed in V6
    CHECK(std::abs(raw(p, ParamIDs::depth) - 11.0f) < 1e-4f);
    CHECK(raw(p, ParamIDs::skirt) > 0.5f);   // missing: default 24
    p.setBypassLit(false);                   // un-bypass turns the suppressor on
    CHECK(raw(p, ParamIDs::resOn) > 0.5f);
    CHECK(raw(p, ParamIDs::bypass) < 0.5f);
    CHECK(!p.bypassLit());
    p.setBypassLit(true);
    CHECK(raw(p, ParamIDs::bypass) > 0.5f);
    CHECK(raw(p, ParamIDs::resOn) > 0.5f);
}

TEST(v5_session_mid_side_modes_are_kept) {
    for (int mode : { 2, 3 }) {
        Juce j;
    UmbraAudioProcessor p;
        const auto mb = v5Session(1, mode);
        p.setStateInformation(mb.getData(), (int) mb.getSize());
        CHECK(juce::roundToInt(raw(p, ParamIDs::stereo)) == mode);
        CHECK(raw(p, ParamIDs::resOn) > 0.5f);
        CHECK(!p.bypassLit());
    }
}

TEST(state_round_trips_including_skirt) {
    Juce j;
    UmbraAudioProcessor a, b;
    auto* sk = a.apvts.getParameter(ParamIDs::skirt);
    sk->setValueNotifyingHost(0.0f); // 12
    juce::MemoryBlock mb;
    a.getStateInformation(mb);
    b.setStateInformation(mb.getData(), (int) mb.getSize());
    CHECK(raw(b, ParamIDs::skirt) < 0.5f);
}
