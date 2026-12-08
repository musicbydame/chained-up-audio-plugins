#include "StarburztProcessor.h"
#include "ChainedUpState.h"
#include "StarburztEditor.h"
#include "StarburztPresets.h"

using namespace starburzt;

namespace {

enum GlobalParam { pMode, pDepth, pSens, pSharp, pDecay, pTilt, pStereo, pLink, pBalA, pBalB, pMix, pTrim, pDelta, pListen, pWindow, pHiRes, pBypass, pCount };
const char* const kIds[pCount] = { SbIDs::mode, SbIDs::depth, SbIDs::sensitivity, SbIDs::sharpness, SbIDs::decay, SbIDs::tilt,
                                   SbIDs::stereo, SbIDs::link, SbIDs::balA, SbIDs::balB, SbIDs::mix, SbIDs::trim, SbIDs::delta,
                                   SbIDs::listen, SbIDs::window, SbIDs::hires, SbIDs::bypass };

juce::NormalisableRange<float> logRange(float lo, float hi) {
    return { lo, hi,
             [](float s, float e, float t) { return s * std::pow(e / s, t); },
             [](float s, float e, float v) { return std::log(v / s) / std::log(e / s); },
             [](float s, float e, float v) { return juce::jlimit(s, e, v); } };
}

juce::String hzText(float v, int) {
    return v >= 1000.0f ? juce::String(v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String(juce::roundToInt(v)) + " Hz";
}
float hzValue(const juce::String& t) {
    const auto s = t.trim().toLowerCase();
    const float v = s.getFloatValue();
    return s.contains("k") ? v * 1000.0f : v;
}

using Attr = juce::AudioParameterFloatAttributes;

std::unique_ptr<juce::AudioParameterFloat> floatParam(const juce::String& id, const juce::String& name, juce::NormalisableRange<float> range,
                                                      float def, const juce::String& unit, int decimals) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, range, def,
        Attr().withLabel(unit).withStringFromValueFunction([unit, decimals](float v, int) {
            if (std::abs(v) < 0.5f * std::pow(10.0f, (float) -decimals)) v = 0.0f; // no "-0.0"
            return juce::String(v, decimals) + (unit == "%" ? unit : unit.isNotEmpty() ? " " + unit : juce::String()); // "100%", "0.0 dB" as in the V5 mock-up
        }));
}

std::unique_ptr<juce::AudioParameterFloat> freqParam(const juce::String& id, const juce::String& name, float def) {
    return std::make_unique<juce::AudioParameterFloat>(juce::ParameterID { id, 1 }, name, logRange(20.0f, 20000.0f), def,
                                                       Attr().withLabel("Hz").withStringFromValueFunction(hzText).withValueFromStringFunction(hzValue));
}

const juce::String kBandNames[StarburztProcessor::kBands] = { "Lo Cut", "Band 1", "Band 2", "Band 3", "Hi Cut" };

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout StarburztProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto main = std::make_unique<juce::AudioProcessorParameterGroup>("main", "Transients", "|");
    main->addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { SbIDs::mode, 1 }, "Mode", juce::StringArray { "Cut", "Boost" }, 0));
    // loads neutral: depth 0 touches nothing until you turn it up (or pick a preset)
    main->addChild(floatParam(SbIDs::depth, "Depth", { 0.0f, 20.0f, 0.1f }, 0.0f, "dB", 1));
    main->addChild(floatParam(SbIDs::sensitivity, "Sensitivity", { 0.0f, 10.0f, 0.01f }, 5.0f, "", 2));
    main->addChild(floatParam(SbIDs::sharpness, "Sharpness", { 0.0f, 10.0f, 0.01f }, 3.0f, "", 2));
    main->addChild(floatParam(SbIDs::decay, "Decay", { 0.0f, 10.0f, 0.01f }, 2.0f, "", 2));
    main->addChild(floatParam(SbIDs::tilt, "Decay LF/HF", { 0.0f, 10.0f, 0.01f }, 5.0f, "", 2));
    layout.add(std::move(main));

    auto st = std::make_unique<juce::AudioProcessorParameterGroup>("stereo", "Stereo", "|");
    st->addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { SbIDs::stereo, 1 }, "Stereo Mode", juce::StringArray { "L/R", "M/S" }, 0));
    st->addChild(floatParam(SbIDs::link, "Stereo Link", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    st->addChild(floatParam(SbIDs::balA, "Balance Mid/Left", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    st->addChild(floatParam(SbIDs::balB, "Balance Side/Right", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    layout.add(std::move(st));

    layout.add(floatParam(SbIDs::mix, "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    layout.add(floatParam(SbIDs::trim, "Trim", { -12.0f, 12.0f, 0.1f }, 0.0f, "dB", 1));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { SbIDs::delta, 1 }, "Delta", false));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { SbIDs::listen, 1 }, "Band Listen", juce::StringArray { "Off", "Lo Cut", "Band 1", "Band 2", "Band 3", "Hi Cut" }, 0,
        juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { SbIDs::window, 1 }, "Window", juce::StringArray { "Short", "Medium", "Long" }, 1,
        juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { SbIDs::hires, 1 }, "Resolution", false,
                                                          juce::AudioParameterBoolAttributes().withAutomatable(false)));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { SbIDs::bypass, 1 }, "Bypass", false));

    const Curve def;
    for (int b = 0; b < kBands; ++b) {
        const auto& d = def.band[b];
        const juce::String n = kBandNames[b] + " ";
        auto g = std::make_unique<juce::AudioProcessorParameterGroup>("curve" + juce::String(b + 1), kBandNames[b], "|");
        g->addChild(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { SbIDs::band(b, "on"), 1 }, n + "On", d.on));
        g->addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { SbIDs::band(b, "type"), 1 }, n + "Type",
                                                                 juce::StringArray { "Bell", "Low Shelf", "High Shelf", "Tilt" }, (int) d.type));
        g->addChild(freqParam(SbIDs::band(b, "freq"), n + "Freq", d.freqHz));
        g->addChild(floatParam(SbIDs::band(b, "gain"), n + "Gain", { -12.0f, 12.0f, 0.01f }, d.gainDb, "dB", 1));
        g->addChild(floatParam(SbIDs::band(b, "q"), n + "Width", logRange(0.2f, 6.0f), d.q, "", 2));
        g->addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { SbIDs::band(b, "slope"), 1 }, n + "Slope",
                                                                 juce::StringArray { "6 dB/oct", "12 dB/oct", "24 dB/oct", "48 dB/oct" }, (int) d.slope));
        layout.add(std::move(g));
    }
    return layout;
}

StarburztProcessor::StarburztProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "Starburzt", createLayout()) {
    for (int i = 0; i < pCount; ++i) p[i] = apvts.getRawParameterValue(kIds[i]);
    for (int b = 0; b < kBands; ++b) {
        auto get = [&](const char* n) { return apvts.getRawParameterValue(SbIDs::band(b, n)); };
        bandRefs[b] = { get("on"), get("type"), get("freq"), get("gain"), get("q"), get("slope") };
    }
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(SbIDs::bypass));
    // presets leave monitoring and the window (latency) alone
    presets = std::make_unique<cua::PresetManager>(apvts, starburzt_presets::factory(), "STARBURZT", "starburztpreset",
                                                   juce::StringArray { SbIDs::bypass, SbIDs::window, SbIDs::hires, SbIDs::delta, SbIDs::listen });
}

bool StarburztProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

Curve StarburztProcessor::readCurve() const {
    Curve c;
    for (int b = 0; b < kBands; ++b) {
        const auto& r = bandRefs[b];
        auto& d = c.band[b];
        d.on = r.on->load() > 0.5f;
        d.type = (CurveType) juce::jlimit(0, 3, juce::roundToInt(r.type->load()));
        d.freqHz = r.freq->load();
        d.gainDb = r.gain->load();
        d.q = r.q->load();
        d.slope = (CutSlope) juce::jlimit(0, 3, juce::roundToInt(r.slope->load()));
    }
    return c;
}

Params StarburztProcessor::readParams() const {
    Params s;
    s.mode = juce::roundToInt(p[pMode]->load()) == 1 ? Mode::Boost : Mode::Cut;
    s.depth = p[pDepth]->load();
    s.sensitivity = p[pSens]->load();
    s.sharpness = p[pSharp]->load();
    s.decay = p[pDecay]->load();
    s.decayTilt = p[pTilt]->load();
    s.stereo = juce::roundToInt(p[pStereo]->load()) == 1 ? StereoMode::MS : StereoMode::LR;
    s.link = p[pLink]->load() / 100.0f;
    s.balanceA = p[pBalA]->load() / 100.0f;
    s.balanceB = p[pBalB]->load() / 100.0f;
    s.curve = readCurve();
    s.mix = p[pMix]->load() / 100.0f;
    s.trimDb = p[pTrim]->load();
    s.delta = p[pDelta]->load() > 0.5f;
    s.listenBand = juce::roundToInt(p[pListen]->load()) - 1;
    return s;
}

void StarburztProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    numMainChannels = juce::jlimit(1, 2, getMainBusNumInputChannels());
    sampleRateForUi = sampleRate;
    engine.prepare(sampleRate, numMainChannels, (Window) juce::jlimit(0, 2, juce::roundToInt(p[pWindow]->load())), p[pHiRes]->load() > 0.5f);
    engine.setParams(readParams());
    engine.reset();

    const int maxN = windowSizeFor(Window::Long, sampleRate);
    scratchSize = juce::jmax(64, samplesPerBlock);
    bypassRing.assign((size_t) numMainChannels, std::vector<float>((size_t) maxN, 0.0f));
    bypassScratch.assign((size_t) numMainChannels, std::vector<float>((size_t) scratchSize, 0.0f));
    bypassPos = 0;
    bypassMix = p[pBypass]->load() > 0.5f ? 1.0 : 0.0;
    bypassStep = 1.0 / juce::jmax(1.0, 0.02 * sampleRate);
    setLatencySamples(engine.latencySamples());
}

void StarburztProcessor::reset() {
    engine.reset();
    for (auto& r : bypassRing) std::fill(r.begin(), r.end(), 0.0f);
    bypassPos = 0;
}

void StarburztProcessor::applyWindow() {
    const auto w = (Window) juce::jlimit(0, 2, juce::roundToInt(p[pWindow]->load()));
    const bool hr = p[pHiRes]->load() > 0.5f;
    if (w == engine.window() && hr == engine.hiRes()) return;
    engine.setWindow(w, hr); // no allocation: sized for the longest window
    for (auto& r : bypassRing) std::fill(r.begin(), r.end(), 0.0f);
    bypassPos = 0;
    setLatencySamples(engine.latencySamples());
}

void StarburztProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    if (licence.locked()) return processBlockBypassed(buffer, midi); // not activated: behave as bypassed
    process(buffer, false);
}
void StarburztProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    process(buffer, true);
}

void StarburztProcessor::process(juce::AudioBuffer<float>& buffer, bool forceBypass) {
    juce::ScopedNoDenormals noDenormals;
    applyWindow();
    engine.setParams(readParams());
    const bool bypassed = forceBypass || p[pBypass]->load() > 0.5f;

    auto main = getBusBuffer(buffer, true, 0);
    const int numCh = juce::jmin(main.getNumChannels(), numMainChannels);
    const int n = main.getNumSamples();
    if (numCh <= 0 || n <= 0) return;
    const int L = engine.latencySamples();
    for (int start = 0; start < n; start += scratchSize) {
        const int len = juce::jmin(scratchSize, n - start);
        float* io[2] = { main.getWritePointer(0, start), numCh > 1 ? main.getWritePointer(1, start) : nullptr };

        // 1. the raw input, delayed by the latency, for bypass
        for (int c = 0; c < numCh; ++c) {
            auto& ring = bypassRing[(size_t) c];
            auto& out = bypassScratch[(size_t) c];
            int pos = bypassPos;
            for (int i = 0; i < len; ++i) {
                out[(size_t) i] = ring[(size_t) pos];
                ring[(size_t) pos] = io[c][i];
                if (++pos >= L) pos = 0;
            }
        }
        bypassPos = (bypassPos + len) % L;

        // 2. transient processing (latency L)
        engine.process(io, numCh, len);

        // 3. click-free bypass crossfade
        const double target = bypassed ? 1.0 : 0.0;
        if (bypassMix == 0.0 && target == 0.0) continue;
        for (int i = 0; i < len; ++i) {
            if (bypassMix < target) bypassMix = juce::jmin(target, bypassMix + bypassStep);
            else if (bypassMix > target) bypassMix = juce::jmax(target, bypassMix - bypassStep);
            for (int c = 0; c < numCh; ++c)
                io[c][i] = (float) (io[c][i] + bypassMix * (bypassScratch[(size_t) c][(size_t) i] - io[c][i]));
        }
    }
}

juce::AudioProcessorEditor* StarburztProcessor::createEditor() { return new StarburztEditor(*this); }

void StarburztProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState(); // hosts may call this off the message thread: never write the live state
    presets->storeInto(state);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void StarburztProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);
            presets->restoreFromState(tree);
            undo.clearUndoHistory();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new StarburztProcessor(); }
