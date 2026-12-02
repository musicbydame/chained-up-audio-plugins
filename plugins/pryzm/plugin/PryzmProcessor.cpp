#include "PryzmProcessor.h"
#include "PryzmEditor.h"
#include "PryzmPresets.h"
#include "ChainedUpState.h"

#include <cstring>

using namespace pryzm;

namespace {

using Attr = juce::AudioParameterFloatAttributes;

std::unique_ptr<juce::AudioParameterChoice> choice(const char* id, const juce::String& name, const juce::StringArray& items, int def,
                                                   bool automatable = true) {
    return std::make_unique<juce::AudioParameterChoice>(juce::ParameterID { id, 1 }, name, items, def,
                                                        juce::AudioParameterChoiceAttributes().withAutomatable(automatable));
}

std::unique_ptr<juce::AudioParameterFloat> percent(const char* id, const juce::String& name, float def, std::function<juce::String(int)> words) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), def,
        Attr().withLabel("%").withStringFromValueFunction([words](float v, int) { return words(juce::roundToInt(v)); }));
}

std::unique_ptr<juce::AudioParameterFloat> decibels(const char* id, const juce::String& name, float lo, float hi, float def) {
    return std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float>(lo, hi, 0.1f), def,
        Attr().withLabel("dB").withStringFromValueFunction([](float v, int) {
            if (std::abs(v) < 0.05f) v = 0.0f;
            return (v > 0 ? "+" : "") + juce::String(v, 1) + " dB";
        }));
}

const juce::String kExportFolder = "Chained Up Audio/PRYZM";

// [first, end) samples: from the start of the bar where the audio first sounds (above -20 dB of
// its peak), kMaxBars long.
std::pair<int, int> soundingBars(const float* x, int n, double barSamples) {
    float peak = 0.0f;
    for (int i = 0; i < n; ++i) peak = juce::jmax(peak, std::abs(x[i]));
    int first = 0;
    while (first < n && std::abs(x[first]) < peak * 0.1f) ++first;
    if (first >= n) first = 0;
    const int from = juce::jlimit(0, n, (int) (std::floor(first / barSamples) * barSamples));
    return { from, juce::jmin(n, from + (int) std::ceil(PryzmAudioProcessor::kMaxBars * barSamples)) };
}
const juce::StringArray kKeys {
    "Auto", "C",
    juce::String::fromUTF8("C\xe2\x99\xaf/D\xe2\x99\xad"),
    "D",
    juce::String::fromUTF8("E\xe2\x99\xad"),
    "E", "F",
    juce::String::fromUTF8("F\xe2\x99\xaf/G\xe2\x99\xad"),
    "G",
    juce::String::fromUTF8("A\xe2\x99\xad"),
    "A",
    juce::String::fromUTF8("B\xe2\x99\xad"),
    "B"
};
const juce::StringArray kScales { "Auto", "Major", "Minor", "Dorian", "Phrygian", "Lydian", "Mixolydian", "Harmonic Minor" };

uint64_t fnv(uint64_t h, double v) {
    uint64_t bits;
    std::memcpy(&bits, &v, sizeof bits);
    return (h ^ bits) * 1099511628211ull;
}

// ---- material in the saved state: the analysis itself (the file may move; this doesn't)
juce::String notesToString(const std::vector<Note>& notes) {
    juce::String s;
    s.preallocateBytes(notes.size() * 24);
    for (const auto& n : notes)
        s << juce::String(n.start, 4) << "," << juce::String(n.length, 4) << "," << n.midi << "," << juce::String(n.strength, 3) << ";";
    return s;
}

std::vector<Note> notesFromString(const juce::String& s) {
    std::vector<Note> out;
    for (const auto& item : juce::StringArray::fromTokens(s, ";", "")) {
        const auto f = juce::StringArray::fromTokens(item, ",", "");
        if (f.size() < 4) continue;
        out.push_back({ f[0].getDoubleValue(), f[1].getDoubleValue(), juce::jlimit(0, 127, f[2].getIntValue()), (float) f[3].getDoubleValue() });
    }
    return out;
}

juce::String chordToString(const Chord& c) {
    return juce::String(c.root) + "," + juce::String((int) c.quality) + "," + juce::String((int) c.source) + "," + juce::String(c.rootLetter) + "," +
           juce::String(c.target) + "," + juce::String(c.targetDegree);
}

bool chordFromString(const juce::String& s, Chord& c) {
    const auto f = juce::StringArray::fromTokens(s, ",", "");
    if (f.size() < 6) return false;
    c.root = wrap12(f[0].getIntValue());
    c.quality = (Quality) juce::jlimit(0, (int) Quality::Count - 1, f[1].getIntValue());
    c.source = (Source) juce::jlimit(0, 4, f[2].getIntValue());
    c.rootLetter = juce::jlimit(0, 6, f[3].getIntValue());
    c.target = f[4].getIntValue();
    c.targetDegree = f[5].getIntValue();
    return true;
}

} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout PryzmAudioProcessor::createLayout() {
    using namespace PzIds;
    juce::AudioProcessorValueTreeState::ParameterLayout l;
    l.add(choice(key, "Key", kKeys, 0, false));
    l.add(choice(scale, "Scale", kScales, 0, false));
    l.add(choice(flavour, "Flavour", { "Deep", "Soul", "Cinematic", "Dark", "Dreamy", "Pop Art" }, 0));
    l.add(percent(density, "Density", 45.0f, [](int v) {
        return juce::String(v) + (v < 25 ? " simple" : v < 55 ? " medium" : v < 80 ? " rich" : " dense");
    }));
    l.add(percent(colour, "Colour", 40.0f, [](int v) {
        return juce::String(v) + (v < 5 ? " in key" : v < 40 ? " subtle" : v < 70 ? " colourful" : " bold");
    }));
    l.add(choice(rate, "Chord Rate", { "Auto", "2 bars", "1 bar", "1/2 bar", "1 beat" }, 0));
    l.add(choice(phrase, "Phrase", { "Off", "1 bar", "2 bars", "4 bars", "8 bars" }, 3));
    l.add(choice(voicing, "Voicing", { "Close", "Open", "Wide" }, 1));
    l.add(choice(bass, "Bass", { "Root", "Smooth", "Pedal", "Off" }, 0));
    l.add(std::make_unique<juce::AudioParameterInt>(juce::ParameterID { reg, 1 }, "Register", -12, 12, 0,
                                                    juce::AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) {
                                                        return v == 0 ? juce::String("C4") : (v > 0 ? "+" : "") + juce::String(v) + " st";
                                                    })));
    l.add(choice(rhythm, "Rhythm", { "Hold", "Stabs", "Pulse", "3-3-2", "Arp" }, 0));
    l.add(choice(sound, "Sound", { "Pad", "Keys", "Pluck" }, 0));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { preview, 1 }, "Preview", true));
    l.add(decibels(level, "Chord Level", -36.0f, 6.0f, -8.0f));
    l.add(choice(source, "Material", { "Auto", "Melody", "Chords" }, 0, false));
    l.add(choice(captureBars, "Capture Length", { "2 bars", "4 bars", "8 bars" }, 1, false));
    l.add(decibels(output, "Output", -24.0f, 12.0f, 0.0f));
    l.add(std::make_unique<juce::AudioParameterBool>(juce::ParameterID { bypass, 1 }, "Bypass", false));
    return l;
}

PryzmAudioProcessor::PryzmAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput("Input", juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)),
      apvts(*this, &undo, "Pryzm", createLayout()) {
    bypassParam = dynamic_cast<juce::AudioParameterBool*>(apvts.getParameter(PzIds::bypass));
    presets = std::make_unique<cua::PresetManager>(apvts, pryzm_presets::factory(), "PRYZM", "pryzmpreset",
                                                   juce::StringArray { PzIds::bypass, PzIds::key, PzIds::scale, PzIds::source, PzIds::captureBars,
                                                                       PzIds::preview, PzIds::level, PzIds::output });
    seed = (uint32_t) juce::Random::getSystemRandom().nextInt(1 << 30) + 1u;
    startTimerHz(10);
    // ideas from the first moment, before any material: free writing in the default key
    juce::MessageManager::callAsync([self = juce::WeakReference<PryzmAudioProcessor>(this)] {
        if (auto* p = self.get()) if (p->progressions.empty() && !p->generating) p->startGeneration();
    });
}

PryzmAudioProcessor::~PryzmAudioProcessor() {
    stopTimer();
    pool.removeAllJobs(true, 10000);
    live.store(nullptr);
}

bool PryzmAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const {
    const auto in = layouts.getMainInputChannelSet(), out = layouts.getMainOutputChannelSet();
    return in == out && (in == juce::AudioChannelSet::mono() || in == juce::AudioChannelSet::stereo());
}

void PryzmAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock) {
    player.prepare(sampleRate);
    chordBuf.setSize(2, juce::jmax(512, samplesPerBlock), false, true, false);
    outGain.reset(sampleRate, 0.02);
    chordGain.reset(sampleRate, 0.03);
    outGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(apvts.getRawParameterValue(PzIds::output)->load()));
    chordGain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(apvts.getRawParameterValue(PzIds::level)->load()));
    expectedBeat = -1.0;
    // the audition copy follows the session's rate
    if (clip != nullptr && std::abs(clip->rate - sampleRate) > 0.5 && sourcePath.isNotEmpty())
        juce::MessageManager::callAsync([self = juce::WeakReference<PryzmAudioProcessor>(this)] {
            if (auto* p = self.get()) p->loadAuditionAudio(juce::File(p->sourcePath));
        });
}

// ------------------------------------------------------------------------------------ audio

void PryzmAudioProcessor::run(juce::AudioBuffer<float>& buffer, bool bypassed) {
    juce::ScopedNoDenormals noDenormals;
    const int numCh = juce::jmin(2, getMainBusNumInputChannels());
    const int n = buffer.getNumSamples();
    for (int c = numCh; c < buffer.getNumChannels(); ++c) buffer.clear(c, 0, n);
    if (numCh == 0 || n == 0) return;
    const double fs = juce::jmax(1.0, getSampleRate());

    bool hostPlaying = false;
    double ppq = 0.0, lastBar = -1.0, hostBpm = bpm.load();
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition()) {
            if (auto b = pos->getBpm()) { hostBpm = juce::jlimit(20.0, 400.0, *b); bpm.store(hostBpm); }
            if (auto q = pos->getPpqPosition()) { ppq = *q; hostPlaying = pos->getIsPlaying(); }
            if (auto lb = pos->getPpqPositionOfLastBarStart()) lastBar = *lb;
        }
    const double bps = hostBpm / 60.0 / fs; // beats per sample

    // ---- capture: from the next bar line, while Live plays
    int state = captureState.load();
    if (state == 1 && hostPlaying && !captureBuf.empty()) {
        const double barLen = 4.0;
        double nextBar = lastBar >= 0.0 ? lastBar : std::floor(ppq / barLen) * barLen;
        if (nextBar < ppq - 1e-6) nextBar += barLen;
        const double offset = (nextBar - ppq) / bps;
        if (offset < n) {
            captureStartPpq = nextBar;
            captureRate = fs;
            capturePos.store(0);
            captureState.store(state = 2);
            const int from = juce::jmax(0, (int) std::floor(offset));
            const int count = juce::jmin(n - from, captureLen);
            for (int i = 0; i < count; ++i) {
                float v = 0.0f;
                for (int c = 0; c < numCh; ++c) v += buffer.getSample(c, from + i);
                captureBuf[(size_t) i] = v / (float) numCh;
            }
            capturePos.store(count);
        }
    } else if (state == 2) {
        if (!hostPlaying) {
            captureState.store(capturePos.load() > (int) (fs * 4.0 * 60.0 / hostBpm) ? 3 : 1); // keep a bar or more, else wait again
        } else {
            const int pos = capturePos.load();
            const int count = juce::jmin(n, captureLen - pos);
            for (int i = 0; i < count; ++i) {
                float v = 0.0f;
                for (int c = 0; c < numCh; ++c) v += buffer.getSample(c, i);
                captureBuf[(size_t) (pos + i)] = v / (float) numCh;
            }
            capturePos.store(pos + count);
            if (pos + count >= captureLen) captureState.store(3);
        }
    }

    // ---- chords
    inBlock.store(true);
    const PlayData* d = live.load();
    player.setData(d);
    const bool previewOn = apvts.getRawParameterValue(PzIds::preview)->load() > 0.5f;
    chordGain.setTargetValue(bypassed ? 0.0f : juce::Decibels::decibelsToGain(apvts.getRawParameterValue(PzIds::level)->load()));
    player.synth().setSound((Sound) juce::jlimit(0, 2, juce::roundToInt(apvts.getRawParameterValue(PzIds::sound)->load())));
    const double loop = d != nullptr ? juce::jmax(0.25, d->loopBeats) : 16.0;
    const double auditionBpm = hostBpm; // the chords follow the project's tempo; the source audio is varispeeded to stay with them
    const double anchor = anchorBeat.load();

    if (hostPlaying && audition.load()) audition.store(false); // Live's transport takes over
    for (int off = 0; off < n; off += chordBuf.getNumSamples()) {
        const int len = juce::jmin(chordBuf.getNumSamples(), n - off);
        chordBuf.clear(0, 0, len);
        chordBuf.clear(1, 0, len);
        float* L = chordBuf.getWritePointer(0);
        float* R = chordBuf.getWritePointer(1);
        if (hostPlaying && previewOn && !bypassed) {
            const double beat = ppq - anchor + off * bps;
            const bool jump = !hostWasPlaying || auditionRunning || std::abs(beat - expectedBeat) > 0.05;
            auditionRunning = false;
            if (beat >= 0.0) player.process(L, R, len, beat, hostBpm, jump, false, 1.0f, 0.0f);
            else { if (jump) player.stop(); player.synth().render(L, R, len); }
            expectedBeat = beat + len * bps;
            shownBeat.store(beat >= 0.0 ? std::fmod(beat, loop) : -1.0);
            hostWasPlaying = true;
        } else if (!hostPlaying && audition.load() && !bypassed) {
            const double abps = auditionBpm / 60.0 / fs;
            const bool jump = !auditionRunning;
            if (jump) auditionBeat = 0.0;
            auditionRunning = true;
            player.process(L, R, len, auditionBeat, auditionBpm, jump, true, 1.0f, 1.0f / juce::jmax(1e-6f, chordGain.getTargetValue()), materialBpm.load());
            auditionBeat = std::fmod(auditionBeat + len * abps, loop);
            shownBeat.store(auditionBeat);
            hostWasPlaying = false;
        } else {
            if (hostWasPlaying || auditionRunning) { player.stop(); hostWasPlaying = false; auditionRunning = false; }
            player.synth().render(L, R, len); // let notes ring out
            shownBeat.store(-1.0);
        }
        // mix: the track (or the audition's source) plus the chords at their level, then the output gain
        for (int i = 0; i < len; ++i) {
            const float cg = chordGain.getNextValue(), og = outGain.getNextValue();
            for (int c = 0; c < numCh; ++c) {
                const float chord = (numCh == 1 ? 0.5f * (L[i] + R[i]) : (c == 0 ? L[i] : R[i])) * cg;
                buffer.setSample(c, off + i, (buffer.getSample(c, off + i) + chord) * og);
            }
        }
    }
    inBlock.store(false);
    outGain.setTargetValue(bypassed ? 1.0f : juce::Decibels::decibelsToGain(apvts.getRawParameterValue(PzIds::output)->load()));
}

void PryzmAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) {
    if (licence.locked()) return processBlockBypassed(buffer, midi); // not activated: behave as bypassed
    run(buffer, bypassParam->get());
}
void PryzmAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { run(buffer, true); }

void PryzmAudioProcessor::toggleAudition() {
    audition.store(!audition.load());
    notify();
}

// ------------------------------------------------------------------------------------ material

void PryzmAudioProcessor::loadFile(const juce::File& file) {
    analysing = true;
    error.clear();
    notify();
    const double hostBpm = bpm.load();
    const double fs = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    const auto kind = (SourceKind) juce::jlimit(0, 2, juce::roundToInt(apvts.getRawParameterValue(PzIds::source)->load()));
    juce::WeakReference<PryzmAudioProcessor> self(this);
    pool.addJob([self, file, hostBpm, fs, kind] {
        juce::String err;
        std::shared_ptr<Analysis> a;
        std::shared_ptr<AudioClip> heard;
        double start = 0.0; // seconds into the file the material starts
        try { // an exception escaping this thread would take the whole host down
            if (file.hasFileExtension("mid;midi")) {
                juce::FileInputStream in(file);
                juce::MidiFile mf;
                if (!in.openedOk() || !mf.readFrom(in) || mf.getTimeFormat() <= 0) {
                    err = "Can't read " + file.getFileName();
                } else {
                    const double tpq = mf.getTimeFormat();
                    double fileBpm = hostBpm;
                    juce::MidiMessageSequence tempos;
                    mf.findAllTempoEvents(tempos);
                    if (tempos.getNumEvents() > 0) fileBpm = 60.0 / juce::jmax(1e-6, tempos.getEventPointer(0)->message.getTempoSecondsPerQuarterNote());
                    std::vector<Note> notes;
                    for (int t = 0; t < mf.getNumTracks(); ++t) {
                        juce::MidiMessageSequence seq(*mf.getTrack(t));
                        seq.updateMatchedPairs();
                        for (int i = 0; i < seq.getNumEvents(); ++i) {
                            const auto* e = seq.getEventPointer(i);
                            if (!e->message.isNoteOn() || e->message.getChannel() == 10) continue;
                            const double on = e->message.getTimeStamp() / tpq;
                            const double offT = e->noteOffObject != nullptr ? e->noteOffObject->message.getTimeStamp() / tpq : on + 0.25;
                            notes.push_back({ on, juce::jmax(0.05, offT - on), e->message.getNoteNumber(), juce::jlimit(0.1f, 1.0f, e->message.getFloatVelocity() * 1.2f) });
                        }
                    }
                    if (notes.empty()) err = file.getFileName() + " has no notes";
                    else {
                        // from the bar of the first note, kMaxBars long
                        double first = notes.front().start;
                        for (const auto& n : notes) first = juce::jmin(first, n.start);
                        const double from = std::floor(first / 4.0) * 4.0, to = from + kMaxBars * 4.0;
                        std::vector<Note> kept;
                        for (auto n : notes)
                            if (n.start < to) { n.start -= from; n.length = juce::jmin(n.length, to - from - n.start); kept.push_back(n); }
                        std::sort(kept.begin(), kept.end(), [](const Note& x, const Note& y) { return x.start < y.start; });
                        a = std::make_shared<Analysis>(analyseNotes(std::move(kept), fileBpm));
                    }
                }
            } else {
                juce::AudioFormatManager formats;
                formats.registerBasicFormats();
                std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
                if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0) {
                    err = "Can't read " + file.getFileName();
                } else {
                    int len = (int) juce::jmin<juce::int64>(reader->lengthInSamples, (juce::int64) (kMaxSeconds * reader->sampleRate));
                    juce::AudioBuffer<float> raw((int) juce::jmax(1u, reader->numChannels > 1 ? 2u : 1u), len);
                    reader->read(&raw, 0, len, 0, true, raw.getNumChannels() > 1);
                    std::vector<float> mono((size_t) len);
                    for (int i = 0; i < len; ++i) {
                        float v = 0.0f;
                        for (int c = 0; c < raw.getNumChannels(); ++c) v += raw.getSample(c, i);
                        mono[(size_t) i] = v / (float) raw.getNumChannels();
                    }
                    raw.setSize(0, 0);
                    double fileBpm = hostBpm;
                    bpmFromName(file.getFileNameWithoutExtension().toStdString(), fileBpm);
                    // A clip dragged from Live arrives as its whole source file (Live passes the file,
                    // not the clip's region): keep the bars from the first one that sounds, up to kMaxBars.
                    {
                        const auto window = soundingBars(mono.data(), len, 4.0 * 60.0 / fileBpm * reader->sampleRate);
                        mono.erase(mono.begin() + window.second, mono.end());
                        mono.erase(mono.begin(), mono.begin() + window.first);
                        len = (int) mono.size();
                        start = window.first / reader->sampleRate;
                    }
                    a = std::make_shared<Analysis>(analyseAudio(mono.data(), len, reader->sampleRate, fileBpm, 0.0, kind));
                    if (a->notes.empty()) { err = "Couldn't hear any notes in " + file.getFileName(); a.reset(); }
                    // the audition copy, at the session's rate
                    if (a != nullptr) {
                        heard = std::make_shared<AudioClip>();
                        heard->rate = fs;
                        const int keep = juce::jmin(len, (int) (kMaxAuditionSeconds * reader->sampleRate));
                        const double ratio = reader->sampleRate / fs;
                        const int outLen = juce::jmax(1, (int) std::floor(keep / ratio));
                        heard->mono.assign((size_t) outLen, 0.0f);
                        if (std::abs(ratio - 1.0) < 1e-9) std::copy(mono.begin(), mono.begin() + juce::jmin(keep, outLen), heard->mono.begin());
                        else { juce::WindowedSincInterpolator interp; interp.process(ratio, mono.data(), heard->mono.data(), outLen, keep, 0); }
                    }
                }
            }
        } catch (const std::bad_alloc&) {
            a.reset(); err = "Not enough memory to load " + file.getFileName();
        } catch (...) {
            a.reset(); err = "Couldn't read " + file.getFileName();
        }
        juce::MessageManager::callAsync([self, file, a, heard, err, start] {
            auto* p = self.get();
            if (p == nullptr) return;
            p->analysing = false;
            if (a == nullptr) { p->error = err; p->notify(); return; }
            p->sourcePath = file.getFullPathName();
            p->sourceStart = start;
            p->install(a, file.getFileNameWithoutExtension(), heard, 0.0);
        });
    });
}

void PryzmAudioProcessor::loadAuditionAudio(const juce::File& file) {
    if (!file.existsAsFile() || file.hasFileExtension("mid;midi")) return;
    const double fs = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    juce::WeakReference<PryzmAudioProcessor> self(this);
    pool.addJob([self, file, fs, start = sourceStart] {
        std::shared_ptr<AudioClip> heard;
        try {
            juce::AudioFormatManager formats;
            formats.registerBasicFormats();
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
            if (reader == nullptr || reader->sampleRate <= 0) return;
            const auto from = (juce::int64) (start * reader->sampleRate);
            const int keep = (int) juce::jlimit<juce::int64>(0, (juce::int64) (kMaxAuditionSeconds * reader->sampleRate), reader->lengthInSamples - from);
            if (keep <= 0) return;
            juce::AudioBuffer<float> raw(reader->numChannels > 1 ? 2 : 1, keep);
            reader->read(&raw, 0, keep, from, true, raw.getNumChannels() > 1);
            if (raw.getNumChannels() > 1) { raw.addFrom(0, 0, raw, 1, 0, keep); raw.applyGain(0, 0, keep, 0.5f); }
            heard = std::make_shared<AudioClip>();
            heard->rate = fs;
            const double ratio = reader->sampleRate / fs;
            const int outLen = juce::jmax(1, (int) std::floor(keep / ratio));
            heard->mono.assign((size_t) outLen, 0.0f);
            juce::WindowedSincInterpolator interp;
            interp.process(ratio, raw.getReadPointer(0), heard->mono.data(), outLen, keep, 0);
        } catch (...) {
            return;
        }
        juce::MessageManager::callAsync([self, heard] {
            if (auto* p = self.get()) { p->clip = heard; p->playedSig = 0; }
        });
    });
}

void PryzmAudioProcessor::armCapture() {
    const int idx = juce::jlimit(0, 2, juce::roundToInt(apvts.getRawParameterValue(PzIds::captureBars)->load()));
    const int bars = 2 << idx;
    const double fs = getSampleRate() > 0.0 ? getSampleRate() : 48000.0;
    captureState.store(0);
    captureLen = (int) std::ceil(bars * 4.0 * 60.0 / juce::jmax(20.0, bpm.load()) * fs);
    captureBuf.assign((size_t) captureLen, 0.0f);
    capturePos.store(0);
    error.clear();
    captureState.store(1);
    notify();
}

void PryzmAudioProcessor::cancelCapture() {
    captureState.store(0);
    notify();
}

float PryzmAudioProcessor::captureProgress() const {
    return captureLen > 0 && captureState.load() == 2 ? (float) capturePos.load() / (float) captureLen : 0.0f;
}

void PryzmAudioProcessor::clearMaterial() {
    analysis.reset();
    clip.reset();
    sourceName.clear();
    sourcePath.clear();
    sourceStart = 0.0;
    anchorBeat.store(0.0);
    guesses.clear();
    hintedKey = false;
    error.clear();
    generatedSig = 0;
    notify();
}

void PryzmAudioProcessor::install(std::shared_ptr<const Analysis> a, const juce::String& name, std::shared_ptr<const AudioClip> audio, double anchor) {
    analysis = std::move(a);
    clip = std::move(audio);
    sourceName = name;
    anchorBeat.store(anchor);
    materialBpm.store(analysis->bpm);
    error.clear();
    hintedKey = keyFromName(name.toStdString(), hint);
    guesses = detectKey(*analysis, hintedKey ? &hint : nullptr);
    overrides.clear();
    // no preset picked yet (or the last auto fit): fit the settings to this material first
    if ((presets->factoryIndex() == 0 || fitActive()) && !presets->edited()) autoFit();
    else fitReason = "Kept your preset \"" + presets->name() + "\". Press fit for the settings PRYZM suggests for this material.";
    generatedSig = 0; // the harmony must be written again
    startGeneration();
    notify();
}

// ------------------------------------------------------------------------------------ harmony

bool PryzmAudioProcessor::keyIsAuto() const {
    return apvts.getRawParameterValue(PzIds::key)->load() < 0.5f && apvts.getRawParameterValue(PzIds::scale)->load() < 0.5f;
}

Settings PryzmAudioProcessor::settings() const {
    auto f = [this](const char* id) { return apvts.getRawParameterValue(id)->load(); };
    Settings s;
    s.density = f(PzIds::density) / 100.0f;
    s.colour = f(PzIds::colour) / 100.0f;
    s.flavour = (Flavour) juce::jlimit(0, (int) Flavour::Count - 1, juce::roundToInt(f(PzIds::flavour)));
    s.rate = (Rate) juce::jlimit(0, 4, juce::roundToInt(f(PzIds::rate)));
    static const int phraseBars[] = { 0, 1, 2, 4, 8 };
    s.phraseBars = phraseBars[juce::jlimit(0, 4, juce::roundToInt(f(PzIds::phrase)))];
    s.voicing = (VoicingStyle) juce::jlimit(0, 2, juce::roundToInt(f(PzIds::voicing)));
    s.bass = (BassMode) juce::jlimit(0, 3, juce::roundToInt(f(PzIds::bass)));
    s.centre = 60 + juce::roundToInt(f(PzIds::reg));
    s.seed = seed;
    return s;
}

uint64_t PryzmAudioProcessor::harmonySignature() const {
    auto f = [this](const char* id) { return (double) apvts.getRawParameterValue(id)->load(); };
    uint64_t h = 1469598103934665603ull;
    for (const char* id : { PzIds::key, PzIds::scale, PzIds::flavour, PzIds::density, PzIds::colour, PzIds::rate, PzIds::phrase }) h = fnv(h, f(id));
    h = fnv(h, (double) seed);
    h = fnv(h, (double) (uintptr_t) analysis.get());
    return h;
}

uint64_t PryzmAudioProcessor::voicingSignature() const {
    auto f = [this](const char* id) { return (double) apvts.getRawParameterValue(id)->load(); };
    uint64_t h = 1469598103934665603ull;
    for (const char* id : { PzIds::voicing, PzIds::bass, PzIds::reg }) h = fnv(h, f(id));
    return h;
}

uint64_t PryzmAudioProcessor::playSignature() const {
    uint64_t h = fnv(1469598103934665603ull, (double) apvts.getRawParameterValue(PzIds::rhythm)->load());
    h = fnv(h, (double) option);
    h = fnv(h, (double) changeSerial);
    h = fnv(h, (double) (uintptr_t) clip.get());
    return h;
}

void PryzmAudioProcessor::startGeneration() {
    generating = true;
    generatedSig = harmonySignature();
    voicedSig = voicingSignature();
    stableTicks = 0;
    const int id = ++genId;
    auto a = analysis;
    const Key k = resolveKey();
    usedKey = k;
    const auto s = settings();
    juce::WeakReference<PryzmAudioProcessor> self(this);
    pool.addJob([self, a, k, s, id] {
        std::vector<Progression> result;
        try {
            static const Analysis none;
            result = generate(a != nullptr ? *a : none, k, s, kOptions);
        } catch (...) {
            result.clear();
        }
        juce::MessageManager::callAsync([self, id, r = std::move(result)]() mutable {
            auto* p = self.get();
            if (p == nullptr || id != p->genId) return;
            p->generating = false;
            p->progressions = std::move(r);
            p->overrides.clear();
            // chords picked by hand in the saved session come back
            for (const auto& o : p->pendingOverrides) {
                static const Analysis none;
                const int opt = o.first.first, idx = o.first.second;
                if (!juce::isPositiveAndBelow(opt, (int) p->progressions.size())) continue;
                auto& prog = p->progressions[(size_t) opt];
                if (!juce::isPositiveAndBelow(idx, (int) prog.chords.size())) continue;
                pryzm::replaceChord(prog, idx, o.second, p->analysis != nullptr ? *p->analysis : none, p->settings());
                p->overrides[o.first] = o.second;
            }
            p->pendingOverrides.clear();
            if (p->progressions.empty()) p->error = "Couldn't write chords for this";
            p->rebuildPlayData();
            p->notify();
        });
    });
}

// the key: what was heard, unless the key / scale boxes say otherwise
Key PryzmAudioProcessor::resolveKey() const {
    const int keyParam = juce::roundToInt(apvts.getRawParameterValue(PzIds::key)->load());
    const int scaleParam = juce::roundToInt(apvts.getRawParameterValue(PzIds::scale)->load());
    Key k = guesses.empty() ? Key { 9, Mode::Minor } : guesses.front().key;
    if (keyParam > 0 || scaleParam > 0) {
        bool found = false;
        for (const auto& g : guesses)
            if ((keyParam == 0 || g.key.tonic == keyParam - 1) && (scaleParam == 0 || (int) g.key.mode == scaleParam - 1)) { k = g.key; found = true; break; }
        if (!found) {
            if (keyParam > 0) k.tonic = keyParam - 1;
            if (scaleParam > 0) k.mode = (Mode) (scaleParam - 1);
        }
    }
    return k;
}

void PryzmAudioProcessor::autoFit() {
    if (analysis == nullptr) { fitReason = "Load or capture material first: PRYZM fits its settings to what it hears."; notify(); return; }
    const auto f = suggestSettings(*analysis, resolveKey());
    static const int phraseIndex[9] = { 0, 1, 2, 2, 3, 3, 3, 3, 4 };
    using namespace PzIds;
    presets->loadValues(juce::String(f.name), {
        { flavour, (float) f.flavour }, { density, std::round(f.density * 100.0f) }, { colour, std::round(f.colour * 100.0f) },
        { rate, (float) f.rate }, { phrase, (float) phraseIndex[juce::jlimit(0, 8, f.phraseBars)] }, { voicing, (float) f.voicing },
        { bass, (float) f.bass }, { reg, (float) f.registerShift }, { rhythm, (float) f.rhythm }, { sound, (float) f.sound } });
    fitReason = juce::String(f.reason);
    notify();
}

bool PryzmAudioProcessor::editedOption(int o) const {
    for (const auto& e : overrides)
        if (e.first.first == o) return true;
    return false;
}

void PryzmAudioProcessor::revoice() {
    static const Analysis none;
    const auto s = settings();
    for (auto& p : progressions) voiceProgression(p, analysis != nullptr ? *analysis : none, s);
    voicedSig = voicingSignature();
    rebuildPlayData();
    notify();
}

void PryzmAudioProcessor::newIdeas() {
    seed = seed * 1664525u + 1013904223u;
    if (seed == 0) seed = 1;
    overrides.clear();
    startGeneration();
    notify();
}

void PryzmAudioProcessor::setOption(int o) {
    if (o == option || !juce::isPositiveAndBelow(o, (int) progressions.size())) return;
    option = o; // edits stay with their option
    rebuildPlayData();
    notify();
}

const Progression* PryzmAudioProcessor::current() const {
    return progressions.empty() ? nullptr : &progressions[(size_t) optionIndex()];
}

std::vector<Chord> PryzmAudioProcessor::alternativesFor(int index, int max) const {
    static const Analysis none;
    if (current() == nullptr) return {};
    return alternatives(analysis != nullptr ? *analysis : none, *current(), index, settings(), max);
}

void PryzmAudioProcessor::replaceChord(int index, const Chord& c) {
    static const Analysis none;
    if (progressions.empty()) return;
    auto& p = progressions[(size_t) optionIndex()];
    if (!juce::isPositiveAndBelow(index, (int) p.chords.size())) return;
    pryzm::replaceChord(p, index, c, analysis != nullptr ? *analysis : none, settings());
    overrides[{ optionIndex(), index }] = c;
    rebuildPlayData();
    notify();
}

void PryzmAudioProcessor::rebuildPlayData() {
    auto d = std::make_unique<PlayData>();
    if (const auto* p = current()) {
        const auto rhythm = (Rhythm) juce::jlimit(0, (int) Rhythm::Count - 1, juce::roundToInt(apvts.getRawParameterValue(PzIds::rhythm)->load()));
        d->events = renderEvents(*p, rhythm, true);
        d->loopBeats = p->lengthBeats;
    }
    d->clip = clip;
    live.store(d.get());
    if (playing != nullptr) graveyard.push_back(std::move(playing));
    playing = std::move(d);
    playedSig = playSignature();
}

void PryzmAudioProcessor::timerCallback() {
    // old play data can go once no block is running (a block that starts now sees the new one)
    if (!graveyard.empty() && !inBlock.load()) graveyard.clear();

    // a capture finished: hear it
    if (captureState.load() == 3 && !analysing) {
        captureState.store(0);
        const int len = capturePos.load();
        auto buf = std::make_shared<std::vector<float>>(captureBuf.begin(), captureBuf.begin() + juce::jmax(0, len));
        std::vector<float>().swap(captureBuf);
        const double fs = captureRate, b = bpm.load(), anchor = captureStartPpq;
        const auto kind = (SourceKind) juce::jlimit(0, 2, juce::roundToInt(apvts.getRawParameterValue(PzIds::source)->load()));
        analysing = true;
        notify();
        juce::WeakReference<PryzmAudioProcessor> self(this);
        pool.addJob([self, buf, fs, b, anchor, kind] {
            std::shared_ptr<Analysis> a;
            std::shared_ptr<AudioClip> heard;
            try {
                a = std::make_shared<Analysis>(analyseAudio(buf->data(), (int) buf->size(), fs, b, 0.0, kind));
                if (a->notes.empty()) a.reset();
                heard = std::make_shared<AudioClip>();
                heard->rate = fs;
                heard->mono = std::move(*buf);
            } catch (...) {
                a.reset();
            }
            juce::MessageManager::callAsync([self, a, heard, anchor] {
                auto* p = self.get();
                if (p == nullptr) return;
                p->analysing = false;
                if (a == nullptr) { p->error = "Couldn't hear any notes in the capture: is the track playing into PRYZM?"; p->notify(); return; }
                p->sourcePath.clear();
                p->sourceStart = 0.0;
                const auto bar = (int) std::floor(anchor / 4.0) + 1;
                p->install(a, "capture from bar " + juce::String(bar), heard, anchor);
            });
        });
    }

    // settings changed: write again once they hold still for ~0.2 s
    if (!generating && !analysing) {
        const auto sig = harmonySignature();
        if (sig != generatedSig) {
            if (sig != pendingSig) { pendingSig = sig; stableTicks = 0; }
            else if (++stableTicks >= 2) startGeneration();
        } else if (voicingSignature() != voicedSig) {
            revoice();
        }
    }
    if (playSignature() != playedSig) rebuildPlayData();
    if (captureState.load() == 2 || audition.load()) notify();
}

// ------------------------------------------------------------------------------------ export

juce::String PryzmAudioProcessor::suggestedName(int o) const {
    const Progression* p = juce::isPositiveAndBelow(o, (int) progressions.size()) ? &progressions[(size_t) o] : current();
    juce::String name = sourceName.isNotEmpty() ? sourceName : juce::String("PRYZM");
    if (p != nullptr) name << " - " << juce::String(p->key.name()) << " " << apvts.getParameter(PzIds::flavour)->getCurrentValueAsText() << " " << juce::String::charToString((juce::juce_wchar) ('A' + p->option));
    return juce::File::createLegalFileName(name);
}

juce::File PryzmAudioProcessor::exportMidi(int o) {
    const Progression* p = juce::isPositiveAndBelow(o, (int) progressions.size()) ? &progressions[(size_t) o] : current();
    if (p == nullptr) return {};
    const auto folder = juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile(kExportFolder);
    if (!folder.createDirectory()) return {};
    auto file = folder.getChildFile(suggestedName(p->option) + ".mid");
    const auto rhythm = (Rhythm) juce::jlimit(0, (int) Rhythm::Count - 1, juce::roundToInt(apvts.getRawParameterValue(PzIds::rhythm)->load()));
    const auto events = renderEvents(*p, rhythm, true);
    constexpr int tpq = 960;
    juce::MidiMessageSequence seq;
    seq.addEvent(juce::MidiMessage::textMetaEvent(3, "PRYZM " + juce::String(p->key.name())), 0);
    seq.addEvent(juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / juce::jmax(20.0, bpm.load()))), 0); // the project's tempo
    seq.addEvent(juce::MidiMessage::timeSignatureMetaEvent(4, 4), 0);
    for (const auto& e : events) {
        const double on = std::round(e.start * tpq), off = std::round((e.start + e.length) * tpq);
        seq.addEvent(juce::MidiMessage::noteOn(1, e.midi, juce::jlimit(0.05f, 1.0f, e.velocity)), on);
        seq.addEvent(juce::MidiMessage::noteOff(1, e.midi), juce::jmax(on + 1.0, off));
    }
    seq.addEvent(juce::MidiMessage::endOfTrack(), std::round(p->lengthBeats * tpq));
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

// ------------------------------------------------------------------------------------ state

void PryzmAudioProcessor::storeMaterial(juce::ValueTree& state) const {
    state.setProperty("seed", (juce::int64) seed, nullptr);
    state.setProperty("option", option, nullptr);
    juce::String ov;
    for (const auto& o : overrides) ov << o.first.first << "." << o.first.second << ":" << chordToString(o.second) << "|";
    state.setProperty("overrides", ov, nullptr);
    state.setProperty("fitReason", fitReason, nullptr);
    state.removeChild(state.getChildWithName("material"), nullptr);
    if (analysis == nullptr) return;
    juce::ValueTree m("material");
    m.setProperty("name", sourceName, nullptr);
    m.setProperty("path", sourcePath, nullptr);
    m.setProperty("start", sourceStart, nullptr);
    m.setProperty("anchor", anchorBeat.load(), nullptr);
    m.setProperty("bpm", analysis->bpm, nullptr);
    m.setProperty("length", analysis->lengthBeats, nullptr);
    m.setProperty("poly", analysis->polyphonic, nullptr);
    m.setProperty("tuning", analysis->tuningCents, nullptr);
    m.setProperty("notes", notesToString(analysis->notes), nullptr);
    juce::String chroma;
    for (const auto& c : analysis->chroma) {
        for (float v : c) chroma << juce::String(v, 3) << ",";
        chroma << ";";
    }
    m.setProperty("chroma", chroma, nullptr);
    juce::MemoryBlock ovw;
    for (float v : analysis->overview) { const auto b = (uint8_t) juce::jlimit(0, 255, juce::roundToInt(v * 255.0f)); ovw.append(&b, 1); }
    m.setProperty("overview", ovw.toBase64Encoding(), nullptr);
    state.appendChild(m, nullptr);
}

void PryzmAudioProcessor::restoreMaterial(const juce::ValueTree& state) {
    seed = (uint32_t) (juce::int64) state.getProperty("seed", (juce::int64) seed);
    if (seed == 0) seed = 1;
    option = (int) state.getProperty("option", 0);
    pendingOverrides.clear();
    for (const auto& item : juce::StringArray::fromTokens(state.getProperty("overrides").toString(), "|", "")) {
        const int colon = item.indexOfChar(':');
        Chord c;
        if (colon <= 0 || !chordFromString(item.substring(colon + 1), c)) continue;
        const auto where = item.substring(0, colon);
        const int dot = where.indexOfChar('.');
        if (dot > 0) pendingOverrides[{ where.substring(0, dot).getIntValue(), where.substring(dot + 1).getIntValue() }] = c;
        else pendingOverrides[{ option, where.getIntValue() }] = c;
    }
    fitReason = state.getProperty("fitReason").toString();
    const auto m = state.getChildWithName("material");
    if (!m.isValid()) { analysis.reset(); clip.reset(); guesses.clear(); sourceName.clear(); sourcePath.clear(); return; }
    auto a = std::make_shared<Analysis>();
    a->bpm = (double) m.getProperty("bpm", 120.0);
    a->lengthBeats = (double) m.getProperty("length", 16.0);
    a->polyphonic = (bool) m.getProperty("poly", false);
    a->tuningCents = (float) (double) m.getProperty("tuning", 0.0);
    a->notes = notesFromString(m.getProperty("notes").toString());
    for (const auto& row : juce::StringArray::fromTokens(m.getProperty("chroma").toString(), ";", "")) {
        std::array<float, 12> c {};
        const auto vals = juce::StringArray::fromTokens(row, ",", "");
        for (int i = 0; i < 12 && i < vals.size(); ++i) c[(size_t) i] = (float) vals[i].getDoubleValue();
        a->chroma.push_back(c);
    }
    juce::MemoryBlock ovw;
    if (ovw.fromBase64Encoding(m.getProperty("overview").toString()))
        for (size_t i = 0; i < ovw.getSize(); ++i) a->overview.push_back((float) (uint8_t) ovw[i] / 255.0f);
    sourceName = m.getProperty("name").toString();
    sourcePath = m.getProperty("path").toString();
    sourceStart = (double) m.getProperty("start", 0.0);
    anchorBeat.store((double) m.getProperty("anchor", 0.0));
    materialBpm.store(a->bpm);
    analysis = a;
    clip.reset();
    hintedKey = keyFromName(sourceName.toStdString(), hint);
    guesses = detectKey(*analysis, hintedKey ? &hint : nullptr);
}

void PryzmAudioProcessor::getStateInformation(juce::MemoryBlock& destData) {
    auto state = apvts.copyState(); // hosts may call this off the message thread: never write the live state
    presets->storeInto(state);
    storeMaterial(state);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void PryzmAudioProcessor::setStateInformation(const void* data, int sizeInBytes) {
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts.state.getType())) {
            const auto tree = juce::ValueTree::fromXml(*xml);
            // Parameters are restored right away, on whatever thread the host calls from (as in the
            // other plug-ins): a host or validator may read them back before the message loop runs.
            // Only the heavy part (material, generation, audition audio, undo) waits for the message thread.
            apvts.replaceState(tree);
            cua::restoreExactParameterValues(apvts, tree);
            presets->restoreFromState(tree);
            auto restore = [self = juce::WeakReference<PryzmAudioProcessor>(this), tree] {
                auto* p = self.get();
                if (p == nullptr) return;
                p->undo.clearUndoHistory();
                p->restoreMaterial(tree);
                p->startGeneration();
                if (p->sourcePath.isNotEmpty()) p->loadAuditionAudio(juce::File(p->sourcePath));
                p->notify();
            };
            if (juce::MessageManager::existsAndIsCurrentThread()) restore();
            else juce::MessageManager::callAsync(restore);
        }
}

juce::AudioProcessorEditor* PryzmAudioProcessor::createEditor() { return new PryzmEditor(*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PryzmAudioProcessor(); }
