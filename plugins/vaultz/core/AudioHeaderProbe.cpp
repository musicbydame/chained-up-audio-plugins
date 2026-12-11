#include "AudioHeaderProbe.h"
#include "Fft.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <vector>

namespace vaultz {
namespace {

inline std::uint16_t readLE16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0]) | (static_cast<std::uint16_t>(p[1]) << 8);
}

inline std::uint32_t readLE32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0])
         | (static_cast<std::uint32_t>(p[1]) << 8)
         | (static_cast<std::uint32_t>(p[2]) << 16)
         | (static_cast<std::uint32_t>(p[3]) << 24);
}

inline std::uint16_t readBE16(const std::uint8_t* p) {
    return (static_cast<std::uint16_t>(p[0]) << 8) | static_cast<std::uint16_t>(p[1]);
}

inline std::uint32_t readBE32(const std::uint8_t* p) {
    return (static_cast<std::uint32_t>(p[0]) << 24)
         | (static_cast<std::uint32_t>(p[1]) << 16)
         | (static_cast<std::uint32_t>(p[2]) << 8)
         | static_cast<std::uint32_t>(p[3]);
}

inline std::uint64_t readBE64(const std::uint8_t* p) {
    return (static_cast<std::uint64_t>(readBE32(p)) << 32) | static_cast<std::uint64_t>(readBE32(p + 4));
}

inline float readLEFloat(const std::uint8_t* p) {
    std::uint32_t u = readLE32(p);
    float f = 0.0f;
    std::memcpy(&f, &u, sizeof(float));
    return f;
}

inline bool tagEq(const std::uint8_t* p, const char* s) {
    return std::memcmp(p, s, 4) == 0;
}

std::string trimNulls(const std::uint8_t* p, std::size_t n) {
    std::size_t end = n;
    while (end > 0 && (p[end - 1] == '\0' || p[end - 1] == ' ' || p[end - 1] == '\r' || p[end - 1] == '\n'))
        --end;
    std::size_t start = 0;
    while (start < end && (p[start] == ' ' || p[start] == '\0'))
        ++start;
    return std::string(reinterpret_cast<const char*>(p + start), end - start);
}

std::string toLowerAscii(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

double parsePositiveDouble(const std::string& s) {
    if (s.empty()) return 0.0;
    try {
        std::size_t idx = 0;
        double v = std::stod(s, &idx);
        return std::isfinite(v) && v > 0.0 ? v : 0.0;
    } catch (...) {
        return 0.0;
    }
}

double decodeIeee80(const std::uint8_t* p) {
    int sign = (p[0] & 0x80) ? -1 : 1;
    int expon = ((p[0] & 0x7F) << 8) | p[1];
    std::uint64_t hiMant = readBE32(p + 2);
    std::uint64_t loMant = readBE32(p + 6);
    if (expon == 0 && hiMant == 0 && loMant == 0) return 0.0;
    if (expon == 0x7FFF) return 0.0;
    expon -= 16383;
    double val = std::ldexp(static_cast<double>(hiMant), expon - 31)
               + std::ldexp(static_cast<double>(loMant), expon - 63);
    return sign * val;
}

void parseWav(const std::uint8_t* buf, std::size_t len, std::uint64_t fileSize, HeaderInfo& out) {
    if (len < 12 || !tagEq(buf, "RIFF") || !tagEq(buf + 8, "WAVE")) return;
    std::size_t pos = 12;
    std::uint32_t byteRate = 0;
    std::uint32_t dataBytes = 0;

    while (pos + 8 <= len) {
        const std::uint8_t* ck = buf + pos;
        std::uint32_t ckSize = readLE32(ck + 4);
        std::size_t payloadPos = pos + 8;
        std::size_t avail = (payloadPos <= len) ? std::min<std::size_t>(ckSize, len - payloadPos) : 0;

        if (tagEq(ck, "fmt ") && avail >= 16) {
            const std::uint8_t* d = buf + payloadPos;
            out.numChannels = static_cast<int>(readLE16(d + 2));
            out.sampleRate = static_cast<int>(readLE32(d + 4));
            byteRate = readLE32(d + 8);
            out.bitsPerSample = static_cast<int>(readLE16(d + 14));
        } else if (tagEq(ck, "data")) {
            dataBytes = ckSize;
            if (dataBytes == 0 && fileSize > payloadPos)
                dataBytes = static_cast<std::uint32_t>(fileSize - payloadPos);
        } else if (tagEq(ck, "LIST") && avail >= 4 && tagEq(buf + payloadPos, "INFO")) {
            std::size_t sub = payloadPos + 4;
            std::size_t listEnd = payloadPos + avail;
            while (sub + 8 <= listEnd) {
                const std::uint8_t* sc = buf + sub;
                std::uint32_t scSize = readLE32(sc + 4);
                std::size_t sAvail = std::min<std::size_t>(scSize, listEnd - (sub + 8));
                std::string val = trimNulls(buf + sub + 8, sAvail);
                if (tagEq(sc, "IART") && out.artist.empty()) out.artist = val;
                else if (tagEq(sc, "IPRD") && out.product.empty()) out.product = val;
                else if (tagEq(sc, "IGNR") && out.genre.empty()) out.genre = val;
                else if (tagEq(sc, "ICMT") && out.comment.empty()) out.comment = val;
                sub += 8 + scSize + (scSize & 1u);
                if (scSize > listEnd) break;
            }
        } else if (tagEq(ck, "acid") && avail >= 24) {
            const std::uint8_t* d = buf + payloadPos;
            std::uint32_t flags = readLE32(d);
            // Bit 0 in ACID chunk flags: 1 = One-Shot, 0 = Loop
            out.acidLoopHint = (flags & 1u) ? 0 : 1;
            float tempo = readLEFloat(d + 20);
            if (std::isfinite(tempo) && tempo >= 40.0f && tempo <= 250.0f && out.bpmTag <= 0.0)
                out.bpmTag = static_cast<double>(tempo);
        } else if (tagEq(ck, "smpl") && avail >= 32) {
            std::uint32_t numLoops = readLE32(buf + payloadPos + 28);
            if (numLoops > 0 && out.acidLoopHint < 0)
                out.acidLoopHint = 1;
        }

        std::uint64_t step = 8ull + static_cast<std::uint64_t>(ckSize) + (ckSize & 1u);
        if (step < 8 || pos + step > len) {
            // If `data` was truncated beyond our 64 KB buffer, try skipping using fileSize only if needed;
            // otherwise stop safely (most metadata sits before `data`, though trailing INFO/acid chunks can follow small files).
            break;
        }
        pos += static_cast<std::size_t>(step);
    }

    if (byteRate > 0 && dataBytes > 0) {
        out.durationSec = static_cast<double>(dataBytes) / static_cast<double>(byteRate);
    } else if (out.sampleRate > 0 && out.numChannels > 0 && out.bitsPerSample > 0 && dataBytes > 0) {
        double bps = static_cast<double>(out.sampleRate) * out.numChannels * (out.bitsPerSample / 8.0);
        if (bps > 0.0) out.durationSec = static_cast<double>(dataBytes) / bps;
    }
}

void parseAiff(const std::uint8_t* buf, std::size_t len, HeaderInfo& out) {
    if (len < 12 || !tagEq(buf, "FORM") || (!tagEq(buf + 8, "AIFF") && !tagEq(buf + 8, "AIFC"))) return;
    std::size_t pos = 12;
    while (pos + 8 <= len) {
        const std::uint8_t* ck = buf + pos;
        std::uint32_t ckSize = readBE32(ck + 4);
        std::size_t payloadPos = pos + 8;
        std::size_t avail = (payloadPos <= len) ? std::min<std::size_t>(ckSize, len - payloadPos) : 0;

        if (tagEq(ck, "COMM") && avail >= 18) {
            const std::uint8_t* d = buf + payloadPos;
            out.numChannels = static_cast<int>(readBE16(d));
            std::uint32_t numSampleFrames = readBE32(d + 2);
            out.bitsPerSample = static_cast<int>(readBE16(d + 6));
            double sr = decodeIeee80(d + 8);
            if (std::isfinite(sr) && sr > 1000.0 && sr < 768000.0) {
                out.sampleRate = static_cast<int>(std::llround(sr));
                if (numSampleFrames > 0)
                    out.durationSec = static_cast<double>(numSampleFrames) / sr;
            }
        } else if (tagEq(ck, "AUTH") && avail > 0 && out.artist.empty()) {
            out.artist = trimNulls(buf + payloadPos, avail);
        } else if (tagEq(ck, "ANNO") && avail > 0 && out.comment.empty()) {
            out.comment = trimNulls(buf + payloadPos, avail);
        }

        std::uint64_t step = 8ull + static_cast<std::uint64_t>(ckSize) + (ckSize & 1u);
        if (step < 8 || pos + step > len) break;
        pos += static_cast<std::size_t>(step);
    }
}

void parseFlac(const std::uint8_t* buf, std::size_t len, HeaderInfo& out) {
    if (len < 8 || !tagEq(buf, "fLaC")) return;
    std::size_t pos = 4;
    while (pos + 4 <= len) {
        std::uint8_t hdr = buf[pos];
        bool isLast = (hdr & 0x80u) != 0;
        std::uint8_t type = hdr & 0x7Fu;
        std::uint32_t bSize = (static_cast<std::uint32_t>(buf[pos + 1]) << 16)
                            | (static_cast<std::uint32_t>(buf[pos + 2]) << 8)
                            | static_cast<std::uint32_t>(buf[pos + 3]);
        std::size_t payloadPos = pos + 4;
        std::size_t avail = (payloadPos <= len) ? std::min<std::size_t>(bSize, len - payloadPos) : 0;

        if (type == 0 && avail >= 18) { // STREAMINFO
            const std::uint8_t* d = buf + payloadPos;
            std::uint64_t x = readBE64(d + 10);
            int sr = static_cast<int>((x >> 44) & 0xFFFFFu);
            int ch = static_cast<int>(((x >> 41) & 0x7u) + 1);
            int bps = static_cast<int>(((x >> 36) & 0x1Fu) + 1);
            std::uint64_t totalSamples = x & 0xFFFFFFFFFull;
            out.sampleRate = sr;
            out.numChannels = ch;
            out.bitsPerSample = bps;
            if (sr > 0 && totalSamples > 0)
                out.durationSec = static_cast<double>(totalSamples) / static_cast<double>(sr);
        } else if (type == 4 && avail >= 8) { // VORBIS_COMMENT
            const std::uint8_t* d = buf + payloadPos;
            std::uint32_t vendorLen = readLE32(d);
            std::size_t cp = 4;
            if (cp + vendorLen + 4 <= avail) {
                cp += vendorLen;
                std::uint32_t count = readLE32(d + cp);
                cp += 4;
                for (std::uint32_t i = 0; i < count && cp + 4 <= avail; ++i) {
                    std::uint32_t clen = readLE32(d + cp);
                    cp += 4;
                    if (cp + clen > avail) break;
                    std::string entry(reinterpret_cast<const char*>(d + cp), clen);
                    cp += clen;
                    auto eq = entry.find('=');
                    if (eq == std::string::npos) continue;
                    std::string k = toLowerAscii(entry.substr(0, eq));
                    std::string v = entry.substr(eq + 1);
                    if ((k == "artist" || k == "albumartist") && out.artist.empty()) out.artist = v;
                    else if (k == "album" && out.product.empty()) out.product = v;
                    else if (k == "genre" && out.genre.empty()) out.genre = v;
                    else if ((k == "bpm" || k == "tempo") && out.bpmTag <= 0.0) {
                        double b = parsePositiveDouble(v);
                        if (b >= 40.0 && b <= 250.0) out.bpmTag = b;
                    } else if ((k == "initialkey" || k == "key") && out.keyTag.empty()) {
                        out.keyTag = v;
                    }
                }
            }
        }

        if (isLast || payloadPos + bSize > len) break;
        pos = payloadPos + bSize;
    }
}

std::string decodeId3Text(const std::uint8_t* p, std::size_t n) {
    if (n <= 1) return {};
    std::uint8_t enc = p[0];
    if (enc == 0 || enc == 3) {
        return trimNulls(p + 1, n - 1);
    }
    // UTF-16: extract ASCII subset cleanly
    std::string out;
    std::size_t i = 1;
    bool littleEndian = true;
    if (n >= 3 && p[1] == 0xFE && p[2] == 0xFF) { littleEndian = false; i = 3; }
    else if (n >= 3 && p[1] == 0xFF && p[2] == 0xFE) { littleEndian = true; i = 3; }
    for (; i + 1 < n; i += 2) {
        std::uint16_t ch = littleEndian
            ? (static_cast<std::uint16_t>(p[i]) | (static_cast<std::uint16_t>(p[i + 1]) << 8))
            : ((static_cast<std::uint16_t>(p[i]) << 8) | static_cast<std::uint16_t>(p[i + 1]));
        if (ch == 0) break;
        if (ch >= 0x20 && ch < 0x7F) out.push_back(static_cast<char>(ch));
    }
    return out;
}

void parseMp3(const std::uint8_t* buf, std::size_t len, std::uint64_t fileSize, HeaderInfo& out) {
    std::size_t audioStart = 0;
    if (len >= 10 && std::memcmp(buf, "ID3", 3) == 0) {
        std::uint8_t verMajor = buf[3];
        std::uint32_t tagSize = ((buf[6] & 0x7Fu) << 21)
                              | ((buf[7] & 0x7Fu) << 14)
                              | ((buf[8] & 0x7Fu) << 7)
                              | (buf[9] & 0x7Fu);
        audioStart = std::min<std::size_t>(len, 10 + tagSize);
        std::size_t pos = 10;
        while (pos + 10 <= audioStart && verMajor >= 3) {
            if (buf[pos] == 0) break;
            std::string id(reinterpret_cast<const char*>(buf + pos), 4);
            std::uint32_t fSize = (verMajor == 4)
                ? (((buf[pos + 4] & 0x7Fu) << 21) | ((buf[pos + 5] & 0x7Fu) << 14) | ((buf[pos + 6] & 0x7Fu) << 7) | (buf[pos + 7] & 0x7Fu))
                : readBE32(buf + pos + 4);
            if (fSize == 0 || pos + 10 + fSize > audioStart) break;
            std::string val = decodeId3Text(buf + pos + 10, fSize);
            if (id == "TPE1" && out.artist.empty()) out.artist = val;
            else if (id == "TALB" && out.product.empty()) out.product = val;
            else if (id == "TCON" && out.genre.empty()) out.genre = val;
            else if (id == "TBPM" && out.bpmTag <= 0.0) {
                double b = parsePositiveDouble(val);
                if (b >= 40.0 && b <= 250.0) out.bpmTag = b;
            } else if (id == "TKEY" && out.keyTag.empty()) out.keyTag = val;
            pos += 10 + fSize;
        }
    }

    // Find first MPEG1 Layer III frame header for approximate sample rate + duration
    static constexpr int kBitratesV1L3[16] = { 0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0 };
    static constexpr int kSampleRatesV1[4] = { 44100, 48000, 32000, 0 };
    for (std::size_t i = audioStart; i + 4 <= len; ++i) {
        if (buf[i] == 0xFF && (buf[i + 1] & 0xE0u) == 0xE0u) {
            int verBits = (buf[i + 1] >> 3) & 0x3;
            int layerBits = (buf[i + 1] >> 1) & 0x3;
            int brIdx = (buf[i + 2] >> 4) & 0xF;
            int srIdx = (buf[i + 2] >> 2) & 0x3;
            int chMode = (buf[i + 3] >> 6) & 0x3;
            if (verBits == 3 && layerBits == 1 && brIdx > 0 && brIdx < 15 && srIdx < 3) {
                out.sampleRate = kSampleRatesV1[srIdx];
                out.numChannels = (chMode == 3) ? 1 : 2;
                int kbps = kBitratesV1L3[brIdx];
                if (kbps > 0 && fileSize > audioStart) {
                    out.durationSec = static_cast<double>(fileSize - audioStart) * 8.0 / (kbps * 1000.0);
                }
                break;
            }
        }
    }
}

} // namespace

HeaderInfo probeAudioHeader(const std::string& filePath) {
    HeaderInfo info;
    std::ifstream f(filePath, std::ios::binary | std::ios::ate);
    if (!f) return info;

    const auto endPos = f.tellg();
    if (endPos <= 0) return info;
    const std::uint64_t fileSize = static_cast<std::uint64_t>(endPos);

    // Read up to 64 KB from the start of the file
    const std::size_t headRead = static_cast<std::size_t>(std::min<std::uint64_t>(fileSize, 65536ull));
    std::vector<std::uint8_t> buf(headRead);
    f.seekg(0, std::ios::beg);
    f.read(reinterpret_cast<char*>(buf.data()), static_cast<std::streamsize>(headRead));
    const std::size_t got = static_cast<std::size_t>(f.gcount());
    if (got < 8) return info;

    if (tagEq(buf.data(), "RIFF")) {
        parseWav(buf.data(), got, fileSize, info);
        // If WAV file is small enough or data chunk left trailing chunks at tail, inspect tail <= 16 KB for INFO/acid
        if (fileSize > got && info.acidLoopHint < 0) {
            const std::size_t tailRead = static_cast<std::size_t>(std::min<std::uint64_t>(fileSize - got, 16384ull));
            std::vector<std::uint8_t> tail(tailRead);
            f.seekg(static_cast<std::streamoff>(fileSize - tailRead), std::ios::beg);
            f.read(reinterpret_cast<char*>(tail.data()), static_cast<std::streamsize>(tailRead));
            const std::size_t tgot = static_cast<std::size_t>(f.gcount());
            for (std::size_t p = 0; p + 28 <= tgot; ++p) {
                if (tagEq(tail.data() + p, "acid")) {
                    std::uint32_t ckSize = readLE32(tail.data() + p + 4);
                    if (ckSize >= 24 && ckSize < 512 && p + 8 + 24 <= tgot) {
                        std::uint32_t flags = readLE32(tail.data() + p + 8);
                        info.acidLoopHint = (flags & 1u) ? 0 : 1;
                        float tempo = readLEFloat(tail.data() + p + 28);
                        if (std::isfinite(tempo) && tempo >= 40.0f && tempo <= 250.0f && info.bpmTag <= 0.0)
                            info.bpmTag = static_cast<double>(tempo);
                    }
                    break;
                }
            }
        }
    } else if (tagEq(buf.data(), "FORM")) {
        parseAiff(buf.data(), got, info);
    } else if (tagEq(buf.data(), "fLaC")) {
        parseFlac(buf.data(), got, info);
    } else {
        parseMp3(buf.data(), got, fileSize, info);
    }

    return info;
}

AudioFeatures analyzeAudioFeatures(const float* mono, std::size_t count, double sampleRate) {
    AudioFeatures feat;
    if (mono == nullptr || count < 256 || sampleRate <= 1000.0) return feat;

    feat.valid = true;
    feat.durationSec = static_cast<double>(count) / sampleRate;

    // 1. Envelope (attack, -20 dB decay, onsets, ZCR)
    float globalPeak = 0.0f;
    std::size_t peakIdx = 0;
    std::size_t zcrCount = 0;
    for (std::size_t i = 0; i < count; ++i) {
        float a = std::abs(mono[i]);
        if (a > globalPeak) {
            globalPeak = a;
            peakIdx = i;
        }
        if (i > 0 && ((mono[i] >= 0.0f && mono[i - 1] < 0.0f) || (mono[i] < 0.0f && mono[i - 1] >= 0.0f)))
            ++zcrCount;
    }
    if (globalPeak < 1e-6f) return feat;

    feat.zcr = static_cast<float>(zcrCount) / static_cast<float>(count);

    // Find start of signal (-40 dB relative to peak)
    const float startThresh = globalPeak * 0.01f;
    std::size_t startIdx = 0;
    for (std::size_t i = 0; i < peakIdx; ++i) {
        if (std::abs(mono[i]) >= startThresh) { startIdx = i; break; }
    }
    feat.attackMs = static_cast<float>(static_cast<double>(peakIdx - startIdx) * 1000.0 / sampleRate);

    // Find last point >= -20 dB relative to peak
    const float decayThresh = globalPeak * 0.1f;
    std::size_t lastActiveIdx = peakIdx;
    for (std::size_t i = count; i > peakIdx; --i) {
        if (std::abs(mono[i - 1]) >= decayThresh) { lastActiveIdx = i - 1; break; }
    }
    feat.decay20dBMs = static_cast<float>(static_cast<double>(lastActiveIdx - startIdx) * 1000.0 / sampleRate);

    // Simple 10 ms RMS frame onset counter
    const std::size_t win = std::max<std::size_t>(64, static_cast<std::size_t>(sampleRate * 0.010));
    std::vector<float> frameRms;
    frameRms.reserve(count / win + 1);
    for (std::size_t p = 0; p + win <= count; p += win) {
        double sum = 0.0;
        for (std::size_t j = 0; j < win; ++j) {
            double v = mono[p + j];
            sum += v * v;
        }
        frameRms.push_back(static_cast<float>(std::sqrt(sum / static_cast<double>(win))));
    }
    float maxRms = 0.0f;
    for (float r : frameRms) maxRms = std::max(maxRms, r);
    const float onsetMin = maxRms * 0.20f;
    int lastOnsetFrame = -8;
    for (int i = 1; i + 1 < static_cast<int>(frameRms.size()); ++i) {
        float prev = frameRms[static_cast<std::size_t>(i - 1)];
        float cur = frameRms[static_cast<std::size_t>(i)];
        float next = frameRms[static_cast<std::size_t>(i + 1)];
        if (cur > onsetMin && cur > prev * 1.45f && cur >= next && (i - lastOnsetFrame) >= 7) {
            ++feat.onsetCount;
            lastOnsetFrame = i;
        }
    }

    // 2. Spectral descriptors via averaged 2048-pt STFT power spectrum
    constexpr int kFft = 2048;
    constexpr int kBins = kFft / 2 + 1;
    umbra::Fft fft;
    fft.prepare(kFft);
    fft.setSize(kFft);

    std::vector<float> winBuf(kFft, 0.0f);
    std::vector<float> re(kBins, 0.0f), im(kBins, 0.0f);
    std::vector<double> avgPower(kBins, 0.0);
    std::vector<float> hann(kFft);
    for (int i = 0; i < kFft; ++i)
        hann[static_cast<std::size_t>(i)] = 0.5f * (1.0f - std::cos(2.0f * 3.14159265358979323846f * i / kFft));

    const std::size_t hop = 1024;
    int numFrames = 0;
    for (std::size_t pos = 0; pos < count; pos += hop) {
        std::fill(winBuf.begin(), winBuf.end(), 0.0f);
        const std::size_t copyN = std::min<std::size_t>(kFft, count - pos);
        for (std::size_t j = 0; j < copyN; ++j)
            winBuf[j] = mono[pos + j] * hann[j];
        fft.forward(winBuf.data(), re.data(), im.data());
        for (int b = 1; b < kBins; ++b) {
            double r = re[static_cast<std::size_t>(b)];
            double m = im[static_cast<std::size_t>(b)];
            avgPower[static_cast<std::size_t>(b)] += r * r + m * m;
        }
        ++numFrames;
        if (pos + kFft >= count) break;
    }

    if (numFrames > 0) {
        double totalE = 0.0, subE = 0.0, lowMidE = 0.0, midE = 0.0, highE = 0.0;
        double weightedFreq = 0.0;
        double logSum = 0.0, linSum = 0.0;
        int validBins = 0;
        const double binHz = sampleRate / static_cast<double>(kFft);

        for (int b = 1; b < kBins; ++b) {
            double p = avgPower[static_cast<std::size_t>(b)] / static_cast<double>(numFrames);
            double f = static_cast<double>(b) * binHz;
            if (f < 20.0 || f > 18000.0) continue;
            totalE += p;
            weightedFreq += p * f;
            if (f < 110.0) subE += p;
            else if (f < 500.0) lowMidE += p;
            else if (f < 3200.0) midE += p;
            else highE += p;

            double ps = std::max(p, 1e-18);
            logSum += std::log(ps);
            linSum += ps;
            ++validBins;
        }

        if (totalE > 1e-18) {
            feat.subRatio = static_cast<float>(subE / totalE);
            feat.lowMidRatio = static_cast<float>(lowMidE / totalE);
            feat.midRatio = static_cast<float>(midE / totalE);
            feat.highRatio = static_cast<float>(highE / totalE);
            feat.centroidHz = static_cast<float>(weightedFreq / totalE);
            double geom = std::exp(logSum / std::max(1, validBins));
            double arith = linSum / std::max(1, validBins);
            double flatness = std::min(1.0, std::max(0.0, geom / std::max(arith, 1e-18)));
            feat.tonality = static_cast<float>(1.0 - flatness);
        }
    }

    return feat;
}

AudioFeatures extractFeaturesQuick(const std::string& filePath, double maxSeconds) {
    std::ifstream f(filePath, std::ios::binary);
    if (!f) return {};

    std::uint8_t head[12];
    f.read(reinterpret_cast<char*>(head), 12);
    if (f.gcount() != 12) return {};
    const bool aiff = tagEq(head, "FORM") && (tagEq(head + 8, "AIFF") || tagEq(head + 8, "AIFC"));
    if (!aiff && !(tagEq(head, "RIFF") && tagEq(head + 8, "WAVE"))) return {};

    bool bigEndian = aiff, isFloat = false, pcm = aiff;
    int ch = 0, sr = 0, bps = 0;
    std::uint64_t dataPos = 0, dataSize = 0;

    // AIFF may put COMM after SSND, so stop only once both are known
    while (f && (dataPos == 0 || ch == 0)) {
        std::uint8_t chdr[8];
        f.read(reinterpret_cast<char*>(chdr), 8);
        if (f.gcount() != 8) break;
        const std::uint32_t ckSize = aiff ? readBE32(chdr + 4) : readLE32(chdr + 4);
        const std::uint64_t payload = static_cast<std::uint64_t>(f.tellg());
        std::uint8_t d[40] = {};
        if (tagEq(chdr, "fmt ") && !aiff && ckSize >= 16) {
            f.read(reinterpret_cast<char*>(d), std::min<std::uint32_t>(ckSize, sizeof(d)));
            int tag = static_cast<int>(readLE16(d));
            if (tag == 0xFFFE && ckSize >= 26) tag = static_cast<int>(readLE16(d + 24)); // WAVE_FORMAT_EXTENSIBLE
            pcm = tag == 1;
            isFloat = tag == 3;
            ch = static_cast<int>(readLE16(d + 2));
            sr = static_cast<int>(readLE32(d + 4));
            bps = static_cast<int>(readLE16(d + 14));
        } else if (tagEq(chdr, "COMM") && aiff && ckSize >= 18) {
            f.read(reinterpret_cast<char*>(d), std::min<std::uint32_t>(ckSize, sizeof(d)));
            ch = static_cast<int>(readBE16(d));
            bps = static_cast<int>(readBE16(d + 6));
            const double rate = decodeIeee80(d + 8);
            sr = rate > 1000.0 && rate < 768000.0 ? static_cast<int>(std::llround(rate)) : 0;
            if (tagEq(head + 8, "AIFC") && ckSize >= 22) {
                bigEndian = !tagEq(d + 18, "sowt");
                isFloat = tagEq(d + 18, "fl32") || tagEq(d + 18, "FL32");
                pcm = tagEq(d + 18, "NONE") || tagEq(d + 18, "twos") || tagEq(d + 18, "sowt");
            }
        } else if (tagEq(chdr, aiff ? "SSND" : "data")) {
            const std::uint64_t skip = aiff ? 8 : 0; // SSND starts with offset and block size
            if (ckSize <= skip) return {};
            dataPos = payload + skip;
            dataSize = ckSize - skip;
        }
        f.clear();
        f.seekg(static_cast<std::streamoff>(payload + ckSize + (ckSize & 1u)), std::ios::beg);
    }
    f.clear();

    if (pcm == isFloat || ch <= 0 || ch > 8 || sr < 8000 || dataSize == 0) return {};
    if (isFloat ? bps != 32 : (bps != 16 && bps != 24 && bps != 32)) return {};

    const std::size_t bytesPerSample = static_cast<std::size_t>(bps / 8);
    const std::size_t frameBytes = bytesPerSample * static_cast<std::size_t>(ch);
    const std::size_t totalFrames = static_cast<std::size_t>(dataSize / frameBytes);
    const std::size_t readFrames = std::min(totalFrames, static_cast<std::size_t>(std::max(0.25, maxSeconds) * sr));
    if (readFrames < 256) return {};

    std::vector<std::uint8_t> raw(readFrames * frameBytes);
    f.seekg(static_cast<std::streamoff>(dataPos), std::ios::beg);
    f.read(reinterpret_cast<char*>(raw.data()), static_cast<std::streamsize>(raw.size()));
    const std::size_t actualFrames = static_cast<std::size_t>(f.gcount()) / frameBytes;
    if (actualFrames < 256) return {};

    const auto sampleAt = [&](const std::uint8_t* p) -> float {
        std::uint32_t u = 0; // left-aligned
        for (std::size_t b = 0; b < bytesPerSample; ++b)
            u |= static_cast<std::uint32_t>(p[b]) << (bigEndian ? 24 - 8 * b : 32 - 8 * (bytesPerSample - b));
        if (isFloat) {
            float v;
            std::memcpy(&v, &u, sizeof(v));
            return std::isfinite(v) ? v : 0.0f;
        }
        return static_cast<float>(static_cast<std::int32_t>(u) / 2147483648.0);
    };

    std::vector<float> mono(actualFrames, 0.0f);
    double midE = 0.0, sideE = 0.0;
    for (std::size_t i = 0; i < actualFrames; ++i) {
        const std::uint8_t* frame = raw.data() + i * frameBytes;
        const float l = sampleAt(frame), r = ch > 1 ? sampleAt(frame + bytesPerSample) : l;
        mono[i] = 0.5f * (l + r);
        midE += static_cast<double>(l + r) * (l + r);
        sideE += static_cast<double>(l - r) * (l - r);
    }

    auto feat = analyzeAudioFeatures(mono.data(), mono.size(), static_cast<double>(sr));
    feat.durationSec = static_cast<double>(totalFrames) / static_cast<double>(sr);
    if (midE + sideE > 1e-9) feat.sideRatio = static_cast<float>(sideE / (midE + sideE));
    return feat;
}

} // namespace vaultz
