#include "Generator.h"
#include "Rng.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <numeric>

namespace seizmic {

namespace {

// Weighted permutation of 16 slots via Efraimidis-Spirakis keys:
// key[i] = u_i^(1 / w_i), sorted descending.
// Slicing the first N slots is strictly monotonic as N increases.
std::array<int, 16> rankSlots(const std::array<double, 16>& weights, Rng& rng) {
    struct Entry { int slot; double key; };
    std::array<Entry, 16> entries {};
    for (int i = 0; i < 16; ++i) {
        const double u = rng.nextOpen01();
        const double w = std::max(0.001, weights[(size_t) i]);
        entries[(size_t) i] = { i, std::pow(u, 1.0 / w) };
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.key != b.key) return a.key > b.key;
        return a.slot < b.slot;
    });
    std::array<int, 16> order {};
    for (int i = 0; i < 16; ++i) order[(size_t) i] = entries[(size_t) i].slot;
    return order;
}

int targetNotesForBar(Style style, float density01) {
    const auto& info = styleInfo(style);
    const double d = std::clamp((double) density01, 0.0, 1.0);
    return (int) std::llround((double) info.minNotesPerBar + d * (double) (info.maxNotesPerBar - info.minNotesPerBar));
}

// Picks a committed pitch pool of scale degree indices (always includes degree 0 = root).
std::vector<int> buildPitchPool(Style style, Scale scale, int rangeOctaves, uint32_t seed) {
    const auto& sdef = scaleDef(scale);
    const int nDeg = sdef.degreeCount;
    auto rng = Rng::forStream(seed, RngStream::PitchPool, (uint32_t) style);

    int poolSize = 3;
    switch (style) {
        case Style::MinimalBass:
            poolSize = 2; // Strictly at most 2 pitches by design
            break;
        case Style::LatinTech:
            poolSize = (rangeOctaves >= 3) ? 4 : (rng.chance(0.55) ? 3 : 2);
            break;
        case Style::MinDeepTech:
            poolSize = (rangeOctaves >= 3) ? 4 : 3;
            break;
        case Style::FunkDisco:
            poolSize = (rangeOctaves >= 3) ? 5 : 4;
            break;
        case Style::UkGarage:
            poolSize = (rangeOctaves >= 3) ? 5 : (rng.chance(0.6) ? 4 : 3);
            break;
        case Style::TechHouse:
        default:
            poolSize = (rangeOctaves >= 3) ? 5 : (rng.chance(0.5) ? 4 : 3);
            break;
    }
    poolSize = std::min(poolSize, nDeg);

    // Degree preference weights per style (indexed by semitone interval above root)
    std::vector<double> degWeights((size_t) nDeg, 0.0);
    for (int d = 1; d < nDeg; ++d) {
        const int semi = sdef.intervals[d];
        double w = 1.0;
        switch (style) {
            case Style::MinDeepTech:
                // Lean hard away from bright degrees (2, 4, 9, 11); favor b2, b3, 4, 5, b7
                if (semi == 1)      w = 3.2; // Phrygian b2 dark gold
                else if (semi == 3) w = 2.8; // b3
                else if (semi == 5) w = 2.2; // 4th
                else if (semi == 7) w = 3.0; // 5th
                else if (semi == 10) w = 3.4; // b7
                else if (semi == 8) w = 1.8; // b6
                else                w = 0.25; // suppress bright 2, M3, M6, M7
                break;
            case Style::MinimalBass:
                // Hypnotic 1-note anchor + b7, b2, b3, or 5th color
                if (semi == 10 || semi == 1 || semi == 3) w = 3.5;
                else if (semi == 7 || semi == 5)          w = 2.0;
                else                                      w = 0.5;
                break;
            case Style::LatinTech:
                // Percussive tumbao intervals: 5th, b7, b3, 4th
                if (semi == 7)      w = 4.0;
                else if (semi == 10) w = 3.2;
                else if (semi == 3 || semi == 4) w = 2.6;
                else if (semi == 5) w = 2.2;
                else if (semi == 1) w = 1.8;
                else                w = 0.8;
                break;
            case Style::FunkDisco:
                // Walking disco vocabulary: b7, 5, b3/M3, 4, 6/2 passing tones
                if (semi == 10 || semi == 7)       w = 3.4;
                else if (semi == 3 || semi == 4)   w = 3.0;
                else if (semi == 5 || semi == 9)   w = 2.6;
                else if (semi == 2 || semi == 11)  w = 1.8;
                else                               w = 1.2;
                break;
            case Style::UkGarage:
                // 2-step sub-heavy intervals: b3, 4, 5, b7, b6
                if (semi == 3 || semi == 7 || semi == 10) w = 3.2;
                else if (semi == 5 || semi == 8)          w = 2.5;
                else                                      w = 1.0;
                break;
            case Style::TechHouse:
            default:
                if (semi == 10)     w = 3.5; // b7
                else if (semi == 7) w = 3.2; // 5th
                else if (semi == 3 || semi == 4) w = 2.8; // 3rd
                else if (semi == 5) w = 2.2; // 4th
                else if (semi == 1 || semi == 8) w = 1.8;
                else                w = 1.0;
                break;
        }
        degWeights[(size_t) d] = w;
    }

    std::vector<int> pool;
    pool.push_back(0); // Root is always in pool
    while ((int) pool.size() < poolSize) {
        const int pick = rng.weightedPick(degWeights);
        if (pick <= 0 || degWeights[(size_t) pick] <= 0.0) break;
        pool.push_back(pick);
        degWeights[(size_t) pick] = 0.0;
    }
    return pool;
}

// Intermediate step representation before post-processing.
struct StepSlot {
    int step = 0;        // 0 .. bars*16 - 1
    int degree = 0;      // scale degree index
    int octaveShift = 0; // 0 .. rangeOctaves - 1
    float accent = 0.5f; // rhythmic accent strength
};

// ---- Strategy 1: TECH HOUSE
// Kick owns downbeat (slot 0 lowest weight); offbeat 8ths (2,6,10,14) and pre-beat 16th pushes (3,7,11,15) dominate.
std::array<double, 16> techHouseWeights(uint32_t seed, uint32_t barSalt) {
    auto rng = Rng::forStream(seed, RngStream::StyleExtra, barSalt);
    // Base pocket: downbeats low (esp. slot 0), offbeat 8ths high, 16th pushes high
    std::array<double, 16> w {
        0.18, 1.35, 3.80, 2.75,   // Beat 1: skip kick on 0, carry on 'a' (2) & push (3)
        0.55, 1.45, 3.60, 2.85,   // Beat 2
        0.75, 1.50, 3.90, 2.65,   // Beat 3
        0.60, 1.55, 3.70, 2.95    // Beat 4: strong pickup into next bar
    };
    // Subtle seeded groove accent flavor (syncopated front vs. back-half push)
    const int flavor = rng.nextInt(0, 2);
    if (flavor == 0) { w[3] *= 1.35; w[6] *= 1.25; w[11] *= 1.30; }
    else if (flavor == 1) { w[2] *= 1.35; w[7] *= 1.35; w[10] *= 1.30; w[14] *= 1.30; }
    else { w[1] *= 1.35; w[6] *= 1.30; w[9] *= 1.30; w[15] *= 1.35; }
    return w;
}

// ---- Strategy 2: LATIN TECH HOUSE
// Built around the 3-3-2 tumbao figure in each half-bar (0,3,6 / 8,11,14 or off-kick 2,3,6 / 10,11,14).
std::array<double, 16> latinTechWeights(uint32_t seed, uint32_t barSalt) {
    auto rng = Rng::forStream(seed, RngStream::StyleExtra, 200u + barSalt);
    const bool offKickTumbao = rng.chance(0.55);
    std::array<double, 16> w {
        offKickTumbao ? 0.30 : 3.40, 0.70, offKickTumbao ? 3.50 : 1.20, 4.60,
        0.40, 0.85, 4.40, 1.40,
        offKickTumbao ? 0.45 : 3.30, 0.75, offKickTumbao ? 3.60 : 1.25, 4.50,
        0.40, 0.90, 4.30, 1.80
    };
    return w;
}

// ---- Strategy 3: MIN DEEP TECH
// Hypnotic repetitive deep pocket; favors syncopated 16ths (3, 6, 10, 14, 15) and clean sub space.
std::array<double, 16> minDeepTechWeights(uint32_t seed, uint32_t barSalt) {
    auto rng = Rng::forStream(seed, RngStream::StyleExtra, 300u + barSalt);
    std::array<double, 16> w {
        0.25, 1.15, 3.10, 3.60,
        0.35, 1.10, 3.50, 2.20,
        0.50, 1.20, 3.40, 3.20,
        0.30, 1.25, 3.30, 2.80
    };
    const int pocket = rng.nextInt(0, 1);
    if (pocket == 0) { w[3] *= 1.4; w[10] *= 1.35; w[14] *= 1.25; }
    else { w[2] *= 1.4; w[6] *= 1.35; w[11] *= 1.35; w[15] *= 1.25; }
    return w;
}

// ---- Strategy 4: MINIMAL BASS
// Pulse-then-nudge: lays down a regular rhythmic pulse, nudges selected pulses +-1 sixteenth step,
// then builds a monotonic priority table around the nudged skeleton.
std::array<double, 16> minimalBassWeights(uint32_t seed, uint32_t barSalt) {
    auto rng = Rng::forStream(seed, RngStream::StyleExtra, 400u + barSalt);
    std::array<double, 16> w;
    w.fill(0.45);
    w[0] = 0.20; w[4] = 0.25; w[8] = 0.35; w[12] = 0.25;

    // Choose base pulse archetype: offbeat 8ths (2,6,10,14) or dotted-8th pulse (2,5,8,11,14)
    std::vector<int> pulse = rng.chance(0.65)
        ? std::vector<int>{ 2, 6, 10, 14 }
        : std::vector<int>{ 2, 5, 8, 11, 14 };

    // Nudge 1 or 2 pulse hits by +-1 sixteenth step
    for (int& p : pulse) {
        if (rng.chance(0.42)) {
            const int delta = rng.chance(0.55) ? 1 : -1;
            const int nudged = std::clamp(p + delta, 1, 15);
            // Avoid nudging directly onto kick 0/4/12 unless high density later
            if (nudged != 0 && nudged != 4 && nudged != 12) p = nudged;
        }
        w[(size_t) p] = 5.0;
    }
    // Secondary push slots around the nudged pulse
    w[3] = std::max(w[3], 2.2);
    w[7] = std::max(w[7], 1.9);
    w[11] = std::max(w[11], 2.2);
    w[15] = std::max(w[15], 2.4);
    return w;
}

// ---- Strategy 5: FUNK / DISCO HOUSE
// Driving 8th/16th disco groove with strong octave-friendly offbeats and beat-1/3 pickups.
std::array<double, 16> funkDiscoWeights(uint32_t seed, uint32_t barSalt) {
    auto rng = Rng::forStream(seed, RngStream::StyleExtra, 500u + barSalt);
    std::array<double, 16> w {
        2.60, 0.90, 4.10, 2.10,
        1.40, 1.30, 3.90, 2.50,
        2.30, 1.00, 4.00, 2.30,
        1.20, 1.60, 3.80, 3.20
    };
    if (rng.chance(0.5)) { w[0] *= 1.25; w[15] *= 1.30; }
    else { w[2] *= 1.25; w[7] *= 1.30; w[14] *= 1.25; }
    return w;
}

// ---- Strategy 6: UK GARAGE
// 2-step dotted-gap phrasing: half the density of Tech House, leaves snare beats 2 & 4 (slots 4, 12) open.
std::array<double, 16> ukGarageWeights(uint32_t seed, uint32_t barSalt) {
    auto rng = Rng::forStream(seed, RngStream::StyleExtra, 600u + barSalt);
    // Dotted gaps: 0 -> 3 -> 6 -> 10 -> 14 or 0 -> 3 -> 7 -> 10 -> 14
    const bool variant = rng.chance(0.5);
    std::array<double, 16> w {
        4.20, 0.35, 0.95, 4.40,   // Beat 1 hit + dotted-8th push on 3
        0.10, 0.60, variant ? 3.90 : 2.10, variant ? 1.50 : 3.80, // Leave snare 4 open
        1.10, 1.30, 4.10, 2.20,   // Syncopated 2-step middle
        0.12, 1.10, 3.70, 2.60    // Leave snare 12 open, bounce on 14/15
    };
    return w;
}

std::array<double, 16> weightsForStyle(Style style, uint32_t seed, uint32_t barSalt) {
    switch (style) {
        case Style::LatinTech:   return latinTechWeights(seed, barSalt);
        case Style::MinDeepTech: return minDeepTechWeights(seed, barSalt);
        case Style::MinimalBass: return minimalBassWeights(seed, barSalt);
        case Style::FunkDisco:   return funkDiscoWeights(seed, barSalt);
        case Style::UkGarage:    return ukGarageWeights(seed, barSalt);
        case Style::TechHouse:
        default:                 return techHouseWeights(seed, barSalt);
    }
}

// Assigns pitches (scale degree + octave shift) to a bar's chosen step slots using style-specific logic.
std::vector<StepSlot> assignBarPitches(Style style,
                                       const std::vector<int>& chosenStepsInBar,
                                       const std::vector<int>& pool,
                                       int rangeOctaves,
                                       uint32_t seed,
                                       uint32_t barSalt,
                                       bool isFirstBarOfLoop) {
    std::vector<StepSlot> out;
    out.reserve(chosenStepsInBar.size());
    if (chosenStepsInBar.empty()) return out;

    auto rng = Rng::forStream(seed, RngStream::NotePitch, barSalt + (uint32_t) style * 31u);
    auto extraRng = Rng::forStream(seed, RngStream::StyleExtra, 900u + barSalt);

    // Funk/Disco contour curve: smooth wave across 0..15 mapped onto sorted pool indices
    const double phase = extraRng.nextDouble() * 6.28318530718;
    const double freq  = extraRng.chance(0.5) ? 1.0 : 2.0;

    int prevDegree = 0;
    for (size_t i = 0; i < chosenStepsInBar.size(); ++i) {
        const int s = chosenStepsInBar[i];
        StepSlot slot;
        slot.step = s;
        slot.accent = (s == 0 || s == 2 || s == 6 || s == 10 || s == 14) ? 0.90f
                    : (s == 3 || s == 7 || s == 11 || s == 15) ? 0.72f : 0.60f;

        // First note of loop is ALWAYS root in base octave (unless overridden later by a KeptNote)
        if (isFirstBarOfLoop && i == 0) {
            slot.degree = 0;
            slot.octaveShift = 0;
            prevDegree = 0;
            out.push_back(slot);
            continue;
        }

        int deg = 0;
        int oct = 0;

        if (style == Style::MinimalBass) {
            // Nearly one note: at most 2 pitches, and any non-root resolves straight back to root!
            if (prevDegree != 0) {
                deg = 0;
            } else {
                const bool leaveRoot = (pool.size() > 1) && rng.chance(0.24);
                deg = leaveRoot ? pool[1] : 0;
            }
            if (rangeOctaves >= 2 && deg == 0 && (s == 14 || s == 15 || s == 6) && rng.chance(0.18))
                oct = 1;
        } else if (style == Style::FunkDisco) {
            // Contour-first walking bass + signature octave jumps
            const double t = (double) s / 16.0;
            const double contour = 0.5 + 0.5 * std::sin(t * freq * 6.28318530718 + phase);
            const int poolIdx = std::clamp((int) std::floor(contour * (double) pool.size()), 0, (int) pool.size() - 1);
            deg = rng.chance(0.75) ? pool[(size_t) poolIdx] : pool[(size_t) rng.nextInt(0, (int) pool.size() - 1)];

            // Signature disco octave jump on offbeat 8th following root or same degree
            if (rangeOctaves >= 2 && (s % 4 == 2 || s == 15) && (prevDegree == deg || deg == 0) && rng.chance(0.45)) {
                oct = 1;
            } else if (rangeOctaves >= 3 && s >= 10 && contour > 0.80 && rng.chance(0.22)) {
                oct = 2;
            }
        } else if (style == Style::LatinTech) {
            // Percussive: heavy root gravity, strong 5th/b7 punctuation on tumbao accents (3, 6, 11, 14)
            const bool isTumbaoAccent = (s == 3 || s == 6 || s == 11 || s == 14);
            if (rng.chance(isTumbaoAccent ? 0.55 : 0.72)) deg = 0;
            else deg = pool[(size_t) rng.nextInt(0, (int) pool.size() - 1)];
            if (rangeOctaves >= 2 && isTumbaoAccent && rng.chance(0.22)) oct = 1;
        } else if (style == Style::MinDeepTech) {
            // Dark hypnotic: root-heavy (~60%), dark color degrees on syncopations
            if (rng.chance(0.58)) deg = 0;
            else deg = pool[(size_t) rng.nextInt(1, std::max(1, (int) pool.size() - 1))];
            if (rangeOctaves >= 2 && (s == 6 || s == 10 || s == 14 || s == 15) && rng.chance(0.22)) oct = 1;
        } else if (style == Style::UkGarage) {
            // Melodic 2-step sub phrasing: moves across pool smoothly
            if (s == 0 && rng.chance(0.65)) deg = 0;
            else if (rng.chance(0.38)) deg = 0;
            else deg = pool[(size_t) rng.nextInt(0, (int) pool.size() - 1)];
            if (rangeOctaves >= 2 && (s == 3 || s == 10 || s == 14) && rng.chance(0.28)) oct = 1;
        } else {
            // Tech House: ~52% root anchor, remaining draws from committed 3-4 pitch pool
            if (rng.chance(0.52)) deg = 0;
            else deg = pool[(size_t) rng.nextInt(1, std::max(1, (int) pool.size() - 1))];
            if (rangeOctaves >= 2 && (s == 2 || s == 6 || s == 10 || s == 14 || s == 15) && rng.chance(0.24)) oct = 1;
        }

        if (rangeOctaves == 1) oct = 0;
        else oct = std::clamp(oct, 0, rangeOctaves - 1);

        slot.degree = deg;
        slot.octaveShift = oct;
        prevDegree = deg;
        out.push_back(slot);
    }
    return out;
}

// Guarantees RANGE is a reach guarantee (~70% stay in bottom octave, >=1 note reaches top octave).
void enforceOctaveReach(std::vector<StepSlot>& allSlots, int rangeOctaves, uint32_t seed) {
    if (allSlots.size() < 2) return;
    if (rangeOctaves <= 1) {
        for (auto& s : allSlots) s.octaveShift = 0;
        return;
    }

    const int topOct = rangeOctaves - 1;
    auto rng = Rng::forStream(seed, RngStream::OctaveReach, (uint32_t) rangeOctaves);

    // First, keep >= 68% of notes in bottom octave (reach, not residence)
    const int maxElevated = std::max(1, (int) std::floor((double) allSlots.size() * 0.32));
    std::vector<size_t> elevatedIdx;
    for (size_t i = 1; i < allSlots.size(); ++i)
        if (allSlots[i].octaveShift > 0) elevatedIdx.push_back(i);

    while ((int) elevatedIdx.size() > maxElevated) {
        const size_t drop = (size_t) rng.nextInt(0, (int) elevatedIdx.size() - 1);
        allSlots[elevatedIdx[drop]].octaveShift = 0;
        elevatedIdx.erase(elevatedIdx.begin() + (ptrdiff_t) drop);
    }

    // Guarantee at least one note (never index 0) reaches topOct
    bool hasTop = false;
    for (size_t i = 1; i < allSlots.size(); ++i)
        if (allSlots[i].octaveShift == topOct) { hasTop = true; break; }

    if (!hasTop) {
        // Prefer an already-elevated accent note, otherwise a strong late-phrase offbeat
        size_t target = 1;
        double bestScore = -1.0;
        for (size_t i = 1; i < allSlots.size(); ++i) {
            const int inBar = allSlots[i].step % 16;
            const double offbeatBonus = (inBar == 6 || inBar == 10 || inBar == 14 || inBar == 15) ? 1.5 : 0.7;
            const double score = (allSlots[i].octaveShift > 0 ? 2.0 : 1.0) * offbeatBonus * (0.5 + rng.nextDouble());
            if (score > bestScore) { bestScore = score; target = i; }
        }
        allSlots[target].octaveShift = topOct;
    }
}

// Builds multi-bar phrase slots for generative mode.
std::vector<StepSlot> buildGenerativePhrase(const GenParams& params) {
    const int bars = params.clampedBars();
    const uint32_t seed = params.clampedSeed();
    const int baseCount = targetNotesForBar(params.style, params.density);
    const auto pool = buildPitchPool(params.style, params.scale, params.rangeOctaves, seed);

    // Bar A rhythm ranking & pitches
    auto rankRngA = Rng::forStream(seed, RngStream::RhythmRank, 0u + (uint32_t) params.style * 17u);
    const auto orderA = rankSlots(weightsForStyle(params.style, seed, 0u), rankRngA);

    std::vector<int> barASteps(orderA.begin(), orderA.begin() + std::clamp(baseCount, 1, 16));
    std::sort(barASteps.begin(), barASteps.end());
    const auto barASlots = assignBarPitches(params.style, barASteps, pool, params.rangeOctaves, seed, 0u, true);

    // Varied Bar B (rebuilds second half steps 8..15, note count may move +-1 within style bounds)
    auto makeVariedBar = [&](uint32_t barSalt, bool preserveFirstHalf, bool minimalTurnaroundOnly) {
        auto varRng = Rng::forStream(seed, RngStream::PhraseVar, barSalt + (uint32_t) params.style * 23u);
        const auto& info = styleInfo(params.style);

        int countDelta = 0;
        if (params.density > 0.05f && params.density < 0.95f && !minimalTurnaroundOnly) {
            const int r = varRng.nextInt(0, 2);
            countDelta = (r == 0) ? -1 : (r == 2 ? 1 : 0);
        }
        const int targetB = std::clamp(baseCount + countDelta, info.minNotesPerBar, info.maxNotesPerBar);

        if (minimalTurnaroundOnly) {
            // Latin Tech: bars repeat almost identically; only subtly vary the last 2 steps (14..15)
            auto copyA = barASlots;
            for (auto& s : copyA) {
                if (s.step >= 14 && pool.size() > 1 && varRng.chance(0.55)) {
                    s.degree = pool[(size_t) varRng.nextInt(1, (int) pool.size() - 1)];
                }
            }
            return copyA;
        }

        std::vector<int> stepsB;
        std::vector<StepSlot> firstHalfSlots;
        if (preserveFirstHalf) {
            for (const auto& s : barASlots)
                if (s.step < 8) { stepsB.push_back(s.step); firstHalfSlots.push_back(s); }
        }

        // Fill second half (or full bar if !preserveFirstHalf) from ranked Bar B slots
        auto rankRngB = Rng::forStream(seed, RngStream::RhythmRank, barSalt + 100u + (uint32_t) params.style * 17u);
        const auto orderB = rankSlots(weightsForStyle(params.style, seed, barSalt + 10u), rankRngB);
        const int need = std::max(0, targetB - (int) stepsB.size());

        std::vector<int> newSteps;
        for (int s : orderB) {
            if ((int) newSteps.size() >= need) break;
            if (preserveFirstHalf && s < 8) continue;
            if (std::find(stepsB.begin(), stepsB.end(), s) != stepsB.end()) continue;
            newSteps.push_back(s);
        }
        // If we still need slots (e.g. high density > 12), pull from first half unused slots
        for (int s : orderB) {
            if ((int) newSteps.size() >= need) break;
            if (std::find(stepsB.begin(), stepsB.end(), s) != stepsB.end()) continue;
            if (std::find(newSteps.begin(), newSteps.end(), s) != newSteps.end()) continue;
            newSteps.push_back(s);
        }
        std::sort(newSteps.begin(), newSteps.end());
        auto newSlots = assignBarPitches(params.style, newSteps, pool, params.rangeOctaves, seed, barSalt + 50u, false);

        std::vector<StepSlot> combined = firstHalfSlots;
        combined.insert(combined.end(), newSlots.begin(), newSlots.end());
        std::sort(combined.begin(), combined.end(), [](const StepSlot& a, const StepSlot& b) { return a.step < b.step; });
        return combined;
    };

    std::vector<StepSlot> phrase;
    auto appendBar = [&](const std::vector<StepSlot>& barSlots, int barIndex) {
        for (auto s : barSlots) {
            s.step += barIndex * 16;
            phrase.push_back(s);
        }
    };

    if (bars == 1) {
        appendBar(barASlots, 0);
    } else if (bars == 2) {
        appendBar(barASlots, 0);
        const bool latinLike = (params.style == Style::LatinTech);
        appendBar(makeVariedBar(1u, true, latinLike), 1);
    } else {
        // 4 bars: UK Garage uses A - B1 - A - B2 call-and-response; all others use A - A - A - B
        if (params.style == Style::UkGarage) {
            appendBar(barASlots, 0);
            appendBar(makeVariedBar(1u, false, false), 1);
            appendBar(barASlots, 2);
            appendBar(makeVariedBar(2u, false, false), 3);
        } else if (params.style == Style::LatinTech) {
            appendBar(barASlots, 0);
            appendBar(barASlots, 1);
            appendBar(barASlots, 2);
            appendBar(makeVariedBar(3u, true, true), 3);
        } else {
            appendBar(barASlots, 0);
            appendBar(barASlots, 1);
            appendBar(barASlots, 2);
            appendBar(makeVariedBar(3u, true, false), 3);
        }
    }

    enforceOctaveReach(phrase, params.rangeOctaves, seed);
    return phrase;
}

// Builds notes in FROM MIDI mode using the imported clip + VARY intensity.
std::vector<BassNote> buildFromMidi(const GenParams& params, const ImportedClip& clip) {
    const int bars = params.clampedBars();
    const int totalSteps = bars * 16;
    const uint32_t seed = params.clampedSeed();
    const double vary = std::clamp((double) params.vary, 0.0, 1.0);
    const int keyShift = params.key - clip.detectedKey;
    const int octShift = params.baseOctaveMidi() - clip.detectedBaseOctave;

    // Tile or crop imported notes to requested bar length
    const int clipSteps = std::max(16, clip.bars * 16);
    std::vector<BassNote> baseNotes;
    for (int bar = 0; bar < bars; ++bar) {
        const int srcBarOffset = (bar * 16) % clipSteps;
        for (const auto& n : clip.notes) {
            if (n.step >= srcBarOffset && n.step < srcBarOffset + 16) {
                BassNote copy = n;
                copy.step = bar * 16 + (n.step - srcBarOffset);
                copy.midi = snapToScale(n.midi + keyShift + octShift, params.key, params.scale, 24, 84);
                copy.locked = false;
                baseNotes.push_back(copy);
            }
        }
    }

    if (vary <= 0.001 || baseNotes.empty()) return baseNotes;

    // Extract pitch pool from imported notes
    std::vector<int> poolMidis;
    for (const auto& n : baseNotes) {
        if (std::find(poolMidis.begin(), poolMidis.end(), n.midi) == poolMidis.end())
            poolMidis.push_back(n.midi);
    }
    if (poolMidis.empty()) poolMidis.push_back(degreeToMidi(params.key, params.scale, params.baseOctaveMidi(), 0, 0));

    auto rng = Rng::forStream(seed, RngStream::Vary, (uint32_t) bars);
    std::map<int, BassNote> byStep;

    for (size_t i = 0; i < baseNotes.size(); ++i) {
        BassNote n = baseNotes[i];
        const bool isFirst = (i == 0);
        const bool isAnchor = isFirst || (n.step % 16 == 2) || (n.step % 16 == 10);

        // At medium/high VARY, occasionally drop a non-anchor note
        if (!isAnchor && vary > 0.35 && rng.chance((vary - 0.30) * 0.45)) continue;

        // Rhythmic nudge (+-1 step) on non-anchors
        if (!isFirst && rng.chance(vary * (isAnchor ? 0.15 : 0.45))) {
            const int delta = rng.chance(0.5) ? 1 : -1;
            const int cand = std::clamp(n.step + delta, 0, totalSteps - 1);
            if (byStep.find(cand) == byStep.end()) n.step = cand;
        }

        // Pitch mutation within imported pool / active scale
        if (!isFirst && rng.chance(vary * 0.65)) {
            if (vary < 0.60 && poolMidis.size() > 1) {
                n.midi = poolMidis[(size_t) rng.nextInt(0, (int) poolMidis.size() - 1)];
            } else {
                const int degStep = rng.nextInt(-2, 2);
                n.midi = stepScaleDegrees(n.midi, degStep, params.key, params.scale,
                                          params.baseOctaveMidi(),
                                          params.baseOctaveMidi() + params.rangeOctaves * 12);
            }
            if (params.rangeOctaves >= 2 && rng.chance(vary * 0.25)) {
                const int oct = rng.nextInt(0, params.rangeOctaves - 1);
                const int baseC = (params.baseOctaveMidi() / 12) * 12;
                n.midi = std::clamp(baseC + pcOf(n.midi) + oct * 12, 24, 84);
            }
        }

        if (byStep.find(n.step) == byStep.end()) byStep[n.step] = n;
    }

    // At higher VARY, add fresh syncopated pushes where space exists
    if (vary > 0.25) {
        const int extras = (int) std::llround(vary * (double) bars * 2.5);
        for (int e = 0; e < extras; ++e) {
            const int s = rng.nextInt(1, totalSteps - 1);
            if (byStep.find(s) != byStep.end()) continue;
            BassNote add;
            add.step = s;
            add.midi = poolMidis[(size_t) rng.nextInt(0, (int) poolMidis.size() - 1)];
            add.velocity = 0.80f;
            add.lengthBeats = 0.16;
            byStep[s] = add;
        }
    }

    std::vector<BassNote> out;
    out.reserve(byStep.size());
    for (auto& kv : byStep) out.push_back(kv.second);
    return out;
}

} // namespace

ImportedClip quantizeImportedMidi(const std::vector<RawMidiNote>& rawNotes, double clipLengthBeats) {
    ImportedClip clip;
    if (rawNotes.empty()) return clip;

    const auto detected = detectKeyAndScale(rawNotes);
    clip.detectedKey = detected.key;
    clip.detectedScale = detected.scale;

    // Determine lowest / median octave aligned to Ableton C1/C2/C3
    int lowestMidi = 127;
    double maxEnd = clipLengthBeats;
    for (const auto& n : rawNotes) {
        lowestMidi = std::min(lowestMidi, n.midi);
        maxEnd = std::max(maxEnd, n.startBeat + n.lengthBeats);
    }
    const int baseOct = std::clamp((lowestMidi / 12) * 12, 36, 60);
    clip.detectedBaseOctave = baseOct;

    const double rawBars = std::max(1.0, std::ceil((maxEnd - 0.05) / 4.0));
    clip.bars = (rawBars <= 1.0) ? 1 : (rawBars <= 2.0 ? 2 : 4);
    const int maxSteps = clip.bars * 16;

    // Quantize to 16th grid; if two notes collide on the same step, keep the stronger/longer one
    std::map<int, BassNote> byStep;
    for (const auto& rn : rawNotes) {
        const int step = (int) std::llround(rn.startBeat * 4.0);
        if (step < 0 || step >= maxSteps) continue;
        BassNote bn;
        bn.step = step;
        bn.startBeat = step * 0.25;
        bn.lengthBeats = std::clamp(rn.lengthBeats, kMinNoteLenBeats, 2.0);
        bn.midi = std::clamp(rn.midi, 0, 127);
        bn.velocity = std::clamp(rn.velocity, 0.2f, 1.0f);
        auto it = byStep.find(step);
        if (it == byStep.end() || bn.velocity > it->second.velocity) byStep[step] = bn;
    }

    clip.notes.reserve(byStep.size());
    for (auto& kv : byStep) clip.notes.push_back(kv.second);
    return clip;
}

void canonicalizeAndValidate(BassPattern& pattern, const GenParams& params) {
    const int bars = params.clampedBars();
    const int maxSteps = bars * 16;
    pattern.bars = bars;
    pattern.loopBeats = (double) bars * 4.0;

    // 1. Deduplicate by step (locked notes win over generated notes) and clamp step/MIDI bounds
    std::map<int, BassNote> unique;
    for (auto n : pattern.notes) {
        if (n.step < 0 || n.step >= maxSteps) continue;
        n.midi = std::clamp(n.midi, 0, 127);
        n.velocity = std::clamp(n.velocity, 0.10f, 1.0f);
        n.startBeat = (double) n.step * 0.25 + swingOffsetBeats(n.step, params.swing);
        n.lengthBeats = std::max(kMinNoteLenBeats, n.lengthBeats);
        auto it = unique.find(n.step);
        if (it == unique.end() || (n.locked && !it->second.locked)) unique[n.step] = n;
    }

    pattern.notes.clear();
    pattern.notes.reserve(unique.size());
    for (auto& kv : unique) pattern.notes.push_back(kv.second);

    // 2. Enforce exact non-slide separation and clean legato slide overlaps
    for (size_t i = 0; i < pattern.notes.size(); ++i) {
        auto& cur = pattern.notes[i];
        cur.slideOut = false;
        const bool hasNext = (i + 1 < pattern.notes.size());
        const double nextStart = hasNext ? pattern.notes[i + 1].startBeat : pattern.loopBeats;

        // First note can never have a leading slide stub
        if (i == 0) cur.slide = false;

        if (hasNext) {
            auto& nxt = pattern.notes[i + 1];
            const double gap = nextStart - cur.startBeat;
            // Slide only valid if pitches differ and gap is reasonable (<= 1.25 beats)
            if (nxt.slide && nxt.midi != cur.midi && gap > kMinNoteLenBeats && gap <= 1.25) {
                cur.slideOut = true;
                const double targetEnd = std::min(pattern.loopBeats - 0.002,
                                                  std::min(nextStart + kSlideOverlapBeats,
                                                           nxt.startBeat + std::max(kMinNoteLenBeats, nxt.lengthBeats * 0.5)));
                cur.lengthBeats = std::max(kMinNoteLenBeats, targetEnd - cur.startBeat);
            } else {
                nxt.slide = false;
                const double maxLen = std::max(kMinNoteLenBeats, nextStart - cur.startBeat - kMinNoteGapBeats);
                cur.lengthBeats = std::clamp(cur.lengthBeats, kMinNoteLenBeats, maxLen);
            }
        } else {
            const double maxLen = std::max(kMinNoteLenBeats, pattern.loopBeats - cur.startBeat - kMinNoteGapBeats);
            cur.lengthBeats = std::clamp(cur.lengthBeats, kMinNoteLenBeats, maxLen);
        }
    }
}

BassPattern generatePattern(const GenParams& params,
                            const std::vector<KeptNote>& keptNotes,
                            const ImportedClip* imported) {
    BassPattern pat;
    pat.bars = params.clampedBars();
    pat.loopBeats = (double) pat.bars * 4.0;
    pat.seed = params.clampedSeed();
    pat.key = wrap12(params.key);
    pat.scale = params.scale;
    pat.style = params.style;
    pat.fromMidi = params.fromMidi && imported != nullptr && imported->valid();

    const int maxSteps = pat.bars * 16;

    // Index user kept/suppressed overrides by step
    std::map<int, KeptNote> keptMap;
    for (const auto& k : keptNotes) {
        if (k.step >= 0 && k.step < maxSteps) keptMap[k.step] = k;
    }

    // Step 1: Build base notes (FROM MIDI or Generative)
    std::vector<BassNote> raw;
    if (pat.fromMidi) {
        raw = buildFromMidi(params, *imported);
    } else {
        const auto slots = buildGenerativePhrase(params);
        raw.reserve(slots.size());
        for (const auto& s : slots) {
            BassNote n;
            n.step = s.step;
            n.midi = degreeToMidi(pat.key, pat.scale, params.baseOctaveMidi(), s.degree, s.octaveShift);
            n.velocity = s.accent;
            n.locked = false;
            raw.push_back(n);
        }
    }

    // Step 2: Merge KeptNote locks & suppressions cleanly
    std::map<int, BassNote> merged;
    for (const auto& n : raw) {
        auto it = keptMap.find(n.step);
        if (it != keptMap.end() && it->second.suppressed) continue; // User deleted this step
        merged[n.step] = n;
    }
    for (const auto& kv : keptMap) {
        const auto& k = kv.second;
        if (k.suppressed) continue;
        BassNote lockedNote;
        lockedNote.step = k.step;
        lockedNote.midi = std::clamp(k.midi, 0, 127);
        lockedNote.lengthBeats = std::max(kMinNoteLenBeats, k.lengthBeats);
        lockedNote.velocity = std::clamp(k.velocity, 0.1f, 1.0f);
        lockedNote.slide = k.slide;
        lockedNote.locked = true;
        merged[k.step] = lockedNote;
    }

    pat.notes.reserve(merged.size());
    for (auto& kv : merged) pat.notes.push_back(kv.second);

    // Step 3: Apply SWING start positions
    for (auto& n : pat.notes)
        n.startBeat = (double) n.step * 0.25 + swingOffsetBeats(n.step, params.swing);

    // Step 4: Non-destructive LENGTH shaping (Stream::GateLength indexed by step)
    const double lenAmt = std::clamp((double) params.length, 0.0, 1.0);
    for (size_t i = 0; i < pat.notes.size(); ++i) {
        auto& n = pat.notes[i];
        auto kit = keptMap.find(n.step);
        if (kit != keptMap.end() && !kit->second.suppressed && kit->second.customLength) {
            continue; // Preserve explicit user edge-dragged length
        }
        const double nextStart = (i + 1 < pat.notes.size()) ? pat.notes[i + 1].startBeat : pat.loopBeats;
        const double avail = std::max(kMinNoteLenBeats, nextStart - n.startBeat - kMinNoteGapBeats);
        const double shortGate = std::min(avail, 0.115); // Uniform tight stab at LENGTH = 0%

        if (lenAmt <= 0.001) {
            n.lengthBeats = shortGate;
        } else {
            auto lenRng = Rng::forStream(pat.seed, RngStream::GateLength, (uint32_t) n.step);
            // Random stretch per note: some hold long, others stay clipped so the line breathes
            const double u = lenRng.nextDouble();
            const double stretchFactor = std::pow(u, 1.35) * lenAmt;
            const double floorBoost = 0.22 * lenAmt; // Gentle baseline lengthen as knob rises
            const double frac = std::clamp(floorBoost + stretchFactor * (1.0 - floorBoost), 0.0, 0.96);
            n.lengthBeats = shortGate + (avail - shortGate) * frac;
        }
    }

    // Step 5: Non-destructive SLIDE shaping (Stream::SlideMask indexed by step)
    const double slideAmt = std::clamp((double) params.slide, 0.0, 1.0);
    for (size_t i = 1; i < pat.notes.size(); ++i) {
        auto& cur = pat.notes[i];
        const auto& prev = pat.notes[i - 1];
        auto kit = keptMap.find(cur.step);
        if (kit != keptMap.end() && !kit->second.suppressed) {
            // Respect explicit locked slide flag
            cur.slide = kit->second.slide;
            continue;
        }
        const double gap = cur.startBeat - prev.startBeat;
        if (cur.midi != prev.midi && gap <= 0.85 && slideAmt > 0.001) {
            auto slRng = Rng::forStream(pat.seed, RngStream::SlideMask, (uint32_t) cur.step);
            // Scale probability so 25% default yields ~1-2 tasteful glides per 2 bars, 100% glides almost all eligible pairs
            const double prob = std::clamp(slideAmt * 0.85, 0.0, 0.92);
            cur.slide = slRng.nextDouble() < prob;
        } else {
            cur.slide = false;
        }
    }

    // Step 6: Velocity micro-shaping (Stream::Velocity indexed by step)
    for (auto& n : pat.notes) {
        if (n.locked) continue;
        auto vRng = Rng::forStream(pat.seed, RngStream::Velocity, (uint32_t) n.step);
        const int inBar = n.step % 16;
        const float base = (inBar == 0 || inBar == 2 || inBar == 6 || inBar == 10 || inBar == 14) ? 0.92f
                         : (inBar == 3 || inBar == 7 || inBar == 11 || inBar == 15) ? 0.78f : 0.72f;
        const float jitter = (vRng.nextFloat() - 0.5f) * 0.12f;
        n.velocity = std::clamp(base + jitter, 0.58f, 0.98f);
    }

    // Step 7: Enforce all hard invariants
    canonicalizeAndValidate(pat, params);
    return pat;
}

} // namespace seizmic
