#include "MidiStream.h"

#include <algorithm>
#include <cmath>

namespace seizmic {

namespace {

inline double wrapMod(double x, double period) {
    if (period <= 0.0) return 0.0;
    double m = std::fmod(x, period);
    if (m < 0.0) m += period;
    // Guard floating-point near-period wrap (-1e-15 -> period)
    if (m >= period) m = 0.0;
    return m;
}

} // namespace

void MidiStream::prepare(double sampleRate) {
    fs = std::max(8000.0, sampleRate);
    reset();
}

void MidiStream::reset() {
    wasPlaying = false;
    expectedNextPpq = -1.0;
    lastWrappedBeat = -1.0;
    active.fill({});
    activeNoteCount.fill(0);
}

int MidiStream::activeCount() const {
    int total = 0;
    for (auto c : activeNoteCount) total += (int) c;
    return total;
}

void MidiStream::emitNoteOff(int sampleOffset, int midi, std::vector<ScheduledMidiEvent>& outMidi) {
    if (midi < 0 || midi > 127) return;
    if (activeNoteCount[(size_t) midi] == 0) return; // Never emit stray noteOff!
    --activeNoteCount[(size_t) midi];
    if (activeNoteCount[(size_t) midi] == 0) {
        outMidi.push_back({ sampleOffset, midi, 0.0f, false });
    }
}

void MidiStream::releaseAllActive(int sampleOffset, std::vector<ScheduledMidiEvent>& outMidi) {
    for (auto& slot : active) {
        if (!slot.used) continue;
        emitNoteOff(sampleOffset, slot.midi, outMidi);
        slot.used = false;
        slot.midi = -1;
        slot.remainingSamples = 0;
    }
    // Safety sweep in case counts ever diverged
    for (int m = 0; m < 128; ++m) {
        if (activeNoteCount[(size_t) m] > 0) {
            activeNoteCount[(size_t) m] = 0;
            outMidi.push_back({ sampleOffset, m, 0.0f, false });
        }
    }
}

void MidiStream::emitNoteOn(int sampleOffset, int midi, float vel, int64_t durationSamples, std::vector<ScheduledMidiEvent>& outMidi) {
    if (midi < 0 || midi > 127) return;

    // If a pre-existing note of the same pitch is still active, release it right at sampleOffset
    for (auto& slot : active) {
        if (slot.used && slot.midi == midi) {
            emitNoteOff(sampleOffset, midi, outMidi);
            slot.used = false;
            slot.midi = -1;
            slot.remainingSamples = 0;
        }
    }
    // Guard against extreme mid-block tempo jumps: if a noteOff for the same pitch was already
    // scheduled at >= sampleOffset in this block, pull it to sampleOffset so it never cuts the new note.
    for (auto& ev : outMidi) {
        if (!ev.isNoteOn && ev.midi == midi && ev.sampleOffset >= sampleOffset) {
            ev.sampleOffset = sampleOffset;
        }
    }

    const float v = std::clamp(vel, 0.05f, 1.0f);
    outMidi.push_back({ sampleOffset, midi, v, true });

    // If remainingSamples after block end is <= 0, the caller already emitted the intra-block noteOff
    if (durationSamples <= 0) return;

    // Find a free active slot (or steal the one closest to ending)
    int freeIdx = -1;
    int stealIdx = 0;
    int64_t minRem = active[0].remainingSamples;
    for (int i = 0; i < kMaxActiveNotes; ++i) {
        if (!active[(size_t) i].used) { freeIdx = i; break; }
        if (active[(size_t) i].remainingSamples < minRem) {
            minRem = active[(size_t) i].remainingSamples;
            stealIdx = i;
        }
    }
    if (freeIdx < 0) {
        emitNoteOff(sampleOffset, active[(size_t) stealIdx].midi, outMidi);
        freeIdx = stealIdx;
    }

    active[(size_t) freeIdx] = { true, midi, durationSamples };
    ++activeNoteCount[(size_t) midi];
}

void MidiStream::schedulePatternRange(const PlayData& data,
                                      double fromBeat,
                                      double toBeat,
                                      double blockStartBeat,
                                      double samplesPerBeat,
                                      int numSamples,
                                      std::vector<ScheduledMidiEvent>& outMidi) {
    const double eps = 1e-7;
    for (const auto& n : data.pattern.notes) {
        if (n.startBeat + eps < fromBeat || n.startBeat + eps >= toBeat) continue;
        double deltaBeats = n.startBeat - blockStartBeat;
        if (deltaBeats < -eps) deltaBeats += data.pattern.loopBeats;
        const int offset = std::clamp((int) std::llround(deltaBeats * samplesPerBeat), 0, numSamples - 1);
        const int64_t durSamples = std::max<int64_t>(1, (int64_t) std::llround(n.lengthBeats * samplesPerBeat));
        const int64_t endSampleInBlock = (int64_t) offset + durSamples;

        if (endSampleInBlock < numSamples) {
            // Starts and ends inside this same audio block
            emitNoteOn(offset, n.midi, n.velocity, 0, outMidi);
            outMidi.push_back({ (int) endSampleInBlock, n.midi, 0.0f, false });
        } else {
            // Carries into subsequent blocks with exact remaining sample count
            emitNoteOn(offset, n.midi, n.velocity, endSampleInBlock - numSamples, outMidi);
        }
    }
}

void MidiStream::scheduleDrumRange(float swing01,
                                   double fromBeat,
                                   double toBeat,
                                   double blockStartBeat,
                                   double samplesPerBeat,
                                   int numSamples,
                                   std::vector<ScheduledDrumEvent>& outDrums) {
    const double eps = 1e-7;
    auto checkHit = [&](double beatInBar, ScheduledDrumEvent::Kind kind, float vel) {
        if (beatInBar + eps < fromBeat || beatInBar + eps >= toBeat) return;
        double delta = beatInBar - blockStartBeat;
        if (delta < -eps) delta += 4.0;
        const int offset = std::clamp((int) std::llround(delta * samplesPerBeat), 0, numSamples - 1);
        outDrums.push_back({ offset, kind, vel });
    };

    for (int beat = 0; beat < 4; ++beat) {
        checkHit((double) beat, ScheduledDrumEvent::Kind::Kick, 0.98f);
        if (beat == 1 || beat == 3)
            checkHit((double) beat, ScheduledDrumEvent::Kind::Clap, 0.85f);
        checkHit((double) beat + 0.5, ScheduledDrumEvent::Kind::HatOpen, 0.72f);
        const int oddStep = beat * 4 + 3;
        const double swung16 = (double) oddStep * 0.25 + swingOffsetBeats(oddStep, swing01);
        checkHit(swung16, ScheduledDrumEvent::Kind::HatClosed, 0.36f);
    }
}

void MidiStream::process(const PlayData* data,
                         int numSamples,
                         double startPpq,
                         double bpm,
                         bool isPlaying,
                         bool emitDrums,
                         std::vector<ScheduledMidiEvent>& outMidi,
                         std::vector<ScheduledDrumEvent>* outDrums) {
    outMidi.clear();
    if (outDrums != nullptr) outDrums->clear();

    if (numSamples <= 0) return;

    if (!isPlaying || data == nullptr || data->pattern.loopBeats <= 0.0) {
        if (wasPlaying || activeCount() > 0) releaseAllActive(0, outMidi);
        wasPlaying = false;
        expectedNextPpq = -1.0;
        lastWrappedBeat = -1.0;
        return;
    }

    const double safeBpm = std::clamp(bpm, 20.0, 300.0);
    const double samplesPerBeat = (60.0 / safeBpm) * fs;
    const double blockBeats = (double) numSamples / samplesPerBeat;
    const double loopBeats = data->pattern.loopBeats;

    // Detect discontinuity (transport start, seek/scrub, or DAW cycle loop wrap)
    const bool discontinuous = !wasPlaying || expectedNextPpq < 0.0 || std::abs(startPpq - expectedNextPpq) > 0.06;
    if (discontinuous) {
        const double prevWrapped = (expectedNextPpq >= 0.0) ? wrapMod(expectedNextPpq, loopBeats) : -1.0;
        const double nowWrapped  = wrapMod(startPpq, loopBeats);
        const bool cleanCycleWrap = wasPlaying && expectedNextPpq >= 0.0
                                    && (std::abs(nowWrapped - prevWrapped) < 0.06
                                        || std::abs((nowWrapped + loopBeats) - prevWrapped) < 0.06
                                        || std::abs((prevWrapped + loopBeats) - nowWrapped) < 0.06);
        if (!cleanCycleWrap) {
            releaseAllActive(0, outMidi);
        }
    }

    // 1. Decrement pre-existing active notes by this block's samples and emit scheduled noteOffs.
    for (auto& slot : active) {
        if (!slot.used) continue;
        if (slot.remainingSamples < numSamples) {
            const int offSample = std::clamp((int) slot.remainingSamples, 0, numSamples - 1);
            emitNoteOff(offSample, slot.midi, outMidi);
            slot.used = false;
            slot.midi = -1;
            slot.remainingSamples = 0;
        } else {
            slot.remainingSamples -= numSamples;
        }
    }

    // 2. Schedule noteOns inside wrapped [wStart, wStart + blockBeats)
    const double wStart = wrapMod(startPpq, loopBeats);
    const double wEnd   = wStart + blockBeats;
    if (wEnd <= loopBeats) {
        schedulePatternRange(*data, wStart, wEnd, wStart, samplesPerBeat, numSamples, outMidi);
    } else {
        schedulePatternRange(*data, wStart, loopBeats, wStart, samplesPerBeat, numSamples, outMidi);
        schedulePatternRange(*data, 0.0, wEnd - loopBeats, wStart, samplesPerBeat, numSamples, outMidi);
    }

    // 3. Optional swung reference drum groove (4.0 beat cycle)
    if (emitDrums && outDrums != nullptr) {
        const double dStart = wrapMod(startPpq, 4.0);
        const double dEnd   = dStart + blockBeats;
        if (dEnd <= 4.0) {
            scheduleDrumRange(data->swing, dStart, dEnd, dStart, samplesPerBeat, numSamples, *outDrums);
        } else {
            scheduleDrumRange(data->swing, dStart, 4.0, dStart, samplesPerBeat, numSamples, *outDrums);
            scheduleDrumRange(data->swing, 0.0, dEnd - 4.0, dStart, samplesPerBeat, numSamples, *outDrums);
        }
        std::sort(outDrums->begin(), outDrums->end(), [](const ScheduledDrumEvent& a, const ScheduledDrumEvent& b) {
            return a.sampleOffset < b.sampleOffset;
        });
    }

    // 4. Sort MIDI events by sampleOffset (noteOff before noteOn at identical offset)
    std::sort(outMidi.begin(), outMidi.end(), [](const ScheduledMidiEvent& a, const ScheduledMidiEvent& b) {
        if (a.sampleOffset != b.sampleOffset) return a.sampleOffset < b.sampleOffset;
        return (!a.isNoteOn && b.isNoteOn);
    });

    wasPlaying = true;
    expectedNextPpq = startPpq + blockBeats;
    lastWrappedBeat = wStart;
}

} // namespace seizmic
