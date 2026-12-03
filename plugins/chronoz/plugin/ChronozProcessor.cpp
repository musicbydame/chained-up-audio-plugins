#include "ChronozProcessor.h"
#include "ChronozEditor.h"
#include "ChronozPresets.h"
#include "ChainedUpState.h"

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
            return String(roundToInt(v)) + " %";
        })));
    p.push_back(std::make_unique<AudioParameterFloat>(
        ParameterID { CzIds::swing, 1 }, "Swing",
        NormalisableRange<float>(0.0f, 100.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) {
            return String(roundToInt(v)) + " %";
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
            return String(roundToInt(v)) + " %";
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
    formatManager_.registerBasicFormats();
    startTimerHz(20);
}

ChronozAudioProcessor::~ChronozAudioProcessor() {
    stopTimer();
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
    const bool sync = apvts.getRawParameterValue(CzIds::dawSync)->load() > 0.5f;
    const double hb = hostBpm_.load(std::memory_order_relaxed);
    if (sync && hb >= 40.0 && hb <= 240.0) return hb;
    return (double) apvts.getRawParameterValue(CzIds::targetBpm)->load();
}

void ChronozAudioProcessor::processBlock(AudioBuffer<float>& buffer, MidiBuffer&) {
    ScopedNoDenormals noDenormals;
    const bool locked = licence.locked();
    const bool bypassed = locked || (bypassParam_ != nullptr && bypassParam_->get());

    chronoz::PlayParams p;
    p.bypassed = bypassed;
    p.dawSync = apvts.getRawParameterValue(CzIds::dawSync)->load() > 0.5f;
    p.loop = apvts.getRawParameterValue(CzIds::loop)->load() > 0.5f;
    p.metronomeOn = apvts.getRawParameterValue(CzIds::metronome)->load() > 0.5f;
    p.metronomeGain = Decibels::decibelsToGain(apvts.getRawParameterValue(CzIds::clickLevel)->load());
    p.outputGain = Decibels::decibelsToGain(apvts.getRawParameterValue(CzIds::output)->load());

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
    engine_.process(L, R, buffer.getNumSamples(), p);
}

void ChronozAudioProcessor::processBlockBypassed(AudioBuffer<float>& buffer, MidiBuffer&) {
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
    if (sourceFile_.existsAsFile()) state.setProperty("vocalPath", sourceFile_.getFullPathName(), nullptr);

    ValueTree umTree("UserMarkers");
    for (const auto& m : userMarkers_) {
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

    userMarkers_ = std::move(loadedUserMarkers);
    ++userMarkerSerial_;

    if (vocalPath.isNotEmpty()) {
        File f(vocalPath);
        if (f.existsAsFile()) loadVocalFile(f);
    }
}

ChronozAudioProcessor::RenderKey ChronozAudioProcessor::currentRenderKey() const {
    RenderKey k;
    k.targetBpm = activeTargetBpm();
    k.bpmMode = roundToInt(apvts.getRawParameterValue(CzIds::bpmMode)->load());
    k.sourceBpm = (double) apvts.getRawParameterValue(CzIds::sourceBpm)->load();
    k.bpmMult = roundToInt(apvts.getRawParameterValue(CzIds::bpmMult)->load());
    k.gridSnap = roundToInt(apvts.getRawParameterValue(CzIds::gridSnap)->load());
    k.tighten = apvts.getRawParameterValue(CzIds::tighten)->load();
    k.swing = apvts.getRawParameterValue(CzIds::swing)->load();
    k.phaseNudge = apvts.getRawParameterValue(CzIds::phaseNudge)->load();
    k.engine = roundToInt(apvts.getRawParameterValue(CzIds::engine)->load());
    k.transients = apvts.getRawParameterValue(CzIds::transients)->load();
    k.pitchEnable = apvts.getRawParameterValue(CzIds::pitchEnable)->load() > 0.5f;
    k.pitch = k.pitchEnable ? apvts.getRawParameterValue(CzIds::pitch)->load() : 0.0f;
    k.formant = k.pitchEnable ? apvts.getRawParameterValue(CzIds::formant)->load() : 0.0f;
    k.preserveFormant = apvts.getRawParameterValue(CzIds::preserveFormant)->load() > 0.5f;
    k.userMarkerSerial = userMarkerSerial_;
    k.sourceSerial = sourceSerial_;
    return k;
}

chronoz::AnalysisConfig ChronozAudioProcessor::readAnalysisConfig() const {
    chronoz::AnalysisConfig c;
    const int mode = roundToInt(apvts.getRawParameterValue(CzIds::bpmMode)->load());
    if (mode == 1) c.bpmOverride = (double) apvts.getRawParameterValue(CzIds::sourceBpm)->load();
    c.bpmHint = chronoz::parseBpmHintFromFilename(sourceFile_.getFileName().toStdString());
    c.bpmMultiplier = multForIndex(roundToInt(apvts.getRawParameterValue(CzIds::bpmMult)->load()));
    c.phaseOffsetBeats = (double) apvts.getRawParameterValue(CzIds::phaseNudge)->load();
    c.gridSnap = (chronoz::GridSnap) jlimit(0, 4, roundToInt(apvts.getRawParameterValue(CzIds::gridSnap)->load()));
    c.tighten = apvts.getRawParameterValue(CzIds::tighten)->load() * 0.01f;
    c.swing = apvts.getRawParameterValue(CzIds::swing)->load() * 0.01f;
    return c;
}

chronoz::StretchConfig ChronozAudioProcessor::readStretchConfig() const {
    chronoz::StretchConfig c;
    c.engine = (chronoz::StretchEngine) jlimit(0, 2, roundToInt(apvts.getRawParameterValue(CzIds::engine)->load()));
    c.targetBpm = activeTargetBpm();
    const bool pitchOn = apvts.getRawParameterValue(CzIds::pitchEnable)->load() > 0.5f;
    c.pitchSemitones = pitchOn ? apvts.getRawParameterValue(CzIds::pitch)->load() : 0.0f;
    c.formantShift = pitchOn ? apvts.getRawParameterValue(CzIds::formant)->load() : 0.0f;
    c.preserveFormants = apvts.getRawParameterValue(CzIds::preserveFormant)->load() > 0.5f;
    c.transientPreservation = apvts.getRawParameterValue(CzIds::transients)->load() * 0.01f;
    c.trimToExactBars = true;
    return c;
}

void ChronozAudioProcessor::loadVocalFile(const File& file) {
    error_.clear();
    if (!file.existsAsFile()) {
        error_ = "File not found";
        stateChanged.sendChangeMessage();
        return;
    }

    std::unique_ptr<AudioFormatReader> reader(formatManager_.createReaderFor(file));
    if (reader == nullptr || reader->sampleRate <= 0.0 || reader->lengthInSamples <= 0) {
        error_ = "Could not decode audio file";
        stateChanged.sendChangeMessage();
        return;
    }

    const int64 maxSamples = (int64) std::llround(kMaxVocalSeconds * reader->sampleRate);
    const int numSamples = (int) jmin<int64>(reader->lengthInSamples, maxSamples);

    AudioBuffer<float> buf((int) jmax<unsigned int>(1, reader->numChannels), numSamples);
    if (!reader->read(&buf, 0, numSamples, 0, true, true)) {
        error_ = "Failed reading audio samples";
        stateChanged.sendChangeMessage();
        return;
    }

    auto audio = std::make_shared<chronoz::AudioData>();
    audio->sampleRate = reader->sampleRate;
    audio->left.assign(buf.getReadPointer(0), buf.getReadPointer(0) + numSamples);
    if (buf.getNumChannels() > 1) {
        audio->right.assign(buf.getReadPointer(1), buf.getReadPointer(1) + numSamples);
    } else {
        audio->right = audio->left;
    }

    sourceFile_ = file;
    sourceAudio_ = std::move(audio);
    userMarkers_.clear();
    ++sourceSerial_;
    ++userMarkerSerial_;
    pendingFullAnalysis_ = true;

    const auto key = currentRenderKey();
    lastSeenKey_ = key;
    startBackgroundWarp(key, true);
    stateChanged.sendChangeMessage();
}

void ChronozAudioProcessor::moveMarker(int index, double newTargetBeat) {
    if (index < 0 || index >= (int) analysis_.markers.size()) return;
    auto m = analysis_.markers[(size_t) index];
    m.targetBeat = std::max(0.0, newTargetBeat);
    m.locked = true;
    m.userEdited = true;

    // Update existing user marker if close in srcSec, else add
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
    userMarkers_.push_back({ srcSec, std::max(0.0, beat), true, true });
    ++userMarkerSerial_;
    debounceTicks_ = 1;
}

void ChronozAudioProcessor::removeMarker(int index) {
    if (index <= 0 || index >= (int) analysis_.markers.size() - 1) return;
    const double srcSec = analysis_.markers[(size_t) index].srcSec;
    userMarkers_.erase(std::remove_if(userMarkers_.begin(), userMarkers_.end(),
                                      [srcSec](const chronoz::WarpMarker& m) { return std::abs(m.srcSec - srcSec) < 0.08; }),
                       userMarkers_.end());
    ++userMarkerSerial_;
    debounceTicks_ = 1;
}

void ChronozAudioProcessor::resetUserMarkers() {
    if (userMarkers_.empty()) return;
    userMarkers_.clear();
    ++userMarkerSerial_;
    debounceTicks_ = 1;
}

void ChronozAudioProcessor::nudgePhase(double deltaBeats) {
    if (auto* param = apvts.getParameter(CzIds::phaseNudge)) {
        const float cur = apvts.getRawParameterValue(CzIds::phaseNudge)->load();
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
    pendingFullAnalysis_ = false;

    worker_ = std::thread([this, audioCopy, prevAnalysis, aCfg, sCfg, userCopy, fullAnalysis, nextSerial]() mutable {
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
    }
    if (newClip == nullptr) return;

    if (activeClip_ != nullptr) retiredClips_.push_back(std::move(activeClip_));
    activeClip_ = std::move(newClip);
    engine_.setClip(activeClip_.get());
    analysis_ = std::move(newAnalysis);

    // Keep retired list small (audio thread finishes any block in <20ms)
    if (retiredClips_.size() > 4) retiredClips_.erase(retiredClips_.begin());

    updateDisplayFrom(*activeClip_, analysis_);
    stateChanged.sendChangeMessage();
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
    if (resultReady_.exchange(false, std::memory_order_acquire)) {
        installCompletedClip();
    }

    if (!hasVocal()) return;

    const auto key = currentRenderKey();
    if (key != lastSeenKey_) {
        lastSeenKey_ = key;
        debounceTicks_ = 2; // ~100ms debounce while dragging sliders
    } else if (debounceTicks_ > 0) {
        --debounceTicks_;
        if (debounceTicks_ == 0 && key != lastRenderedKey_) {
            startBackgroundWarp(key, pendingFullAnalysis_);
        }
    }
}

bool ChronozAudioProcessor::saveWarpedWavTo(const File& dest) {
    if (activeClip_ == nullptr || activeClip_->audio.empty()) return false;
    const auto& a = activeClip_->audio;
    const int n = a.numSamples();
    AudioBuffer<float> buf(2, n);
    std::memcpy(buf.getWritePointer(0), a.left.data(), (size_t) n * sizeof(float));
    std::memcpy(buf.getWritePointer(1), a.right.data(), (size_t) n * sizeof(float));

    dest.getParentDirectory().createDirectory();
    dest.deleteFile();
    WavAudioFormat wav;
    std::unique_ptr<OutputStream> os(dest.createOutputStream());
    if (os == nullptr) return false;
    std::unique_ptr<AudioFormatWriter> w(wav.createWriterFor(
        os, AudioFormatWriterOptions().withSampleRate(a.sampleRate).withNumChannels(2).withBitsPerSample(24)));
    if (w == nullptr) return false;
    return w->writeFromAudioSampleBuffer(buf, 0, n);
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
    return saveWarpedWavTo(out) ? out : File();
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new ChronozAudioProcessor();
}
