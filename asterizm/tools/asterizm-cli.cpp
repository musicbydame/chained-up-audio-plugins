// asterizm-cli: prints what ASTERIZM hears and the progressions it writes, without a host.
//   asterizm-cli [file.wav] [--bpm N] [--density 0..1] [--colour 0..1] [--flavour 0..5] [--rate 0..4]
//                [--bass 0..3] [--seed N] [--key "C minor"]
// With no file it harmonises a few built-in melodies.

#include "Analyzer.h"
#include "Generator.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

using namespace asterizm;

namespace {

bool readWav(const char* path, std::vector<float>& mono, double& fs) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::vector<char> d((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    if (d.size() < 44 || std::memcmp(d.data(), "RIFF", 4) != 0) return false;
    size_t p = 12;
    int ch = 0, bits = 0, fmt = 0;
    while (p + 8 <= d.size()) {
        const uint32_t len = *(const uint32_t*) (d.data() + p + 4);
        if (std::memcmp(d.data() + p, "fmt ", 4) == 0) {
            fmt = *(const uint16_t*) (d.data() + p + 8);
            ch = *(const uint16_t*) (d.data() + p + 10);
            fs = *(const uint32_t*) (d.data() + p + 12);
            bits = *(const uint16_t*) (d.data() + p + 22);
        } else if (std::memcmp(d.data() + p, "data", 4) == 0) {
            const size_t bytes = bits / 8, frames = std::min<size_t>(len, d.size() - p - 8) / (bytes * ch);
            mono.assign(frames, 0.0f);
            const unsigned char* s = (const unsigned char*) d.data() + p + 8;
            for (size_t i = 0; i < frames; ++i)
                for (int c = 0; c < ch; ++c) {
                    const unsigned char* q = s + (i * ch + c) * bytes;
                    float v = 0.0f;
                    if (fmt == 3 && bits == 32) v = *(const float*) q;
                    else if (bits == 16) v = (int16_t) (q[0] | q[1] << 8) / 32768.0f;
                    else if (bits == 24) v = (float) ((int32_t) ((q[0] << 8) | (q[1] << 16) | (q[2] << 24)) >> 8) / 8388608.0f;
                    else if (bits == 32) v = (float) (*(const int32_t*) q) / 2147483648.0f;
                    mono[i] += v / ch;
                }
            return true;
        }
        p += 8 + len + (len & 1);
    }
    return false;
}

void print(const Analysis& a, const Key& k, const Settings& s) {
    std::printf("key %s, %d bars, %d notes%s\n", k.name().c_str(), a.bars(), (int) a.notes.size(), a.polyphonic ? " (chords)" : "");
    std::printf("melody:");
    for (const auto& n : a.notes) std::printf(" %s@%.1f", k.spellPc(pcOf(n.midi)).c_str(), n.start);
    std::printf("\n");
    for (const auto& p : generate(a, k, s, 4)) {
        std::printf("  %c  ", 'A' + p.option);
        for (const auto& c : p.chords) std::printf("%s%s(%s) ", c.passing ? "~" : "", c.symbol.c_str(), c.roman.c_str());
        std::printf("\n     %s%s\n", p.summary.c_str(), findClash(p, a).empty() ? "" : ("  CLASH " + findClash(p, a)).c_str());
        if (std::getenv("VOICES"))
            for (const auto& c : p.chords) {
                std::printf("       %-10s bass %3d:", c.symbol.c_str(), c.bass);
                for (int m : c.notes) std::printf(" %d", m);
                std::printf("\n");
            }
    }
}

Analysis line(const std::vector<std::pair<int, double>>& notes, double bpm = 124.0) {
    std::vector<Note> v;
    double t = 0.0;
    for (const auto& n : notes) {
        if (n.first >= 0) v.push_back({ t, n.second * 0.95, n.first, 1.0f });
        t += n.second;
    }
    return analyseNotes(v, bpm, t);
}

} // namespace

int main(int argc, char** argv) {
    Settings s;
    const char* file = nullptr;
    double bpm = 124.0;
    std::string keyArg;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&] { return i + 1 < argc ? std::atof(argv[++i]) : 0.0; };
        if (a == "--bpm") bpm = next();
        else if (a == "--density") s.density = (float) next();
        else if (a == "--colour") s.colour = (float) next();
        else if (a == "--flavour") s.flavour = (Flavour) (int) next();
        else if (a == "--rate") s.rate = (Rate) (int) next();
        else if (a == "--bass") s.bass = (BassMode) (int) next();
        else if (a == "--seed") s.seed = (uint32_t) next();
        else if (a == "--key" && i + 1 < argc) keyArg = argv[++i];
        else file = argv[i];
    }
    std::printf("flavour %s, density %.2f, colour %.2f\n\n", flavourName(s.flavour), s.density, s.colour);
    if (file != nullptr) {
        std::vector<float> mono;
        double fs = 0.0;
        if (!readWav(file, mono, fs)) { std::fprintf(stderr, "can't read %s\n", file); return 1; }
        double b = bpm;
        bpmFromName(file, b);
        const auto a = analyseAudio(mono.data(), (int) mono.size(), fs, b);
        Key hint;
        const bool hinted = keyFromName(file, hint);
        auto k = detectKey(a, hinted ? &hint : nullptr).front().key;
        std::printf("tuning %.1f cents, voiced %.2f, bpm %.1f\n", a.tuningCents, a.voicedFraction, b);
        print(a, k, s);
        return 0;
    }
    const std::vector<std::vector<std::pair<int, double>>> demos {
        // a minor vocal hook (tech house)
        { { 69, 1.5 }, { 72, 0.5 }, { 74, 1 }, { 72, 1 }, { 69, 2 }, { 67, 1 }, { 64, 1 }, { 65, 1.5 }, { 67, 0.5 }, { 69, 2 }, { -1, 4 }, { 76, 1 }, { 74, 1 }, { 72, 2 } },
        // a major lead
        { { 76, 1 }, { 74, 1 }, { 72, 2 }, { 79, 2 }, { 77, 1 }, { 76, 1 }, { 74, 3 }, { 71, 1 }, { 72, 2 }, { 74, 2 }, { 76, 4 } },
        // a dorian vocal
        { { 62, 1 }, { 65, 1 }, { 69, 2 }, { 71, 1 }, { 69, 1 }, { 67, 2 }, { 65, 2 }, { 64, 2 }, { 62, 4 }, { 71, 2 }, { 72, 2 } },
    };
    for (const auto& d : demos) {
        const auto a = line(d, bpm);
        const auto k = detectKey(a).front().key;
        print(a, k, s);
        std::printf("\n");
    }
    return 0;
}
