#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace vaultz {

enum class SampleForm : int {
    OneShot = 0,
    Loop = 1
};

enum class SampleCategory : int {
    Kicks = 0,
    Snares,
    Claps,
    Hats,
    Percussion,
    Cymbals, // retired: cymbals are filed under Percussion; the slot stays because saved files store the number
    Toms,
    Tops,
    FullDrums,
    Sub808,
    Bass,
    Synths,
    Vocals,
    FxRisers,
    Instruments,
    Other,
    Count
};

enum class ExportLayout : int {
    AuthorPackBracketType = 0, // <Author>/<PackName> [<PackType>]/<Loops|One-Shots>/<Category>/<Subtype>/<file>
    AuthorTypePack = 1         // <Author>/<PackType>/<PackName>/<Loops|One-Shots>/<Category>/<Subtype>/<file>
};

enum class ExportMode : int {
    HardlinkOrCopy = 0,
    CopyOnly = 1
};

enum class SortBy : int {
    Name = 0,
    Author,
    Pack,
    Category,
    Bpm,
    Duration,
    Favorites
};

inline const char* formName(SampleForm f) noexcept {
    return f == SampleForm::Loop ? "Loops" : "One-Shots";
}

inline const char* formShortName(SampleForm f) noexcept {
    return f == SampleForm::Loop ? "LOOP" : "1-SHOT";
}

inline SampleForm formFromString(const std::string& s) {
    if (s == "Loops" || s == "Loop" || s == "loops" || s == "loop" || s == "LOOP")
        return SampleForm::Loop;
    return SampleForm::OneShot;
}

inline const char* categoryName(SampleCategory c) noexcept {
    switch (c) {
        case SampleCategory::Kicks:       return "Kicks";
        case SampleCategory::Snares:      return "Snares";
        case SampleCategory::Claps:       return "Claps";
        case SampleCategory::Hats:        return "Hats";
        case SampleCategory::Percussion:  return "Percussion";
        case SampleCategory::Cymbals:     return "Cymbals";
        case SampleCategory::Toms:        return "Toms";
        case SampleCategory::Tops:        return "Tops";
        case SampleCategory::FullDrums:   return "Full Drums";
        case SampleCategory::Sub808:      return "808 & Sub";
        case SampleCategory::Bass:        return "Bass";
        case SampleCategory::Synths:      return "Synths & Leads";
        case SampleCategory::Vocals:      return "Vocals";
        case SampleCategory::FxRisers:    return "FX";
        case SampleCategory::Instruments: return "Instruments";
        case SampleCategory::Other:
        case SampleCategory::Count:
        default:                          return "Other";
    }
}

/// Category from a number in a saved file, or -1 when it is out of range.
inline int savedCategory(int c) noexcept {
    if (c < 0 || c >= static_cast<int>(SampleCategory::Count)) return -1;
    return c == static_cast<int>(SampleCategory::Cymbals) ? static_cast<int>(SampleCategory::Percussion) : c;
}

inline SampleCategory categoryFromString(const std::string& s) {
    for (int i = 0; i < static_cast<int>(SampleCategory::Count); ++i) {
        auto c = static_cast<SampleCategory>(i);
        if (s == categoryName(c)) return c;
    }
    return SampleCategory::Other;
}

inline const std::vector<std::string>& allPackTypesList() {
    static const std::vector<std::string> kTypes {
        "Tech House",
        "House",
        "Deep House",
        "Minimal / Deep Tech",
        "Latin Tech",
        "Afro House",
        "Melodic Techno",
        "Techno",
        "UK Garage",
        "Bass House",
        "Drum & Bass",
        "Dubstep / Bass",
        "Trap / Hip-Hop",
        "R&B / Soul",
        "Pop / Dance",
        "Disco / Funk",
        "Lo-Fi",
        "Cinematic / FX",
        "Vocals",
        "Drum Kit",
        "Synth / Melodic",
        "Percussion",
        "General"
    };
    return kTypes;
}

struct SampleRecord {
    std::string id;
    std::string filePath;
    std::string displayName;
    std::string extension;
    std::string sourceRoot;
    std::string sourceLabel;
    std::string packKey;      // internal grouping key for pack-level refinement

    std::string author;
    std::string packName;
    std::string packType;
    SampleForm form = SampleForm::OneShot;
    SampleCategory category = SampleCategory::Other;
    std::vector<std::string> subTypes; // most telling first, e.g. { "Thin", "Mono" }; never empty once classified
    int classifierVersion = 0;         // older than kClassifierVersion: the next scan sorts it again

    double bpm = 0.0;         // 0 = unknown
    std::string musicalKey;
    double durationSec = 0.0;
    int sampleRate = 0;
    int numChannels = 0;
    int bitsPerSample = 0;
    std::uint64_t fileSizeBytes = 0;
    std::int64_t mtimeEpochMs = 0;

    bool cloudOnly = false;
    bool favorite = false;
    bool hasUserOverride = false;
};

struct SampleOverride {
    bool hasAuthor = false;
    std::string author;

    bool hasPackName = false;
    std::string packName;

    bool hasPackType = false;
    std::string packType;

    bool hasForm = false;
    SampleForm form = SampleForm::OneShot;

    bool hasCategory = false;
    SampleCategory category = SampleCategory::Other;

    bool hasSubType = false;
    std::string subType;

    bool hasBpm = false;
    double bpm = 0.0;

    bool hasMusicalKey = false;
    std::string musicalKey;

    bool hasFavorite = false;
    bool favorite = false;
};

struct SourceFolder {
    std::string path;
    std::string label;
    bool enabled = true;
};

} // namespace vaultz
