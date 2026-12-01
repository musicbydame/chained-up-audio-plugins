// seizmic-cli: pure-C++ command-line inspector & WAV preview renderer for SEIZMIC.
//   seizmic-cli [--style tech_house|latin_tech|min_deep_tech|minimal_bass|funk_disco|uk_garage]
//            [--all-styles] [--seed N] [--bars 1|2|4] [--key 0..11] [--scale minor|...]
//            [--density 0..1] [--length 0..1] [--slide 0..1] [--swing 0..1] [--range 1|2|3]
//            [--voice 0..5] [--bpm N] [--drums 0|1] [--audit] [--render out.wav]

#include "BassSynth.h"
#include "BassTheory.h"
#include "Generator.h"
#include "MidiStream.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <set>
#include <string>
#include <vector>

using namespace seizmic;

namespace {

void printPattern(const BassPattern& pat, const GenParams& params, bool audit) {
    std::printf("=== %s | %s %s | %d bars | seed #%u | %zu notes ===\n",
                styleInfo(pat.style).name, keyName(pat.key), scaleName(pat.scale),
                pat.bars, pat.seed, pat.notes.size());

    int lo = 127, hi = 0;
    for (const auto& n : pat.notes) { lo = std::min(lo, n.midi); hi = std::max(hi, n.midi); }
    if (lo > hi) { lo = params.baseOctaveMidi(); hi = lo + 12; }

    // Print step header
    std::printf("      ");
    for (int s = 0; s < pat.bars * 16; ++s) {
        if (s > 0 && s % 16 == 0) std::printf("|");
        if (s % 4 == 0) std::printf("%d", (s % 16) / 4 + 1);
        else std::printf(".");
    }
    std::printf("\n");

    // Distinct pitches top-to-bottom
    std::set<int> pitches;
    for (const auto& n : pat.notes) pitches.insert(n.midi);
    for (auto it = pitches.rbegin(); it != pitches.rend(); ++it) {
        const int m = *it;
        std::printf("%-4s |", midiNoteName(m).c_str());
        for (int s = 0; s < pat.bars * 16; ++s) {
            if (s > 0 && s % 16 == 0) std::printf("|");
            const BassNote* hit = nullptr;
            for (const auto& n : pat.notes)
                if (n.step == s && n.midi == m) { hit = &n; break; }
            if (hit != nullptr) std::printf("%c", hit->slide ? '/' : (hit->locked ? '*' : '#'));
            else std::printf((s % 4 == 0) ? ":" : " ");
        }
        std::printf("|\n");
    }

    if (audit) {
        int downbeats = 0, off8 = 0, slides = 0, bottomOct = 0;
        std::set<int> pcs;
        const int baseRoot = degreeToMidi(pat.key, pat.scale, params.baseOctaveMidi(), 0, 0);
        for (const auto& n : pat.notes) {
            pcs.insert(pcOf(n.midi));
            if (n.step % 16 == 0) ++downbeats;
            if (n.step % 4 == 2) ++off8;
            if (n.slide) ++slides;
            if (n.midi < baseRoot + 12) ++bottomOct;
        }
        const double pctBottom = pat.notes.empty() ? 0.0 : 100.0 * (double) bottomOct / (double) pat.notes.size();
        std::printf("  audit: pcs=%zu, beat1_hits=%d, offbeat8=%d, slides=%d, bottom_oct=%.0f%%, span=%d st\n",
                    pcs.size(), downbeats, off8, slides, pctBottom, hi - lo);
    }
    std::printf("\n");
}

bool writeStereoWav(const std::string& path, const std::vector<float>& l, const std::vector<float>& r, int fs) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    const uint32_t frames = (uint32_t) l.size();
    const uint32_t dataBytes = frames * 4u;
    const uint32_t riffSize = 36u + dataBytes;
    auto u16 = [&](uint16_t v) { f.write((const char*) &v, 2); };
    auto u32 = [&](uint32_t v) { f.write((const char*) &v, 4); };
    f.write("RIFF", 4); u32(riffSize); f.write("WAVE", 4);
    f.write("fmt ", 4); u32(16); u16(1); u16(2); u32((uint32_t) fs); u32((uint32_t) fs * 4u); u16(4); u16(16);
    f.write("data", 4); u32(dataBytes);
    for (uint32_t i = 0; i < frames; ++i) {
        const int16_t sl = (int16_t) std::clamp((int) std::llround(l[i] * 32767.0f), -32768, 32767);
        const int16_t sr = (int16_t) std::clamp((int) std::llround(r[i] * 32767.0f), -32768, 32767);
        f.write((const char*) &sl, 2);
        f.write((const char*) &sr, 2);
    }
    return true;
}

} // namespace

int main(int argc, char** argv) {
    GenParams p;
    bool allStyles = false;
    bool audit = false;
    bool withDrums = true;
    int voiceIdx = 0;
    double bpm = 126.0;
    std::string renderPath;

    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto nextStr = [&]() -> std::string { return i + 1 < argc ? argv[++i] : ""; };
        auto nextF   = [&]() -> double { return i + 1 < argc ? std::atof(argv[++i]) : 0.0; };
        if (a == "--style")      p.style = styleFromId(nextStr());
        else if (a == "--all-styles") allStyles = true;
        else if (a == "--seed")  p.seed = (uint32_t) std::max(1, (int) nextF());
        else if (a == "--bars")  p.bars = (int) nextF();
        else if (a == "--key")   p.key = wrap12((int) nextF());
        else if (a == "--scale") p.scale = scaleFromId(nextStr());
        else if (a == "--density") p.density = (float) nextF();
        else if (a == "--length")  p.length = (float) nextF();
        else if (a == "--slide")   p.slide = (float) nextF();
        else if (a == "--swing")   p.swing = (float) nextF();
        else if (a == "--range")   p.rangeOctaves = std::clamp((int) nextF(), 1, 3);
        else if (a == "--octave")  p.octaveIndex = std::clamp((int) nextF(), 0, 2);
        else if (a == "--voice")   voiceIdx = std::clamp((int) nextF(), 0, (int) BassVoice::Count - 1);
        else if (a == "--bpm")     bpm = std::clamp(nextF(), 60.0, 200.0);
        else if (a == "--drums")   withDrums = (int) nextF() != 0;
        else if (a == "--audit")   audit = true;
        else if (a == "--render")  renderPath = nextStr();
    }

    if (allStyles) {
        for (int s = 0; s < (int) Style::Count; ++s) {
            GenParams sp = p;
            sp.style = (Style) s;
            printPattern(generatePattern(sp), sp, audit);
        }
    } else {
        const auto pat = generatePattern(p);
        printPattern(pat, p, audit);

        if (!renderPath.empty()) {
            constexpr int fs = 48000;
            constexpr int block = 256;
            const double samplesPerBeat = (60.0 / bpm) * (double) fs;
            const int totalSamples = (int) std::llround(pat.loopBeats * 2.0 * samplesPerBeat); // 2 loop passes

            PlayData pd { pat, p.swing };
            MidiStream stream;
            MonoBassSynth synth;
            DrumGroove drums;
            stream.prepare(fs);
            synth.prepare(fs);
            synth.setVoice((BassVoice) voiceIdx);
            drums.prepare(fs);

            std::vector<float> outL((size_t) totalSamples, 0.0f), outR((size_t) totalSamples, 0.0f);
            std::vector<ScheduledMidiEvent> midis;
            std::vector<ScheduledDrumEvent> drumEvs;

            for (int pos = 0; pos < totalSamples; pos += block) {
                const int n = std::min(block, totalSamples - pos);
                const double ppq = (double) pos / samplesPerBeat;
                stream.process(&pd, n, ppq, bpm, true, withDrums, midis, &drumEvs);

                // Sample-accurate segmented rendering inside the block
                int cursor = 0;
                size_t mi = 0, di = 0;
                while (cursor < n) {
                    int nextEv = n;
                    if (mi < midis.size()) nextEv = std::min(nextEv, midis[mi].sampleOffset);
                    if (di < drumEvs.size()) nextEv = std::min(nextEv, drumEvs[di].sampleOffset);
                    if (nextEv > cursor) {
                        const int seg = nextEv - cursor;
                        synth.render(outL.data() + pos + cursor, outR.data() + pos + cursor, seg, 0.80f);
                        if (withDrums) drums.render(outL.data() + pos + cursor, outR.data() + pos + cursor, seg, 0.60f);
                        cursor = nextEv;
                    }
                    while (mi < midis.size() && midis[mi].sampleOffset <= cursor) {
                        if (midis[mi].isNoteOn) synth.noteOn(midis[mi].midi, midis[mi].velocity);
                        else synth.noteOff(midis[mi].midi);
                        ++mi;
                    }
                    while (di < drumEvs.size() && drumEvs[di].sampleOffset <= cursor) {
                        const auto& d = drumEvs[di];
                        if (d.kind == ScheduledDrumEvent::Kind::Kick) drums.triggerKick(d.velocity);
                        else if (d.kind == ScheduledDrumEvent::Kind::Clap) drums.triggerClap(d.velocity);
                        else drums.triggerHat(d.kind == ScheduledDrumEvent::Kind::HatOpen, d.velocity);
                        ++di;
                    }
                }
            }
            if (writeStereoWav(renderPath, outL, outR, fs))
                std::printf("rendered %s (%.2fs @ %.1f BPM, voice=%s)\n", renderPath.c_str(),
                            (double) totalSamples / fs, bpm, bassVoiceName((BassVoice) voiceIdx));
        }
    }
    return 0;
}
