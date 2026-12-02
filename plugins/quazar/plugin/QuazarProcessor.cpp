#include "QuazarProcessor.h"
#include "ChainedUpState.h"
#include "QuazarEditor.h"

#include <algorithm>
#include <map>

using namespace quazar;

namespace {

juce::NormalisableRange<float> skewed(float lo, float hi, float centre) {
    juce::NormalisableRange<float> r(lo, hi);
    r.setSkewForCentre(centre);
    return r;
}

using Attr = juce::AudioParameterFloatAttributes;

std::unique_ptr<juce::AudioParameterFloat> num(const char* id, const juce::String& name, juce::NormalisableRange<float> range, float def,
                                               const juce::String& unit, int decimals, bool signedDb = false) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, range, def,
        Attr().withLabel(unit).withStringFromValueFunction([unit, decimals, signedDb](float v, int) {
            if (std::abs(v) < 0.5f * std::pow(10.0f, (float) -decimals)) v = 0.0f;
            return (signedDb && v > 0 ? "+" : "") + juce::String(v, decimals) + (unit.isNotEmpty() ? " " + unit : juce::String());
        }));
}

// a frequency where 0 means off
std::unique_ptr<juce::AudioParameterFloat> hzOrOff(const char* id, const juce::String& name, float hi) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float>(0.0f, hi, 1.0f), 0.0f,
        Attr().withLabel("Hz")
            .withStringFromValueFunction([](float v, int) { return v < 1.0f ? juce::String("off") : juce::String(juce::roundToInt(v)) + " Hz"; })
            .withValueFromStringFunction([](const juce::String& t) { return t.trim().equalsIgnoreCase("off") ? 0.0f : t.getFloatValue(); }));
}

std::unique_ptr<juce::AudioParameterBool> toggle(const char* id, const juce::String& name, bool def) {
    return std::make_unique<juce::AudioParameterBool>(juce::ParameterID { id, 1 }, name, def);
}

std::unique_ptr<juce::AudioParameterChoice> choice(const char* id, const juce::String& name, const juce::StringArray& items, int def) {
    return std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id, 1 }, name, items, def);
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout QuazarAudioProcessor::createLayout() {
    using namespace QzIds;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    // tracking
    l.add(choice(mode, "Pitch Source", { "Audio", "MIDI" }, 0));
    l.add(choice(range, "Range", { "Low 25-250 Hz", "Mid 35-500 Hz", "Wide 50-1k Hz" }, 1));
    l.add(num(sens, "Sensitivity", { 0.0f, 100.0f, 0.1f }, 50.0f, "%", 0));
    l.add(num(glide, "Glide", skewed(0.0f, 300.0f, 40.0f), 10.0f, "ms", 0));
    l.add(choice(look, "Lookahead", { "Off", "5 ms", "10 ms", "20 ms" }, 2));
    // SUB
    l.add(toggle(subOn, "Sub", true));
    l.add(num(subLvl, "Sub Level", { -24.0f, 12.0f, 0.1f }, 0.0f, "dB", 1, true));
    l.add(choice(subOct, "Sub Octave", { "0", "-1", "-2" }, 1));
    l.add(num(subShape, "Sub Shape", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    // ROOT
    l.add(toggle(rootOn, "Root Boost", false));
    l.add(num(rootGain, "Root Gain", { 0.0f, 18.0f, 0.1f }, 6.0f, "dB", 1, true));
    l.add(num(rootWidth, "Root Width", { 0.0f, 100.0f, 0.1f }, 50.0f, "%", 0));
    // RESONANCE
    l.add(toggle(resOn, "Resonance", false));
    l.add(num(resLvl, "Resonance Level", { -24.0f, 12.0f, 0.1f }, -6.0f, "dB", 1, true));
    l.add(num(resTune, "Resonance Tune", { 0.0f, 36.0f, 1.0f }, 12.0f, "st", 0, true));
    l.add(num(resQ, "Resonance Amount", { 0.0f, 100.0f, 0.1f }, 60.0f, "%", 0));
    // HARMONICS
    l.add(toggle(harmOn, "Harmonics", false));
    l.add(num(harmLvl, "Harmonics Level", { -24.0f, 12.0f, 0.1f }, -6.0f, "dB", 1, true));
    l.add(num(harmTone, "Harmonics Tone", { 0.0f, 100.0f, 0.1f }, 40.0f, "%", 0));
    // processing
    l.add(choice(satType, "Saturation Type", { "Warm", "Tube", "Fuzz" }, 0));
    l.add(num(drive, "Drive", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    l.add(num(comp, "Compress", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    l.add(num(eqLow, "EQ Low", { -12.0f, 12.0f, 0.1f }, 0.0f, "dB", 1, true));
    l.add(num(eqMid, "EQ Mid", { -12.0f, 12.0f, 0.1f }, 0.0f, "dB", 1, true));
    l.add(num(eqHigh, "EQ High", { -12.0f, 12.0f, 0.1f }, 0.0f, "dB", 1, true));
    l.add(hzOrOff(lowCut, "Low Cut", 200.0f));
    l.add(hzOrOff(mono, "Mono Below", 300.0f));
    l.add(num(mix, "Mix", { 0.0f, 100.0f, 0.1f }, 100.0f, "%", 0));
    l.add(num(output, "Output", { -24.0f, 12.0f, 0.1f }, 0.0f, "dB", 1, true));
    l.add(toggle(autoGain, "Auto Gain", true));
    l.add(toggle(bypass, "Bypass", false));
    return l;
}

QuazarAudioProcessor::QuazarAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "Quazar", createLayout()) {
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(QzIds::bypass));
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm)) apvts.addParameterListener(r->getParameterID(), this);
    held.reserve(128);
}

QuazarAudioProcessor::~QuazarAudioProcessor() {
    stopTimer();
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm)) apvts.removeParameterListener(r->getParameterID(), this);
}

void QuazarAudioProcessor::parameterChanged(const juce::String& id, float) {
    if (!applyingPreset && id != QzIds::bypass) edited.store(true);
}

bool QuazarAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

Params QuazarAudioProcessor::readParams(bool bypassed) const {
    auto f = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    auto on = [&](const char* id) { return f(id) > 0.5f; };
    auto idx = [&](const char* id) { return juce::roundToInt(f(id)); };
    Params p;
    p.midiMode = idx(QzIds::mode) == 1;
    p.range = (Range) juce::jlimit(0, 2, idx(QzIds::range));
    p.sensitivity = f(QzIds::sens) / 100.0f;
    p.glideMs = f(QzIds::glide);
    p.lookaheadMs = kLookaheads[juce::jlimit(0, 3, idx(QzIds::look))];
    p.subOn = on(QzIds::subOn);
    p.subDb = f(QzIds::subLvl);
    p.subOctave = -juce::jlimit(0, 2, idx(QzIds::subOct));
    p.subShape = f(QzIds::subShape) / 100.0f;
    p.rootOn = on(QzIds::rootOn);
    p.rootDb = f(QzIds::rootGain);
    p.rootWidth = f(QzIds::rootWidth) / 100.0f;
    p.resOn = on(QzIds::resOn);
    p.resDb = f(QzIds::resLvl);
    p.resTune = f(QzIds::resTune);
    p.resQ = f(QzIds::resQ) / 100.0f;
    p.harmOn = on(QzIds::harmOn);
    p.harmDb = f(QzIds::harmLvl);
    p.harmTone = f(QzIds::harmTone) / 100.0f;
    p.satType = (SatType) juce::jlimit(0, 2, idx(QzIds::satType));
    p.drive = f(QzIds::drive) / 100.0f;
    p.comp = f(QzIds::comp) / 100.0f;
    p.eqLowDb = f(QzIds::eqLow);
    p.eqMidDb = f(QzIds::eqMid);
    p.eqHighDb = f(QzIds::eqHigh);
    p.lowCutHz = f(QzIds::lowCut) < 1.0f ? 0.0f : f(QzIds::lowCut);
    p.monoBelowHz = f(QzIds::mono) < 1.0f ? 0.0f : f(QzIds::mono);
    p.mix = f(QzIds::mix) / 100.0f;
    p.outputDb = f(QzIds::output);
    p.autoGain = on(QzIds::autoGain);
    if (bypassed) { // a pure delay, so the latency stays the same
        const float la = p.lookaheadMs;
        p = Params {};
        p.subOn = p.rootOn = p.resOn = p.harmOn = false;
        p.autoGain = false;
        p.lookaheadMs = la;
    }
    return p;
}

void QuazarAudioProcessor::prepareToPlay(double sampleRate, int) {
    rateForUi = sampleRate;
    engine.prepare(sampleRate, juce::jlimit(1, 2, getMainBusNumInputChannels()));
    engine.setParams(readParams(bypassParam->get()));
    engine.reset();
    reportedLatency = engine.latencySamples();
    setLatencySamples(reportedLatency);
    held.clear();
    engine.setMidiNote(0.0f, 0.0f);
    fifo.reset();
    // The fit capture (8 s, two channels) is only allocated once listen & fit is first used; if it
    // was, keep it sized for this rate so the audio thread never allocates.
    fitState.store(0);
    capWrite.store(0);
    if (!capMid.empty()) sizeCapture(sampleRate);
}

void QuazarAudioProcessor::run(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool bypassed) {
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin(2, getMainBusNumInputChannels());
    const int n = buffer.getNumSamples();
    for (int c = numCh; c < buffer.getNumChannels(); ++c) buffer.clear(c, 0, n);
    const auto p = readParams(bypassed);
    engine.setParams(p);

    // listen & fit: keep the blocks that have something in them
    if (fitState.load() == 1) { // the capture was sized by startFit / prepareToPlay before this was set
        const float* l = buffer.getReadPointer(0);
        const float* r = numCh > 1 ? buffer.getReadPointer(1) : l;
        double s = 0.0;
        for (int i = 0; i < n; ++i) s += 0.25 * (double) (l[i] + r[i]) * (l[i] + r[i]);
        if (std::sqrt(s / juce::jmax(1, n)) > 0.0018) { // about -55 dBFS
            const int len = capLen.load(), w = capWrite.load(), m = juce::jmin(n, len - w);
            for (int i = 0; i < m; ++i) {
                capMid[(size_t) (w + i)] = 0.5f * (l[i] + r[i]);
                capSide[(size_t) (w + i)] = 0.5f * (l[i] - r[i]);
            }
            capWrite.store(w + m);
            if (w + m >= len) fitState.store(2);
        }
    }

    auto processRange = [&](int start, int len) {
        for (int done = 0; done < len;) {
            const int m = juce::jmin(len - done, taps.getNumSamples());
            float* ch[2] = { buffer.getWritePointer(0, start + done), numCh > 1 ? buffer.getWritePointer(1, start + done) : nullptr };
            engine.process(ch, numCh, m, taps.getWritePointer(0), taps.getWritePointer(1));
            // feed the spectrum (drop if the editor isn't reading)
            const auto scope = fifo.write(m);
            if (scope.blockSize1 > 0) { fifoData.copyFrom(0, scope.startIndex1, taps, 0, 0, scope.blockSize1); fifoData.copyFrom(1, scope.startIndex1, taps, 1, 0, scope.blockSize1); }
            if (scope.blockSize2 > 0) { fifoData.copyFrom(0, scope.startIndex2, taps, 0, scope.blockSize1, scope.blockSize2); fifoData.copyFrom(1, scope.startIndex2, taps, 1, scope.blockSize1, scope.blockSize2); }
            done += m;
        }
    };
    auto applyHeld = [&] {
        if (held.empty()) { engine.setMidiNote(0.0f, 0.0f); return; }
        const int note = *std::min_element(held.begin(), held.end());
        engine.setMidiNote((float) juce::MidiMessage::getMidiNoteInHertz(note), (float) heldVel[note] / 127.0f);
    };

    // MIDI notes take effect at their own sample positions
    int pos = 0;
    bool sawNote = false;
    for (const auto meta : midi) {
        const auto msg = meta.getMessage();
        const int at = juce::jlimit(0, n, meta.samplePosition);
        if (msg.isNoteOn()) {
            if (at > pos) { processRange(pos, at - pos); pos = at; }
            const int nn = msg.getNoteNumber();
            if (std::find(held.begin(), held.end(), nn) == held.end()) held.push_back(nn);
            heldVel[nn] = msg.getVelocity();
            applyHeld();
            sawNote = true;
        } else if (msg.isNoteOff()) {
            if (at > pos) { processRange(pos, at - pos); pos = at; }
            held.erase(std::remove(held.begin(), held.end(), msg.getNoteNumber()), held.end());
            applyHeld();
        } else if (msg.isAllNotesOff() || msg.isAllSoundOff()) {
            held.clear();
            applyHeld();
        }
    }
    if (pos < n) processRange(pos, n - pos);
    if (sawNote) midiActive.store(true);

    {
        const auto st = engine.state();
        uiHz.store(st.hz, std::memory_order_relaxed);
        uiConfidence.store(st.confidence, std::memory_order_relaxed);
        uiLevel.store(st.level, std::memory_order_relaxed);
        uiVoiced.store(st.voiced, std::memory_order_relaxed);
        uiAutoGainDb.store(st.autoGainDb, std::memory_order_relaxed);
    }
    if (engine.latencySamples() != reportedLatency) {
        reportedLatency = engine.latencySamples();
        setLatencySamples(reportedLatency);
    }
}

void QuazarAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    if (licence.locked()) return processBlockBypassed(buffer, midi); // not activated: behave as bypassed
    run(buffer, midi, bypassParam->get());
}
void QuazarAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) { run(buffer, midi, true); }

// ------------------------------------------------------------------------------------ listen & fit

void QuazarAudioProcessor::sizeCapture(double sampleRate) {
    const size_t cap = (size_t) (kFitSeconds * juce::jmax(8000.0, sampleRate));
    if (capMid.size() != cap) { capMid.assign(cap, 0.0f); capSide.assign(cap, 0.0f); }
    capLen.store((int) cap);
}

void QuazarAudioProcessor::startFit() {
    if (fitState.load() != 0) return;
    const double sr = getSampleRate() > 0.0 ? getSampleRate() : rateForUi.load();
    sizeCapture(sr); // message thread; the audio thread only touches the capture while fitState == 1
    capWrite.store(0);
    fitState.store(1);
    startTimerHz(10);
}

float QuazarAudioProcessor::fitProgress() const {
    return capLen.load() <= 0 ? 0.0f : juce::jlimit(0.0f, 1.0f, (float) capWrite.load() / (float) capLen.load());
}

void QuazarAudioProcessor::stopFit() {
    if (fitState.load() == 0) return;
    finishFit();
}

void QuazarAudioProcessor::timerCallback() {
    if (fitState.load() == 2) finishFit();
    if (fitState.load() == 0) stopTimer();
}

void QuazarAudioProcessor::finishFit() {
    fitState.store(0); // the audio thread stops writing; it never writes below what capWrite says
    const int count = capWrite.load();
    const bool stereo = getMainBusNumInputChannels() > 1;
    fit = quazar::fitBass(capMid.data(), stereo ? capSide.data() : nullptr, count, getSampleRate() > 0 ? getSampleRate() : rateForUi.load());
    if (fit.ok) {
        applyParams(fit.params);
        setPresetName("Auto fit", -1);
    }
    ++fitCount;
}

void QuazarAudioProcessor::applyParams(const Params& p) {
    using namespace QzIds;
    const float lookIdx = p.lookaheadMs >= 15.0f ? 3.0f : p.lookaheadMs >= 7.5f ? 2.0f : p.lookaheadMs > 0.0f ? 1.0f : 0.0f;
    const std::map<juce::String, float> v {
        { mode, p.midiMode ? 1.0f : 0.0f }, { range, (float) p.range }, { sens, p.sensitivity * 100.0f }, { glide, p.glideMs }, { look, lookIdx },
        { subOn, p.subOn ? 1.0f : 0.0f }, { subLvl, p.subDb }, { subOct, (float) -p.subOctave }, { subShape, p.subShape * 100.0f },
        { rootOn, p.rootOn ? 1.0f : 0.0f }, { rootGain, p.rootDb }, { rootWidth, p.rootWidth * 100.0f },
        { resOn, p.resOn ? 1.0f : 0.0f }, { resLvl, p.resDb }, { resTune, p.resTune }, { resQ, p.resQ * 100.0f },
        { harmOn, p.harmOn ? 1.0f : 0.0f }, { harmLvl, p.harmDb }, { harmTone, p.harmTone * 100.0f },
        { satType, (float) p.satType }, { drive, p.drive * 100.0f }, { comp, p.comp * 100.0f },
        { eqLow, p.eqLowDb }, { eqMid, p.eqMidDb }, { eqHigh, p.eqHighDb }, { lowCut, p.lowCutHz }, { mono, p.monoBelowHz },
        { mix, p.mix * 100.0f }, { output, p.outputDb }, { autoGain, p.autoGain ? 1.0f : 0.0f },
    };
    applyValues([&v](juce::RangedAudioParameter& r) {
        const auto it = v.find(r.getParameterID());
        return it != v.end() ? it->second : r.convertFrom0to1(r.getDefaultValue());
    });
}

// ------------------------------------------------------------------------------------ presets

const juce::String QuazarAudioProcessor::getProgramName(int index) {
    return juce::isPositiveAndBelow(index, qzpresets::kCount) ? juce::String(qzpresets::kFactory[index].name) : juce::String();
}

void QuazarAudioProcessor::setPresetName(const juce::String& name, int factory) {
    currentName = name;
    factoryIndex = factory;
    edited.store(false);
    apvts.state.setProperty("presetName", name, nullptr);
    apvts.state.setProperty("presetFactory", factory, nullptr);
}

void QuazarAudioProcessor::applyValues(const std::function<float(juce::RangedAudioParameter&)>& valueFor) {
    undo.beginNewTransaction("Load preset");
    applyingPreset = true;
    for (auto* prm : getParameters()) {
        auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm);
        if (r == nullptr || r->getParameterID() == QzIds::bypass) continue;
        const float norm = r->convertTo0to1(valueFor(*r));
        if (std::abs(norm - r->getValue()) > 1e-6f) {
            r->beginChangeGesture();
            r->setValueNotifyingHost(norm);
            r->endChangeGesture();
        }
    }
    applyingPreset = false;
}

void QuazarAudioProcessor::loadFactoryPreset(int index) {
    if (!juce::isPositiveAndBelow(index, qzpresets::kCount)) return;
    const auto& pr = qzpresets::kFactory[index];
    applyValues([&pr](juce::RangedAudioParameter& r) {
        for (const auto& [id, v] : pr.values)
            if (r.getParameterID() == id) return v;
        return r.convertFrom0to1(r.getDefaultValue());
    });
    setPresetName(pr.name, index);
}

juce::File QuazarAudioProcessor::userPresetFolder() {
#if JUCE_MAC
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Library/Audio/Presets/Chained Up Audio/QUAZAR");
#else
    return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("Chained Up Audio/QUAZAR Presets");
#endif
}

juce::Array<juce::File> QuazarAudioProcessor::userPresets() const {
    auto files = userPresetFolder().findChildFiles(juce::File::findFiles, false, "*.qzpreset");
    files.sort();
    return files;
}

bool QuazarAudioProcessor::saveUserPreset(const juce::String& rawName) {
    const auto name = juce::File::createLegalFileName(rawName.trim());
    if (name.isEmpty()) return false;
    juce::XmlElement xml("QuazarPreset");
    xml.setAttribute("name", rawName.trim());
    for (auto* prm : getParameters())
        if (auto* r = dynamic_cast<juce::RangedAudioParameter*>(prm); r != nullptr && r->getParameterID() != QzIds::bypass) {
            auto* e = xml.createNewChildElement("param");
            e->setAttribute("id", r->getParameterID());
            e->setAttribute("value", (double) r->convertFrom0to1(r->getValue()));
        }
    const auto folder = userPresetFolder();
    if (!folder.createDirectory()) return false;
    if (!xml.writeTo(folder.getChildFile(name + ".qzpreset"))) return false;
    setPresetName(rawName.trim(), -1);
    return true;
}

bool QuazarAudioProcessor::loadUserPreset(const juce::File& file) {
    auto xml = juce::XmlDocument::parse(file);
    if (xml == nullptr || !xml->hasTagName("QuazarPreset")) return false;
    std::map<juce::String, float> values;
    for (auto* e : xml->getChildWithTagNameIterator("param")) values[e->getStringAttribute("id")] = (float) e->getDoubleAttribute("value");
    applyValues([&values](juce::RangedAudioParameter& r) {
        const auto it = values.find(r.getParameterID());
        return it != values.end() ? it->second : r.convertFrom0to1(r.getDefaultValue());
    });
    setPresetName(xml->getStringAttribute("name", file.getFileNameWithoutExtension()), -1);
    return true;
}

// ------------------------------------------------------------------------------------ state

void QuazarAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState(); // hosts may call this off the message thread: never write the live state
    state.setProperty("presetEdited", edited.load(), nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void QuazarAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            applyingPreset = true;
            const auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);
            applyingPreset = false;
            currentName = apvts.state.getProperty("presetName", "Init").toString();
            factoryIndex = (int) apvts.state.getProperty("presetFactory", 0);
            edited.store((bool) apvts.state.getProperty("presetEdited", false));
            undo.clearUndoHistory();
        }
}

juce::AudioProcessorEditor* QuazarAudioProcessor::createEditor() { return new QuazarEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new QuazarAudioProcessor(); }
