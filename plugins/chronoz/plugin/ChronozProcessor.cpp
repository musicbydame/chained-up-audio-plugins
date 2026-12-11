#include "ChronozProcessor.h"
#include "ChronozEditor.h"
#include "ChronozPresets.h"
#include "ChainedUpState.h"
#include "ChainedUpExport.h"

#include <algorithm>
#include <cmath>

using namespace juce;

namespace {
inline double multForIndex(int idx) {
    if (idx == 0) return 0.5;
    if (idx == 2) return 2.0;
    return 1.0;
}
} // namespace

bool ChronozAudioProcessor::RenderKey::operator==(const RenderKey& o) const {
    return std::abs(targetBpm - o.targetBpm) < 0.05 &&
           bpmMode == o.bpmMode &&
           std::abs(sourceBpm - o.sourceBpm) < 0.05 &&
           bpmMult == o.bpmMult &&
           gridSnap == o.gridSnap &&
           std::abs(tighten - o.tighten) < 0.25f &&
           std::abs(swing - o.swing) < 0.25f &&
           std::abs(phaseNudge - o.phaseNudge) < 0.01f &&
           engine == o.engine &&
           std::abs(transients - o.transients) < 0.25f &&
           pitchEnable == o.pitchEnable &&
           std::abs(pitch - o.pitch) < 0.02f &&
           std::abs(formant - o.formant) < 0.02f &&
           preserveFormant == o.preserveFormant &&
           userMarkerSerial == o.userMarkerSerial &&
           sourceSerial == o.sourceSerial;
}

AudioProcessorValueTreeState::ParameterLayout ChronozAudioProcessor::createLayout() {
    std::vector<std::unique_ptr<RangedAudioParameter>> p;

    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { CzIds::dawSync, 1 }, "DAW Sync", true));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::targetBpm, 1 }, "Target BPM",
        NormalisableRange<float>(60.0f, 200.0f, 0.1f), 128.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return String(v, 1) + " BPM";
        })));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID { CzIds::bpmMode, 1 }, "Source BPM Mode", StringArray { "Auto", "Manual" }, 0));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::sourceBpm, 1 }, "Source BPM",
        NormalisableRange<float>(60.0f, 200.0f, 0.1f), 120.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return String(v, 1) + " BPM";
        })));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID { CzIds::bpmMult, 1 }, "Tempo Scale", StringArray { String::fromUTF8("\xc2\xbd\xc3\x97"), String::fromUTF8("1\xc3\x97"), String::fromUTF8("2\xc3\x97") }, 1));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID { CzIds::gridSnap, 1 }, "Grid Snap", StringArray { "Off", "1/4", "1/8", "1/16", "Auto" }, 4));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::tighten, 1 }, "Tighten",
        NormalisableRange<float>(0.0f, 100.0f, 1.0f), 100.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return String(roundToInt(v)) + "%";
        })));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::swing, 1 }, "Swing",
        NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return String(roundToInt(v)) + "%";
        })));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::phaseNudge, 1 }, "Phase Nudge",
        NormalisableRange<float>(-4.0f, 4.0f, 0.25f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            if (std::abs(v) < 0.01f) return String("0");
            return (v > 0.0f ? "+" : "") + String(v, 2) + " b";
        })));
    p.push_back(std::make_unique<AudioParameterChoice>(
        ParameterID { CzIds::engine, 1 }, "Engine", StringArray { "Vocal Pro", "Solo", "Complex" }, 0));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::transients, 1 }, "Transients",
        NormalisableRange<float>(0.0f, 100.0f, 1.0f), 85.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return String(roundToInt(v)) + "%";
        })));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { CzIds::pitchEnable, 1 }, "Pitch Shift Enable", false));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::pitch, 1 }, "Pitch",
        NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            if (std::abs(v) < 0.05f) return String("0.0 st");
            return (v > 0.0f ? "+" : "") + String(v, 1) + " st";
        })));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::formant, 1 }, "Formant",
        NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            if (std::abs(v) < 0.05f) return String("0.0 st");
            return (v > 0.0f ? "+" : "") + String(v, 1) + " st";
        })));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { CzIds::preserveFormant, 1 }, "Formant Lock", true));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { CzIds::metronome, 1 }, "Metronome", true));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::clickLevel, 1 }, "Click Level",
        NormalisableRange<float>(-24.0f, 0.0f, 0.5f), -8.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return String(v, 1) + " dB";
        })));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { CzIds::loop, 1 }, "Loop", true));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::output, 1 }, "Output",
        NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return (v > 0.05f ? "+" : "") + String(v, 1) + " dB";
        })));
    p.push_back(std::make_unique<AudioParameterBool>(ParameterID { CzIds::bypass, 1 }, "Bypass", false));

    return { p.begin(), p.end() };
}

ChronozAudioProcessor::ChronozAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", AudioChannelSet::stereo(), true)
                         .withOutput("Output", AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "CHRONOZ", createLayout()) {
    bypassParam_ = dynamic_cast<AudioParameterBool*>(apvts.getParameter(CzIds::bypass));
    presets_ = std::make_unique<cua::PresetManager>(
        apvts, chronoz::factoryPresets(), "CHRONOZ", "chronoz",
        StringArray { CzIds::bypass, CzIds::dawSync, CzIds::targetBpm, CzIds::metronome, CzIds::clickLevel, CzIds::loop, CzIds::output });
    startTimerHz(20);
}

ChronozAudioProcessor::~ChronozAudioProcessor() {
    stopTimer();
    if (loading_) loading_->cancelled.store(true);
    cancelWorker_.store(true, std::memory_order_release);
    if (worker_.joinable()) worker_.join();
    engine_.setClip(nullptr);
}

void ChronozAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    sampleRate_ = sampleRate > 0.0 ? sampleRate : 48000.0;
    engine_.prepare(sampleRate_, samplesPerBlock);
}

bool ChronozAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::stereo() && out != AudioChannelSet::mono()) return false;
    const auto in = layouts.getMainInputChannelSet();
    return in.isDisabled() || in == out;
}

double ChronozAudioProcessor::activeTargetBpm() const {
    const bool sync = rawParam(CzIds::dawSync)->load() > 0.5f;
    const double hb = hostBpm_.load(std::memory_order_relaxed);
    if (sync && hb >= 40.0 && hb <= 240.0) return hb;
    return (double) rawParam(CzIds::targetBpm)->load();
}

void ChronozAudioProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    ScopedNoDenormals noDenormals;
    const bool locked = licence.locked();
    const bool bypassed = locked || (bypassParam_ != nullptr && bypassParam_->get());

    chronoz::PlayParams p;
    p.bypassed = bypassed;
    p.dawSync = rawParam(CzIds::dawSync)->load() > 0.5f;
    p.loop = rawParam(CzIds::loop)->load() > 0.5f;
    p.metronomeOn = rawParam(CzIds::metronome)->load() > 0.5f;
    p.metronomeGain = Decibels::decibelsToGain(rawParam(CzIds::clickLevel)->load());
    p.outputGain = Decibels::decibelsToGain(rawParam(CzIds::output)->load());

    if (auto* ph = getPlayHead()) {
        if (auto pos = ph->getPosition()) {
            if (auto b = pos->getBpm(); b.hasValue() && *b >= 40.0 && *b <= 240.0) {
                hostBpm_.store(*b, std::memory_order_relaxed);
                p.hostBpm = *b;
            }
            p.hostPlaying = pos->getIsPlaying();
            if (auto ppq = pos->getPpqPosition(); ppq.hasValue()) p.hostPpq = *ppq;
        }
    }

    float* L = buffer.getNumChannels() > 0 ? buffer.getWritePointer(0) : nullptr;
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    inBlock_.store(true);
    engine_.process(L, R, buffer.getNumSamples(), p);
    inBlock_.store(false);
}

void ChronozAudioProcessor::processBlockBypassed(AudioBuffer<float>& buffer, MidiBuffer&) {
    const cua::OutputLevel::Scope outMeter { outLevel, buffer }; // footer LEDs
    ScopedNoDenormals noDenormals;
    chronoz::PlayParams p;
    p.bypassed = true;
    float* L = buffer.getNumChannels() > 0 ? buffer.getWritePointer(0) : nullptr;
    float* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer(1) : nullptr;
    engine_.process(L, R, buffer.getNumSamples(), p);
}

AudioProcessorEditor* ChronozAudioProcessor::createEditor() {
    return new ChronozEditor(*this);
}

void ChronozAudioProcessor::getStateInformation(MemoryBlock& destData) {
    auto state = apvts.copyState();
    presets_->storeInto(state);
    String path;
    std::vector<chronoz::WarpMarker> markers;
    {
        std::lock_guard<std::mutex> g(vocalMutex_);
        if (restorePending_) {
            path = restorePath_;
            markers = restoreMarkers_;
        } else if (loading_) {
            path = loading_->file.getFullPathName();
            markers = loading_->markers;
        } else {
            path = sourceFile_.getFullPathName();
            markers = userMarkers_;
        }
    }
    if (path.isNotEmpty()) state.setProperty("vocalPath", path, nullptr);
    else state.removeProperty("vocalPath", nullptr);

    ValueTree umTree("UserMarkers");
    for (const auto& m : markers) {
        ValueTree mt("M");
        mt.setProperty("srcSec", m.srcSec, nullptr);
        mt.setProperty("targetBeat", m.targetBeat, nullptr);
        umTree.addChild(mt, -1, nullptr);
    }
    state.addChild(umTree, -1, nullptr);

    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void ChronozAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts.state.getType())) return;
    auto state = ValueTree::fromXml(*xml);
    const String vocalPath = state.getProperty("vocalPath").toString();

    std::vector<chronoz::WarpMarker> loadedUserMarkers;
    if (auto umTree = state.getChildWithName("UserMarkers"); umTree.isValid()) {
        for (int i = 0; i < umTree.getNumChildren(); ++i) {
            auto mt = umTree.getChild(i);
            loadedUserMarkers.push_back({ (double) mt.getProperty("srcSec"), (double) mt.getProperty("targetBeat"), true, true });
        }
        state.removeChild(umTree, nullptr);
    }

    apvts.replaceState(state);
    cua::restoreExactParameterValues(apvts, state);
    presets_->restoreFromState(state);

    int gen;
    {
        std::lock_guard<std::mutex> g(vocalMutex_);
        restorePending_ = true;
        gen = ++restoreGen_;
        restorePath_ = vocalPath;
        restoreMarkers_ = std::move(loadedUserMarkers);
    }
    auto restore = [self = WeakReference<ChronozAudioProcessor>(this), gen] {
        auto* p = self.get();
        if (p == nullptr) return;
        std::lock_guard<std::mutex> g(p->vocalMutex_);
        if (gen != p->restoreGen_) return; // a newer restore or manual selection won
        p->restoreVocal(p->restorePath_, std::move(p->restoreMarkers_));
        p->restorePending_ = false;
    };
    if (MessageManager::existsAndIsCurrentThread()) restore();
    else MessageManager::callAsync(restore);
}

void ChronozAudioProcessor::restoreVocal(const String& path, std::vector<chronoz::WarpMarker> markers) {
    clearVocal();
    sourceFile_ = path.isNotEmpty() ? File(path) : File();
    userMarkers_ = std::move(markers);
    ++userMarkerSerial_;
    error_.clear();
    if (path.isNotEmpty()) startLoading(sourceFile_, userMarkers_);
    else stateChanged.sendChangeMessage();
}

void ChronozAudioProcessor::clearVocal() {
    if (loading_) loading_->cancelled.store(true);
    loading_.reset();
    cancelWorker_.store(true, std::memory_order_release);
    resultReady_.store(false, std::memory_order_release);
    sourceAudio_.reset();
    ++sourceSerial_;
    pendingFullAnalysis_ = false;
    engine_.setClip(nullptr);
    if (activeClip_ != nullptr) retiredClips_.push_back(std::move(activeClip_)); // freed by the timer once no block runs
    analysis_ = {};
    const int serial = display_.serial;
    display_ = {};
    display_.serial = serial + 1;
}

ChronozAudioProcessor::RenderKey ChronozAudioProcessor::currentRenderKey() const {
    RenderKey k;
    k.targetBpm = activeTargetBpm();
    k.bpmMode = roundToInt(rawParam(CzIds::bpmMode)->load());
    k.sourceBpm = (double) rawParam(CzIds::sourceBpm)->load();
    k.bpmMult = roundToInt(rawParam(CzIds::bpmMult)->load());
    k.gridSnap = roundToInt(rawParam(CzIds::gridSnap)->load());
    k.tighten = rawParam(CzIds::tighten)->load();
    k.swing = rawParam(CzIds::swing)->load();
    k.phaseNudge = rawParam(CzIds::phaseNudge)->load();
    k.engine = roundToInt(rawParam(CzIds::engine)->load());
    k.transients = rawParam(CzIds::transients)->load();
    k.pitchEnable = rawParam(CzIds::pitchEnable)->load() > 0.5f;
    k.pitch = k.pitchEnable ? rawParam(CzIds::pitch)->load() : 0.0f;
    k.formant = k.pitchEnable ? rawParam(CzIds::formant)->load() : 0.0f;
    k.preserveFormant = rawParam(CzIds::preserveFormant)->load() > 0.5f;
    k.userMarkerSerial = userMarkerSerial_;
    k.sourceSerial = sourceSerial_;
    return k;
}

chronoz::AnalysisConfig ChronozAudioProcessor::readAnalysisConfig() const {
    chronoz::AnalysisConfig c;
    const int mode = roundToInt(rawParam(CzIds::bpmMode)->load());
    if (mode == 1) c.bpmOverride = (double) rawParam(CzIds::sourceBpm)->load();
    c.bpmHint = chronoz::parseBpmHintFromFilename(sourceFile_.getFileName().toStdString());
    c.bpmMultiplier = multForIndex(roundToInt(rawParam(CzIds::bpmMult)->load()));
    c.phaseOffsetBeats = (double) rawParam(CzIds::phaseNudge)->load();
    c.gridSnap = (chronoz::GridSnap) jlimit(0, 4, roundToInt(rawParam(CzIds::gridSnap)->load()));
    c.tighten = rawParam(CzIds::tighten)->load() * 0.01f;
    c.swing = rawParam(CzIds::swing)->load() * 0.01f;
    return c;
}

chronoz::StretchConfig ChronozAudioProcessor::readStretchConfig() const {
    chronoz::StretchConfig c;
    c.engine = (chronoz::StretchEngine) jlimit(0, 2, roundToInt(rawParam(CzIds::engine)->load()));
    c.targetBpm = activeTargetBpm();
    const bool pitchOn = rawParam(CzIds::pitchEnable)->load() > 0.5f;
    c.pitchSemitones = pitchOn ? rawParam(CzIds::pitch)->load() : 0.0f;
    c.formantShift = pitchOn ? rawParam(CzIds::formant)->load() : 0.0f;
    c.preserveFormants = rawParam(CzIds::preserveFormant)->load() > 0.5f;
    c.transientPreservation = rawParam(CzIds::transients)->load() * 0.01f;
    c.trimToExactBars = true;
    return c;
}

void ChronozAudioProcessor::Load::decode() {
    if (cancelled.load()) return;
    if (!file.existsAsFile()) { error = "Missing: " + file.getFileName(); return; }
    AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader || reader->numChannels == 0 || !(reader->sampleRate > 0 && reader->sampleRate <= 768000)
        || reader->lengthInSamples <= 0) {
        error = "Could not decode audio file";
        return;
    }
    const int n = (int) jmin<int64>(reader->lengthInSamples, std::llround(kMaxVocalSeconds * reader->sampleRate));
    auto decoded = std::make_shared<chronoz::AudioData>();
    decoded->sampleRate = reader->sampleRate;
    decoded->left.resize((size_t) n);
    decoded->right.resize((size_t) n);
    float* channels[] = { decoded->left.data(), decoded->right.data() };
    AudioBuffer<float> buffer(channels, 2, n);
    for (int start = 0; start < n; start += 32768) {
        if (cancelled.load()) return;
        if (!reader->read(&buffer, start, jmin(32768, n - start), start, true, true)) {
            error = "Failed reading audio samples";
            return;
        }
    }
    audio = std::move(decoded);
}

void ChronozAudioProcessor::loadVocalFile(const File& file, std::vector<chronoz::WarpMarker> markers) {
    std::lock_guard<std::mutex> g(vocalMutex_);
    ++restoreGen_;
    restorePending_ = false;
    startLoading(file, std::move(markers));
}

void ChronozAudioProcessor::startLoading(const File& file, std::vector<chronoz::WarpMarker> markers) {
    if (loading_) loading_->cancelled.store(true);
    if (!decoder_) decoder_ = std::make_unique<ThreadPool>(1);
    loading_ = std::make_shared<Load>();
    loading_->file = file;
    loading_->markers = std::move(markers);
    error_.clear();
    decoder_->addJob([job = loading_] {
        try { job->decode(); }
        catch (...) { job->error = "Could not load this vocal"; }
        job->done.store(true, std::memory_order_release);
    });
    stateChanged.sendChangeMessage();
}

void ChronozAudioProcessor::finishLoading() {
    if (!loading_->audio) {
        error_ = loading_->error;
        std::lock_guard<std::mutex> g(vocalMutex_);
        loading_.reset(); // a failed manual import keeps the previous vocal
        stateChanged.sendChangeMessage();
        return;
    }
    if (busy_.load(std::memory_order_acquire)) {
        cancelWorker_.store(true, std::memory_order_release);
        return; // never join an active warp on the message thread
    }
    sourceAudio_ = std::move(loading_->audio);
    {
        std::lock_guard<std::mutex> g(vocalMutex_);
        sourceFile_ = loading_->file;
        userMarkers_ = std::move(loading_->markers);
        loading_.reset();
    }
    ++sourceSerial_;
    ++userMarkerSerial_;
    pendingFullAnalysis_ = true;
    lastSeenKey_ = currentRenderKey();
    startBackgroundWarp(lastSeenKey_, true);
    stateChanged.sendChangeMessage();
}

void ChronozAudioProcessor::moveMarker(int index, double newTargetBeat) {
    if (index < 0 || index >= (int) analysis_.markers.size()) return;
    auto m = analysis_.markers[(size_t) index];
    m.targetBeat = std::max(0.0, newTargetBeat);
    m.locked = true;
    m.userEdited = true;

    // Update existing user marker if close in srcSec, else add
    std::lock_guard<std::mutex> g(vocalMutex_);
    bool updated = false;
    for (auto& um : userMarkers_) {
        if (std::abs(um.srcSec - m.srcSec) < 0.08) {
            um.targetBeat = m.targetBeat;
            updated = true;
            break;
        }
    }
    if (!updated) userMarkers_.push_back(m);
    ++userMarkerSerial_;
    debounceTicks_ = 1;
}

void ChronozAudioProcessor::addMarkerAtBeat(double beat) {
    if (!hasVocal() || analysis_.markers.size() < 2) return;
    chronoz::WarpMap map(analysis_.markers, activeTargetBpm(), sourceAudio_->sampleRate, sourceAudio_->durationSeconds());
    const double srcSec = map.srcSecForOutBeat(std::max(0.0, beat));
    std::lock_guard<std::mutex> g(vocalMutex_);
    userMarkers_.push_back({ srcSec, std::max(0.0, beat), true, true });
    ++userMarkerSerial_;
    debounceTicks_ = 1;
}

void ChronozAudioProcessor::removeMarker(int index) {
    if (index <= 0 || index >= (int) analysis_.markers.size() - 1) return;
    const double srcSec = analysis_.markers[(size_t) index].srcSec;
    std::lock_guard<std::mutex> g(vocalMutex_);
    userMarkers_.erase(std::remove_if(userMarkers_.begin(), userMarkers_.end(),
                                      [srcSec](const chronoz::WarpMarker& m) { return std::abs(m.srcSec - srcSec) < 0.08; }),
                       userMarkers_.end());
    ++userMarkerSerial_;
    debounceTicks_ = 1;
}

void ChronozAudioProcessor::resetUserMarkers() {
    if (userMarkers_.empty()) return;
    std::lock_guard<std::mutex> g(vocalMutex_);
    userMarkers_.clear();
    ++userMarkerSerial_;
    debounceTicks_ = 1;
}

void ChronozAudioProcessor::nudgePhase(double deltaBeats) {
    if (auto* param = apvts.getParameter(CzIds::phaseNudge)) {
        const float cur = rawParam(CzIds::phaseNudge)->load();
        const float next = jlimit(-4.0f, 4.0f, cur + (float) deltaBeats);
        param->setValueNotifyingHost(param->convertTo0to1(next));
    }
}

void ChronozAudioProcessor::startBackgroundWarp(const RenderKey& key, bool fullAnalysis) {
    if (!hasVocal()) return;

    // Cancel any in-flight render cleanly
    cancelWorker_.store(true, std::memory_order_release);
    if (worker_.joinable()) worker_.join();
    cancelWorker_.store(false, std::memory_order_release);
    resultReady_.store(false, std::memory_order_release);
    busy_.store(true, std::memory_order_release);

    auto audioCopy = sourceAudio_;
    auto prevAnalysis = analysis_;
    auto aCfg = readAnalysisConfig();
    auto sCfg = readStretchConfig();
    auto userCopy = userMarkers_;
    const int nextSerial = display_.serial + 1;

    lastRenderedKey_ = key;

    worker_ = std::thread([this, audioCopy, prevAnalysis, aCfg, sCfg, userCopy, fullAnalysis, nextSerial]() mutable {
        try { // an exception escaping this thread would take the whole host down
        chronoz::AnalysisResult res = prevAnalysis;
        if (fullAnalysis || res.noveltyCurve.empty()) {
            res = chronoz::analyzeVocal(*audioCopy, aCfg);
            if (!userCopy.empty()) chronoz::rebuildWarpMarkers(*audioCopy, res, aCfg, userCopy);
        } else {
            chronoz::rebuildWarpMarkers(*audioCopy, res, aCfg, userCopy);
        }

        if (cancelWorker_.load(std::memory_order_relaxed)) {
            busy_.store(false, std::memory_order_release);
            return;
        }

        auto warped = chronoz::stretchVocal(*audioCopy, res.markers, res.totalBeats, sCfg, &cancelWorker_);
        if (cancelWorker_.load(std::memory_order_relaxed) || warped.empty()) {
            busy_.store(false, std::memory_order_release);
            return;
        }

        auto clip = std::make_unique<chronoz::WarpedClip>();
        clip->audio = std::move(warped);
        clip->bpm = sCfg.targetBpm;
        clip->totalBeats = res.totalBeats;
        clip->serial = nextSerial;

        {
            std::lock_guard<std::mutex> lock(resultMutex_);
            pendingClip_ = std::move(clip);
            pendingAnalysis_ = std::move(res);
            pendingError_.clear();
        }
        } catch (...) {
            std::lock_guard<std::mutex> lock(resultMutex_);
            pendingClip_.reset();
            pendingError_ = "Not enough memory to warp this vocal";
        }
        resultReady_.store(true, std::memory_order_release);
        busy_.store(false, std::memory_order_release);
    });
}

void ChronozAudioProcessor::installCompletedClip() {
    std::unique_ptr<chronoz::WarpedClip> newClip;
    chronoz::AnalysisResult newAnalysis;
    {
        std::lock_guard<std::mutex> lock(resultMutex_);
        newClip = std::move(pendingClip_);
        newAnalysis = std::move(pendingAnalysis_);
        error_ = pendingError_;
    }
    stateChanged.sendChangeMessage();
    if (newClip == nullptr) return;
    pendingFullAnalysis_ = false;

    if (activeClip_ != nullptr) retiredClips_.push_back(std::move(activeClip_));
    activeClip_ = std::move(newClip);
    engine_.setClip(activeClip_.get());
    analysis_ = std::move(newAnalysis);

    updateDisplayFrom(*activeClip_, analysis_);
}

void ChronozAudioProcessor::updateDisplayFrom(const chronoz::WarpedClip& clip, const chronoz::AnalysisResult& analysis) {
    const int n = clip.audio.numSamples();
    const int bins = jlimit(1200, 16384, n > 0 ? jmax(1200, (int) std::ceil(clip.totalBeats * 128.0)) : 1200);
    display_.waveLo.assign((size_t) bins, 0.0f);
    display_.waveHi.assign((size_t) bins, 0.0f);
    if (n > 0) {
        for (int b = 0; b < bins; ++b) {
            const int i0 = (int) ((int64) b * n / bins);
            const int i1 = std::max(i0 + 1, (int) ((int64) (b + 1) * n / bins));
            float lo = 0.0f, hi = 0.0f;
            for (int i = i0; i < i1 && i < n; ++i) {
                const float s = 0.5f * (clip.audio.left[(size_t) i] + clip.audio.right[(size_t) i]);
                if (s < lo) lo = s;
                if (s > hi) hi = s;
            }
            display_.waveLo[(size_t) b] = lo;
            display_.waveHi[(size_t) b] = hi;
        }
    }

    display_.markers = analysis.markers;
    display_.onsetBeats.clear();
    if (sourceAudio_ != nullptr && analysis.markers.size() >= 2) {
        chronoz::WarpMap map(analysis.markers, clip.bpm, clip.audio.sampleRate, sourceAudio_->durationSeconds());
        for (const auto& o : analysis.onsets) {
            if (o.strength >= 0.28) {
                const double b = map.outBeatForSrcSec(o.pCenterSec);
                if (b >= 0.0 && b <= clip.totalBeats) display_.onsetBeats.push_back(b);
            }
        }
    }

    display_.detectedBpm = analysis.detectedBpm;
    display_.effectiveSourceBpm = analysis.effectiveSourceBpm;
    display_.targetBpm = clip.bpm;
    display_.confidence = analysis.confidence;
    display_.totalBeats = clip.totalBeats;
    display_.preErrMs = analysis.preWarpAvgErrorMs;
    display_.postErrMs = analysis.postWarpAvgErrorMs;
    display_.serial = clip.serial;
}

void ChronozAudioProcessor::timerCallback() {
    if (loading_ && loading_->done.load(std::memory_order_acquire)) finishLoading();
    if (resultReady_.exchange(false, std::memory_order_acquire) && hasVocal()) {
        installCompletedClip();
    }
    if (!retiredClips_.empty() && !inBlock_.load()) retiredClips_.clear(); // tens of MB each

    if (loading_ || !hasVocal()) return;

    const auto key = currentRenderKey();
    if (key != lastSeenKey_) {
        lastSeenKey_ = key;
        debounceTicks_ = 2; // ~100ms debounce while dragging sliders
    } else if (debounceTicks_ > 0) {
        --debounceTicks_;
        if (debounceTicks_ == 0 && key != lastRenderedKey_) {
            if (busy_.load()) { // ask the running render to stop and look again: joining it here would freeze the host's UI
                cancelWorker_.store(true, std::memory_order_release);
                lastRenderedKey_ = {}; // that render is lost, so going back to its settings must start it again
                debounceTicks_ = 1;
            } else {
                startBackgroundWarp(key, pendingFullAnalysis_);
            }
        }
    }
}

static File writeWarpedWav(const File& dest, chronoz::AudioData& audio, cua::WavDestination mode) {
    if (audio.empty() || audio.left.size() != audio.right.size()) return {};
    float* channels[] = { audio.left.data(), audio.right.data() };
    const AudioBuffer<float> view(channels, 2, audio.numSamples());
    return cua::exportStereoWav(dest, view, audio.sampleRate, mode);
}

bool ChronozAudioProcessor::saveWarpedWavTo(const File& dest) {
    return activeClip_ && writeWarpedWav(dest, activeClip_->audio, cua::WavDestination::explicitSave) != File();
}

File ChronozAudioProcessor::exportWarpedWav() {
    if (activeClip_ == nullptr || activeClip_->audio.empty()) return {};
    const auto dir = File::getSpecialLocation(File::userMusicDirectory)
                         .getChildFile("Chained Up Audio")
                         .getChildFile("CHRONOZ");
    dir.createDirectory();
    const String base = sourceFile_.getFileNameWithoutExtension().isNotEmpty()
        ? sourceFile_.getFileNameWithoutExtension() : "vocal";
    const String bpmStr = String(roundToInt(activeClip_->bpm));
    const File out = dir.getChildFile(base + "_" + bpmStr + "bpm_chronoz.wav");
    return writeWarpedWav(out, activeClip_->audio, cua::WavDestination::newTake);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new ChronozAudioProcessor();
}
