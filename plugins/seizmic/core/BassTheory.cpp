#include "BassTheory.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace seizmic {

namespace {

constexpr ScaleDef kScales[] = {
    { Scale::Minor,         "minor",         "Minor",          "Min",   7, { 0, 2, 3, 5, 7, 8, 10 } },
    { Scale::Phrygian,      "phrygian",      "Phrygian",       "Phryg", 7, { 0, 1, 3, 5, 7, 8, 10 } },
    { Scale::Dorian,        "dorian",        "Dorian",         "Dor",   7, { 0, 2, 3, 5, 7, 9, 10 } },
    { Scale::HarmonicMinor, "harmonic_minor","Harmonic Minor", "HMin",  7, { 0, 2, 3, 5, 7, 8, 11 } },
    { Scale::Pentatonic,    "pentatonic",    "Pentatonic",     "Pent",  5, { 0, 3, 5, 7, 10, 0, 0 } },
    { Scale::Major,         "major",         "Major",          "Maj",   7, { 0, 2, 4, 5, 7, 9, 11 } },
};

constexpr const char* kKeyNamesFlat[12]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
constexpr const char* kKeyNamesSharp[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
constexpr const char* kKeyNamesStd[12]   = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

} // namespace

const ScaleDef& scaleDef(Scale s) {
    const int idx = std::clamp(static_cast<int>(s), 0, static_cast<int>(Scale::Count) - 1);
    return kScales[idx];
}

const char* scaleName(Scale s) { return scaleDef(s).name; }
const char* scaleId(Scale s) { return scaleDef(s).id; }

Scale scaleFromId(const std::string& id, Scale fallback) {
    for (const auto& def : kScales)
        if (id == def.id || id == def.name) return def.scale;
    return fallback;
}

const char* keyName(int keyPc) { return kKeyNamesStd[wrap12(keyPc)]; }
const char* keyNameAscii(int keyPc) { return kKeyNamesStd[wrap12(keyPc)]; }

std::string midiNoteName(int midi, bool preferFlats) {
    const int clamped = std::clamp(midi, 0, 127);
    const char* pc = preferFlats ? kKeyNamesFlat[pcOf(clamped)] : kKeyNamesSharp[pcOf(clamped)];
    return std::string(pc) + std::to_string(octaveOf(clamped));
}

bool isInScale(int midi, int keyPc, Scale scale) {
    return scaleDegreeOf(midi, keyPc, scale) >= 0;
}

int scaleDegreeOf(int midi, int keyPc, Scale scale) {
    const auto& def = scaleDef(scale);
    const int rel = wrap12(midi - keyPc);
    for (int i = 0; i < def.degreeCount; ++i)
        if (def.intervals[i] == rel) return i;
    return -1;
}

int degreeToMidi(int keyPc, Scale scale, int baseOctaveMidi, int degree, int octaveOffset) {
    const auto& def = scaleDef(scale);
    const int n = def.degreeCount;
    int deg = degree;
    int oct = octaveOffset;
    while (deg < 0) { deg += n; --oct; }
    while (deg >= n) { deg -= n; ++oct; }
    // Align baseOctaveMidi to C of its octave, then add keyPc
    const int baseC = (baseOctaveMidi / 12) * 12;
    const int midi = baseC + wrap12(keyPc) + def.intervals[deg] + oct * 12;
    return std::clamp(midi, 0, 127);
}

int snapToScale(int midi, int keyPc, Scale scale, int loMidi, int hiMidi) {
    const int m = std::clamp(midi, loMidi, hiMidi);
    if (isInScale(m, keyPc, scale)) return m;
    for (int d = 1; d <= 12; ++d) {
        if (m - d >= loMidi && isInScale(m - d, keyPc, scale)) return m - d;
        if (m + d <= hiMidi && isInScale(m + d, keyPc, scale)) return m + d;
    }
    return m;
}

int stepScaleDegrees(int midi, int deltaDegrees, int keyPc, Scale scale, int loMidi, int hiMidi) {
    int cur = snapToScale(midi, keyPc, scale, loMidi, hiMidi);
    if (deltaDegrees == 0) return cur;
    const int dir = deltaDegrees > 0 ? 1 : -1;
    int remaining = std::abs(deltaDegrees);
    while (remaining > 0) {
        int next = cur + dir;
        while (next >= loMidi && next <= hiMidi && !isInScale(next, keyPc, scale)) next += dir;
        if (next < loMidi || next > hiMidi) break;
        cur = next;
        --remaining;
    }
    return cur;
}

DetectedKey detectKeyAndScale(const std::vector<RawMidiNote>& notes) {
    DetectedKey best { 0, Scale::Minor, 0.0 };
    if (notes.empty()) return best;

    std::array<double, 12> hist {};
    double totalW = 0.0;
    int firstPc = pcOf(notes.front().midi);
    int lowestMidi = notes.front().midi;
    double earliestStart = notes.front().startBeat;

    for (const auto& n : notes) {
        const double durW = std::clamp(n.lengthBeats, 0.1, 2.0);
        const double beatPos = std::fmod(std::max(0.0, n.startBeat), 4.0);
        const double downbeatBonus = (beatPos < 0.08 || std::abs(beatPos - 2.0) < 0.08) ? 1.35 : 1.0;
        const double w = durW * downbeatBonus;
        hist[(size_t) pcOf(n.midi)] += w;
        totalW += w;
        if (n.startBeat < earliestStart) {
            earliestStart = n.startBeat;
            firstPc = pcOf(n.midi);
        }
        if (n.midi < lowestMidi) lowestMidi = n.midi;
    }
    if (totalW <= 0.0) return best;

    const int lowestPc = pcOf(lowestMidi);
    double bestScore = -1e9;
    double secondScore = -1e9;

    // Slight prior for minor/house scales when tied (Minor > Pentatonic > Dorian > Phrygian > HarmMin > Major)
    constexpr double kScalePrior[6] = { 0.06, 0.03, 0.04, 0.02, 0.01, 0.00 };

    for (int s = 0; s < static_cast<int>(Scale::Count); ++s) {
        const auto sc = static_cast<Scale>(s);
        const auto& def = scaleDef(sc);
        for (int k = 0; k < 12; ++k) {
            double inWeight = 0.0;
            double outWeight = 0.0;
            int distinctIn = 0;
            for (int pc = 0; pc < 12; ++pc) {
                if (hist[(size_t) pc] <= 0.0) continue;
                const int deg = scaleDegreeOf(pc, k, sc);
                if (deg >= 0) {
                    inWeight += hist[(size_t) pc];
                    ++distinctIn;
                } else {
                    outWeight += hist[(size_t) pc];
                }
            }
            const double coverage = (inWeight - 1.6 * outWeight) / totalW;
            const double tonicWeight = hist[(size_t) k] / totalW;
            const double fifthWeight = hist[(size_t) wrap12(k + 7)] / totalW;
            const double firstBonus = (firstPc == k) ? 0.30 : 0.0;
            const double lowBonus = (lowestPc == k) ? 0.10 : 0.0;
            // Pentatonic shouldn't steal clear 7-note minor scales unless all notes truly fit pentatonic
            const double pentBonus = (sc == Scale::Pentatonic && outWeight == 0.0 && distinctIn <= 5) ? 0.03 : 0.0;
            const double score = coverage + 0.45 * tonicWeight + 0.15 * fifthWeight + firstBonus + lowBonus + kScalePrior[s] + pentBonus;

            if (score > bestScore) {
                secondScore = bestScore;
                bestScore = score;
                best.key = k;
                best.scale = sc;
            } else if (score > secondScore) {
                secondScore = score;
            }
        }
    }

    best.confidence = std::clamp((bestScore - secondScore) * 2.5 + 0.5, 0.0, 1.0);
    return best;
}

} // namespace seizmic
