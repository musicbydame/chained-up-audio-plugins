#pragma once
// Core immutable data model for SEIZMIC patterns, styles, parameters, and locked/edited notes.
// Pure C++17, zero JUCE dependencies.

#include "BassTheory.h"

#include <algorithm>
#include <cstdint>
#include <string>
#include <vector>

namespace seizmic {

enum class Style : int {
    TechHouse = 0,
    LatinTech,
    MinDeepTech,
    MinimalBass,
    FunkDisco,
    UkGarage,
    Count
};

struct StyleInfo {
    Style style;
    const char* id;        // Stable serialized ID (forward-compatible across future style additions)
    const char* name;      // Display name
    const char* shortName; // Compact badge name
    int minNotesPerBar;
    int maxNotesPerBar;
    int defaultNotesPerBar;
};

inline const StyleInfo& styleInfo(Style s) {
    static constexpr StyleInfo kInfos[] = {
        { Style::TechHouse,   "tech_house",   "TECH HOUSE",       "TECH",     2, 16, 9 },
        { Style::LatinTech,   "latin_tech",   "LATIN TECH",       "LATIN",    2, 14, 8 },
        { Style::MinDeepTech, "min_deep_tech","MIN DEEP TECH",    "DEEP",     2, 13, 7 },
        { Style::MinimalBass, "minimal_bass", "MINIMAL BASS",     "MINIMAL",  2, 11, 6 },
        { Style::FunkDisco,   "funk_disco",   "FUNK / DISCO",     "DISCO",    3, 15, 10 },
        { Style::UkGarage,    "uk_garage",    "UK GARAGE",        "UKG",      2,  9, 5 },
    };
    const int idx = std::clamp(static_cast<int>(s), 0, static_cast<int>(Style::Count) - 1);
    return kInfos[idx];
}

inline Style styleFromId(const std::string& id, Style fallback = Style::TechHouse) {
    for (int i = 0; i < static_cast<int>(Style::Count); ++i) {
        const auto s = static_cast<Style>(i);
        const auto& info = styleInfo(s);
        if (id == info.id || id == info.name) return s;
    }
    return fallback;
}

enum class BassVoice : int {
    DeepSub = 0,
    TechPluck,
    LatelyFm,
    FifthStab,
    Acid303,
    UkgWarp,
    Count
};

inline const char* bassVoiceName(BassVoice v) {
    static constexpr const char* kNames[] = {
        "DEEP SUB", "TECH PLUCK", "LATELY FM", "5TH STAB", "ACID 303", "UKG WARP"
    };
    return kNames[std::clamp(static_cast<int>(v), 0, static_cast<int>(BassVoice::Count) - 1)];
}

// One note in a generated or edited bassline.
struct BassNote {
    int step = 0;              // 0 .. bars*16 - 1 (unique 16th-note slot)
    double startBeat = 0.0;    // step * 0.25 + swingOffset (beats)
    double lengthBeats = 0.15; // Note duration in beats (may slightly overlap next note when slideOut is true)
    int midi = 48;             // 0..127 sounding MIDI note (Ableton C2 = 48)
    float velocity = 0.88f;    // 0..1
    bool slide = false;        // True if previous note glides INTO this note (drawn as leading-edge stub)
    bool slideOut = false;     // True if this note's noteOff extends past next note's noteOn for mono-legato
    bool locked = false;       // True if kept/edited by user (survives re-roll)
};

// User lock / in-grid edit override at a specific 16th-note step.
// Supports keeping a note (suppressed == false) OR suppressing/deleting a generated step (suppressed == true).
struct KeptNote {
    int step = 0;
    int midi = 48;
    double lengthBeats = 0.18;
    float velocity = 0.90f;
    bool slide = false;
    bool customLength = false; // If false, LENGTH knob can still shape it unless user resized edge
    bool suppressed = false;   // Right-click delete: keeps this step silent across edits until cleared
};

struct GenParams {
    Style style = Style::TechHouse;
    int key = 0;               // 0 = C .. 11 = B
    Scale scale = Scale::Minor;
    int octaveIndex = 1;       // 0 = C1 (36), 1 = C2 (48, default), 2 = C3 (60) [Ableton/Yamaha standard]
    int rangeOctaves = 2;      // 1, 2, or 3
    int bars = 2;              // 1, 2, or 4
    float density = 0.50f;     // 0..1
    float length = 0.35f;      // 0..1
    float slide = 0.25f;       // 0..1
    float swing = 0.0f;        // 0..1
    bool fromMidi = false;     // True when transforming an imported MIDI clip
    float vary = 0.35f;        // 0..1 (FROM MIDI variation intensity)
    uint32_t seed = 482913;    // 1..999999

    int baseOctaveMidi() const {
        static constexpr int kOctMidi[3] = { 36, 48, 60 }; // C1, C2, C3 (Ableton/Yamaha)
        return kOctMidi[std::clamp(octaveIndex, 0, 2)];
    }

    int clampedBars() const {
        if (bars <= 1) return 1;
        if (bars <= 2) return 2;
        return 4;
    }

    uint32_t clampedSeed() const {
        return std::clamp(seed, 1u, 999999u);
    }
};

struct BassPattern {
    std::vector<BassNote> notes; // Strictly sorted by step, strictly unique steps, valid MIDI 0..127
    double loopBeats = 8.0;      // bars * 4.0
    int bars = 2;
    uint32_t seed = 482913;
    int key = 0;
    Scale scale = Scale::Minor;
    Style style = Style::TechHouse;
    bool fromMidi = false;
};

// Maximum swing delay on odd 16th slots: 1/12 beat = 80 ticks at 960 TPQ (exact 66.7% triplet shuffle).
inline double swingOffsetBeats(int step, float swing01) {
    if ((step & 1) == 0 || swing01 <= 0.0f) return 0.0;
    const double s = std::clamp((double) swing01, 0.0, 1.0);
    return s * (1.0 / 12.0);
}

} // namespace seizmic
