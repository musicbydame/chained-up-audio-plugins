#include "FuzionProcessor.h"
#include "ChainedUpState.h"
#include "FuzionEditor.h"
#include "FuzionPresets.h"

namespace {

using Attr = juce::AudioParameterFloatAttributes;

juce::NormalisableRange<float> logRange(float lo, float hi) {
    return { lo, hi,
             [](float s, float e, float t) { return s * std::pow(e / s, t); },
             [](float s, float e, float v) { return std::log(v / s) / std::log(e / s); },
             [](float s, float e, float v) { return juce::jlimit(s, e, v); } };
}

std::unique_ptr<juce::AudioParameterFloat> num(const char* id, const juce::String& name, juce::NormalisableRange<float> range, float def,
                                               const juce::String& unit, int decimals, bool signedValue = false) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, range, def,
        Attr().withLabel(unit).withStringFromValueFunction([unit, decimals, signedValue](float v, int) {
            if (std::abs(v) < 0.5f * std::pow(10.0f, (float) -decimals)) v = 0.0f;
            return (signedValue && v > 0 ? "+" : "") + juce::String(v, decimals) + (unit == "%" ? unit : unit.isNotEmpty() ? " " + unit : juce::String()); // "100%", "0.0 dB" as in the V5 mock-up
        }));
}

std::unique_ptr<juce::AudioParameterBool> toggle(const char* id, const juce::String& name, bool def) {
    return std::make_unique<juce::AudioParameterBool>(juce::ParameterID { id, 1 }, name, def);
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout FuzionAudioProcessor::createLayout() {
    using namespace FzIds;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { mode, 1 }, "Mode", juce::StringArray { "Bus", "Layers" }, 0,
                                                       juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { xover, 1 }, "Crossover", logRange(40.0f, 300.0f), 110.0f,
        Attr().withLabel("Hz")
            .withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v)) + " Hz"; })
            .withValueFromStringFunction([](const juce::String& t) { return t.getFloatValue(); })));
    // compressor
    l.add(num(thresh, "Threshold", { -48.0f, 0.0f, 0.1f }, 0.0f, "dB", 1));
    {
        juce::NormalisableRange<float> r(1.0f, 20.0f, 0.01f);
        r.setSkewForCentre(4.0f);
        l.add(std::make_unique<juce::AudioParameterFloat>(
            juce::ParameterID { ratio, 1 }, "Ratio", r, 3.0f,
            Attr().withStringFromValueFunction([](float v, int) { return juce::String(v, v < 10.0f ? 1 : 0) + ":1"; })
                .withValueFromStringFunction([](const juce::String& t) { return t.upToFirstOccurrenceOf(":", false, false).getFloatValue(); })));
    }
    l.add(num(attack, "Attack", logRange(0.1f, 100.0f), 10.0f, "ms", 1));
    l.add(num(release, "Release", logRange(10.0f, 1000.0f), 120.0f, "ms", 0));
    l.add(toggle(autoRel, "Auto Release", true));
    l.add(num(link, "Link", { 0.0f, 100.0f, 0.1f }, 70.0f, "%", 0));
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { focus, 1 }, "Focus", juce::NormalisableRange<float>(-100.0f, 100.0f, 0.1f), 0.0f,
        Attr().withStringFromValueFunction([](float v, int) {
                  const int i = juce::roundToInt(v);
                  return i == 0 ? juce::String("even") : (i < 0 ? "sub " + juce::String(-i) : "top " + juce::String(i));
              })
            .withValueFromStringFunction([](const juce::String& t) {
                const auto s = t.trim().toLowerCase();
                if (s.startsWith("even")) return 0.0f;
                const float v = std::abs(s.retainCharacters("0123456789.").getFloatValue());
                return s.startsWith("sub") || s.startsWith("-") ? -v : v;
            })));
    // follow
    l.add(num(follow, "Follow", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    l.add(num(smooth, "Follow Smooth", logRange(1.0f, 200.0f), 20.0f, "ms", 0));
    // align
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { align, 1 }, "Align", juce::NormalisableRange<float>(-180.0f, 180.0f, 0.1f), 0.0f,
        Attr().withLabel(juce::CharPointer_UTF8("\xc2\xb0"))
            .withStringFromValueFunction([](float v, int) {
                const int i = juce::roundToInt(v);
                return (i > 0 ? "+" : "") + juce::String(i) + juce::String(juce::CharPointer_UTF8("\xc2\xb0"));
            })
            .withValueFromStringFunction([](const juce::String& t) { return t.retainCharacters("-0123456789.").getFloatValue(); })));
    // bind
    l.add(num(bridge, "Bridge", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    l.add(num(glue, "Glue", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    // stereo
    l.add(toggle(monoSub, "Mono Sub", false));
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { taper, 1 }, "Width Taper", juce::NormalisableRange<float>(0.0f, 3.0f, 0.05f), 0.0f,
        Attr().withLabel("oct")
            .withStringFromValueFunction([](float v, int) { return v < 0.025f ? juce::String("off") : juce::String(v, 1) + " oct"; })
            .withValueFromStringFunction([](const juce::String& t) { return t.trim().equalsIgnoreCase("off") ? 0.0f : t.getFloatValue(); })));
    // output
    l.add(num(mix, "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    l.add(num(output, "Output", { -24.0f, 12.0f, 0.1f }, 0.0f, "dB", 1, true));
    l.add(toggle(autoGain, "Auto Gain", true));
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { listen, 1 }, "Listen", juce::StringArray { "Both", "Sub", "Top" }, 0,
                                                       juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    l.add(toggle(bypass, "Bypass", false));
    return l;
}

FuzionAudioProcessor::FuzionAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "Fuzion", createLayout()) {
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(FzIds::bypass));
    // presets leave routing (bus / layers), listening, bypass and the layers' alignment alone
    presets = std::make_unique<cua::PresetManager>(apvts, fuzion_presets::factory(), "FUZION", "fuzionpreset",
                                                   juce::StringArray { FzIds::bypass, FzIds::mode, FzIds::listen, FzIds::align });
}

bool FuzionAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (layouts.inputBuses.size() > 1) {
        const auto sc = layouts.getChannelSet(true, 1);
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

fuzion::Params FuzionAudioProcessor::readParams() const {
    auto f = [this](const char* id) { return rawParam(id)->load(); };
    auto on = [&](const char* id) { return f(id) > 0.5f; };
    fuzion::Params p;
    p.layers = on(FzIds::mode);
    p.xoverHz = f(FzIds::xover);
    p.thresholdDb = f(FzIds::thresh);
    p.ratio = f(FzIds::ratio);
    p.attackMs = f(FzIds::attack);
    p.releaseMs = f(FzIds::release);
    p.autoRelease = on(FzIds::autoRel);
    p.link = f(FzIds::link) / 100.0f;
    p.focus = f(FzIds::focus) / 100.0f;
    p.follow = f(FzIds::follow) / 100.0f;
    p.smoothMs = f(FzIds::smooth);
    p.alignDeg = f(FzIds::align);
    p.bridge = f(FzIds::bridge) / 100.0f;
    p.glue = f(FzIds::glue) / 100.0f;
    p.monoSub = on(FzIds::monoSub);
    p.taperOct = f(FzIds::taper) < 0.025f ? 0.0f : f(FzIds::taper);
    p.mix = f(FzIds::mix) / 100.0f;
    p.outputDb = f(FzIds::output);
    p.autoGain = on(FzIds::autoGain);
    p.listen = (fuzion::Listen) juce::jlimit(0, 2, juce::roundToInt(f(FzIds::listen)));
    return p;
}

void FuzionAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    rateForUi = sampleRate;
    engine.setParams(readParams());
    engine.prepare(sampleRate, juce::jlimit(1, 2, getMainBusNumInputChannels()));
    dryCopy.setSize(2, juce::jmax(1, samplesPerBlock), false, false, true);
    scClean.prepare(samplesPerBlock);
    bypassStep = (float) (1.0 / (0.02 * sampleRate)); // 20 ms crossfade
    bypassMix = bypassParam->get() ? 1.0f : 0.0f;
    setLatencySamples(0);
}

void FuzionAudioProcessor::run(juce::AudioBuffer<float>& buffer, bool forceBypass) {
    juce::ScopedNoDenormals noDenormals;
    auto main = getBusBuffer(buffer, true, 0);
    cua::dropNonFinite(main);
    const int numCh = juce::jmin(2, main.getNumChannels());
    const int n = buffer.getNumSamples();
    for (int c = getTotalNumInputChannels(); c < getTotalNumOutputChannels(); ++c) buffer.clear(c, 0, n);
    if (numCh == 0 || n == 0) return;

    const float* sc[2] = { nullptr, nullptr };
    int numSc = 0;
    if (getBusCount(true) > 1 && getBus(true, 1)->isEnabled()) {
        auto scBuf = getBusBuffer(buffer, true, 1);
        numSc = juce::jmin(2, scBuf.getNumChannels());
        for (int c = 0; c < numSc; ++c) sc[c] = scBuf.getReadPointer(c);
        scClean.apply(sc, numSc, n);
    }
    scConnected.store(numSc > 0, std::memory_order_relaxed);

    // keep the input for the bypass crossfade. In layers mode, bypass is the two layers simply added
    // (the top layer only reaches the output through FUZION), so A/B compares like with like.
    if (dryCopy.getNumSamples() < n) dryCopy.setSize(2, n, false, false, true); // only if the host broke its promise
    for (int c = 0; c < numCh; ++c) {
        dryCopy.copyFrom(c, 0, main, c, 0, n);
        if (layersMode() && numSc > 0) dryCopy.addFrom(c, 0, sc[juce::jmin(c, numSc - 1)], n);
    }

    engine.setParams(readParams());
    engine.process(main.getArrayOfWritePointers(), numCh, numSc > 0 ? sc : nullptr, numSc, n);

    const float target = (forceBypass || bypassParam->get()) ? 1.0f : 0.0f;
    if (target < 0.5f && bypassMix <= 0.0f) return; // not bypassed and not fading
    for (int i = 0; i < n; ++i) {
        if (bypassMix < target) bypassMix = juce::jmin(target, bypassMix + bypassStep);
        else if (bypassMix > target) bypassMix = juce::jmax(target, bypassMix - bypassStep);
        for (int c = 0; c < numCh; ++c) {
            float* io = main.getWritePointer(c);
            io[i] += bypassMix * (dryCopy.getSample(c, i) - io[i]);
        }
    }
}

void FuzionAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    if (licence.locked()) return processBlockBypassed(buffer, midi); // not activated: behave as bypassed
    run(buffer, false);
}
void FuzionAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    run(buffer, true);
}

bool FuzionAudioProcessor::autoAlign() {
    const auto& m = engine.meters;
    if (!layersMode() || m.alignConfidence.load() < 0.3f) return false;
    auto* prm = apvts.getParameter(FzIds::align);
    undo.beginNewTransaction("Auto align");
    prm->beginChangeGesture();
    prm->setValueNotifyingHost(prm->convertTo0to1(juce::jlimit(-180.0f, 180.0f, m.suggestedAlign.load())));
    prm->endChangeGesture();
    undo.beginNewTransaction();
    return true;
}

void FuzionAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState(); // hosts may call this off the message thread: never write the live state
    presets->storeInto(state);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void FuzionAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);
            presets->restoreFromState(tree);
            undo.clearUndoHistory();
        }
}

juce::AudioProcessorEditor* FuzionAudioProcessor::createEditor() { return new FuzionEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new FuzionAudioProcessor(); }
