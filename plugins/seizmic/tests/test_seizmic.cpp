#include "TestHarness.h"
#include "BassSynth.h"
#include "BassTheory.h"
#include "Generator.h"
#include "MidiStream.h"

#include <cmath>
#include <map>
#include <set>
#include <vector>

using namespace seizmic;

TEST(ableton_yamaha_octave_naming) {
    CHECK(octaveOf(60) == 3);
    CHECK(octaveOf(48) == 2);
    CHECK(octaveOf(36) == 1);
    CHECK(midiNoteName(60) == "C3");
    CHECK(midiNoteName(48) == "C2");
    CHECK(midiNoteName(36) == "C1");
    CHECK(midiNoteName(51, true) == "Eb2");
    CHECK(midiNoteName(55) == "G2");
    GenParams p;
    CHECK(p.octaveIndex == 1);
    CHECK(p.baseOctaveMidi() == 48); // Ableton C2 default
}

TEST(determinism_and_seed_replay) {
    for (int s = 0; s < (int) Style::Count; ++s) {
        GenParams p;
        p.style = (Style) s;
        p.seed = 482913u + (uint32_t) s * 137u;
        p.bars = 4;
        const auto a = generatePattern(p);
        const auto b = generatePattern(p);
        CHECK(a.notes.size() == b.notes.size());
        for (size_t i = 0; i < a.notes.size(); ++i) {
            CHECK(a.notes[i].step == b.notes[i].step);
            CHECK(a.notes[i].midi == b.notes[i].midi);
            CHECK(std::abs(a.notes[i].startBeat - b.notes[i].startBeat) < 1e-9);
            CHECK(std::abs(a.notes[i].lengthBeats - b.notes[i].lengthBeats) < 1e-9);
            CHECK(a.notes[i].slide == b.notes[i].slide);
        }
    }
}

TEST(tech_house_exact_density_table) {
    const float densities[5] = { 0.0f, 0.25f, 0.50f, 0.75f, 1.0f };
    const int expected[5]    = { 2, 6, 9, 13, 16 };
    for (int i = 0; i < 5; ++i) {
        GenParams p;
        p.style = Style::TechHouse;
        p.bars = 1;
        p.density = densities[i];
        p.seed = 123456;
        const auto pat = generatePattern(p);
        CHECK_MSG((int) pat.notes.size() == expected[i],
                  "density=%.2f got=%d expected=%d", densities[i], (int) pat.notes.size(), expected[i]);
    }
}

TEST(monotonic_density_all_styles) {
    for (int s = 0; s < (int) Style::Count; ++s) {
        for (uint32_t seed = 100; seed < 120; ++seed) {
            GenParams p;
            p.style = (Style) s;
            p.bars = 1;
            p.seed = seed * 997u;
            std::set<int> prevSteps;
            for (int stepD = 0; stepD <= 10; ++stepD) {
                p.density = (float) stepD / 10.0f;
                const auto pat = generatePattern(p);
                std::set<int> curSteps;
                for (const auto& n : pat.notes) curSteps.insert(n.step);
                for (int ps : prevSteps) {
                    CHECK_MSG(curSteps.count(ps) == 1,
                              "style=%d seed=%u d=%.1f dropped step %d", s, p.seed, p.density, ps);
                }
                prevSteps = curSteps;
            }
        }
    }
}

TEST(non_destructive_length_slide_swing) {
    GenParams base;
    base.style = Style::TechHouse;
    base.seed = 777123;
    base.bars = 2;
    base.density = 0.5f;
    base.length = 0.0f;
    base.slide = 0.0f;
    base.swing = 0.0f;
    const auto p0 = generatePattern(base);

    GenParams mod = base;
    mod.length = 0.85f;
    mod.slide = 0.70f;
    mod.swing = 0.65f;
    const auto p1 = generatePattern(mod);

    CHECK(p0.notes.size() == p1.notes.size());
    bool anyLenChanged = false;
    bool anySlideAdded = false;
    bool anySwingMoved = false;
    for (size_t i = 0; i < p0.notes.size(); ++i) {
        CHECK(p0.notes[i].step == p1.notes[i].step);
        CHECK(p0.notes[i].midi == p1.notes[i].midi);
        if (std::abs(p0.notes[i].lengthBeats - p1.notes[i].lengthBeats) > 0.01) anyLenChanged = true;
        if (p1.notes[i].slide) anySlideAdded = true;
        if ((p1.notes[i].step & 1) && (p1.notes[i].startBeat > p0.notes[i].startBeat + 0.01)) anySwingMoved = true;
    }
    CHECK(anyLenChanged);
    CHECK(anySlideAdded);
    CHECK(anySwingMoved);
}

TEST(twelve_thousand_seed_fuzz_invariants) {
    for (int s = 0; s < (int) Style::Count; ++s) {
        int duplicateErrors = 0;
        int scaleErrors = 0;
        int rootErrors = 0;
        int overlapErrors = 0;
        int rangeReachErrors = 0;
        int minimalPitchErrors = 0;

        for (uint32_t i = 1; i <= 2000; ++i) {
            GenParams p;
            p.style = (Style) s;
            p.seed = i * 487u % 999999u + 1u;
            p.key = (int) (i % 12);
            p.scale = (Scale) (i % (int) Scale::Count);
            p.bars = (i % 3 == 0) ? 1 : (i % 3 == 1 ? 2 : 4);
            p.rangeOctaves = (int) (i % 3) + 1;
            p.density = (float) ((i * 17) % 101) / 100.0f;
            p.length = (float) ((i * 29) % 101) / 100.0f;
            p.slide = (float) ((i * 43) % 101) / 100.0f;
            p.swing = (float) ((i * 59) % 101) / 100.0f;

            const auto pat = generatePattern(p);
            if (pat.notes.empty()) continue;

            // First note must be root
            if (pcOf(pat.notes.front().midi) != wrap12(p.key)) ++rootErrors;

            std::set<int> seenSteps;
            std::set<int> pitchClasses;
            int maxOctShift = 0;
            int baseOctCount = 0;
            const int baseRootMidi = degreeToMidi(p.key, p.scale, p.baseOctaveMidi(), 0, 0);

            for (size_t idx = 0; idx < pat.notes.size(); ++idx) {
                const auto& n = pat.notes[idx];
                if (!seenSteps.insert(n.step).second) ++duplicateErrors;
                if (idx > 0 && n.step <= pat.notes[idx - 1].step) ++duplicateErrors;
                if (!isInScale(n.midi, p.key, p.scale)) ++scaleErrors;
                pitchClasses.insert(pcOf(n.midi));

                const int octDiff = (n.midi - baseRootMidi) / 12;
                maxOctShift = std::max(maxOctShift, octDiff);
                if (n.midi < baseRootMidi + 12) ++baseOctCount;

                if (idx + 1 < pat.notes.size()) {
                    const auto& nxt = pat.notes[idx + 1];
                    const double end = n.startBeat + n.lengthBeats;
                    if (!nxt.slide && end > nxt.startBeat + 1e-6) ++overlapErrors;
                    if (nxt.slide && n.midi == nxt.midi) ++overlapErrors;
                }
                if (n.startBeat + n.lengthBeats > pat.loopBeats + 1e-6) ++overlapErrors;
            }

            if (p.rangeOctaves >= 2 && pat.notes.size() >= 2 && maxOctShift < p.rangeOctaves - 1)
                ++rangeReachErrors;
            if (p.style == Style::MinimalBass && pitchClasses.size() > 2)
                ++minimalPitchErrors;
        }

        CHECK_MSG(duplicateErrors == 0, "style=%d duplicateErrors=%d", s, duplicateErrors);
        CHECK_MSG(scaleErrors == 0, "style=%d scaleErrors=%d", s, scaleErrors);
        CHECK_MSG(rootErrors == 0, "style=%d rootErrors=%d", s, rootErrors);
        CHECK_MSG(overlapErrors == 0, "style=%d overlapErrors=%d", s, overlapErrors);
        CHECK_MSG(rangeReachErrors == 0, "style=%d rangeReachErrors=%d", s, rangeReachErrors);
        CHECK_MSG(minimalPitchErrors == 0, "style=%d minimalPitchErrors=%d", s, minimalPitchErrors);
    }
}

TEST(kept_notes_and_in_grid_edits) {
    GenParams p;
    p.style = Style::TechHouse;
    p.bars = 2;
    p.seed = 111111;

    KeptNote keep;
    keep.step = 6;
    keep.midi = 55; // G2
    keep.lengthBeats = 0.40;
    keep.customLength = true;
    keep.slide = false;

    KeptNote suppress;
    suppress.step = 2;
    suppress.suppressed = true;

    const std::vector<KeptNote> edits { keep, suppress };

    for (uint32_t seed : { 111111u, 222222u, 333333u, 999999u }) {
        p.seed = seed;
        const auto pat = generatePattern(p, edits);
        bool foundKept = false;
        bool foundSuppressed = false;
        for (const auto& n : pat.notes) {
            if (n.step == 6) {
                foundKept = true;
                CHECK(n.midi == 55);
                CHECK(n.locked);
            }
            if (n.step == 2) foundSuppressed = true;
        }
        CHECK(foundKept);
        CHECK(!foundSuppressed);
    }
}

TEST(from_midi_detection_and_vary) {
    // Classic F Phrygian bassline: F2, F2, Gb2, Ab2, C3, F2
    std::vector<RawMidiNote> raw {
        { 0.0,  0.20, 53, 0.9f }, // F2
        { 0.5,  0.20, 53, 0.9f }, // F2
        { 0.75, 0.20, 54, 0.8f }, // Gb2
        { 1.5,  0.20, 56, 0.85f }, // Ab2
        { 2.5,  0.20, 60, 0.9f }, // C3
        { 3.5,  0.20, 53, 0.9f }, // F2
    };
    const auto clip = quantizeImportedMidi(raw, 4.0);
    CHECK(clip.valid());
    CHECK(clip.detectedKey == 5); // F
    CHECK(clip.detectedScale == Scale::Phrygian);

    GenParams p;
    p.fromMidi = true;
    p.key = clip.detectedKey;
    p.scale = clip.detectedScale;
    p.octaveIndex = 1; // C2
    p.bars = 1;
    p.vary = 0.0f;
    const auto exact = generatePattern(p, {}, &clip);
    CHECK(exact.notes.size() == clip.notes.size());

    p.vary = 0.85f;
    p.seed = 424242;
    const auto varied = generatePattern(p, {}, &clip);
    CHECK(!varied.notes.empty());
    for (const auto& n : varied.notes) CHECK(isInScale(n.midi, p.key, p.scale));
}

TEST(bass_synth_and_drums_dsp_safety) {
    const double fs = 48000.0;
    const int n = 4096;
    std::vector<float> l(n), r(n);

    for (int v = 0; v < (int) BassVoice::Count; ++v) {
        MonoBassSynth syn;
        syn.prepare(fs);
        syn.setVoice((BassVoice) v);
        std::fill(l.begin(), l.end(), 0.0f);
        std::fill(r.begin(), r.end(), 0.0f);

        syn.noteOn(36, 0.9f); // C1 low sub
        syn.render(l.data(), r.data(), n / 2, 0.8f);
        syn.noteOn(43, 0.9f); // Legato glide to G1
        syn.noteOff(36);
        syn.render(l.data() + n / 2, r.data() + n / 2, n / 2, 0.8f);

        float peak = 0.0f;
        bool bad = false;
        for (int i = 0; i < n; ++i) {
            if (!std::isfinite(l[i]) || !std::isfinite(r[i])) bad = true;
            peak = std::max(peak, std::max(std::abs(l[i]), std::abs(r[i])));
        }
        CHECK_MSG(!bad, "voice=%d produced NaN/Inf", v);
        CHECK_MSG(peak > 0.05f && peak < 1.2f, "voice=%d peak=%.3f", v, peak);
    }

    DrumGroove drums;
    drums.prepare(fs);
    std::fill(l.begin(), l.end(), 0.0f);
    std::fill(r.begin(), r.end(), 0.0f);
    drums.triggerKick(1.0f);
    drums.triggerClap(0.85f);
    drums.triggerHat(true, 0.75f);
    drums.render(l.data(), r.data(), n, 0.6f);
    float dPeak = 0.0f;
    for (int i = 0; i < n; ++i) {
        CHECK(std::isfinite(l[i]) && std::isfinite(r[i]));
        dPeak = std::max(dPeak, std::abs(l[i]));
    }
    CHECK(dPeak > 0.05f && dPeak < 1.5f);
}

TEST(midi_stream_loop_wrap_and_seek_stress) {
    // Reproduces the exact DAW cycle-loop scenario that caused SPIT FX's v1.3.1 2ms-blip bug
    // and stray noteOff bug: 10 consecutive passes of a 2-bar (8-beat) DAW loop where host PPQ
    // wraps from 8.0 back to 0.0 on every pass, followed by playhead scrubs and transport Stop.
    GenParams p;
    p.style = Style::TechHouse;
    p.bars = 2;
    p.density = 0.65f;
    p.length = 0.55f;
    p.slide = 0.35f;
    p.seed = 482913;

    PlayData pd;
    pd.pattern = generatePattern(p);
    pd.swing = p.swing;

    const double fs = 48000.0;
    const double bpm = 128.0;
    const int block = 256;
    const double samplesPerBeat = (60.0 / bpm) * fs;
    const int loopSamples = (int) std::llround(pd.pattern.loopBeats * samplesPerBeat);

    MidiStream stream;
    stream.prepare(fs);

    std::vector<ScheduledMidiEvent> evs;
    std::map<int, int64_t> activeOnSample;
    int strayNoteOffs = 0;
    std::vector<int64_t> pass1Durations;
    std::vector<int64_t> pass10Durations;

    int64_t globalSample = 0;
    for (int pass = 0; pass < 10; ++pass) {
        for (int pos = 0; pos < loopSamples; pos += block) {
            const int n = std::min(block, loopSamples - pos);
            const double hostPpq = (double) pos / samplesPerBeat; // Jumps back to 0.0 on every pass!
            stream.process(&pd, n, hostPpq, bpm, true, false, evs, nullptr);

            for (const auto& e : evs) {
                const int64_t t = globalSample + e.sampleOffset;
                if (e.isNoteOn) {
                    activeOnSample[e.midi] = t;
                } else {
                    auto it = activeOnSample.find(e.midi);
                    if (it == activeOnSample.end()) {
                        ++strayNoteOffs;
                    } else {
                        const int64_t dur = t - it->second;
                        if (pass == 0) pass1Durations.push_back(dur);
                        if (pass == 9) pass10Durations.push_back(dur);
                        activeOnSample.erase(it);
                    }
                }
            }
            globalSample += n;
        }
    }

    // Random playhead scrubs (must never emit stray noteOffs!)
    for (double jumpPpq : { 3.25, 0.10, 6.75, 1.50 }) {
        stream.process(&pd, block, jumpPpq, bpm, true, false, evs, nullptr);
        for (const auto& e : evs) {
            if (e.isNoteOn) activeOnSample[e.midi] = globalSample + e.sampleOffset;
            else {
                auto it = activeOnSample.find(e.midi);
                if (it == activeOnSample.end()) ++strayNoteOffs;
                else activeOnSample.erase(it);
            }
        }
        globalSample += block;
    }

    // Transport stop must release all remaining active notes with zero stray noteOffs
    stream.process(&pd, block, 0.0, bpm, false, false, evs, nullptr);
    for (const auto& e : evs) {
        CHECK(!e.isNoteOn);
        auto it = activeOnSample.find(e.midi);
        if (it == activeOnSample.end()) ++strayNoteOffs;
        else activeOnSample.erase(it);
    }

    // Extra stopped blocks must emit ZERO events (zero stray noteOffs)
    stream.process(&pd, block, 2.0, bpm, false, false, evs, nullptr);
    CHECK(evs.empty());

    CHECK_MSG(strayNoteOffs == 0, "strayNoteOffs=%d", strayNoteOffs);
    CHECK_MSG(activeOnSample.empty(), "stuckNotes=%d", (int) activeOnSample.size());
    CHECK(stream.activeCount() == 0);
    CHECK(!pass1Durations.empty());
    CHECK(pass1Durations.size() == pass10Durations.size());
    for (size_t i = 0; i < std::min(pass1Durations.size(), pass10Durations.size()); ++i) {
        CHECK_MSG(std::abs(pass1Durations[i] - pass10Durations[i]) <= 2,
                  "note %zu shrunk across loop wrap: pass1=%lld pass10=%lld",
                  i, (long long) pass1Durations[i], (long long) pass10Durations[i]);
    }
}
