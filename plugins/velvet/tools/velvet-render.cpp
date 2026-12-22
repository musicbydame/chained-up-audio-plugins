// velvet-render: offline renderer for the Velvet core.
//   velvet-render in.wav out.wav [--depth 8] [--sharpness 5] [--selectivity 6] [--attack 5]
//                [--release 100] [--hard] [--focus-lo 200] [--focus-hi 18000] [--mix 100]
//                [--delta] [--stereo lr|ms|mid|side] [--link 100] [--quality low|standard|high]
// Output is 32-bit float WAV, latency-compensated (same length and alignment as the input).

#include "Suppressor.h"

#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace velvet;

namespace {

struct Audio { int channels = 0; int rate = 0; std::vector<std::vector<float>> data; };

uint32_t rd32(const uint8_t* p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t) p[3] << 24); }
uint16_t rd16(const uint8_t* p) { return (uint16_t) (p[0] | (p[1] << 8)); }

bool readWav(const char* path, Audio& a, std::string& err) {
    FILE* f = std::fopen(path, "rb");
    if (!f) { err = "cannot open input"; return false; }
    std::vector<uint8_t> b;
    uint8_t tmp[65536];
    size_t r;
    while ((r = std::fread(tmp, 1, sizeof tmp, f)) > 0) b.insert(b.end(), tmp, tmp + r);
    std::fclose(f);
    if (b.size() < 12 || std::memcmp(b.data(), "RIFF", 4) || std::memcmp(b.data() + 8, "WAVE", 4)) { err = "not a RIFF/WAVE file"; return false; }
    int fmt = 0, bits = 0;
    size_t pos = 12;
    const uint8_t* dataPtr = nullptr;
    size_t dataLen = 0;
    while (pos + 8 <= b.size()) {
        const uint32_t len = rd32(&b[pos + 4]);
        const uint8_t* body = &b[pos + 8];
        if (!std::memcmp(&b[pos], "fmt ", 4)) {
            fmt = rd16(body); a.channels = rd16(body + 2); a.rate = (int) rd32(body + 4); bits = rd16(body + 14);
            if (fmt == 0xFFFE && len >= 26) fmt = rd16(body + 24);
        } else if (!std::memcmp(&b[pos], "data", 4)) {
            dataPtr = body; dataLen = std::min<size_t>(len, b.size() - pos - 8);
        }
        pos += 8 + len + (len & 1);
    }
    if (!dataPtr || a.channels < 1) { err = "missing fmt or data chunk"; return false; }
    if (!((fmt == 1 && (bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && bits == 32))) { err = "unsupported sample format"; return false; }
    const int bps = bits / 8;
    const size_t frames = dataLen / (size_t) (bps * a.channels);
    a.data.assign((size_t) a.channels, std::vector<float>(frames));
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < a.channels; ++c) {
            const uint8_t* p = dataPtr + (i * (size_t) a.channels + (size_t) c) * (size_t) bps;
            float v;
            if (fmt == 3) std::memcpy(&v, p, 4);
            else if (bits == 16) v = (int16_t) rd16(p) / 32768.0f;
            else if (bits == 24) v = (float) ((int32_t) ((uint32_t) p[0] << 8 | (uint32_t) p[1] << 16 | (uint32_t) p[2] << 24) >> 8) / 8388608.0f;
            else v = (float) ((double) (int32_t) rd32(p) / 2147483648.0);
            a.data[(size_t) c][i] = v;
        }
    return true;
}

bool writeWav(const char* path, const Audio& a) {
    FILE* f = std::fopen(path, "wb");
    if (!f) return false;
    const size_t frames = a.data[0].size();
    const uint32_t dataLen = (uint32_t) (frames * (size_t) a.channels * 4);
    auto w32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); };
    auto w16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 1, 4, f); w32(36 + dataLen); std::fwrite("WAVEfmt ", 1, 8, f);
    w32(16); w16(3); w16((uint16_t) a.channels); w32((uint32_t) a.rate); w32((uint32_t) a.rate * (uint32_t) a.channels * 4);
    w16((uint16_t) (a.channels * 4)); w16(32);
    std::fwrite("data", 1, 4, f); w32(dataLen);
    for (size_t i = 0; i < frames; ++i)
        for (int c = 0; c < a.channels; ++c) std::fwrite(&a.data[(size_t) c][i], 4, 1, f);
    return std::fclose(f) == 0;
}

int usage() {
    std::fprintf(stderr, "usage: velvet-render in.wav out.wav [--depth dB] [--sharpness 0-10] [--selectivity 0-10]\n"
                         "       [--attack ms] [--release ms] [--hard] [--focus-lo Hz] [--focus-hi Hz] [--mix %%]\n"
                         "       [--delta] [--stereo lr|ms|mid|side] [--link %%] [--quality low|standard|high]\n");
    return 2;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 3) return usage();
    SuppressorParams p;
    Quality q = Quality::Standard;
    for (int i = 3; i < argc; ++i) {
        const std::string k = argv[i];
        auto val = [&]() -> const char* { if (i + 1 >= argc) { usage(); std::exit(2); } return argv[++i]; };
        if (k == "--depth") p.depth = std::strtof(val(), nullptr);
        else if (k == "--sharpness") p.sharpness = std::strtof(val(), nullptr);
        else if (k == "--selectivity") p.selectivity = std::strtof(val(), nullptr);
        else if (k == "--attack") p.attackMs = std::strtof(val(), nullptr);
        else if (k == "--release") p.releaseMs = std::strtof(val(), nullptr);
        else if (k == "--hard") p.mode = Mode::Hard;
        else if (k == "--focus-lo") p.focusLoHz = std::strtof(val(), nullptr);
        else if (k == "--focus-hi") p.focusHiHz = std::strtof(val(), nullptr);
        else if (k == "--mix") p.mix = std::strtof(val(), nullptr) / 100.0f;
        else if (k == "--delta") p.delta = true;
        else if (k == "--link") p.link = std::strtof(val(), nullptr) / 100.0f;
        else if (k == "--stereo") {
            const std::string v = val();
            p.stereo = v == "ms" ? StereoMode::MS : v == "mid" ? StereoMode::Mid : v == "side" ? StereoMode::Side : StereoMode::LR;
        } else if (k == "--quality") {
            const std::string v = val();
            q = v == "low" ? Quality::LowLatency : v == "high" ? Quality::High : Quality::Standard;
        } else return usage();
    }

    Audio in;
    std::string err;
    if (!readWav(argv[1], in, err)) { std::fprintf(stderr, "error: %s\n", err.c_str()); return 1; }
    if (in.channels > 2) { std::fprintf(stderr, "error: only mono and stereo files are supported\n"); return 1; }

    Suppressor s;
    s.prepare(in.rate, in.channels, q);
    s.setParams(p);
    s.reset();
    const int L = s.latencySamples();
    const size_t frames = in.data[0].size();
    for (auto& ch : in.data) ch.resize(frames + (size_t) L, 0.0f);
    std::vector<float*> ptr((size_t) in.channels);
    for (size_t pos = 0; pos < frames + (size_t) L; pos += 1024) {
        const int n = (int) std::min<size_t>(1024, frames + (size_t) L - pos);
        for (int c = 0; c < in.channels; ++c) ptr[(size_t) c] = in.data[(size_t) c].data() + pos;
        s.process(ptr.data(), in.channels, nullptr, 0, n);
    }
    for (auto& ch : in.data) ch.erase(ch.begin(), ch.begin() + L);
    if (!writeWav(argv[2], in)) { std::fprintf(stderr, "error: cannot write output\n"); return 1; }
    std::printf("rendered %zu frames at %d Hz, %d ch (latency %d samples compensated)\n", frames, in.rate, in.channels, L);
    return 0;
}
