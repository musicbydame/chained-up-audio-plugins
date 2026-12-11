#include "ImplozionProcessor.h"
#include "ChainedUpState.h"
#include "ImplozionEditor.h"
#include "ImplozionPresets.h"

using namespace implozion;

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

std::unique_ptr<juce::AudioParameterFloat> seconds(const char* id, const juce::String& name, float lo, float hi, float def) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, logRange(lo, hi), def,
        Attr().withLabel("s")
            .withStringFromValueFunction([](float v, int) { return v < 1.0f ? juce::String(juce::roundToInt(v * 1000.0f)) + " ms" : juce::String(v, 2) + " s"; })
            .withValueFromStringFunction([](const juce::String& t) {
                const auto s = t.trim().toLowerCase();
                return s.endsWith("ms") ? s.getFloatValue() / 1000.0f : s.getFloatValue();
            }));
}

std::unique_ptr<juce::AudioParameterChoice> choice(const char* id, const juce::String& name, const juce::StringArray& items, int def,
                                                   bool automatable = true) {
    return std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id, 1 }, name, items, def,
                                                        juce::AudioParameterChoiceAttributes().withAutomatable(automatable));
}

const juce::String kExportFolder = "Chained Up Audio/IMPLOZION";

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout ImplozionAudioProcessor::createLayout() {
    using namespace IzIds;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    // sample mode (drop a sample) is the default; live listening is opt-in
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { liveListen, 1 }, "Live Listen", false,
                                                     juce::AudioParameterBoolAttributes().withAutomatable(false)));
    l.add(choice(trigger, "Trigger", { "Audio", "MIDI" }, 0, false));
    // the space
    l.add(choice(space, "Space", { "Hall", "Plate", "Cathedral", "Room", "Dark", "Shimmer", "Air" }, 0));
    l.add(seconds(decay, "Decay", 0.3f, 15.0f, 3.0f));
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { tone, 1 }, "Tone", juce::NormalisableRange<float>(-100.0f, 100.0f, 0.1f), 0.0f,
        Attr().withStringFromValueFunction([](float v, int) {
            const int i = juce::roundToInt(v);
            return i == 0 ? juce::String("neutral") : (i < 0 ? "dark " + juce::String(-i) : "bright " + juce::String(i));
        })));
    l.add(num(width, "Width", { 0.0f, 100.0f, 0.1f }, 80.0f, "%", 0));
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { lowCut, 1 }, "Low Cut", logRange(20.0f, 1000.0f), 150.0f,
        Attr().withLabel("Hz").withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v)) + " Hz"; })));
    // the riser
    l.add(choice(length, "Length", { "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "Free" }, 3));
    l.add(seconds(freeTime, "Free Length", 0.1f, 8.0f, 1.0f));
    l.add(num(tension, "Tension", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    l.add(num(sweep, "Sweep", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    l.add(num(gap, "Gap", { 0.0f, 250.0f, 0.1f }, 0.0f, "ms", 0));
    l.add(num(level, "Riser Level", { -24.0f, 12.0f, 0.1f }, 0.0f, "dB", 1, true));
    // trigger
    l.add(seconds(source, "Source", 0.02f, 1.0f, 0.25f));
    l.add(num(threshold, "Threshold", { -60.0f, 0.0f, 0.1f }, -24.0f, "dB", 1));
    l.add(seconds(spacing, "Spacing", (float) implozion::Engine::kMinSpacing, 8.0f, 0.5f));
    // output
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { hit, 1 }, "Hits Through", true));
    l.add(num(output, "Output", { -24.0f, 12.0f, 0.1f }, 0.0f, "dB", 1, true));
    l.add(choice(maxLen, "Max Length", { "2 s", "4 s", "8 s" }, 1, false));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { bypass, 1 }, "Bypass", false));
    // creative effect and tremolo on the riser
    l.add(choice(fx, "FX", { "Off", "Chorus", "Flanger", "Telephone", "Lo-Fi", "Underwater", "Pitch Rise", "Ping-Pong" }, 0));
    l.add(num(fxAmount, "FX Amount", { 0.0f, 100.0f, 0.1f }, 50.0f, "%", 0));
    l.add(num(tremDepth, "Tremolo Depth", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    l.add(choice(tremRate, "Tremolo Rate", { "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32" }, 3));
    l.add(choice(tremShape, "Tremolo Shape", { "Smooth", "Gate", "Ramp" }, 0));
    l.add(num(tremAccel, "Tremolo Accelerate", { 0.0f, 100.0f, 0.1f }, 0.0f, "%", 0));
    return l;
}

ImplozionAudioProcessor::ImplozionAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "Implozion", createLayout()) {
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(IzIds::bypass));
    // presets leave live listen, trigger, latency (max length) and bypass alone
    presets = std::make_unique<cua::PresetManager>(apvts, implozion_presets::factory(), "IMPLOZION", "implozionpreset",
                                                   juce::StringArray { IzIds::bypass, IzIds::liveListen, IzIds::trigger, IzIds::maxLen });
    startTimerHz(10);
}

ImplozionAudioProcessor::~ImplozionAudioProcessor() {
    stopTimer();
    pool.removeAllJobs(true, 10000);
    engine.setSample(nullptr);
}

bool ImplozionAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

double ImplozionAudioProcessor::riserSeconds() const {
    const int idx = juce::jlimit(0, 6, juce::roundToInt(rawParam(IzIds::length)->load()));
    const double maxSec = kMaxLengths[juce::jlimit(0, 2, juce::roundToInt(rawParam(IzIds::maxLen)->load()))];
    const double sec = kLengthBeats[idx] > 0.0 ? kLengthBeats[idx] * 60.0 / juce::jmax(20.0, bpm.load())
                                               : (double) rawParam(IzIds::freeTime)->load();
    return juce::jlimit(0.05, maxSec, sec);
}

RenderParams ImplozionAudioProcessor::readRender() const {
    auto f = [this](const char* id) { return rawParam(id)->load(); };
    RenderParams p;
    p.space = (Space) juce::jlimit(0, (int) Space::Count - 1, juce::roundToInt(f(IzIds::space)));
    p.decaySec = f(IzIds::decay);
    p.tone = f(IzIds::tone) / 100.0f;
    p.width = f(IzIds::width) / 100.0f;
    p.tension = f(IzIds::tension) / 100.0f;
    p.sweep = f(IzIds::sweep) / 100.0f;
    p.lowCutHz = f(IzIds::lowCut);
    p.levelDb = f(IzIds::level);
    p.fx = (Fx) juce::jlimit(0, (int) Fx::Count - 1, juce::roundToInt(f(IzIds::fx)));
    p.fxAmount = f(IzIds::fxAmount) / 100.0f;
    p.tremDepth = f(IzIds::tremDepth) / 100.0f;
    p.tremBeats = kTremBeats[juce::jlimit(0, 5, juce::roundToInt(f(IzIds::tremRate)))];
    p.tremShape = (TremShape) juce::jlimit(0, 2, juce::roundToInt(f(IzIds::tremShape)));
    p.tremAccel = f(IzIds::tremAccel) / 100.0f;
    p.bpm = bpm.load();
    return p;
}

LiveParams ImplozionAudioProcessor::readLive(bool bypassed) const {
    auto f = [this](const char* id) { return rawParam(id)->load(); };
    LiveParams p;
    p.sampleMode = f(IzIds::liveListen) < 0.5f;
    p.midiTrigger = f(IzIds::trigger) > 0.5f;
    p.thresholdDb = f(IzIds::threshold);
    p.spacingSec = f(IzIds::spacing);
    p.sourceSec = f(IzIds::source);
    p.riserSec = riserSeconds();
    p.gapMs = f(IzIds::gap);
    p.dry = f(IzIds::hit) > 0.5f || bypassed;
    p.risers = !bypassed;
    p.outputDb = bypassed ? 0.0f : f(IzIds::output);
    return p;
}

void ImplozionAudioProcessor::prepareToPlay(double sampleRate, int) {
    appliedMaxLen = juce::jlimit(0, 2, juce::roundToInt(rawParam(IzIds::maxLen)->load()));
    engine.setMaxRiser(kMaxLengths[appliedMaxLen]);
    engine.setParams(readLive(bypassParam->get()), readRender());
    engine.prepare(sampleRate, juce::jlimit(1, 2, getMainBusNumInputChannels()));
    setLatencySamples(engine.latencySamples());
}

void ImplozionAudioProcessor::run(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi, bool bypassed) {
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin(2, getMainBusNumInputChannels());
    const int n = buffer.getNumSamples();
    for (int c = numCh; c < buffer.getNumChannels(); ++c) buffer.clear(c, 0, n);
    if (numCh == 0) return;
    cua::dropNonFinite(buffer);

    if (auto* ph = getPlayHead())
        if (auto p = ph->getPosition())
            if (auto b = p->getBpm()) bpm.store(*b);

    // the lookahead follows "max length" (not automatable) and is only used in live mode
    const int ml = juce::jlimit(0, 2, juce::roundToInt(rawParam(IzIds::maxLen)->load()));
    if (ml != appliedMaxLen) {
        appliedMaxLen = ml;
        engine.setMaxRiser(kMaxLengths[ml]);
    }
    engine.setParams(readLive(bypassed), readRender());
    if (engine.latencySamples() != getLatencySamples()) setLatencySamples(engine.latencySamples()); // tell the host

    engine.setOffline(isNonRealtime());
    int count = 0;
    for (const auto m : midi)
        if (m.getMessage().isNoteOn() && count < (int) notePositions.size()) notePositions[(size_t) count++] = juce::jlimit(0, n - 1, m.samplePosition);
    engine.process(buffer.getArrayOfWritePointers(), numCh, n, notePositions.data(), count);
}

void ImplozionAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    if (licence.locked()) return processBlockBypassed(buffer, midi); // not activated: behave as bypassed
    run(buffer, midi, bypassParam->get());
}
void ImplozionAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    run(buffer, midi, true);
}

// ------------------------------------------------------------------------------------ sample mode

void ImplozionAudioProcessor::loadSample(const juce::File& file) {
    loading = true;
    error.clear();
    sampleChanged.sendChangeMessage();
    const double fs = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    juce::WeakReference<ImplozionAudioProcessor> self(this);
    pool.addJob([self, file, fs] {
        juce::String err;
        std::shared_ptr<SampleAudio> audio;
        try { // an exception escaping this thread would take the whole host down
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0) {
            err = "Can't read " + file.getFileName();
        } else if ((double) reader->lengthInSamples / reader->sampleRate > kMaxSampleSeconds) {
            err = file.getFileName() + " is over 20 s: drop a one-shot or a short phrase";
        } else {
            const int len = (int) reader->lengthInSamples;
            juce::AudioBuffer<float> raw(2, len);
            reader->read(&raw, 0, len, 0, true, reader->numChannels > 1);
            if (reader->numChannels < 2) raw.copyFrom(1, 0, raw, 0, 0, len);
            // to the session's rate
            const double ratio = reader->sampleRate / fs;
            const int outLen = juce::jmax(1, (int) std::floor(len / ratio));
            audio = std::make_shared<SampleAudio>();
            for (int c = 0; c < 2; ++c) {
                auto& out = audio->ch[c];
                out.assign((size_t) outLen, 0.0f);
                if (std::abs(ratio - 1.0) < 1e-9) {
                    std::copy(raw.getReadPointer(c), raw.getReadPointer(c) + juce::jmin(len, outLen), out.begin());
                } else {
                    juce::WindowedSincInterpolator interp;
                    interp.process(ratio, raw.getReadPointer(c), out.data(), outLen, len, 0);
                }
            }
            raw.setSize(0, 0); // the file-rate copy isn't needed any more
            // start at the sound: skip leading silence (60 dB under the peak), in place
            float peak = 0.0f;
            for (const auto& ch : audio->ch)
                for (float v : ch) peak = std::max(peak, std::abs(v));
            int start = 0;
            while (start < outLen - 1 && std::max(std::abs(audio->ch[0][(size_t) start]), std::abs(audio->ch[1][(size_t) start])) < peak * 0.001f) ++start;
            if (start > 0)
                for (auto& ch : audio->ch) ch.erase(ch.begin(), ch.begin() + start);
            if (peak <= 0.0f) { err = file.getFileName() + " is silent"; audio.reset(); }
        }
        } catch (const std::bad_alloc&) {
            audio.reset();
            err = "Not enough memory to load " + file.getFileName();
        } catch (...) {
            audio.reset();
            err = "Couldn't decode " + file.getFileName();
        }
        juce::MessageManager::callAsync([self, file, audio, err] {
            auto* p = self.get();
            if (p == nullptr) return;
            p->loading = false;
            if (audio == nullptr) {
                p->error = err;
                p->sampleChanged.sendChangeMessage();
                return;
            }
            p->sampleFile = file;
            p->sampleAudio = audio;
            p->apvts.state.setProperty("sample", file.getFullPathName(), nullptr);
            if (!p->sampleMode()) { // dropping a sample turns live listening off
                auto* m = p->apvts.getParameter(IzIds::liveListen);
                m->setValueNotifyingHost(0.0f);
            }
            p->startSampleRender();
        });
    });
}

uint64_t ImplozionAudioProcessor::renderSignature() const {
    const auto rp = readRender();
    auto h = (uint64_t) 1469598103934665603ull;
    auto mix = [&h](double v) {
        uint64_t bits;
        std::memcpy(&bits, &v, sizeof bits);
        h = (h ^ bits) * 1099511628211ull;
    };
    mix((double) rp.space); mix(rp.decaySec); mix(rp.tone); mix(rp.width); mix(rp.tension); mix(rp.sweep); mix(rp.lowCutHz); mix(rp.levelDb);
    mix((double) rp.fx); mix(rp.fxAmount); mix(rp.tremDepth); mix(rp.tremBeats); mix((double) rp.tremShape); mix(rp.tremAccel); mix(std::round(rp.bpm * 100.0));
    mix(std::round(riserSeconds() * 1000.0)); mix(rawParam(IzIds::source)->load()); mix(rawParam(IzIds::gap)->load());
    mix(getSampleRate());
    return h;
}

void ImplozionAudioProcessor::startSampleRender() {
    if (sampleAudio == nullptr) return;
    renderInFlight = true;
    renderedSignature = renderSignature();
    stableTicks = 0;
    const int gen = ++renderGen;
    const double fs = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const auto rp = readRender();
    const int riserLen = juce::jmax(16, (int) std::round(riserSeconds() * fs));
    const int srcLen = juce::jmax(16, (int) (rawParam(IzIds::source)->load() * fs));
    const float gapMs = rawParam(IzIds::gap)->load();
    auto audio = sampleAudio;
    juce::WeakReference<ImplozionAudioProcessor> self(this);
    pool.addJob([self, audio, rp, riserLen, srcLen, fs, gapMs, gen] {
        std::unique_ptr<SampleSource> src;
        try { // an exception escaping this thread would take the whole host down
            src = std::make_unique<SampleSource>();
            src->fs = fs;
            src->gapMs = gapMs;
            const int n = audio->length();
            const float* ch[2] = { audio->ch[0].data(), audio->ch[1].data() };
            static thread_local RiserRenderer renderer; // the pool has one thread: its IR cache carries over
            renderer.render(ch, 2, juce::jmin(n, srcLen), 0, fs, riserLen, rp, src->riser);
            src->hit = audio; // shared, not copied
        } catch (...) {
            juce::MessageManager::callAsync([self, gen] {
                auto* p = self.get();
                if (p == nullptr || gen != p->renderGen) return;
                p->renderInFlight = false;
                p->error = "Not enough memory to render the riser";
                p->sampleChanged.sendChangeMessage();
            });
            return;
        }
        juce::MessageManager::callAsync([self, gen, s = std::shared_ptr<SampleSource>(src.release())]() mutable {
            auto* p = self.get();
            if (p == nullptr) return;
            if (gen == p->renderGen) p->renderInFlight = false;
            if (gen != p->renderGen) return; // a newer render is on its way
            p->install(std::make_unique<SampleSource>(std::move(*s)));
        });
    });
}

void ImplozionAudioProcessor::install(std::unique_ptr<SampleSource> s) {
    // what the display shows
    SampleView v;
    const float* r[2] = { s->riser.ch[0].data(), s->riser.ch[1].data() };
    overview(r, 2, s->riser.length(), 400, v.riserLo, v.riserHi);
    spectrum(r, 2, s->riser.length(), s->fs, v.specDb, v.spectro);
    const int hitLen = s->hitLength();
    const float* h[2] = { s->hit->ch[0].data(), s->hit->ch[1].data() };
    const int hitCols = juce::jlimit(12, 220, (int) (400.0 * hitLen / juce::jmax(1, s->riser.length())));
    overview(h, 2, hitLen, hitCols, v.hitLo, v.hitHi);
    v.riserSec = s->riser.length() / s->fs;
    v.hitSec = hitLen / s->fs;
    v.serial = view.serial + 1;
    view = std::move(v);

    auto old = std::move(current);
    current = std::move(s);
    engine.setSample(current.get());
    if (old != nullptr) graveyard.push_back(std::move(old));
    sampleChanged.sendChangeMessage();
}

void ImplozionAudioProcessor::timerCallback() {
    // An old sample can go once no block is running: the next block sees the new pointer and
    // stops its voices before reading them (see Engine::process).
    if (!graveyard.empty() && !engine.inBlock()) graveyard.clear();
    // the session's rate changed: decode the sample again for it
    if (sampleAudio != nullptr && current != nullptr && getSampleRate() > 0.0 && std::abs(current->fs - getSampleRate()) > 0.5 && !loading && !renderInFlight) {
        loadSample(sampleFile);
        return;
    }
    // settings changed: render the sample's riser again once they hold still for ~0.2 s
    if (sampleAudio == nullptr || loading || renderInFlight) return;
    const auto sig = renderSignature();
    if (sig == renderedSignature) return;
    if (sig != pendingSignature) { pendingSignature = sig; stableTicks = 0; return; }
    if (++stableTicks >= 2) startSampleRender();
}

juce::File ImplozionAudioProcessor::exportRiser(bool withHit) {
    if (current == nullptr) return {};
    const auto folder = juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile(kExportFolder);
    if (!folder.createDirectory()) return {};
    const auto lengthName = apvts.getParameter(IzIds::length)->getCurrentValueAsText();
    auto file = folder.getChildFile(juce::File::createLegalFileName(sampleName() + " riser " + lengthName.replace("/", "-") + (withHit ? " + hit" : "") + ".wav"));
    file.deleteFile();
    const int r = current->riser.length(), h = withHit ? current->hitLength() : 0;
    const int gap = withHit ? (int) (current->gapMs * 0.001 * current->fs) : 0;
    juce::AudioBuffer<float> out(2, r + gap + h);
    out.clear();
    for (int c = 0; c < 2; ++c) {
        out.copyFrom(c, 0, current->riser.ch[c].data(), r);
        if (h > 0) out.copyFrom(c, r + gap, current->hit->ch[c].data(), h);
    }
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream());
    if (stream == nullptr) return {};
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wav.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(current->fs).withNumChannels(2).withBitsPerSample(24)));
    if (writer == nullptr || !writer->writeFromAudioSampleBuffer(out, 0, out.getNumSamples())) return {};
    writer.reset();
    return file;
}

// ------------------------------------------------------------------------------------ state

void ImplozionAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState(); // hosts may call this off the message thread: never write the live state
    presets->storeInto(state);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void ImplozionAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);
            presets->restoreFromState(tree);
            undo.clearUndoHistory();
            // reload the sample the session used (the file, not its audio, is saved)
            auto restore = [self = juce::WeakReference<ImplozionAudioProcessor>(this)] {
                auto* p = self.get();
                if (p == nullptr) return;
                const juce::File f(p->apvts.state.getProperty("sample").toString());
                if (f == juce::File() || f == p->sampleFile) return;
                if (f.existsAsFile()) { p->loadSample(f); return; }
                p->error = "Missing sample: " + f.getFileName();
                p->sampleChanged.sendChangeMessage();
            };
            if (juce::MessageManager::existsAndIsCurrentThread()) restore();
            else juce::MessageManager::callAsync(restore);
        }
}

juce::AudioProcessorEditor* ImplozionAudioProcessor::createEditor() { return new ImplozionEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ImplozionAudioProcessor(); }
