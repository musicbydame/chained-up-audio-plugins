#include "RecoilProcessor.h"
#include "ChainedUpState.h"
#include "RecoilEditor.h"

using namespace recoil;

namespace {

juce::NormalisableRange<float> logRange(float lo, float hi) {
    return { lo, hi,
             [](float s, float e, float t) { return s * std::pow(e / s, t); },
             [](float s, float e, float v) { return std::log(v / s) / std::log(e / s); },
             [](float s, float e, float v) { return juce::jlimit(s, e, v); } };
}

using Attr = juce::AudioParameterFloatAttributes;
const juce::String degreeSign = juce::String::charToString((juce::juce_wchar) 0xb0);

std::unique_ptr<juce::AudioParameterFloat> floatParam(const char* id, const juce::String& name, juce::NormalisableRange<float> range,
                                                      float def, const juce::String& unit, int decimals) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, range, def,
        Attr().withLabel(unit).withStringFromValueFunction([unit, decimals](float v, int) {
            if (std::abs(v) < 0.5f * std::pow(10.0f, (float) -decimals)) v = 0.0f;
            return juce::String(v, decimals) + (unit == "%" ? unit : unit.isNotEmpty() ? " " + unit : juce::String()); // "100%", "0.0 dB" as in the V5 mock-up
        }));
}

std::unique_ptr<juce::AudioParameterFloat> hzParam(const char* id, const juce::String& name, float def, float hi = 640.0f) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, logRange(20.0f, hi), def,
        Attr().withLabel("Hz")
            .withStringFromValueFunction([](float v, int) {
                return v >= 1000.0f ? juce::String(v / 1000.0f, v >= 10000.0f ? 1 : 2) + " kHz" : juce::String(juce::roundToInt(v)) + " Hz"; })
            .withValueFromStringFunction([](const juce::String& t) {
                const auto low = t.trim().toLowerCase();
                return low.getFloatValue() * (low.contains("k") ? 1000.0f : 1.0f); }));
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout RecoilAudioProcessor::createLayout() {
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(floatParam(TzIds::depth, "Depth", { 0.0f, 24.0f, 0.1f }, 12.0f, "dB", 1));
    l.add(floatParam(TzIds::threshold, "Threshold", { -60.0f, 0.0f, 0.1f }, -18.0f, "dB", 1));
    l.add(floatParam(TzIds::range, "Range", { 1.0f, 48.0f, 0.1f }, 18.0f, "dB", 1));
    l.add(floatParam(TzIds::precision, "Precision", { 0.0f, 100.0f, 0.1f }, 50.0f, "%", 0));
    l.add(floatParam(TzIds::attack, "Attack", logRange(0.1f, 30.0f), 1.0f, "ms", 1));
    l.add(floatParam(TzIds::hold, "Hold", { 0.0f, 200.0f, 0.1f }, 15.0f, "ms", 0));
    l.add(floatParam(TzIds::release, "Release", logRange(10.0f, 1000.0f), 90.0f, "ms", 0));
    l.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { TzIds::lookahead, 1 }, "Lookahead", juce::StringArray { "Off", "2 ms", "5 ms", "10 ms", "20 ms" }, 3,
        juce::AudioParameterChoiceAttributes().withAutomatable(false)));
    l.add(floatParam(TzIds::mix, "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { TzIds::delta, 1 }, "Delta", false));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { TzIds::listen, 1 }, "Listen to Sidechain", false));
    l.add(floatParam(TzIds::output, "Output", { -12.0f, 12.0f, 0.1f }, 0.0f, "dB", 1));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { TzIds::bypass, 1 }, "Bypass", false));
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { TzIds::trigger, 1 }, "Trigger",
                                                       juce::StringArray { "Audio", "Sync" }, 0));
    l.add(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID { TzIds::curve, 1 }, "Curve",
        juce::StringArray { "Follow kick", "Pump", "Smooth", "Tight", "Linear", "Short", "Long", "Swell", "Gate", "Custom" },
        3)); // default Tight: a fixed punchy duck suits tech house better than following the kick
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { TzIds::length, 1 }, "Length",
                                                       juce::StringArray { "1/16", "1/8", "1/4", "1/2", "1/1" }, 2));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { TzIds::split, 1 }, "Duck Below", true));
    l.add(hzParam(TzIds::splitFreq, "Duck Below Frequency", 320.0f, 640.0f));
    // version hint 2: Audio Unit hosts keep the older parameters' order
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { TzIds::phaseFlip, 2 }, "Phase Flip", false));
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { TzIds::phase, 2 }, "Phase", juce::NormalisableRange<float> { 0.0f, 180.0f, 1.0f }, 0.0f,
        Attr().withLabel(degreeSign).withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v)) + degreeSign; })));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { TzIds::phaseAuto, 2 }, "Phase Auto", false));
    return l;
}

RecoilAudioProcessor::RecoilAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "Recoil", createLayout()) {
    auto get = [this](const char* id) { return apvts.getRawParameterValue(id); };
    depth = get(TzIds::depth); threshold = get(TzIds::threshold); range = get(TzIds::range);
    precision = get(TzIds::precision);
    attack = get(TzIds::attack); hold = get(TzIds::hold); release = get(TzIds::release);
    lookahead = get(TzIds::lookahead); mix = get(TzIds::mix); delta = get(TzIds::delta);
    listen = get(TzIds::listen); output = get(TzIds::output); bypass = get(TzIds::bypass);
    trigger = get(TzIds::trigger); curve = get(TzIds::curve); length = get(TzIds::length);
    split = get(TzIds::split); splitFreq = get(TzIds::splitFreq);
    phaseFlip = get(TzIds::phaseFlip); phase = get(TzIds::phase); phaseAuto = get(TzIds::phaseAuto);
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(TzIds::bypass));
    for (int c = 0; c < (int) Curve::Count; ++c) CurveShape::preset((Curve) c).toTable(presetTables[c]);
    storeCustom(CurveShape::preset(Curve::Pump));
}

Curve RecoilAudioProcessor::selectedCurve() const {
    return (Curve) juce::jlimit(0, (int) Curve::Count - 1, juce::roundToInt(curve->load()));
}

CurveShape RecoilAudioProcessor::shapeForDisplay() const {
    const auto c = selectedCurve();
    return c == Curve::Custom ? customShape : CurveShape::preset(c == Curve::Follow ? Curve::Pump : c);
}

void RecoilAudioProcessor::storeCustom(const CurveShape& shape) {
    customShape = shape;
    float t[CurveShape::kTableSize];
    shape.toTable(t);
    for (int i = 0; i < CurveShape::kTableSize; ++i) customTable[(size_t) i].store(t[i], std::memory_order_relaxed);
    customDirty.store(true, std::memory_order_release);
}

void RecoilAudioProcessor::editCurve(const CurveShape& shape) {
    storeCustom(shape);
    apvts.state.setProperty("curvePoints", juce::String(shape.toString()), nullptr);
    if (selectedCurve() != Curve::Custom) {
        auto* prm = apvts.getParameter(TzIds::curve);
        prm->setValueNotifyingHost(prm->convertTo0to1((float) Curve::Custom));
    }
}

// One undo step of the drawn curve.
struct RecoilAudioProcessor::CurveEdit : juce::UndoableAction {
    CurveEdit(RecoilAudioProcessor& p, juce::String b, juce::String a) : proc(p), before(std::move(b)), after(std::move(a)) {}
    bool perform() override { proc.applyDrawnCurve(after); return true; }
    bool undo() override { proc.applyDrawnCurve(before); return true; }
    RecoilAudioProcessor& proc;
    const juce::String before, after;
};

void RecoilAudioProcessor::applyDrawnCurve(const juce::String& text) {
    CurveShape s;
    if (CurveShape::fromString(text.toStdString(), s)) {
        apvts.state.setProperty("curvePoints", text, nullptr);
    } else { // empty (or damaged): the default shape
        s = CurveShape::preset(Curve::Pump);
        apvts.state.removeProperty("curvePoints", nullptr);
    }
    storeCustom(s);
}

void RecoilAudioProcessor::recordCurveEdit(const juce::String& before) {
    if (before == drawnCurve()) return;
    undo.perform(new CurveEdit(*this, before, drawnCurve()));
}

bool RecoilAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    if (in != out) return false;
    if (in != juce::AudioChannelSet::mono() && in != juce::AudioChannelSet::stereo()) return false;
    if (layouts.inputBuses.size() > 1) {
        const auto sc = layouts.getChannelSet(true, 1);
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo()) return false;
    }
    return true;
}

DuckerParams RecoilAudioProcessor::readParams(bool bypassed) const {
    DuckerParams p;
    p.depthDb = depth->load();
    p.thresholdDb = threshold->load();
    p.rangeDb = range->load();
    p.precision = precision->load() / 100.0f;
    p.attackMs = attack->load();
    p.holdMs = hold->load();
    p.releaseMs = release->load();
    p.lookaheadMs = kLookaheads[juce::jlimit(0, 4, juce::roundToInt(lookahead->load()))];
    // Bypass keeps the latency: mix 0 is the delayed dry signal, bit for bit.
    p.mix = bypassed ? 0.0f : mix->load() / 100.0f;
    p.delta = !bypassed && delta->load() > 0.5f;
    p.listenSc = !bypassed && listen->load() > 0.5f;
    p.outputDb = bypassed ? 0.0f : output->load();
    p.trigger = trigger->load() > 0.5f ? Trigger::Sync : Trigger::Audio;
    p.curve = (Curve) juce::jlimit(0, (int) Curve::Count - 1, juce::roundToInt(curve->load()));
    p.lengthBeats = kLengths[juce::jlimit(0, 4, juce::roundToInt(length->load()))];
    p.split = split->load() > 0.5f;
    p.splitHz = splitFreq->load();
    p.phaseDeg = bypassed ? 0.0f : phase->load() + (phaseFlip->load() > 0.5f ? 180.0f : 0.0f);
    p.phaseAuto = phaseAuto->load() > 0.5f;
    p.phaseWaits = bypassed || isNonRealtime();
    return p;
}

void RecoilAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    scClean.prepare(samplesPerBlock);
    tapInput.resize((size_t) juce::jmax(1, samplesPerBlock));
    sampleRateForUi = sampleRate;
    ducker.setParams(readParams(bypass->load() > 0.5f));
    ducker.prepare(sampleRate, juce::jlimit(1, 2, getMainBusNumInputChannels()));
    latencyReporter.prepare(ducker.latencySamples());
    lastTableCurve = -1;
    startTimerHz(20);
}

void RecoilAudioProcessor::timerCallback() {
    if (phaseAuto->load() < 0.5f) return ducker.phase().holdAuto(false);
    const int deg = ducker.phase().takeSuggestion();
    // An export keeps the angle you heard: it outruns this timer, so a move would land anywhere.
    if (deg < 0 || bypass->load() > 0.5f || licence.locked() || isNonRealtime()) return;
    auto set = [this](const char* id, float v) {
        auto* prm = apvts.getParameter(id);
        prm->setValueNotifyingHost(prm->convertTo0to1(v));
        // as v6::Binding does without undo: the tree already has it, so Auto's moves never become undo steps
        if (auto t = apvts.state.getChildWithProperty("id", id); t.isValid())
            t.setProperty("value", apvts.getRawParameterValue(id)->load(), nullptr);
    };
    set(TzIds::phaseFlip, deg >= 180 ? 1.0f : 0.0f);
    set(TzIds::phase, (float) (deg % 180));
}

void RecoilAudioProcessor::run(juce::AudioBuffer<float>& buffer, bool forceBypass) {
    juce::ScopedNoDenormals noDenormals;
    auto main = getBusBuffer(buffer, true, 0);
    cua::dropNonFinite(main);
    const int numCh = juce::jmin(2, main.getNumChannels());
    const int n = buffer.getNumSamples();

    const float* sc[2] = { nullptr, nullptr };
    int numSc = 0;
    if (getBusCount(true) > 1 && getBus(true, 1)->isEnabled()) {
        auto scBuf = getBusBuffer(buffer, true, 1);
        numSc = juce::jmin(2, scBuf.getNumChannels());
        for (int c = 0; c < numSc; ++c) sc[c] = scBuf.getReadPointer(c);
    }
    scConnected.store(numSc > 0, std::memory_order_relaxed);

    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            ducker.setTransport(pos->getPpqPosition().orFallback(0.0), pos->getBpm().orFallback(0.0), pos->getIsPlaying());

    // hand the engine the curve to play when it changes (Follow in Sync mode plays Pump)
    {
        auto c = selectedCurve();
        if (c == Curve::Follow && trigger->load() > 0.5f) c = Curve::Pump;
        const bool custom = c == Curve::Custom;
        if ((int) c != lastTableCurve || (custom && customDirty.exchange(false, std::memory_order_acquire))) {
            if (custom) {
                float t[CurveShape::kTableSize];
                for (int i = 0; i < CurveShape::kTableSize; ++i) t[i] = customTable[(size_t) i].load(std::memory_order_relaxed);
                ducker.setCurveTable(t);
            } else if (c != Curve::Follow) {
                ducker.setCurveTable(presetTables[(int) c]);
            }
            lastTableCurve = (int) c;
        }
    }

    ducker.setParams(readParams(forceBypass || bypass->load() > 0.5f));
    scClean.forEachChunk(sc, numSc, n, [&](int start, int len, const float* const* scp) {
        float* io[2] = { main.getWritePointer(0, start), numCh > 1 ? main.getWritePointer(1, start) : nullptr };

        // Save the mono bass input before ducking, then publish all three channels together.
        const float g = numCh > 1 ? 0.5f : 1.0f, gs = numSc > 1 ? 0.5f : 1.0f;
        for (int i = 0; i < len; ++i) {
            float m = 0.0f;
            for (int c = 0; c < numCh; ++c) m += io[c][i];
            tapInput[(size_t) i] = m * g;
        }
        ducker.process(io, numCh, scp, numSc, len);
        for (int i = 0; i < len; ++i) {
            float m = 0.0f, kick = 0.0f;
            for (int c = 0; c < numCh; ++c) m += io[c][i];
            for (int c = 0; c < numSc; ++c) kick += scp[c][i];
            tap.push({ tapInput[(size_t) i], m * g, kick * gs });
        }
    });

    latencyReporter.request(ducker.latencySamples());
}

void RecoilAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    if (licence.locked()) return processBlockBypassed(buffer, midi); // not activated: behave as bypassed
    run(buffer, false);
}
void RecoilAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    run(buffer, true);
}

void RecoilAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState(); // hosts may call this off the message thread: never write the live state
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void RecoilAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (cua::adoptSession(*xml, apvts)) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);
            CurveShape drawn;
            // a state with no drawn curve gets the default one back, not whatever this instance had
            if (CurveShape::fromString(apvts.state.getProperty("curvePoints").toString().toStdString(), drawn)) storeCustom(drawn);
            else storeCustom(CurveShape::preset(Curve::Pump));
            ducker.phase().holdAuto(phaseAuto->load() > 0.5f);
            undo.clearUndoHistory();
        }
}

juce::AudioProcessorEditor* RecoilAudioProcessor::createEditor() { return new RecoilEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new RecoilAudioProcessor(); }
