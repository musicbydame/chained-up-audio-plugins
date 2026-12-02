#include "EclipzeProcessor.h"
#include "ChainedUpState.h"
#include "EclipzeEditor.h"

using namespace eclipze;

// ------------------------------------------------------------------------------------ tracks

std::unique_ptr<RefTrack> RefTrack::make(RefAudio&& audio, const juce::String& name, const juce::String& path) {
    auto t = std::make_unique<RefTrack>();
    t->audio = std::move(audio);
    t->name = name;
    t->path = path;
    const long n = t->audio.length();
    const int nc = t->audio.numChannels();
    const float* ch[2] = { t->audio.ch[0].data(), nc > 1 ? t->audio.ch[1].data() : nullptr };
    t->wholeLufs = integratedLoudness(ch, nc, n, t->audio.sampleRate);
    t->peakLo.assign(kOverview, 0.0f);
    t->peakHi.assign(kOverview, 0.0f);
    t->rms.assign(kOverview, 0.0f);
    for (int col = 0; col < kOverview && n > 0; ++col) {
        const long a = n * col / kOverview, b = std::max(a + 1, n * (col + 1) / kOverview);
        float lo = 0.0f, hi = 0.0f;
        double sq = 0.0;
        for (long i = a; i < b; ++i) {
            const float v = nc > 1 ? 0.5f * (ch[0][i] + ch[1][i]) : ch[0][i];
            lo = std::min(lo, v);
            hi = std::max(hi, v);
            sq += (double) v * v;
        }
        t->rms[(size_t) col] = (float) std::sqrt(sq / (double) (b - a));
        t->peakLo[(size_t) col] = lo;
        t->peakHi[(size_t) col] = hi;
    }
    return t;
}

std::unique_ptr<RefTrack> RefTrack::decode(const juce::File& file, juce::String& err) {
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (reader == nullptr) { err = "Can't read " + file.getFileName(); return {}; }
    if (reader->sampleRate <= 0 || reader->lengthInSamples <= 0) { err = file.getFileName() + " is empty"; return {}; }
    if ((double) reader->lengthInSamples / reader->sampleRate > 20.0 * 60.0) { err = file.getFileName() + " is over 20 minutes"; return {}; }
    const int n = (int) reader->lengthInSamples;
    const int nc = reader->numChannels >= 2 ? 2 : 1;
    // decode straight into the track's own storage (a whole song is big: no second copy)
    RefAudio a;
    a.sampleRate = reader->sampleRate;
    float* dest[2] = { nullptr, nullptr };
    for (int c = 0; c < nc; ++c) {
        a.ch[c].resize((size_t) n);
        dest[c] = a.ch[c].data();
    }
    juce::AudioBuffer<float> view(dest, nc, n); // refers to a.ch, owns nothing
    if (!reader->read(&view, 0, n, 0, true, nc > 1)) { err = "Couldn't decode " + file.getFileName(); return {}; }
    return make(std::move(a), file.getFileNameWithoutExtension(), file.getFullPathName());
}

// ------------------------------------------------------------------------------------ parameters

juce::AudioProcessorValueTreeState::ParameterLayout EclipzeAudioProcessor::createLayout() {
    using Attr = juce::AudioParameterFloatAttributes;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { EzIds::ab, 1 }, "Listen to Reference", false));
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { EzIds::slot, 1 }, "Reference",
                                                       juce::StringArray { "1", "2", "3", "4" }, 0));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { EzIds::demaster, 1 }, "De-master", false));
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { EzIds::amount, 1 }, "De-master Amount", juce::NormalisableRange<float> { 0.0f, 100.0f, 0.1f }, 60.0f,
        Attr().withLabel("%").withStringFromValueFunction([](float v, int) { return juce::String(juce::roundToInt(v)) + " %"; })));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { EzIds::match, 1 }, "Level Match", false));
    l.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { EzIds::trim, 1 }, "Reference Trim", juce::NormalisableRange<float> { -6.0f, 6.0f, 0.1f }, 0.0f,
        Attr().withLabel("dB").withStringFromValueFunction([](float v, int) {
            if (std::abs(v) < 0.05f) v = 0.0f;
            return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB"; })));
    l.add(std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { EzIds::window, 1 }, "Match Over",
                                                       juce::StringArray { "3 s", "10 s", "30 s" }, 1));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { EzIds::mono, 1 }, "Mono", false));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { EzIds::bypass, 1 }, "Bypass", false));
    return l;
}

EclipzeAudioProcessor::EclipzeAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, nullptr, "Eclipze", createLayout()) {
    auto get = [this](const char* id) { return apvts.getRawParameterValue(id); };
    ab = get(EzIds::ab); slot = get(EzIds::slot); demaster = get(EzIds::demaster); amount = get(EzIds::amount); match = get(EzIds::match);
    trim = get(EzIds::trim); window = get(EzIds::window); mono = get(EzIds::mono); bypass = get(EzIds::bypass);
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(EzIds::bypass));
    for (auto& p : live) p.store(nullptr);
    for (auto& o : offset) o.store(0.0);
    mixMeter.prepare(fs, 32.0);
    refMeter.prepare(fs, 32.0);
    deMaster.prepare(fs, 2);
}

EclipzeAudioProcessor::~EclipzeAudioProcessor() {
    stopTimer();
    loader.removeAllJobs(true, 10000);
}

int EclipzeAudioProcessor::currentSlot() const { return juce::jlimit(0, kSlots - 1, juce::roundToInt(slot->load())); }

bool EclipzeAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void EclipzeAudioProcessor::prepareToPlay(double sampleRate, int) {
    fs = sampleRate;
    hostRate = sampleRate;
    for (auto& t : owned)
        if (t) t->player.prepare(t->audio.sampleRate, sampleRate);
    mixMeter.prepare(sampleRate, 32.0);
    refMeter.prepare(sampleRate, 32.0);
    deMaster.prepare(sampleRate, 2);
    setLatencySamples(0); // the mix passes straight through; the reference is read ahead instead
    reset();
}

void EclipzeAudioProcessor::reset() {
    mixMeter.reset();
    refMeter.reset();
    deMaster.reset();
    gMix = gRef = 1.0f;
    targetMixDb = targetRefDb = 0.0;
    xfade = ab->load() > 0.5f ? 1.0f : 0.0f;
    lastSlot = -1;
    lastTrack = nullptr;
}

// ------------------------------------------------------------------------------------ audio

void EclipzeAudioProcessor::run(juce::AudioBuffer<float>& buffer, bool bypassed) {
    juce::ScopedNoDenormals noDenormals;
    inBlock.store(true);
    const int numCh = juce::jmin(2, getMainBusNumInputChannels());
    const int n = buffer.getNumSamples();
    for (int c = numCh; c < buffer.getNumChannels(); ++c) buffer.clear(c, 0, n);
    const long long tapPos = tap.written.load(std::memory_order_relaxed);

    // where the host is
    bool playing = true;
    double now = freeRunSeconds;
    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            playing = pos->getIsPlaying();
            if (auto s = pos->getTimeInSamples()) now = (double) *s / fs;
            else if (auto t = pos->getTimeInSeconds()) now = *t;
        }
    }
    freeRunSeconds = now + n / fs;
    hostSeconds.store(now, std::memory_order_relaxed);

    const int si = currentSlot();
    RefTrack* t = live[(size_t) si].load();
    if (si != lastSlot || t != lastTrack) { // a different reference: measure it afresh
        refMeter.reset();
        deMaster.reset();
        lastSlot = si;
        lastTrack = t;
    }
    const double windowSec = kWindows[juce::jlimit(0, 2, juce::roundToInt(window->load()))];
    mixMeter.setWindowSeconds(windowSec);
    refMeter.setWindowSeconds(windowSec);
    deMaster.setAmount(demaster->load() > 0.5f ? amount->load() / 100.0f : 0.0f);

    const bool refOn = t != nullptr && playing;
    const double lookahead = deMaster.latencySamples() / fs;
    const double startRef = now - offset[(size_t) si].load(std::memory_order_relaxed) + lookahead;
    const float abTarget = ab->load() > 0.5f ? 1.0f : 0.0f;
    const float xStep = (float) (1.0 / (0.015 * fs));            // 15 ms crossfade
    const float gCoef = (float) (1.0 - std::exp(-1.0 / (0.15 * fs))); // gain glide
    const bool monoOut = mono->load() > 0.5f || numCh == 1;
    const float trimDb = trim->load();

    for (int done = 0; done < n; done += kChunk) {
        const int m = juce::jmin(kChunk, n - done);
        float* io[2] = { buffer.getWritePointer(0, done), numCh > 1 ? buffer.getWritePointer(1, done) : buffer.getWritePointer(0, done) };
        float* ref[2] = { refBuf.getWritePointer(0), refBuf.getWritePointer(1) };

        const float* mixIn[2] = { io[0], io[1] };
        mixMeter.process(mixIn, numCh, m);

        if (refOn) t->player.render(t->audio, startRef + done / fs, ref, 2, m);
        else refBuf.clear();
        deMaster.process(ref, 2, m);
        if (refOn) {
            const float* r[2] = { ref[0], ref[1] };
            refMeter.process(r, 2, m);
        }

        // matching: both sides measured the same way; until the reference has a second or so of
        // its own measurement, use its whole-song loudness
        const double mixL = mixMeter.windowSecondsFilled() >= 0.5 ? mixMeter.windowLufs() : kSilenceLufs;
        double refL = kSilenceLufs;
        if (t != nullptr) refL = refMeter.windowSecondsFilled() >= 1.0 ? refMeter.windowLufs() : t->wholeLufs;
        const bool matchOn = match->load() > 0.5f;
        if (mixL > kSilenceLufs && refL > kSilenceLufs) {
            readout.refOverMixDb.store((float) (refL - mixL), std::memory_order_relaxed);
            const auto g = matchOn ? matchGains(mixL, refL) : MatchGains {};
            targetMixDb = g.mixDb;
            targetRefDb = g.refDb;
            readout.matched.store(true, std::memory_order_relaxed);
        }
        if (!matchOn) { // the reference at its own level, the mix untouched
            targetMixDb = targetRefDb = 0.0;
        } else if (t == nullptr) {
            targetMixDb = targetRefDb = 0.0;
            readout.matched.store(false, std::memory_order_relaxed);
        }
        const float tMix = juce::Decibels::decibelsToGain((float) targetMixDb);
        const float tRef = juce::Decibels::decibelsToGain((float) targetRefDb + trimDb);

        for (int i = 0; i < m; ++i) { // copies for the editor's spectrum (reads only; the output is untouched)
            const auto k = (size_t) ((tapPos + done + i) & SpectrumTap::kMask);
            tap.mix[k] = 0.5f * (io[0][i] + io[1][i]) * tMix;
            tap.ref[k] = refOn ? 0.5f * (ref[0][i] + ref[1][i]) * tRef : 0.0f;
        }

        if (bypassed) continue;
        for (int i = 0; i < m; ++i) {
            gMix += (tMix - gMix) * gCoef;
            gRef += (tRef - gRef) * gCoef;
            xfade = abTarget > xfade ? juce::jmin(abTarget, xfade + xStep) : juce::jmax(abTarget, xfade - xStep);
            // equal-gain crossfade
            const float a = gMix * (1.0f - xfade), b = gRef * xfade;
            float l = io[0][i] * a + ref[0][i] * b;
            float r = io[1][i] * a + ref[1][i] * b;
            if (monoOut) l = r = 0.5f * (l + r);
            io[0][i] = l;
            if (numCh > 1) io[1][i] = r;
        }
    }

    readout.mixLufs.store((float) mixMeter.windowLufs(), std::memory_order_relaxed);
    readout.refLufs.store((float) (refMeter.windowSecondsFilled() >= 1.0 ? refMeter.windowLufs() : t ? t->wholeLufs : kSilenceLufs),
                          std::memory_order_relaxed);
    readout.mixShort.store((float) mixMeter.shortTermLufs(), std::memory_order_relaxed);
    readout.refShort.store((float) refMeter.shortTermLufs(), std::memory_order_relaxed);
    readout.mixGainDb.store((float) targetMixDb, std::memory_order_relaxed);
    readout.refGainDb.store((float) targetRefDb + trimDb, std::memory_order_relaxed);
    readout.boostDb.store(deMaster.lastGainDb(), std::memory_order_relaxed);
    readout.playing.store(playing, std::memory_order_relaxed);
    readout.matchOn.store(match->load() > 0.5f, std::memory_order_relaxed);
    if (t != nullptr) {
        double p = std::fmod(startRef - lookahead + n / fs, t->audio.seconds());
        if (p < 0) p += t->audio.seconds();
        readout.refPos.store((float) p, std::memory_order_relaxed);
    } else {
        readout.refPos.store(-1.0f, std::memory_order_relaxed);
    }
    tap.written.store(tapPos + n, std::memory_order_release);
    inBlock.store(false);
}

void EclipzeAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    if (licence.locked()) return processBlockBypassed(buffer, midi); // not activated: behave as bypassed
    run(buffer, bypass->load() > 0.5f);
}
void EclipzeAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { run(buffer, true); }

// ------------------------------------------------------------------------------------ references

void EclipzeAudioProcessor::retire(std::unique_ptr<RefTrack> old) {
    if (old == nullptr) return;
    graveyard.push_back(std::move(old));
    timerCallback();
    if (!graveyard.empty()) startTimerHz(10);
}

void EclipzeAudioProcessor::timerCallback() {
    // Every slot's `live` was swapped before its old track got here, and a block reads `live`
    // only after raising inBlock. So with no block running, no block can still hold an old track.
    if (!inBlock.load()) graveyard.clear();
    if (graveyard.empty()) stopTimer();
}

void EclipzeAudioProcessor::installReference(int si, std::unique_ptr<RefTrack> t, double startOffset) {
    jassert(juce::MessageManager::existsAndIsCurrentThread() || juce::MessageManager::getInstanceWithoutCreating() == nullptr);
    si = juce::jlimit(0, kSlots - 1, si);
    if (t) t->player.prepare(t->audio.sampleRate, hostRate.load());
    auto old = std::move(owned[(size_t) si]);
    owned[(size_t) si] = std::move(t);
    live[(size_t) si].store(owned[(size_t) si].get());
    offset[(size_t) si].store(startOffset);
    loading[(size_t) si] = false;
    apvts.state.setProperty("ref" + juce::String(si), owned[(size_t) si] ? owned[(size_t) si]->path : juce::String(), nullptr);
    apvts.state.setProperty("off" + juce::String(si), startOffset, nullptr);
    retire(std::move(old));
    tracksChanged.sendChangeMessage();
}

void EclipzeAudioProcessor::clearReference(int si) {
    ++loadGen[(size_t) si];
    installReference(si, nullptr);
}

void EclipzeAudioProcessor::loadReference(int si, const juce::File& file, double startOffset) {
    si = juce::jlimit(0, kSlots - 1, si);
    const int gen = ++loadGen[(size_t) si];
    loading[(size_t) si] = true;
    error.clear();
    tracksChanged.sendChangeMessage();
    juce::WeakReference<EclipzeAudioProcessor> self(this);
    loader.addJob([self, si, gen, file, startOffset] {
        juce::String err;
        std::shared_ptr<RefTrack> t;
        try { // an exception escaping this thread would take the whole host down
            t.reset(RefTrack::decode(file, err).release());
        } catch (const std::bad_alloc&) {
            t.reset();
            err = "Not enough memory to load " + file.getFileName();
        } catch (...) {
            t.reset();
            err = "Couldn't decode " + file.getFileName();
        }
        juce::MessageManager::callAsync([self, si, gen, t, err, startOffset]() mutable {
            auto* p = self.get();
            if (p == nullptr || p->loadGen[(size_t) si] != gen) return; // gone, or a newer load replaced this one
            if (t == nullptr) {
                p->loading[(size_t) si] = false;
                p->error = err;
                p->tracksChanged.sendChangeMessage();
                return;
            }
            // hand ownership over: the shared_ptr is the only owner here
            auto* raw = new RefTrack(std::move(*t));
            t.reset();
            p->installReference(si, std::unique_ptr<RefTrack>(raw), startOffset);
        });
    });
}

void EclipzeAudioProcessor::cueReference(int si, double refSeconds) {
    const double off = hostSeconds.load() - refSeconds;
    offset[(size_t) si].store(off);
    apvts.state.setProperty("off" + juce::String(si), off, nullptr);
}

// ------------------------------------------------------------------------------------ state

void EclipzeAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    if (auto xml = apvts.copyState().createXml()) copyXmlToBinary(*xml, destData);
}

void EclipzeAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return;
    const auto tree = juce::ValueTree::fromXml(*xml);
    apvts.replaceState(tree);
    cua::restoreExactParameterValues(apvts, tree);
    // Reload the references the session used (the files, not their audio, are saved).
    auto restore = [self = juce::WeakReference<EclipzeAudioProcessor>(this)] {
        auto* p = self.get();
        if (p == nullptr) return;
        for (int i = 0; i < kSlots; ++i) {
            const auto path = p->apvts.state.getProperty("ref" + juce::String(i)).toString();
            const double off = (double) p->apvts.state.getProperty("off" + juce::String(i), 0.0);
            const auto* cur = p->owned[(size_t) i].get();
            if (path.isEmpty()) {
                if (cur != nullptr) p->clearReference(i);
            } else if (cur == nullptr || cur->path != path) {
                const juce::File f(path);
                if (f.existsAsFile()) p->loadReference(i, f, off);
                else p->error = "Missing reference: " + f.getFileName();
            } else {
                p->offset[(size_t) i].store(off);
            }
        }
    };
    if (juce::MessageManager::existsAndIsCurrentThread()) restore();
    else juce::MessageManager::callAsync(restore);
}

juce::AudioProcessorEditor* EclipzeAudioProcessor::createEditor() { return new EclipzeEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new EclipzeAudioProcessor(); }
