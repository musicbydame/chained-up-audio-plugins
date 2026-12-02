#include "SeizmicProcessor.h"
#include "SeizmicEditor.h"
#include "SeizmicPresets.h"
#include "ChainedUpState.h"
#include "Rng.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

constexpr const char* kExportSubfolder = "Chained Up Audio/SEIZMIC";

// Undoable action for in-grid note editing (lock, add, drag pitch, drag length, delete, slide, clear).
class KeptNotesUndoAction : public juce::UndoableAction {
public:
    KeptNotesUndoAction(SeizmicAudioProcessor& p,
                        std::vector<seizmic::KeptNote> beforeState,
                        std::vector<seizmic::KeptNote> afterState)
        : proc(p), before(std::move(beforeState)), after(std::move(afterState)) {}

    bool perform() override {
        proc.applyKeptNotesInternal(after);
        return true;
    }

    bool undo() override {
        proc.applyKeptNotesInternal(before);
        return true;
    }

    int getSizeInUnits() override { return 16; }

private:
    SeizmicAudioProcessor& proc;
    std::vector<seizmic::KeptNote> before, after;
};

// Undoable action for seed rolls / manual seed edits (also preserves keptNotes).
class SeedUndoAction : public juce::UndoableAction {
public:
    SeedUndoAction(SeizmicAudioProcessor& p,
                   uint32_t oldSeed, std::vector<seizmic::KeptNote> oldKept,
                   uint32_t newSeed, std::vector<seizmic::KeptNote> newKept)
        : proc(p), s0(oldSeed), k0(std::move(oldKept)), s1(newSeed), k1(std::move(newKept)) {}

    bool perform() override {
        proc.applySeedAndKeptInternal(s1, k1);
        return true;
    }

    bool undo() override {
        proc.applySeedAndKeptInternal(s0, k0);
        return true;
    }

    int getSizeInUnits() override { return 16; }

private:
    SeizmicAudioProcessor& proc;
    uint32_t s0, s1;
    std::vector<seizmic::KeptNote> k0, k1;
};

juce::String serializeImportedClip(const seizmic::ImportedClip& clip) {
    if (!clip.valid()) return {};
    juce::String out;
    out << clip.bars << "|" << clip.detectedKey << "|" << seizmic::scaleId(clip.detectedScale)
        << "|" << clip.detectedBaseOctave << "|";
    for (size_t i = 0; i < clip.notes.size(); ++i) {
        const auto& n = clip.notes[i];
        if (i > 0) out << ";";
        out << n.step << "," << n.midi << "," << juce::String(n.lengthBeats, 4) << ","
            << juce::String(n.velocity, 3) << "," << (n.slide ? 1 : 0);
    }
    return out;
}

seizmic::ImportedClip deserializeImportedClip(const juce::String& text) {
    seizmic::ImportedClip clip;
    if (text.trim().isEmpty()) return clip;
    juce::StringArray header;
    header.addTokens(text, "|", "");
    if (header.size() < 5) return clip;
    clip.bars = header[0].getIntValue();
    if (clip.bars != 1 && clip.bars != 2 && clip.bars != 4) clip.bars = 2;
    clip.detectedKey = seizmic::wrap12(header[1].getIntValue());
    clip.detectedScale = seizmic::scaleFromId(header[2].toStdString(), seizmic::Scale::Minor);
    clip.detectedBaseOctave = juce::jlimit(24, 72, header[3].getIntValue());

    juce::StringArray toks;
    toks.addTokens(header[4], ";", "");
    for (const auto& t : toks) {
        juce::StringArray p;
        p.addTokens(t, ",", "");
        if (p.size() < 5) continue;
        seizmic::BassNote n;
        n.step = juce::jlimit(0, 63, p[0].getIntValue());
        n.startBeat = n.step * 0.25;
        n.midi = juce::jlimit(0, 127, p[1].getIntValue());
        n.lengthBeats = juce::jlimit(0.05, 4.0, p[2].getDoubleValue());
        n.velocity = juce::jlimit(0.05f, 1.0f, p[3].getFloatValue());
        n.slide = p[4].getIntValue() != 0;
        clip.notes.push_back(n);
    }
    return clip;
}

void hashCombine(uint64_t& h, uint64_t v) {
    h ^= v + 0x9e3779b97f4a7c15ULL + (h << 6) + (h >> 2);
}

} // namespace

// ------------------------------------------------------------------------------------ setup

juce::AudioProcessor::BusesProperties SeizmicAudioProcessor::makeBusesProperties() {
    if constexpr (seizmic::kCaps.isAuMidiFx) {
        // Logic Pro AU MIDI Processor (aumi): strictly zero audio buses.
        return BusesProperties();
    } else {
        // Main Instrument & Ableton VST3 FX (dummy silent stereo out bus).
        return BusesProperties().withOutput("Output", juce::AudioChannelSet::stereo(), true);
    }
}

juce::AudioProcessorValueTreeState::ParameterLayout SeizmicAudioProcessor::createLayout() {
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> p;

    juce::StringArray styleNames;
    for (int i = 0; i < (int) seizmic::Style::Count; ++i)
        styleNames.add(seizmic::styleInfo((seizmic::Style) i).name);
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(GzIds::style, 1), "Style", styleNames, 0));

    auto pctFmt = [](float v, int) { return juce::String(juce::roundToInt(v)) + "%"; };
    auto pctRange = juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f);

    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID(GzIds::density, 1), "Density", pctRange, 50.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctFmt)));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID(GzIds::length, 1), "Length", pctRange, 35.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctFmt)));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID(GzIds::slide, 1), "Slide", pctRange, 25.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctFmt)));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID(GzIds::swing, 1), "Swing", pctRange, 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctFmt)));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID(GzIds::vary, 1), "Vary", pctRange, 35.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctFmt)));

    juce::StringArray keyNames;
    for (int k = 0; k < 12; ++k) keyNames.add(seizmic::keyName(k));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(GzIds::key, 1), "Key", keyNames, 5)); // Default F (classic house bass key)

    juce::StringArray scaleNames;
    for (int s = 0; s < (int) seizmic::Scale::Count; ++s)
        scaleNames.add(seizmic::scaleName((seizmic::Scale) s));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(GzIds::scale, 1), "Scale", scaleNames, 0)); // Minor

    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(GzIds::octave, 1), "Octave", juce::StringArray { "C1", "C2", "C3" }, 1)); // Ableton C2 = 48
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(GzIds::dragOctave, 1), "Drag Octave", juce::StringArray { "C1", "C2", "C3" }, 1)); // Ableton C2 = 48
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(GzIds::range, 1), "Range", juce::StringArray { "1 OCT", "2 OCT", "3 OCT" }, 1)); // 2 OCT
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(GzIds::bars, 1), "Bars", juce::StringArray { "1 BAR", "2 BARS", "4 BARS" }, 1)); // 2 BARS

    juce::StringArray soundNames;
    for (int v = 0; v < (int) seizmic::BassVoice::Count; ++v)
        soundNames.add(seizmic::bassVoiceName((seizmic::BassVoice) v));
    p.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID(GzIds::sound, 1), "Sound", soundNames, 1)); // Tech Pluck

    p.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID(GzIds::drums, 1), "Drums", true));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID(GzIds::bassLevel, 1), "Bass Level", pctRange, 80.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctFmt)));
    p.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID(GzIds::drumsLevel, 1), "Drums Level", pctRange, 60.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctFmt)));
    p.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID(GzIds::bypass, 1), "Bypass", false));

    return { p.begin(), p.end() };
}

SeizmicAudioProcessor::SeizmicAudioProcessor(bool fxModeOverride)
    : AudioProcessor(makeBusesProperties()),
      apvts(*this, &undo, "SEIZMIC", createLayout()),
      fxMode(fxModeOverride) {
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(GzIds::bypass));
    presets = std::make_unique<cua::PresetManager>(
        apvts, seizmic::factoryPresets(), "SEIZMIC", "seizmicpreset",
        juce::StringArray {
            GzIds::bypass, GzIds::key, GzIds::scale, GzIds::dragOctave,
            GzIds::drums, GzIds::bassLevel, GzIds::drumsLevel
        });

    midiScratch.reserve(128);
    drumScratch.reserve(64);
    incomingMidiScratch.ensureSize(4096);

    lastParamSig = computeParamSignature();
    regenerateAndPublish();
    pushCurrentToHistory();

    if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
        startTimerHz(30);
}

SeizmicAudioProcessor::~SeizmicAudioProcessor() {
    stopTimer();
    live.store(nullptr, std::memory_order_release);
}

bool SeizmicAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    if constexpr (seizmic::kCaps.isAuMidiFx) {
        return layouts.getMainInputChannelSet().isDisabled()
            && layouts.getMainOutputChannelSet().isDisabled();
    } else {
        if (!layouts.getMainInputChannelSet().isDisabled())
            return false;
        const auto& out = layouts.getMainOutputChannelSet();
        return out == juce::AudioChannelSet::stereo() || out == juce::AudioChannelSet::mono();
    }
}

void SeizmicAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/) {
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    midiStream.prepare(fs);
    bassSynth.prepare(fs);
    drumGroove.prepare(fs);
    midiScratch.reserve(128);
    drumScratch.reserve(64);
    incomingMidiScratch.ensureSize(4096);
    previewBeat = 0.0;
    previewWasRunning = false;
}

// ------------------------------------------------------------------------------------ audio thread

void SeizmicAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    inBlock.store(true, std::memory_order_release);
    const int numSamples = buffer.getNumSamples();
    if constexpr (seizmic::kCaps.hasAudioOutBus) {
        if (buffer.getNumChannels() > 0) buffer.clear();
    }

    // Release any currently sounding generated notes cleanly without losing incoming manual MIDI.
    if (midiStream.activeCount() > 0) {
        midiScratch.clear();
        midiStream.process(nullptr, numSamples, 0.0, currentBpm.load(std::memory_order_relaxed), false, false, midiScratch, nullptr);
        for (const auto& ev : midiScratch) {
            if (!ev.isNoteOn)
                midiMessages.addEvent(juce::MidiMessage::noteOff(1, ev.midi), ev.sampleOffset);
        }
    }
    bassSynth.allNotesOff();
    previewWasRunning = false;
    shownBeat.store(-1.0, std::memory_order_release);
    inBlock.store(false, std::memory_order_release);
}

void SeizmicAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages) {
    if (licence.locked()) return processBlockBypassed(buffer, midiMessages); // not activated: behave as bypassed
    juce::ScopedNoDenormals noDenormals;

    if (bypassParam != nullptr && bypassParam->get()) {
        processBlockBypassed(buffer, midiMessages);
        return;
    }

    inBlock.store(true, std::memory_order_release);
    const int numSamples = buffer.getNumSamples();

    if constexpr (seizmic::kCaps.hasAudioOutBus) {
        if (buffer.getNumChannels() > 0) buffer.clear();
    }

    // Read host transport & tempo
    double hostBpm = currentBpm.load(std::memory_order_relaxed);
    bool playheadPlaying = false;
    double hostPpq = 0.0;
    bool hasPpq = false;
    if (auto* ph = getPlayHead()) {
        if (const auto pos = ph->getPosition()) {
            if (const auto b = pos->getBpm(); b.hasValue() && *b > 20.0 && *b < 400.0) {
                hostBpm = *b;
                currentBpm.store(hostBpm, std::memory_order_relaxed);
            }
            playheadPlaying = pos->getIsPlaying();
            if (const auto ppq = pos->getPpqPosition(); ppq.hasValue()) {
                hostPpq = *ppq;
                hasPpq = true;
            }
        }
    }
    hostPlaying.store(playheadPlaying, std::memory_order_release);

    const seizmic::PlayData* data = live.load(std::memory_order_acquire);

    if (fxMode) {
        // ---- SEIZMIC FX: Live host-synced MIDI generator + pass-through manual MIDI untouched.
        incomingMidiScratch.clear();
        incomingMidiScratch.addEvents(midiMessages, 0, numSamples, 0);
        midiMessages.clear();

        midiScratch.clear();
        const bool shouldRun = playheadPlaying && hasPpq && data != nullptr;
        midiStream.process(data, numSamples, hostPpq, hostBpm, shouldRun, false, midiScratch, nullptr);

        // Emit incoming manual MIDI first, then merge generated notes on MIDI Channel 1.
        midiMessages.addEvents(incomingMidiScratch, 0, numSamples, 0);
        for (const auto& ev : midiScratch) {
            if (ev.isNoteOn)
                midiMessages.addEvent(juce::MidiMessage::noteOn(1, ev.midi, juce::jlimit(0.05f, 1.0f, ev.velocity)), ev.sampleOffset);
            else
                midiMessages.addEvent(juce::MidiMessage::noteOff(1, ev.midi), ev.sampleOffset);
        }

        shownBeat.store(shouldRun ? midiStream.currentLoopBeat() : -1.0, std::memory_order_release);
    } else {
        // ---- Main SEIZMIC Instrument: Free-running preview synth + drum groove + optional MIDI out.
        const bool previewOn = previewPlaying.load(std::memory_order_acquire);
        const bool muted = previewMuted.load(std::memory_order_acquire);
        const int soundIdx = juce::jlimit(0, (int) seizmic::BassVoice::Count - 1,
                                          juce::roundToInt(apvts.getRawParameterValue(GzIds::sound)->load()));
        const bool drumsOn = apvts.getRawParameterValue(GzIds::drums)->load() >= 0.5f;
        const float bassGain = muted ? 0.0f : (apvts.getRawParameterValue(GzIds::bassLevel)->load() * 0.01f);
        const float drumsGain = (muted || !drumsOn) ? 0.0f : (apvts.getRawParameterValue(GzIds::drumsLevel)->load() * 0.01f);

        bassSynth.setVoice((seizmic::BassVoice) soundIdx);

        if (previewOn && !previewWasRunning) {
            // Restart cleanly at bar 1 beat 1 whenever Play is engaged.
            previewBeat = 0.0;
            midiStream.reset();
            drumGroove.reset();
        }
        previewWasRunning = previewOn;

        // Capture any live incoming MIDI (for keyboard auditioning of the selected bass voice)
        incomingMidiScratch.clear();
        incomingMidiScratch.addEvents(midiMessages, 0, numSamples, 0);

        midiScratch.clear();
        drumScratch.clear();
        const double blockBeats = ((double) numSamples / fs) * (hostBpm / 60.0);

        midiStream.process(data, numSamples, previewBeat, hostBpm, previewOn && data != nullptr,
                           previewOn && drumsOn, midiScratch, &drumScratch);

        if (previewOn) {
            previewBeat += blockBeats;
            if (data != nullptr && data->pattern.loopBeats > 0.0 && previewBeat > 1e6)
                previewBeat = std::fmod(previewBeat, data->pattern.loopBeats);
        }

        // Also emit generated MIDI events on Channel 1 while previewing.
        for (const auto& ev : midiScratch) {
            if (ev.isNoteOn)
                midiMessages.addEvent(juce::MidiMessage::noteOn(1, ev.midi, juce::jlimit(0.05f, 1.0f, ev.velocity)), ev.sampleOffset);
            else
                midiMessages.addEvent(juce::MidiMessage::noteOff(1, ev.midi), ev.sampleOffset);
        }

        // Feed live incoming MIDI into the bass synth when preview is stopped
        if (!previewOn) {
            for (const auto meta : incomingMidiScratch) {
                const auto msg = meta.getMessage();
                if (msg.isNoteOn())
                    bassSynth.noteOn(msg.getNoteNumber(), msg.getFloatVelocity());
                else if (msg.isNoteOff())
                    bassSynth.noteOff(msg.getNoteNumber());
                else if (msg.isAllNotesOff() || msg.isAllSoundOff())
                    bassSynth.allNotesOff();
            }
        }

        // Sample-accurate sub-block rendering of BassSynth + DrumGroove
        if constexpr (seizmic::kCaps.hasAudioPreview && seizmic::kCaps.hasAudioOutBus) {
            const int numCh = buffer.getNumChannels();
            if (numCh > 0 && numSamples > 0) {
                float* outL = buffer.getWritePointer(0);
                float* outR = numCh > 1 ? buffer.getWritePointer(1) : outL;

                size_t mi = 0, di = 0;
                int cursor = 0;
                while (cursor < numSamples) {
                    int nextPos = numSamples;
                    if (mi < midiScratch.size()) nextPos = std::min(nextPos, midiScratch[mi].sampleOffset);
                    if (di < drumScratch.size()) nextPos = std::min(nextPos, drumScratch[di].sampleOffset);
                    nextPos = std::clamp(nextPos, cursor, numSamples);

                    if (nextPos > cursor) {
                        const int chunk = nextPos - cursor;
                        bassSynth.render(outL + cursor, outR + cursor, chunk, bassGain);
                        if (drumsGain > 0.0001f || previewOn)
                            drumGroove.render(outL + cursor, outR + cursor, chunk, drumsGain);
                        cursor = nextPos;
                    }

                    while (mi < midiScratch.size() && midiScratch[mi].sampleOffset <= cursor) {
                        const auto& ev = midiScratch[mi++];
                        if (ev.isNoteOn) bassSynth.noteOn(ev.midi, ev.velocity);
                        else bassSynth.noteOff(ev.midi);
                    }
                    while (di < drumScratch.size() && drumScratch[di].sampleOffset <= cursor) {
                        const auto& d = drumScratch[di++];
                        switch (d.kind) {
                            case seizmic::ScheduledDrumEvent::Kind::Kick:      drumGroove.triggerKick(d.velocity); break;
                            case seizmic::ScheduledDrumEvent::Kind::Clap:      drumGroove.triggerClap(d.velocity); break;
                            case seizmic::ScheduledDrumEvent::Kind::HatClosed: drumGroove.triggerHat(false, d.velocity); break;
                            case seizmic::ScheduledDrumEvent::Kind::HatOpen:   drumGroove.triggerHat(true, d.velocity); break;
                        }
                    }
                }
                if (numCh == 1) {
                    // Mono output: halve summed L+R safely
                    buffer.applyGain(0, 0, numSamples, 0.5f);
                }
            }
        }

        shownBeat.store(previewOn ? midiStream.currentLoopBeat() : -1.0, std::memory_order_release);
    }

    inBlock.store(false, std::memory_order_release);
}

// ------------------------------------------------------------------------------------ pattern generation & publishing

seizmic::GenParams SeizmicAudioProcessor::currentGenParams() const {
    seizmic::GenParams gp;
    gp.style = (seizmic::Style) juce::jlimit(0, (int) seizmic::Style::Count - 1,
                                          juce::roundToInt(apvts.getRawParameterValue(GzIds::style)->load()));
    gp.key = seizmic::wrap12(juce::roundToInt(apvts.getRawParameterValue(GzIds::key)->load()));
    gp.scale = (seizmic::Scale) juce::jlimit(0, (int) seizmic::Scale::Count - 1,
                                          juce::roundToInt(apvts.getRawParameterValue(GzIds::scale)->load()));
    gp.octaveIndex = juce::jlimit(0, 2, juce::roundToInt(apvts.getRawParameterValue(GzIds::octave)->load()));
    gp.rangeOctaves = juce::jlimit(1, 3, juce::roundToInt(apvts.getRawParameterValue(GzIds::range)->load()) + 1);
    const int barsChoice = juce::jlimit(0, 2, juce::roundToInt(apvts.getRawParameterValue(GzIds::bars)->load()));
    gp.bars = (barsChoice == 0) ? 1 : (barsChoice == 1 ? 2 : 4);
    gp.density = juce::jlimit(0.0f, 1.0f, apvts.getRawParameterValue(GzIds::density)->load() * 0.01f);
    gp.length  = juce::jlimit(0.0f, 1.0f, apvts.getRawParameterValue(GzIds::length)->load() * 0.01f);
    gp.slide   = juce::jlimit(0.0f, 1.0f, apvts.getRawParameterValue(GzIds::slide)->load() * 0.01f);
    gp.swing   = juce::jlimit(0.0f, 1.0f, apvts.getRawParameterValue(GzIds::swing)->load() * 0.01f);
    gp.vary    = juce::jlimit(0.0f, 1.0f, apvts.getRawParameterValue(GzIds::vary)->load() * 0.01f);

    const juce::SpinLock::ScopedLockType lock(stateLock);
    gp.seed = seed;
    gp.fromMidi = fromMidi && importedClip.valid();
    return gp;
}

uint32_t SeizmicAudioProcessor::currentSeed() const {
    const juce::SpinLock::ScopedLockType lock(stateLock);
    return seed;
}

std::vector<seizmic::KeptNote> SeizmicAudioProcessor::keptNotesCopy() const {
    const juce::SpinLock::ScopedLockType lock(stateLock);
    return keptNotes;
}

int SeizmicAudioProcessor::lockedCount() const {
    const juce::SpinLock::ScopedLockType lock(stateLock);
    return (int) keptNotes.size();
}

bool SeizmicAudioProcessor::isFromMidi() const {
    const juce::SpinLock::ScopedLockType lock(stateLock);
    return fromMidi && importedClip.valid();
}

juce::String SeizmicAudioProcessor::importedMidiName() const {
    const juce::SpinLock::ScopedLockType lock(stateLock);
    return importedName;
}

uint64_t SeizmicAudioProcessor::computeParamSignature() const {
    uint64_t h = 0xcbf29ce484222325ULL;
    auto addF = [&](const char* id) {
        const float v = apvts.getRawParameterValue(id)->load();
        uint32_t bits = 0;
        std::memcpy(&bits, &v, sizeof(bits));
        hashCombine(h, bits);
    };
    addF(GzIds::style);
    addF(GzIds::density);
    addF(GzIds::length);
    addF(GzIds::slide);
    addF(GzIds::swing);
    addF(GzIds::vary);
    addF(GzIds::key);
    addF(GzIds::scale);
    addF(GzIds::octave);
    addF(GzIds::range);
    addF(GzIds::bars);
    return h;
}

void SeizmicAudioProcessor::regenerateAndPublish() {
    const auto gp = currentGenParams();
    std::vector<seizmic::KeptNote> kept;
    seizmic::ImportedClip impCopy;
    bool useImp = false;
    {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        kept = keptNotes;
        if (fromMidi && importedClip.valid()) {
            impCopy = importedClip;
            useImp = true;
        }
    }

    currentPattern = seizmic::generatePattern(gp, kept, useImp ? &impCopy : nullptr);

    auto next = std::make_unique<seizmic::PlayData>();
    next->pattern = currentPattern;
    next->swing = gp.swing;

    const seizmic::PlayData* raw = next.get();
    if (activePlayData != nullptr)
        graveyard.push_back(std::move(activePlayData));
    activePlayData = std::move(next);
    live.store(raw, std::memory_order_release);

    if (!inBlock.load(std::memory_order_acquire) && graveyard.size() > 8)
        graveyard.erase(graveyard.begin(), graveyard.end() - 2);
}

void SeizmicAudioProcessor::forceRegenerate() {
    lastParamSig = computeParamSignature();
    regenerateAndPublish();
    notify();
}

void SeizmicAudioProcessor::timerCallback() {
    if (!inBlock.load(std::memory_order_acquire) && !graveyard.empty())
        graveyard.clear();

    const bool dirty = stateDirty.exchange(false, std::memory_order_acq_rel);
    const uint64_t sig = computeParamSignature();
    if (dirty || sig != lastParamSig) {
        lastParamSig = sig;
        regenerateAndPublish();
        notify();
    }
}

// ------------------------------------------------------------------------------------ seed & roll history

SeizmicAudioProcessor::HistoryEntry SeizmicAudioProcessor::captureHistoryEntry() const {
    HistoryEntry e;
    {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        e.seed = seed;
        e.fromMidi = fromMidi;
        e.keptNotes = keptNotes;
    }
    e.style   = juce::roundToInt(apvts.getRawParameterValue(GzIds::style)->load());
    e.key     = juce::roundToInt(apvts.getRawParameterValue(GzIds::key)->load());
    e.scale   = juce::roundToInt(apvts.getRawParameterValue(GzIds::scale)->load());
    e.octave  = juce::roundToInt(apvts.getRawParameterValue(GzIds::octave)->load());
    e.range   = juce::roundToInt(apvts.getRawParameterValue(GzIds::range)->load());
    e.bars    = juce::roundToInt(apvts.getRawParameterValue(GzIds::bars)->load());
    e.density = apvts.getRawParameterValue(GzIds::density)->load();
    e.length  = apvts.getRawParameterValue(GzIds::length)->load();
    e.slide   = apvts.getRawParameterValue(GzIds::slide)->load();
    e.swing   = apvts.getRawParameterValue(GzIds::swing)->load();
    e.vary    = apvts.getRawParameterValue(GzIds::vary)->load();
    return e;
}

void SeizmicAudioProcessor::pushCurrentToHistory() {
    auto entry = captureHistoryEntry();
    if (historyIdx >= 0 && historyIdx + 1 < (int) history.size())
        history.erase(history.begin() + historyIdx + 1, history.end());
    history.push_back(std::move(entry));
    if ((int) history.size() > kMaxHistory)
        history.erase(history.begin());
    historyIdx = (int) history.size() - 1;
}

void SeizmicAudioProcessor::setParamValue(const char* id, float plainValue) {
    if (auto* p = apvts.getParameter(id))
        p->setValueNotifyingHost(p->convertTo0to1(plainValue));
}

void SeizmicAudioProcessor::restoreHistoryEntry(const HistoryEntry& e) {
    setParamValue(GzIds::style, (float) e.style);
    setParamValue(GzIds::key, (float) e.key);
    setParamValue(GzIds::scale, (float) e.scale);
    setParamValue(GzIds::octave, (float) e.octave);
    setParamValue(GzIds::range, (float) e.range);
    setParamValue(GzIds::bars, (float) e.bars);
    setParamValue(GzIds::density, e.density);
    setParamValue(GzIds::length, e.length);
    setParamValue(GzIds::slide, e.slide);
    setParamValue(GzIds::swing, e.swing);
    setParamValue(GzIds::vary, e.vary);
    {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        seed = std::clamp(e.seed, 1u, 999999u);
        keptNotes = e.keptNotes;
        if (!e.fromMidi) fromMidi = false;
    }
    lastParamSig = computeParamSignature();
    regenerateAndPublish();
    notify();
}

void SeizmicAudioProcessor::rollNewSeed() {
    const uint64_t entropy = (uint64_t) juce::Time::getHighResolutionTicks()
                           ^ ((uint64_t) currentSeed() * 0x9e3779b97f4a7c15ULL)
                           ^ (rngRollCounter++ * 0xbf58476d1ce4e5b9ULL);
    seizmic::Rng r(entropy);
    uint32_t nextSeed = 1u + (uint32_t) (r.nextU64() % 999999u);
    if (nextSeed == currentSeed())
        nextSeed = (nextSeed % 999999u) + 1u;
    setSeed(nextSeed, true);
}

void SeizmicAudioProcessor::setSeed(uint32_t newSeed, bool pushHistory) {
    newSeed = std::clamp(newSeed, 1u, 999999u);
    const uint32_t oldSeed = currentSeed();
    if (newSeed == oldSeed) return;

    auto kept = keptNotesCopy();
    undo.beginNewTransaction("Roll Seed #" + juce::String(newSeed));
    undo.perform(new SeedUndoAction(*this, oldSeed, kept, newSeed, kept));
    if (pushHistory)
        pushCurrentToHistory();
}

void SeizmicAudioProcessor::historyBack() {
    if (!canHistoryBack()) return;
    --historyIdx;
    restoreHistoryEntry(history[(size_t) historyIdx]);
}

void SeizmicAudioProcessor::historyForward() {
    if (!canHistoryForward()) return;
    ++historyIdx;
    restoreHistoryEntry(history[(size_t) historyIdx]);
}

// ------------------------------------------------------------------------------------ undoable in-grid editing

void SeizmicAudioProcessor::applyKeptNotesInternal(std::vector<seizmic::KeptNote> next) {
    {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        keptNotes = std::move(next);
    }
    regenerateAndPublish();
    notify();
}

void SeizmicAudioProcessor::applySeedAndKeptInternal(uint32_t nextSeed, std::vector<seizmic::KeptNote> nextKept) {
    {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        seed = std::clamp(nextSeed, 1u, 999999u);
        keptNotes = std::move(nextKept);
    }
    regenerateAndPublish();
    notify();
}

void SeizmicAudioProcessor::toggleLockStep(int step) {
    const int totalSteps = currentPattern.bars * 16;
    if (step < 0 || step >= totalSteps) return;

    auto before = keptNotesCopy();
    auto after = before;
    auto it = std::find_if(after.begin(), after.end(), [step](const seizmic::KeptNote& k) { return k.step == step; });
    if (it != after.end()) {
        after.erase(it);
    } else {
        auto nit = std::find_if(currentPattern.notes.begin(), currentPattern.notes.end(),
                                [step](const seizmic::BassNote& n) { return n.step == step; });
        if (nit == currentPattern.notes.end()) return;
        seizmic::KeptNote k;
        k.step = nit->step;
        k.midi = nit->midi;
        k.lengthBeats = nit->lengthBeats;
        k.velocity = nit->velocity;
        k.slide = nit->slide;
        k.customLength = false;
        k.suppressed = false;
        after.push_back(k);
    }
    undo.beginNewTransaction("Toggle Note Lock");
    undo.perform(new KeptNotesUndoAction(*this, std::move(before), std::move(after)));
}

void SeizmicAudioProcessor::addOrEditNote(int step, int midi, double lengthBeats, bool slide, bool customLength,
                                       const juce::String& actionName) {
    const int totalSteps = currentPattern.bars * 16;
    if (step < 0 || step >= totalSteps) return;

    auto before = keptNotesCopy();
    auto after = before;
    auto it = std::find_if(after.begin(), after.end(), [step](const seizmic::KeptNote& k) { return k.step == step; });
    seizmic::KeptNote k;
    k.step = step;
    k.midi = juce::jlimit(24, 96, midi);
    k.lengthBeats = juce::jlimit(0.08, 4.0, lengthBeats);
    k.velocity = 0.90f;
    k.slide = slide;
    k.customLength = customLength;
    k.suppressed = false;
    if (it != after.end()) *it = k;
    else after.push_back(k);

    undo.beginNewTransaction(actionName);
    undo.perform(new KeptNotesUndoAction(*this, std::move(before), std::move(after)));
}

void SeizmicAudioProcessor::suppressStep(int step) {
    const int totalSteps = currentPattern.bars * 16;
    if (step < 0 || step >= totalSteps) return;

    auto before = keptNotesCopy();
    auto after = before;
    auto it = std::find_if(after.begin(), after.end(), [step](const seizmic::KeptNote& k) { return k.step == step; });
    if (it != after.end()) {
        if (!it->suppressed) {
            it->suppressed = true;
        } else {
            after.erase(it);
        }
    } else {
        seizmic::KeptNote k;
        k.step = step;
        k.suppressed = true;
        after.push_back(k);
    }

    undo.beginNewTransaction("Delete Note");
    undo.perform(new KeptNotesUndoAction(*this, std::move(before), std::move(after)));
}

void SeizmicAudioProcessor::toggleSlideStep(int step) {
    const int totalSteps = currentPattern.bars * 16;
    if (step < 0 || step >= totalSteps) return;

    auto nit = std::find_if(currentPattern.notes.begin(), currentPattern.notes.end(),
                            [step](const seizmic::BassNote& n) { return n.step == step; });
    if (nit == currentPattern.notes.end()) return;

    addOrEditNote(step, nit->midi, nit->lengthBeats, !nit->slide, false, "Toggle Slide");
}

void SeizmicAudioProcessor::clearAllLocks() {
    auto before = keptNotesCopy();
    if (before.empty()) return;
    undo.beginNewTransaction("Clear Locked Notes");
    undo.perform(new KeptNotesUndoAction(*this, std::move(before), {}));
}

// ------------------------------------------------------------------------------------ favorites

bool SeizmicAudioProcessor::isCurrentStarred() const {
    return favStore.isStarred(currentGenParams(), keptNotesCopy());
}

bool SeizmicAudioProcessor::toggleStarCurrent() {
    const bool starred = favStore.toggleStar(currentGenParams(), keptNotesCopy());
    notify();
    return starred;
}

void SeizmicAudioProcessor::loadFavorite(int index) {
    const auto& entries = favStore.entries();
    if (index < 0 || index >= (int) entries.size()) return;
    const auto& e = entries[(size_t) index];

    const auto style = seizmic::styleFromId(e.styleId.toStdString());
    const auto scale = seizmic::scaleFromId(e.scaleId.toStdString());
    const int barsChoice = (e.bars == 1) ? 0 : (e.bars == 2 ? 1 : 2);

    setParamValue(GzIds::style, (float) (int) style);
    setParamValue(GzIds::key, (float) e.key);
    setParamValue(GzIds::scale, (float) (int) scale);
    setParamValue(GzIds::octave, (float) e.octaveIndex);
    setParamValue(GzIds::range, (float) (e.rangeOctaves - 1));
    setParamValue(GzIds::bars, (float) barsChoice);
    setParamValue(GzIds::density, e.density * 100.0f);
    setParamValue(GzIds::length, e.length * 100.0f);
    setParamValue(GzIds::slide, e.slide * 100.0f);
    setParamValue(GzIds::swing, e.swing * 100.0f);
    setParamValue(GzIds::vary, e.vary * 100.0f);
    {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        seed = e.seed;
        keptNotes = e.keptNotes;
        if (!e.fromMidi) fromMidi = false;
    }
    lastParamSig = computeParamSignature();
    regenerateAndPublish();
    pushCurrentToHistory();
    notify();
}

// ------------------------------------------------------------------------------------ MIDI import / export

juce::File SeizmicAudioProcessor::exportFolder() {
    return juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile(kExportSubfolder);
}

juce::File SeizmicAudioProcessor::dragTempFolder() {
    return juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("ChainedUpAudio_SEIZMIC_Drag");
}

bool SeizmicAudioProcessor::isOwnExportFile(const juce::File& file) {
    const auto norm = file.getFullPathName();
    return norm.startsWith(exportFolder().getFullPathName())
        || norm.startsWith(dragTempFolder().getFullPathName());
}

void SeizmicAudioProcessor::pruneOldDragFiles() const {
    const auto dir = dragTempFolder();
    if (!dir.isDirectory()) return;
    const auto cutoff = juce::Time::getCurrentTime() - juce::RelativeTime::hours(1.0);
    for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*.mid")) {
        if (f.getLastModificationTime() < cutoff)
            f.deleteFile();
    }
}

juce::String SeizmicAudioProcessor::suggestedMidiFilename() const {
    const auto gp = currentGenParams();
    juce::String name;
    name << "SEIZMIC " << seizmic::keyNameAscii(gp.key) << " " << seizmic::scaleDef(gp.scale).shortName
         << " " << gp.clampedBars() << "bars " << (int) gp.clampedSeed();
    return juce::File::createLegalFileName(name);
}

juce::File SeizmicAudioProcessor::exportMidi(bool forDrag) {
    const auto folder = forDrag ? dragTempFolder() : exportFolder();
    if (!folder.createDirectory()) return {};
    if (forDrag) pruneOldDragFiles();

    auto file = folder.getChildFile(suggestedMidiFilename() + ".mid");
    if (forDrag) {
        // Unique filename per drag so host DAW never caches stale clip content
        file = folder.getChildFile(suggestedMidiFilename() + " " + juce::String(juce::Time::currentTimeMillis() % 100000) + ".mid");
    }

    const int genOctIdx = juce::jlimit(0, 2, juce::roundToInt(apvts.getRawParameterValue(GzIds::octave)->load()));
    const int dragOctIdx = juce::jlimit(0, 2, juce::roundToInt(apvts.getRawParameterValue(GzIds::dragOctave)->load()));
    const int transposeSemis = (dragOctIdx - genOctIdx) * 12;

    constexpr int tpq = 960;
    juce::MidiMessageSequence seq;
    const auto gp = currentGenParams();
    seq.addEvent(juce::MidiMessage::textMetaEvent(3, "SEIZMIC " + juce::String(seizmic::keyNameAscii(gp.key)) + " " + juce::String(seizmic::scaleDef(gp.scale).shortName)), 0);
    const double bpm = juce::jlimit(40.0, 300.0, currentBpm.load(std::memory_order_relaxed));
    seq.addEvent(juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / bpm)), 0);
    seq.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0);

    const double loopTicks = std::round(currentPattern.loopBeats * tpq);
    for (const auto& n : currentPattern.notes) {
        const int midiNote = juce::jlimit(0, 127, n.midi + transposeSemis);
        const double onTick = std::round(n.startBeat * tpq);
        double offTick = std::round((n.startBeat + n.lengthBeats) * tpq);
        if (offTick <= onTick) offTick = onTick + 12.0;
        if (offTick > loopTicks - 1.0) offTick = std::max(onTick + 1.0, loopTicks - 1.0);
        seq.addEvent(juce::MidiMessage::noteOn(1, midiNote, juce::jlimit(0.05f, 1.0f, n.velocity)), onTick);
        seq.addEvent(juce::MidiMessage::noteOff(1, midiNote), offTick);
    }
    seq.addEvent(juce::MidiMessage::endOfTrack(), loopTicks);
    seq.sort();
    seq.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote(tpq);
    mf.addTrack(seq);

    file.deleteFile();
    juce::FileOutputStream os(file);
    if (!os.openedOk() || !mf.writeTo(os)) return {};
    os.flush();
    return file;
}

bool SeizmicAudioProcessor::importMidiFile(const juce::File& file) {
    errorMsg.clear();
    if (!file.existsAsFile()) {
        errorMsg = "MIDI file not found";
        notify();
        return false;
    }

    juce::FileInputStream in(file);
    if (!in.openedOk()) {
        errorMsg = "Could not open MIDI file";
        notify();
        return false;
    }

    juce::MidiFile mf;
    if (!mf.readFrom(in)) {
        errorMsg = "Invalid MIDI file";
        notify();
        return false;
    }

    const short timeFormat = mf.getTimeFormat();
    const double tpq = (timeFormat > 0) ? (double) timeFormat : 960.0;

    std::vector<seizmic::RawMidiNote> raw;
    double maxEndBeat = 0.0;

    for (int t = 0; t < mf.getNumTracks(); ++t) {
        juce::MidiMessageSequence seq(*mf.getTrack(t));
        seq.updateMatchedPairs();
        for (int i = 0; i < seq.getNumEvents(); ++i) {
            auto* ev = seq.getEventPointer(i);
            if (ev == nullptr || !ev->message.isNoteOn()) continue;
            const double startBeat = ev->message.getTimeStamp() / tpq;
            double endBeat = startBeat + 0.25;
            if (ev->noteOffObject != nullptr)
                endBeat = ev->noteOffObject->message.getTimeStamp() / tpq;
            if (endBeat <= startBeat) endBeat = startBeat + 0.25;
            if (startBeat < 0.0 || startBeat >= 16.0) continue; // cap at 4 bars

            seizmic::RawMidiNote rn;
            rn.startBeat = startBeat;
            rn.lengthBeats = std::clamp(endBeat - startBeat, 0.05, 4.0);
            rn.midi = ev->message.getNoteNumber();
            rn.velocity = ev->message.getFloatVelocity();
            raw.push_back(rn);
            maxEndBeat = std::max(maxEndBeat, endBeat);
        }
    }

    auto clip = seizmic::quantizeImportedMidi(raw, maxEndBeat);
    if (!clip.valid()) {
        errorMsg = "No notes found in MIDI file";
        notify();
        return false;
    }

    // Apply detected key, scale, octave, and bar length
    const int octIdx = (clip.detectedBaseOctave <= 42) ? 0 : (clip.detectedBaseOctave <= 54 ? 1 : 2);
    const int barsChoice = (clip.bars == 1) ? 0 : (clip.bars == 2 ? 1 : 2);
    setParamValue(GzIds::key, (float) clip.detectedKey);
    setParamValue(GzIds::scale, (float) (int) clip.detectedScale);
    setParamValue(GzIds::octave, (float) octIdx);
    setParamValue(GzIds::bars, (float) barsChoice);

    {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        importedClip = std::move(clip);
        importedName = file.getFileNameWithoutExtension();
        fromMidi = true;
        keptNotes.clear();
    }

    lastParamSig = computeParamSignature();
    regenerateAndPublish();
    pushCurrentToHistory();
    notify();
    return true;
}

void SeizmicAudioProcessor::clearImportedMidi() {
    {
        const juce::SpinLock::ScopedLockType lock(stateLock);
        fromMidi = false;
        importedClip = {};
        importedName.clear();
        keptNotes.clear();
    }
    regenerateAndPublish();
    pushCurrentToHistory();
    notify();
}

// ------------------------------------------------------------------------------------ transport / preview

void SeizmicAudioProcessor::setPreviewPlaying(bool shouldPlay) {
    if (fxMode) return;
    previewPlaying.store(shouldPlay, std::memory_order_release);
    if (!shouldPlay) shownBeat.store(-1.0, std::memory_order_release);
    notify();
}

void SeizmicAudioProcessor::togglePreviewPlaying() {
    setPreviewPlaying(!isPreviewPlaying());
}

// ------------------------------------------------------------------------------------ state persistence

void SeizmicAudioProcessor::storeExtraState(juce::ValueTree& state) const {
    const juce::SpinLock::ScopedLockType lock(stateLock);
    const int styleIdx = juce::jlimit(0, (int) seizmic::Style::Count - 1,
                                      juce::roundToInt(apvts.getRawParameterValue(GzIds::style)->load()));
    state.setProperty("styleId", juce::String(seizmic::styleInfo((seizmic::Style) styleIdx).id), nullptr);
    state.setProperty("seed", (juce::int64) seed, nullptr);
    state.setProperty("keptNotes", seizmic::FavoritesStore::serializeKeptNotes(keptNotes), nullptr);
    state.setProperty("fromMidi", fromMidi, nullptr);
    state.setProperty("importedName", importedName, nullptr);
    state.setProperty("importedClip", serializeImportedClip(importedClip), nullptr);
    // Deliberately NEVER serialize previewPlaying or previewMuted (session always reloads silent).
}

void SeizmicAudioProcessor::restoreExtraState(const juce::ValueTree& state) {
    const juce::SpinLock::ScopedLockType lock(stateLock);
    if (state.hasProperty("seed"))
        seed = (uint32_t) juce::jlimit<juce::int64>(1, 999999, (juce::int64) state.getProperty("seed"));
    keptNotes = seizmic::FavoritesStore::deserializeKeptNotes(state.getProperty("keptNotes").toString());
    fromMidi = (bool) state.getProperty("fromMidi", false);
    importedName = state.getProperty("importedName").toString();
    importedClip = deserializeImportedClip(state.getProperty("importedClip").toString());
    if (!importedClip.valid()) fromMidi = false;
}

void SeizmicAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState();
    presets->storeInto(state);
    storeExtraState(state);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void SeizmicAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes)) {
        if (xml->hasTagName(apvts.state.getType())) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            // Synchronously restore APVTS + exact parameter values + extra state so non-message-thread
            // validator round-trips (pluginval strictness 10) always read back exact state immediately.
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);

            // Forward-compatible styleId resolution (falls back gracefully if future styles reorder)
            if (tree.hasProperty("styleId")) {
                const auto sid = tree.getProperty("styleId").toString().toStdString();
                const auto s = seizmic::styleFromId(sid, seizmic::Style::TechHouse);
                if (auto* p = apvts.getParameter(GzIds::style)) {
                    const float norm = p->convertTo0to1((float) (int) s);
                    if (std::abs(p->getValue() - norm) > 1e-6f)
                        p->setValueNotifyingHost(norm);
                }
            }

            presets->restoreFromState(tree);
            restoreExtraState(tree);

            // Never resume preview audio on project reload
            previewPlaying.store(false, std::memory_order_release);
            previewMuted.store(false, std::memory_order_release);
            stateDirty.store(true, std::memory_order_release);

            auto finishRestore = [self = juce::WeakReference<SeizmicAudioProcessor>(this)] {
                auto* p = self.get();
                if (p == nullptr) return;
                p->undo.clearUndoHistory();
                p->lastParamSig = p->computeParamSignature();
                p->regenerateAndPublish();
                p->history.clear();
                p->historyIdx = -1;
                p->pushCurrentToHistory();
                p->notify();
            };

            if (juce::MessageManager::existsAndIsCurrentThread()) finishRestore();
            else if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
                juce::MessageManager::callAsync(finishRestore);
        }
    }
}

juce::AudioProcessorEditor* SeizmicAudioProcessor::createEditor() {
    return new SeizmicEditor(*this);
}

#ifndef SEIZMIC_SNAPSHOT_BUILD
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() {
    return new SeizmicAudioProcessor();
}
#endif
