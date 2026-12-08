#include "PluginProcessor.h"
#include "ChainedUpState.h"
#include "PluginEditor.h"
#include "UmbraPresets.h"

using namespace umbra;

namespace {

enum GlobalParam { pResOn, pDepth, pSharp, pSel, pAtt, pRel, pMode, pFLo, pFHi, pMix, pDelta, pOut, pStereo, pLink, pSc, pQuality, pBypass, pCount };
const char* const kGlobalIds[pCount] = { ParamIDs::resOn, ParamIDs::depth, ParamIDs::sharpness, ParamIDs::selectivity,
                                         ParamIDs::attack, ParamIDs::release, ParamIDs::mode, ParamIDs::focusLo,
                                         ParamIDs::focusHi, ParamIDs::mix, ParamIDs::delta, ParamIDs::output,
                                         ParamIDs::stereo, ParamIDs::link, ParamIDs::sidechain, ParamIDs::quality,
                                         ParamIDs::bypass };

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

std::unique_ptr<juce::AudioParameterFloat> floatParam(const juce::String& id, const juce::String& name,
                                                      juce::NormalisableRange<float> range, float def,
                                                      const juce::String& unit, int decimals) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, range, def,
        Attr().withLabel(unit).withStringFromValueFunction([unit, decimals](float v, int) {
            if (std::abs(v) < 0.5f * std::pow(10.0f, (float) -decimals)) v = 0.0f; // no "-0.0"
            return juce::String(v, decimals) + (unit == "%" ? unit : unit.isNotEmpty() ? " " + unit : juce::String()); // "100%", "0.0 dB" as in the V5 mock-up
        }));
}

std::unique_ptr<juce::AudioParameterFloat> freqParam(const juce::String& id, const juce::String& name, float def) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, logRange(20.0f, 20000.0f), def,
        Attr().withLabel("Hz").withStringFromValueFunction(hzText).withValueFromStringFunction(hzValue));
}

constexpr float kDefaultBandFreqs[DynamicEq::kNumBands] = { 40, 120, 350, 900, 2200, 4500, 9000, 16000 };

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout UmbraAudioProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto res = std::make_unique<juce::AudioProcessorParameterGroup>("res", "Resonance", "|");
    res->addChild(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { ParamIDs::resOn, 1 }, "Resonance On", false)); // load neutral: nothing processes until you turn it on
    res->addChild(floatParam(ParamIDs::depth, "Depth", { 0.0f, 20.0f, 0.1f }, 8.0f, "dB", 1));
    res->addChild(floatParam(ParamIDs::sharpness, "Sharpness", { 0.0f, 10.0f, 0.01f }, 5.0f, "", 2));
    res->addChild(floatParam(ParamIDs::selectivity, "Selectivity", { 0.0f, 10.0f, 0.01f }, 6.0f, "", 2));
    res->addChild(floatParam(ParamIDs::attack, "Attack", logRange(1.0f, 50.0f), 5.0f, "ms", 1));
    res->addChild(floatParam(ParamIDs::release, "Release", logRange(10.0f, 500.0f), 100.0f, "ms", 0));
    res->addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ParamIDs::mode, 1 }, "Mode",
                                                               juce::StringArray { "Soft", "Hard" }, 0));
    res->addChild(freqParam(ParamIDs::focusLo, "Focus Low", 200.0f));
    res->addChild(freqParam(ParamIDs::focusHi, "Focus High", 18000.0f));
    res->addChild(floatParam(ParamIDs::mix, "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    res->addChild(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { ParamIDs::delta, 1 }, "Delta", false));
    res->addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ParamIDs::stereo, 1 }, "Stereo",
                                                               juce::StringArray { "L/R", "M/S", "Mid", "Side" }, 0));
    res->addChild(floatParam(ParamIDs::link, "Link", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    res->addChild(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { ParamIDs::sidechain, 1 }, "Sidechain", false));
    layout.add(std::move(res));

    layout.add(floatParam(ParamIDs::output, "Output", { -12.0f, 12.0f, 0.1f }, 0.0f, "dB", 1));
    layout.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { ParamIDs::quality, 1 }, "Quality", juce::StringArray { "Low-latency", "Standard", "High" }, 1,
        juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    layout.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { ParamIDs::bypass, 1 }, "Bypass", false));

    const juce::StringArray types { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" };
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        const juce::String n = "Band " + juce::String(b + 1) + " ";
        auto g = std::make_unique<juce::AudioProcessorParameterGroup>("band" + juce::String(b + 1), "Band " + juce::String(b + 1), "|");
        const int defType = b == 0 ? (int) BandType::LowCut : b == DynamicEq::kNumBands - 1 ? (int) BandType::HighCut : (int) BandType::Bell;
        g->addChild(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { ParamIDs::band(b, "on"), 1 }, n + "On", false));
        g->addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ParamIDs::band(b, "type"), 1 }, n + "Type", types, defType));
        g->addChild(freqParam(ParamIDs::band(b, "freq"), n + "Freq", kDefaultBandFreqs[b]));
        g->addChild(floatParam(ParamIDs::band(b, "gain"), n + "Gain", { -24.0f, 24.0f, 0.01f }, 0.0f, "dB", 1));
        g->addChild(floatParam(ParamIDs::band(b, "q"), n + "Q", logRange(0.1f, 18.0f), 0.707f, "", 2));
        g->addChild(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { ParamIDs::band(b, "slope"), 1 }, n + "Slope",
                                                                 juce::StringArray { "12 dB/oct", "24 dB/oct", "48 dB/oct" }, 1));
        g->addChild(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { ParamIDs::band(b, "dyn"), 1 }, n + "Dynamic", false));
        g->addChild(floatParam(ParamIDs::band(b, "thr"), n + "Threshold", { -60.0f, 0.0f, 0.1f }, -30.0f, "dB", 1));
        g->addChild(floatParam(ParamIDs::band(b, "range"), n + "Range", { -24.0f, 24.0f, 0.1f }, -6.0f, "dB", 1));
        g->addChild(floatParam(ParamIDs::band(b, "att"), n + "Attack", logRange(0.1f, 200.0f), 10.0f, "ms", 1));
        g->addChild(floatParam(ParamIDs::band(b, "rel"), n + "Release", logRange(5.0f, 2000.0f), 120.0f, "ms", 0));
        g->addChild(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { ParamIDs::band(b, "autorel"), 1 }, n + "Auto Release", false));
        layout.add(std::move(g));
    }
    return layout;
}

UmbraAudioProcessor::UmbraAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "Umbra", createLayout()) {
    for (int i = 0; i < pCount; ++i) p[i] = apvts.getRawParameterValue(kGlobalIds[i]);
    for (int b = 0; b < DynamicEq::kNumBands; ++b) {
        auto get = [&](const char* n) { return apvts.getRawParameterValue(ParamIDs::band(b, n)); };
        bandRefs[b] = { get("on"), get("type"), get("freq"), get("gain"), get("q"), get("slope"),
                        get("dyn"), get("thr"), get("range"), get("att"), get("rel"), get("autorel") };
    }
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(ParamIDs::bypass));
    // presets leave monitoring, routing and quality (latency) alone
    presets = std::make_unique<cua::PresetManager>(apvts, umbra_presets::factory(), "UMBRA", "umbrapreset",
                                                   juce::StringArray { ParamIDs::bypass, ParamIDs::quality, ParamIDs::sidechain, ParamIDs::delta });
}

bool UmbraAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (layouts.inputBuses.size() > 1) {
        const auto sc = layouts.getChannelSet(true, 1);
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

void UmbraAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    numMainChannels = juce::jlimit(1, 2, getMainBusNumInputChannels());
    sampleRateForUi = sampleRate;
    suppressor.prepare(sampleRate, numMainChannels, (Quality) juce::roundToInt(p[pQuality]->load()));
    suppressor.setParams(readSuppressor());
    suppressor.reset();
    eq.prepare(sampleRate, numMainChannels);
    for (int b = 0; b < DynamicEq::kNumBands; ++b) eq.setBand(b, readBand(b));

    const int maxN = fftSizeFor(Quality::High, sampleRate);
    scratchSize = juce::jmax(64, samplesPerBlock);
    bypassRing.assign((size_t) numMainChannels, std::vector<float>((size_t) maxN, 0.0f));
    bypassScratch.assign((size_t) numMainChannels, std::vector<float>((size_t) scratchSize, 0.0f));
    bypassPos = 0;
    bypassMix = p[pBypass]->load() > 0.5f ? 1.0 : 0.0;
    bypassStep = 1.0 / juce::jmax(1.0, 0.02 * sampleRate);
    const juce::ScopedLock lock(latencyReportLock);
    pendingLatency.store(-1);
    setLatencySamples(suppressor.latencySamples());
    startTimerHz(60);
}

void UmbraAudioProcessor::timerCallback() {
    if (pendingLatency.load() < 0) return;
    const juce::ScopedLock lock(latencyReportLock);
    const int latency = pendingLatency.exchange(-1);
    if (latency >= 0) setLatencySamples(latency);
}

void UmbraAudioProcessor::reset() {
    suppressor.reset();
    eq.reset();
    for (auto& r : bypassRing) std::fill(r.begin(), r.end(), 0.0f);
    bypassPos = 0;
}

SuppressorParams UmbraAudioProcessor::readSuppressor() const {
    SuppressorParams s;
    s.enabled = p[pResOn]->load() > 0.5f;
    s.depth = p[pDepth]->load();
    s.sharpness = p[pSharp]->load();
    s.selectivity = p[pSel]->load();
    s.attackMs = p[pAtt]->load();
    s.releaseMs = p[pRel]->load();
    s.mode = juce::roundToInt(p[pMode]->load()) == 1 ? Mode::Hard : Mode::Soft;
    s.focusLoHz = p[pFLo]->load();
    s.focusHiHz = p[pFHi]->load();
    s.mix = p[pMix]->load() / 100.0f;
    s.delta = p[pDelta]->load() > 0.5f;
    s.outputDb = p[pOut]->load();
    s.stereo = (StereoMode) juce::jlimit(0, 3, juce::roundToInt(p[pStereo]->load()));
    s.link = p[pLink]->load() / 100.0f;
    s.sidechain = p[pSc]->load() > 0.5f;
    return s;
}

BandParams UmbraAudioProcessor::readBand(int i) const {
    const auto& r = bandRefs[i];
    BandParams b;
    b.on = r.on->load() > 0.5f;
    b.type = (BandType) juce::jlimit(0, 5, juce::roundToInt(r.type->load()));
    b.freqHz = r.freq->load();
    b.gainDb = r.gain->load();
    b.q = r.q->load();
    b.slope = (CutSlope) juce::jlimit(0, 2, juce::roundToInt(r.slope->load()));
    b.dynamic = r.dyn->load() > 0.5f;
    b.thresholdDb = r.thr->load();
    b.rangeDb = r.range->load();
    b.attackMs = r.att->load();
    b.releaseMs = r.rel->load();
    b.autoRelease = r.autorel->load() > 0.5f;
    return b;
}

void UmbraAudioProcessor::applyQuality() {
    const auto q = (Quality) juce::jlimit(0, 2, juce::roundToInt(p[pQuality]->load()));
    if (q == suppressor.quality()) return;
    suppressor.setQuality(q);           // no allocation: buffers are sized for High
    std::for_each(bypassRing.begin(), bypassRing.end(), [](auto& r) { std::fill(r.begin(), r.end(), 0.0f); });
    bypassPos = 0;
    pendingLatency.store(suppressor.latencySamples());
}

void UmbraAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    if (licence.locked()) return processBlockBypassed(buffer, midi); // not activated: behave as bypassed
    process(buffer, false);
}
void UmbraAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process(buffer, true); }

void UmbraAudioProcessor::process(juce::AudioBuffer<float>& buffer, bool forceBypass) {
    juce::ScopedNoDenormals noDenormals;
    applyQuality();

    auto main = getBusBuffer(buffer, true, 0);
    const int numCh = juce::jmin(main.getNumChannels(), numMainChannels);
    const float* sc[2] = { nullptr, nullptr };
    int numSc = 0;
    if (getBusCount(true) > 1 && getBus(true, 1)->isEnabled()) {
        auto scBuf = getBusBuffer(buffer, true, 1);
        numSc = juce::jmin(2, scBuf.getNumChannels());
        for (int c = 0; c < numSc; ++c) sc[c] = scBuf.getReadPointer(c);
    }
    suppressor.setParams(readSuppressor());
    for (int b = 0; b < DynamicEq::kNumBands; ++b) eq.setBand(b, readBand(b));
    const bool bypassed = forceBypass || p[pBypass]->load() > 0.5f;

    const int n = main.getNumSamples();
    for (int start = 0; start < n; start += scratchSize) {
        const int len = juce::jmin(scratchSize, n - start);
        float* io[2] = { main.getWritePointer(0, start), numCh > 1 ? main.getWritePointer(1, start) : nullptr };
        const float* scp[2] = { sc[0] ? sc[0] + start : nullptr, sc[1] ? sc[1] + start : nullptr };
        processChunk(io, numCh, numSc > 0 ? scp : nullptr, numSc, len, bypassed);
    }
    outLevel.push(main);
}

void UmbraAudioProcessor::processChunk(float* const* io, int numCh, const float* const* sc, int numSc, int n, bool bypassed) {
    // 1. remember the raw input, delayed by the latency, for bypass
    const int L = suppressor.latencySamples();
    for (int c = 0; c < numCh; ++c) {
        auto& ring = bypassRing[(size_t) c];
        auto& out = bypassScratch[(size_t) c];
        int pos = bypassPos;
        for (int i = 0; i < n; ++i) {
            out[(size_t) i] = ring[(size_t) pos];
            ring[(size_t) pos] = io[c][i];
            if (++pos >= L) pos = 0;
        }
    }
    bypassPos = (bypassPos + n) % L;

    // 2. EQ (zero latency) then resonance suppression (latency L)
    eq.process(io, numCh, n);
    suppressor.process(io, numCh, sc, numSc, n);

    // 3. click-free bypass crossfade
    const double target = bypassed ? 1.0 : 0.0;
    if (bypassMix == 0.0 && target == 0.0) return;
    for (int i = 0; i < n; ++i) {
        if (bypassMix < target) bypassMix = juce::jmin(target, bypassMix + bypassStep);
        else if (bypassMix > target) bypassMix = juce::jmax(target, bypassMix - bypassStep);
        for (int c = 0; c < numCh; ++c)
            io[c][i] = (float) (io[c][i] + bypassMix * (bypassScratch[(size_t) c][(size_t) i] - io[c][i]));
    }
}

juce::AudioProcessorEditor* UmbraAudioProcessor::createEditor() { return new UmbraAudioProcessorEditor(*this); }

void UmbraAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState(); // hosts may call this off the message thread: never write the live state
    presets->storeInto(state);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void UmbraAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);
            presets->restoreFromState(tree);
            undo.clearUndoHistory();
        }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new UmbraAudioProcessor(); }
