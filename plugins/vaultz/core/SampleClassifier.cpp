#include "SampleClassifier.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <map>
#include <sstream>
#include <unordered_map>

namespace fs = std::filesystem;

namespace vaultz {
namespace {

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    std::size_t a = 0;
    while (a < s.size() && (std::isspace(static_cast<unsigned char>(s[a])) || s[a] == '-' || s[a] == '_'))
        ++a;
    std::size_t b = s.size();
    while (b > a && (std::isspace(static_cast<unsigned char>(s[b - 1])) || s[b - 1] == '-' || s[b - 1] == '_'))
        --b;
    return s.substr(a, b - a);
}

std::string trimSpaces(const std::string& s) {
    std::size_t a = 0;
    while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    std::size_t b = s.size();
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

bool startsWithIgnoreCase(const std::string& s, const std::string& prefix) {
    if (s.size() < prefix.size()) return false;
    return toLower(s.substr(0, prefix.size())) == toLower(prefix);
}

bool endsWithIgnoreCase(const std::string& s, const std::string& suffix) {
    if (s.size() < suffix.size()) return false;
    return toLower(s.substr(s.size() - suffix.size())) == toLower(suffix);
}

bool isDigits(const std::string& s) {
    if (s.empty()) return false;
    for (char c : s)
        if (!std::isdigit(static_cast<unsigned char>(c))) return false;
    return true;
}

std::vector<std::string> splitPath(const std::string& p) {
    std::vector<std::string> parts;
    std::string cur;
    for (char c : p) {
        if (c == '/' || c == '\\') {
            if (!cur.empty()) {
                parts.push_back(cur);
                cur.clear();
            }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) parts.push_back(cur);
    return parts;
}

// Raw delimiter tokenization (preserves combined tokens like `hh01`, `126bpm`, `C#m`)
std::vector<std::string> tokenizeRaw(const std::string& s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s) {
        unsigned char uc = static_cast<unsigned char>(c);
        if (c == '/' || c == '\\' || c == '_' || c == '-' || c == ' ' || c == '.' ||
            c == '(' || c == ')' || c == '[' || c == ']' || c == '{' || c == '}' ||
            c == ',' || c == ';' || c == ':' || c == '+' || c == '&') {
            if (!cur.empty()) {
                out.push_back(cur);
                cur.clear();
            }
        } else if (std::isprint(uc)) {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}

// Word-boundary tokenization including camelCase and alpha<->digit splits (`HiHat01` -> `hi`, `hat`, `01`)
std::vector<std::string> tokenizeWords(const std::string& s) {
    std::vector<std::string> out;
    auto raw = tokenizeRaw(s);
    for (const auto& tok : raw) {
        std::string cur;
        for (std::size_t i = 0; i < tok.size(); ++i) {
            char c = tok[i];
            if (!cur.empty()) {
                char prev = cur.back();
                bool prevLower = std::islower(static_cast<unsigned char>(prev)) != 0;
                bool curUpper = std::isupper(static_cast<unsigned char>(c)) != 0;
                bool prevAlpha = std::isalpha(static_cast<unsigned char>(prev)) != 0;
                bool curDigit = std::isdigit(static_cast<unsigned char>(c)) != 0;
                bool prevDigit = std::isdigit(static_cast<unsigned char>(prev)) != 0;
                bool curAlpha = std::isalpha(static_cast<unsigned char>(c)) != 0;
                if ((prevLower && curUpper) || (prevAlpha && curDigit) || (prevDigit && curAlpha)) {
                    out.push_back(toLower(cur));
                    cur.clear();
                }
            }
            cur.push_back(c);
        }
        if (!cur.empty()) out.push_back(toLower(cur));
    }
    return out;
}

// Strip trailing digits from a lowercase raw token (`hh01` -> `hh`) to catch abbreviated hits safely.
std::string stripTrailingDigits(const std::string& lowerTok) {
    std::size_t end = lowerTok.size();
    while (end > 0 && std::isdigit(static_cast<unsigned char>(lowerTok[end - 1])))
        --end;
    return lowerTok.substr(0, end);
}

bool hasTokenExact(const std::vector<std::string>& words, const std::vector<std::string>& rawLower, const char* needle) {
    for (const auto& w : words)
        if (w == needle) return true;
    for (const auto& r : rawLower)
        if (r == needle || stripTrailingDigits(r) == needle) return true;
    return false;
}

bool hasAnyToken(const std::vector<std::string>& words, const std::vector<std::string>& rawLower,
                 std::initializer_list<const char*> needles) {
    for (const char* n : needles)
        if (hasTokenExact(words, rawLower, n)) return true;
    return false;
}

bool hasTwoTokenPhrase(const std::vector<std::string>& words, const char* a, const char* b) {
    for (std::size_t i = 0; i + 1 < words.size(); ++i)
        if (words[i] == a && words[i + 1] == b) return true;
    return false;
}

// Pack and genre names that contain category words ("Kick & Bass Vol.1 - Vox 03", "Full Bundle", "Bass House").
std::string withoutPackNoise(const std::string& text) {
    static const char* const kNoise[] = {
        "kick & bass", "kick and bass", "drum & bass", "drum and bass", "full bundle", "bass house", "deep house",
        "acid house", "hard house", "deep tech", "acid techno", "hard techno", "melodic techno", "melodic house",
        "minimal techno", "bass music"
    };
    std::string out = text, low = toLower(text);
    for (char& c : low) if (c == '_') c = ' ';
    for (const char* n : kNoise)
        for (std::size_t p; (p = low.find(n)) != std::string::npos;) {
            std::fill_n(low.begin() + static_cast<std::ptrdiff_t>(p), std::strlen(n), ' ');
            std::fill_n(out.begin() + static_cast<std::ptrdiff_t>(p), std::strlen(n), ' ');
        }
    return out;
}

// "Artist - Title (Somebody Remix)": a finished track, whatever words its title contains
bool looksLikeTrackTitle(const std::string& name) {
    if (name.empty() || (name.back() != ')' && name.back() != ']') || name.find(" - ") == std::string::npos) return false;
    return hasAnyToken(tokenizeWords(name), tokenizeRaw(toLower(name)),
                       { "remix", "mashup", "bootleg", "extended", "edit", "vip", "mix", "master" });
}

// Canonical vendor dictionary (prefixes & full names found across Splice, Loopmasters, Beatport Sounds, etc.)
struct VendorEntry {
    const char* token;
    const char* canonicalAuthor;
};

const std::vector<VendorEntry>& vendorTable() {
    static const std::vector<VendorEntry> kVendors {
        // Acronyms / filename prefixes
        { "kshmr", "KSHMR" },
        { "dharma", "KSHMR" },
        { "esm", "Echo Sound Works" },
        { "esw", "Echo Sound Works" },
        { "echosoundworks", "Echo Sound Works" },
        { "sm", "Sample Magic" },
        { "samplemagic", "Sample Magic" },
        { "so", "Splice Originals" },
        { "spliceoriginals", "Splice Originals" },
        { "decap", "DECAP" },
        { "olv", "Oliver" },
        { "oliver", "Oliver" },
        { "bos", "Black Octopus" },
        { "bop", "Black Octopus" },
        { "blackoctopus", "Black Octopus" },
        { "tool", "Toolroom" },
        { "toolroom", "Toolroom" },
        { "tr", "Toolroom" },
        { "dfct", "Defected" },
        { "defected", "Defected" },
        { "pml", "Production Music Live" },
        { "cap", "Capsun ProAudio" },
        { "capsun", "Capsun ProAudio" },
        { "riem", "Riemann Kollektion" },
        { "riemann", "Riemann Kollektion" },
        { "tp", "Test Press" },
        { "testpress", "Test Press" },
        { "cym", "Cymatics" },
        { "cymatics", "Cymatics" },
        { "vee", "Vengeance" },
        { "vec", "Vengeance" },
        { "veh", "Vengeance" },
        { "ved", "Vengeance" },
        { "vem", "Vengeance" },
        { "vengeance", "Vengeance" },
        { "znh", "Zenhiser" },
        { "zenhiser", "Zenhiser" },
        { "lm", "Loopmasters" },
        { "loopmasters", "Loopmasters" },
        { "loopcloud", "Loopmasters" },
        { "tl", "Touch Loops" },
        { "touchloops", "Touch Loops" },
        { "os", "Origin Sound" },
        { "originsound", "Origin Sound" },
        { "dc", "Datacode" },
        { "datacode", "Datacode" },
        { "cr2", "Sample Tools by Cr2" },
        { "at", "Audiotent" },
        { "audiotent", "Audiotent" },
        { "gh", "Ghosthack" },
        { "ghosthack", "Ghosthack" },
        { "wa", "Wave Alchemy" },
        { "wavealchemy", "Wave Alchemy" },
        { "f9", "F9 Audio" },
        { "drp", "Dropgun" },
        { "dropgun", "Dropgun" },
        { "evs", "EvoSounds" },
        { "evosounds", "EvoSounds" },
        { "sgm", "Singomakers" },
        { "singomakers", "Singomakers" },
        { "aud", "Audentity" },
        { "audentity", "Audentity" },
        { "bfr", "BFractal" },
        { "bfractal", "BFractal" },
        { "sbox", "Soundbox" },
        { "soundbox", "Soundbox" },
        { "thk", "Thick Sounds" },
        { "thicksounds", "Thick Sounds" },
        { "hy2", "Hy2rogen" },
        { "hy2rogen", "Hy2rogen" },
        { "smp", "Samplestate" },
        { "samplestate", "Samplestate" },
        { "hol", "House of Loop" },
        { "fs", "Freshly Squeezed" },
        { "vnd", "Vandalism" },
        { "vandalism", "Vandalism" },
        { "789ten", "789ten" },
        { "dirtybird", "Dirtybird" },
        { "elrow", "Elrow" },
        { "solidgrooves", "Solid Grooves" },
        { "hotcreations", "Hot Creations" },
        { "drumcode", "Drumcode" },
        { "afterlife", "Afterlife" },
        { "anjunabeats", "Anjunabeats" },
        { "anjunadeep", "Anjunadeep" },
        { "revealed", "Revealed Recordings" },
        { "spinnin", "Spinnin' Records" },
        { "stmpd", "STMPD RCRDS" },
        { "disciple", "Disciple" },
        { "xlnt", "XLNT Sound" },
        { "kount", "The Kount" },
        { "bishu", "Bishu" },
        { "medasin", "Medasin" },
        { "unkwn", "Unkwn Sounds" },
        { "modeaudio", "ModeAudio" },
        { "rawcutz", "Raw Cutz" },
        { "organicloops", "Organic Loops" },
        { "nativeinstruments", "Native Instruments" },
        { "ableton", "Ableton" },
        { "elektron", "Elektron" },
        { "roland", "Roland" },
        { "chrislake", "Chris Lake" },
        { "johnsummit", "John Summit" },
        { "domdolla", "Dom Dolla" },
        { "maup", "Mau P" },
        { "cloonee", "Cloonee" },
        { "pawsa", "PAWSA" },
        { "matroda", "Matroda" },
        { "gorgoncity", "Gorgon City" },
        { "camelphat", "CamelPhat" },
        { "solardo", "Solardo" },
        { "elibrown", "Eli Brown" },
        { "vintageculture", "Vintage Culture" },
        { "markknight", "Mark Knight" },
        { "sonnyfodera", "Sonny Fodera" },
        { "westend", "Westend" },
        { "fisher", "FISHER" },
        { "waxmotif", "Wax Motif" },
        { "acraze", "ACRAZE" },
        { "noizu", "Noizu" },
        { "murda", "Murda Beatz" },
        { "murdabeatz", "Murda Beatz" },
        { "boi1da", "Boi-1da" },
        { "kennybeats", "Kenny Beats" },
        { "lexluger", "Lex Luger" },
        { "noisia", "Noisia" },
        { "virtualriot", "Virtual Riot" },
        { "au5", "Au5" },
        { "mrbbill", "Mr. Bill" },
        { "mrbill", "Mr. Bill" },
        { "deadmau5", "deadmau5" },
        { "kaskade", "Kaskade" },
        { "sophie", "SOPHIE" },
        { "uma", "UMBRA" },
        { "dame", "Dame" },
        { "chainedup", "Chained Up Audio" },
    };
    return kVendors;
}

std::string lookupVendorByCode(const std::string& lowerCode) {
    for (const auto& v : vendorTable()) {
        if (lowerCode == v.token) return v.canonicalAuthor;
    }
    return {};
}

// Multi-word author match inside a slug or folder name (e.g. "Sample Magic", "Black Octopus", "Chris Lake")
std::string matchKnownMultiWordAuthor(const std::string& text) {
    struct PairRule { const char* a; const char* b; const char* out; };
    static constexpr PairRule kPairs[] = {
        { "sample", "magic", "Sample Magic" },
        { "black", "octopus", "Black Octopus" },
        { "splice", "originals", "Splice Originals" },
        { "riemann", "kollektion", "Riemann Kollektion" },
        { "test", "press", "Test Press" },
        { "echo", "sound", "Echo Sound Works" },
        { "touch", "loops", "Touch Loops" },
        { "origin", "sound", "Origin Sound" },
        { "wave", "alchemy", "Wave Alchemy" },
        { "f9", "audio", "F9 Audio" },
        { "thick", "sounds", "Thick Sounds" },
        { "house", "of", "House of Loop" },
        { "freshly", "squeezed", "Freshly Squeezed" },
        { "production", "music", "Production Music Live" },
        { "capsun", "proaudio", "Capsun ProAudio" },
        { "solid", "grooves", "Solid Grooves" },
        { "hot", "creations", "Hot Creations" },
        { "xlnt", "sound", "XLNT Sound" },
        { "the", "kount", "The Kount" },
        { "unkwn", "sounds", "Unkwn Sounds" },
        { "raw", "cutz", "Raw Cutz" },
        { "organic", "loops", "Organic Loops" },
        { "native", "instruments", "Native Instruments" },
        { "chris", "lake", "Chris Lake" },
        { "john", "summit", "John Summit" },
        { "dom", "dolla", "Dom Dolla" },
        { "mau", "p", "Mau P" },
        { "gorgon", "city", "Gorgon City" },
        { "eli", "brown", "Eli Brown" },
        { "vintage", "culture", "Vintage Culture" },
        { "mark", "knight", "Mark Knight" },
        { "sonny", "fodera", "Sonny Fodera" },
        { "wax", "motif", "Wax Motif" },
        { "murda", "beatz", "Murda Beatz" },
        { "kenny", "beats", "Kenny Beats" },
        { "virtual", "riot", "Virtual Riot" },
        { "sample", "tools", "Sample Tools by Cr2" },
    };

    auto words = tokenizeWords(text);
    std::size_t bestPos = std::string::npos;
    std::string bestOut;

    for (const auto& rule : kPairs) {
        for (std::size_t i = 0; i + 1 < words.size(); ++i) {
            if (words[i] == rule.a && words[i + 1] == rule.b) {
                if (i < bestPos) {
                    bestPos = i;
                    bestOut = rule.out;
                }
                break;
            }
        }
    }

    // Check single iconic author/label words; earlier token position wins over embedded collaborator names
    static constexpr const char* kFullSingleAuthors[] = {
        "kshmr", "decap", "toolroom", "defected", "cymatics", "vengeance", "zenhiser", "loopmasters",
        "datacode", "audiotent", "ghosthack", "dropgun", "evosounds", "singomakers", "audentity",
        "bfractal", "soundbox", "hy2rogen", "samplestate", "vandalism", "789ten", "dirtybird",
        "elrow", "drumcode", "afterlife", "anjunabeats", "anjunadeep", "disciple", "bishu",
        "medasin", "modeaudio", "ableton", "elektron", "roland", "cloonee", "pawsa", "matroda",
        "camelphat", "solardo", "fisher", "acraze", "noizu", "deadmau5", "kaskade", "noisia",
        "au5", "dharma", "oliver", "dame"
    };
    for (const char* a : kFullSingleAuthors) {
        for (std::size_t i = 0; i < words.size(); ++i) {
            if (words[i] == a) {
                if (i < bestPos) {
                    bestPos = i;
                    bestOut = lookupVendorByCode(a);
                }
                break;
            }
        }
    }
    return bestOut;
}

bool isGenericContainerFolder(const std::string& lower) {
    static const char* const kGeneric[] = {
        "samples", "sample packs", "sample_packs", "samplepacks", "sample library", "sample_library",
        "audio", "music", "libraries", "library", "sounds", "packs", "downloads", "my samples",
        "wav", "wavs", "24bit", "24-bit", "16bit", "16-bit", "audio files", "audio_files",
        "all samples", "splice", "icloud", "icloud drive", "desktop", "documents", "kit", "kits",
        "bonus", "extras", "midi", "presets", "stems", "rex", "aiff", "flac", "mp3"
    };
    std::string norm = toLower(trimSpaces(lower));
    for (const char* g : kGeneric)
        if (norm == g) return true;
    return false;
}

bool isFormOrCategoryFolder(const std::string& seg) {
    auto words = tokenizeWords(seg);
    auto raw = tokenizeRaw(toLower(seg));
    if (words.empty()) return false;

    // Exact or obvious structural folders inside a pack
    static const char* const kStructural[] = {
        "loop", "loops", "oneshot", "oneshots", "shot", "shots", "hit", "hits", "single", "singles",
        "drum", "drums", "kick", "kicks", "snare", "snares", "clap", "claps", "hat", "hats",
        "hihat", "hihats", "open", "closed", "perc", "percussion", "percs", "cymbal", "cymbals",
        "crash", "crashes", "ride", "rides", "tom", "toms", "top", "tops", "toploop", "toploops",
        "full", "groove", "grooves", "break", "breaks", "808", "808s", "sub", "subs", "bass",
        "basses", "bassline", "basslines", "synth", "synths", "lead", "leads", "pad", "pads",
        "arp", "arps", "chord", "chords", "pluck", "plucks", "stab", "stabs", "melodic", "melody",
        "vocal", "vocals", "vox", "acapella", "acapellas", "chant", "chants", "phrase", "phrases",
        "fx", "sfx", "riser", "risers", "sweep", "sweeps", "impact", "impacts", "downlifter",
        "uplifter", "transition", "transitions", "noise", "atmos", "atmosphere", "texture",
        "instrument", "instruments", "guitar", "guitars", "piano", "keys", "brass", "horn", "horns",
        "strings", "flute", "sax", "music", "musical", "combi", "fills", "fill", "shaker", "shakers",
        "tambourine", "conga", "bongo", "rim", "rimshot", "rimshots", "hh", "oh", "ch"
    };
    int hits = 0;
    for (const auto& w : words) {
        for (const char* st : kStructural) {
            if (w == st) { ++hits; break; }
        }
    }
    if (hits > 0 && hits >= static_cast<int>(words.size()) - 1) return true;
    // Also common folder titles like "Drum Loops", "One Shots", "Bass Loops", "Top & Perc Loops", "FX & Risers"
    if (hasAnyToken(words, raw, { "loops", "oneshots", "hits", "kicks", "snares", "claps", "hats", "hihats",
                                  "percussion", "cymbals", "toms", "vocals", "risers", "synths", "drums" }) &&
        words.size() <= 4) {
        return true;
    }
    return false;
}

std::string cleanPackDisplayName(std::string raw, const std::string& author) {
    // Replace underscores/hyphens if slug-like (no spaces or lots of underscores)
    bool hasUnderscore = raw.find('_') != std::string::npos;
    if (hasUnderscore) {
        for (char& c : raw)
            if (c == '_') c = ' ';
    }
    // Collapse multiple spaces and clean trailing noise tags
    static const char* const kNoise[] = {
        "(wav)", "[wav]", "(splice)", "[splice]", "24-bit", "24 bit", "24bit", "multiformat", "wav"
    };
    std::string low = toLower(raw);
    for (const char* nz : kNoise) {
        auto pos = low.rfind(nz);
        if (pos != std::string::npos && pos + std::strlen(nz) >= low.size() - 2) {
            raw = raw.substr(0, pos);
            low = toLower(raw);
        }
    }

    // Strip leading author separator if duplicated (e.g., "KSHMR - Vol 4" -> "Vol 4")
    if (!author.empty() && author != "Unsorted Author") {
        std::string aLow = toLower(author);
        std::string rLow = toLower(trimSpaces(raw));
        if (rLow.size() > aLow.size() + 2 && rLow.substr(0, aLow.size()) == aLow) {
            std::string rest = trim(trimSpaces(raw).substr(author.size()));
            if (!rest.empty() && !startsWithIgnoreCase(raw, "sounds of ")) {
                // Keep "Presents ..." trimmed
                if (startsWithIgnoreCase(rest, "presents ")) rest = trim(rest.substr(9));
                if (!rest.empty()) raw = rest;
            }
        }
    }

    // Normalize whitespace + gentle Title Case only if string is all lowercase
    std::string out;
    bool prevSpace = true;
    bool anyUpper = false;
    for (char c : raw) {
        if (std::isupper(static_cast<unsigned char>(c))) anyUpper = true;
    }
    for (char c : raw) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!prevSpace) out.push_back(' ');
            prevSpace = true;
        } else {
            if (!anyUpper && prevSpace && std::islower(static_cast<unsigned char>(c)))
                out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
            else
                out.push_back(c);
            prevSpace = false;
        }
    }
    return trim(out);
}

std::string cleanAuthorDisplayName(std::string s) {
    for (char& c : s)
        if (c == '_') c = ' ';
    s = trim(s);
    if (s.empty()) return {};
    if (auto known = matchKnownMultiWordAuthor(s); !known.empty())
        return known;
    return s;
}

std::string detectPackType(const std::string& combinedText, const std::string& hdrGenre) {
    std::string text = combinedText + " " + hdrGenre;
    auto words = tokenizeWords(text);
    auto raw = tokenizeRaw(toLower(text));

    // Order from most specific sub-genres to broader genres
    if (hasTwoTokenPhrase(words, "tech", "house") || hasTokenExact(words, raw, "techhouse"))
        return "Tech House";
    if (hasTwoTokenPhrase(words, "minimal", "deep") || hasTwoTokenPhrase(words, "deep", "tech") ||
        hasTwoTokenPhrase(words, "min", "deep") || hasTokenExact(words, raw, "minimal"))
        return "Minimal / Deep Tech";
    if (hasTwoTokenPhrase(words, "latin", "tech") || hasTwoTokenPhrase(words, "latin", "house"))
        return "Latin Tech";
    if (hasTwoTokenPhrase(words, "afro", "house") || hasTokenExact(words, raw, "afrohouse") || hasTokenExact(words, raw, "amapiano"))
        return "Afro House";
    if (hasTwoTokenPhrase(words, "deep", "house") || hasTokenExact(words, raw, "deephouse"))
        return "Deep House";
    if (hasTwoTokenPhrase(words, "bass", "house") || hasTokenExact(words, raw, "basshouse") || hasTwoTokenPhrase(words, "g", "house"))
        return "Bass House";
    if (hasTwoTokenPhrase(words, "uk", "garage") || hasTokenExact(words, raw, "ukg") || hasTokenExact(words, raw, "garage") || hasTokenExact(words, raw, "2step"))
        return "UK Garage";
    if (hasTwoTokenPhrase(words, "melodic", "techno") || hasTwoTokenPhrase(words, "melodic", "house") || hasTokenExact(words, raw, "afterlife"))
        return "Melodic Techno";
    if (hasAnyToken(words, raw, { "techno", "drumcode", "industrial", "rave", "acid" }))
        return "Techno";
    if (hasTwoTokenPhrase(words, "drum", "bass") || hasAnyToken(words, raw, { "dnb", "jungle", "neuro", "neurofunk", "liquid" }))
        return "Drum & Bass";
    if (hasAnyToken(words, raw, { "dubstep", "riddim", "brostep", "tearout", "halftime" }))
        return "Dubstep / Bass";
    if (hasAnyToken(words, raw, { "trap", "drill", "hiphop", "boombap", "phonk", "808" }) || hasTwoTokenPhrase(words, "hip", "hop"))
        return "Trap / Hip-Hop";
    if (hasAnyToken(words, raw, { "rnb", "soul", "neosoul", "gospel" }) || hasTwoTokenPhrase(words, "r", "b"))
        return "R&B / Soul";
    if (hasAnyToken(words, raw, { "disco", "funk", "nudisco", "nu", "boogie", "motown" }))
        return "Disco / Funk";
    if (hasAnyToken(words, raw, { "lofi", "chillhop", "chill", "downtempo" }) || hasTwoTokenPhrase(words, "lo", "fi"))
        return "Lo-Fi";
    if (hasAnyToken(words, raw, { "house", "club", "jackin", "soulful", "progressive", "electro", "edm" }))
        return "House";
    if (hasAnyToken(words, raw, { "pop", "synthwave", "retrowave", "hyperpop", "dance", "future" }))
        return "Pop / Dance";
    if (hasAnyToken(words, raw, { "cinematic", "trailer", "foley", "soundtrack", "ambient", "risers", "sfx" }))
        return "Cinematic / FX";
    if (hasAnyToken(words, raw, { "vocal", "vocals", "acapella", "acapellas", "choir" }))
        return "Vocals";
    if (hasAnyToken(words, raw, { "drums", "drumkit", "percussion" }) || hasTwoTokenPhrase(words, "drum", "kit"))
        return "Drum Kit";
    if (hasAnyToken(words, raw, { "synth", "synths", "melodic", "analog", "serum", "keys" }))
        return "Synth / Melodic";
    return "General";
}

double parseBpmFromTokens(const std::vector<std::string>& rawTokens, const std::vector<std::string>& words,
                          const HeaderInfo& hdr, SampleForm form, double durationSec) {
    if (hdr.bpmTag >= 45.0 && hdr.bpmTag <= 230.0)
        return std::round(hdr.bpmTag * 10.0) / 10.0;

    // 1. Explicit `<num>bpm` or `bpm<num>` or `<num> bpm`
    for (std::size_t i = 0; i < rawTokens.size(); ++i) {
        std::string r = toLower(rawTokens[i]);
        if (r.size() > 3 && r.size() <= 7 && r.substr(r.size() - 3) == "bpm") {
            std::string numStr = r.substr(0, r.size() - 3);
            if (isDigits(numStr)) {
                int v = std::stoi(numStr);
                if (v >= 55 && v <= 210) return static_cast<double>(v);
            }
        }
        if (r.size() > 3 && r.size() <= 7 && r.substr(0, 3) == "bpm") {
            std::string numStr = r.substr(3);
            if (isDigits(numStr)) {
                int v = std::stoi(numStr);
                if (v >= 55 && v <= 210) return static_cast<double>(v);
            }
        }
        if (r == "bpm" && i > 0 && isDigits(rawTokens[i - 1])) {
            int v = std::stoi(rawTokens[i - 1]);
            if (v >= 55 && v <= 210) return static_cast<double>(v);
        }
        if (r == "bpm" && i + 1 < rawTokens.size() && isDigits(rawTokens[i + 1])) {
            int v = std::stoi(rawTokens[i + 1]);
            if (v >= 55 && v <= 210) return static_cast<double>(v);
        }
    }

    // 2. Standalone 2/3-digit integer token in plausible BPM range when it's a loop (or not a hardware/bit-depth number)
    auto isHardwareNum = [](int v) {
        return v == 808 || v == 909 || v == 707 || v == 606 || v == 505 || v == 303 ||
               v == 44100 || v == 48000 || v == 96000 || v == 16 || v == 24 || v == 32;
    };
    if (form == SampleForm::Loop || hasTwoTokenPhrase(words, "bpm", "loop")) {
        for (const auto& t : rawTokens) {
            if (t.size() >= 2 && t.size() <= 3 && isDigits(t)) {
                int v = std::stoi(t);
                if (v >= 70 && v <= 185 && !isHardwareNum(v)) {
                    // Reject tiny zero-padded sample indices like `01`, `02`, `04` (only 70..185 are allowed anyway,
                    // still skip leading zeros like `080` which is almost always a pack index).
                    if (t[0] != '0') return static_cast<double>(v);
                }
            }
        }
    }

    // 3. Duration-based bar-snap fallback for loops without explicit BPM tag
    if (form == SampleForm::Loop && durationSec >= 1.4 && durationSec <= 32.0) {
        static constexpr int kBeatCounts[] = { 4, 8, 16, 2, 32 };
        double bestBpm = 0.0;
        double bestErr = 0.015; // within 1.5% of exact integer BPM
        for (int beats : kBeatCounts) {
            double rawBpm = 60.0 * static_cast<double>(beats) / durationSec;
            double rounded = std::round(rawBpm);
            if (rounded >= 80.0 && rounded <= 175.0) {
                double relErr = std::abs(rawBpm - rounded) / rounded;
                // Prefer typical electronic/pop pocket 115..142 on ties
                if (rounded >= 115.0 && rounded <= 142.0) relErr *= 0.7;
                if (relErr < bestErr) {
                    bestErr = relErr;
                    bestBpm = rounded;
                }
            }
        }
        if (bestBpm > 0.0) return bestBpm;
    }

    return 0.0;
}

std::string normalizeMusicalKey(const std::string& rawTok) {
    if (rawTok.empty() || rawTok.size() > 7) return {};
    std::string s = rawTok;

    // Camelot wheel (1A..12B)
    if (s.size() >= 2 && s.size() <= 3 && std::isdigit(static_cast<unsigned char>(s[0]))) {
        char last = static_cast<char>(std::toupper(static_cast<unsigned char>(s.back())));
        if (last == 'A' || last == 'B') {
            int n = std::stoi(s.substr(0, s.size() - 1));
            if (n >= 1 && n <= 12) return std::to_string(n) + last;
        }
    }

    char root = static_cast<char>(std::toupper(static_cast<unsigned char>(s[0])));
    if (root < 'A' || root > 'G') return {};

    std::size_t pos = 1;
    std::string accidental;
    if (pos < s.size()) {
        if (s[pos] == '#') { accidental = "#"; ++pos; }
        else if (s[pos] == 'b' || s[pos] == 'B') {
            // Careful: `Ab`, `Bb`, `Db`, `Eb`, `Gb` (not `Am` or `Bm` or `Cm`)
            if (pos + 1 == s.size() || s[pos + 1] == 'm' || s[pos + 1] == 'M') {
                accidental = "b";
                ++pos;
            }
        }
    }
    std::string tail = toLower(s.substr(pos));
    if (tail == "m" || tail == "min" || tail == "minor")
        return std::string(1, root) + accidental + "m";
    if (tail == "maj" || tail == "major")
        return std::string(1, root) + accidental;
    // Bare key with accidental (`F#`, `Bb`, `C#`, `Eb`) or bare `C`..`G` ONLY if accidental is present;
    // bare single letters `A`..`G` without mode/accidental produce too many false positives in filenames.
    if (tail.empty() && !accidental.empty())
        return std::string(1, root) + accidental;

    return {};
}

std::string parseKeyFromTokens(const std::vector<std::string>& rawTokens, const HeaderInfo& hdr) {
    if (!hdr.keyTag.empty()) {
        auto k = normalizeMusicalKey(trimSpaces(hdr.keyTag));
        if (!k.empty()) return k;
    }
    // Scan right-to-left (keys in filenames usually appear near the tail or alongside BPM)
    for (auto it = rawTokens.rbegin(); it != rawTokens.rend(); ++it) {
        // Ignore common words like "am" unless accompanied by musical context or properly cased/separated:
        // Wait: "Am" in `Chord_Am.wav` or `124_Am_Bass.wav` is uppercase A + m!
        // Reject lowercase "am" only when preceded by "i" (`i_am_...`)
        if (toLower(*it) == "am") {
            auto next = std::next(it);
            if (next != rawTokens.rend() && toLower(*next) == "i") continue;
            // Require `Am` or `am` to not be followed by unrelated English words? Most sample packs write `Am`, `Cm`, `F#m`.
            if ((*it)[0] == 'a') continue; // lowercase `am` in English filenames like `who_i_am.wav`
        }
        auto k = normalizeMusicalKey(*it);
        if (!k.empty()) return k;
    }
    return {};
}

SampleCategory classifyCategoryFromTokens(const std::vector<std::string>& words,
                                            const std::vector<std::string>& rawLower,
                                            bool& outMatched) {
    outMatched = true;

    // 1. Kicks (check before Bass so `bassdrum` / `bass_drum` / `kick_808` maps accurately)
    if (hasAnyToken(words, rawLower, { "kick", "kicks", "kck", "bd", "bassdrum", "kickdrum", "stomp" }) ||
        hasTwoTokenPhrase(words, "bass", "drum") || hasTwoTokenPhrase(words, "bass", "drums")) {
        // Exception: `sub_kick` or `808` without kick folder? No, `sub_kick` is still a kick unless it says `808_bass`.
        if (!hasAnyToken(words, rawLower, { "subbass", "808" }) || hasAnyToken(words, rawLower, { "kick", "kicks", "bd" })) {
            return SampleCategory::Kicks;
        }
    }

    // 2. Claps (check before Snares so `clap_snare` or `handclap` lands in Claps)
    if (hasAnyToken(words, rawLower, { "clap", "claps", "clp", "cp", "handclap", "handclaps", "snap", "snaps" })) {
        return SampleCategory::Claps;
    }

    // 3. Rim shots and cymbals are percussion; a snare with a rim in its name stays a snare
    if (hasAnyToken(words, rawLower, { "rimshot", "rimshots", "sidestick", "crossstick" }))
        return SampleCategory::Percussion;

    // 4. Snares
    if (hasAnyToken(words, rawLower, { "snare", "snares", "snr", "sd" })) {
        return SampleCategory::Snares;
    }

    // 5. Hats
    if (hasAnyToken(words, rawLower, { "hat", "hats", "hihat", "hihats", "hh", "oh", "ch", "openhat", "closedhat",
                                       "pedalhat", "hatloop", "hatloops" }) ||
        hasTwoTokenPhrase(words, "hi", "hat") || hasTwoTokenPhrase(words, "hi", "hats") ||
        hasTwoTokenPhrase(words, "open", "hat") || hasTwoTokenPhrase(words, "closed", "hat") ||
        hasTwoTokenPhrase(words, "open", "hats") || hasTwoTokenPhrase(words, "closed", "hats")) {
        return SampleCategory::Hats;
    }

    if (hasAnyToken(words, rawLower, { "cymbal", "cymbals", "cym", "crash", "crashes", "ride", "rides", "splash", "china", "gong" }))
        return SampleCategory::Percussion;

    // 6. Toms
    if (hasAnyToken(words, rawLower, { "tom", "toms", "floortom", "racktom", "rototom" })) {
        return SampleCategory::Toms;
    }

    // 7. Tops (top loops / drum tops)
    if (hasAnyToken(words, rawLower, { "top", "tops", "toploop", "toploops" }) ||
        hasTwoTokenPhrase(words, "top", "loop") || hasTwoTokenPhrase(words, "top", "loops") ||
        hasTwoTokenPhrase(words, "drum", "top")) {
        return SampleCategory::Tops;
    }

    // 8. Percussion
    if (hasAnyToken(words, rawLower, { "perc", "percs", "percussion", "prc", "shaker", "shakers", "shk",
                                       "tamb", "tambourine", "conga", "congas", "bongo", "bongos",
                                       "clave", "claves", "cowbell", "woodblock", "rim", "timbale", "timbales",
                                       "djembe", "tabla", "maraca", "maracas", "guiro", "cabasa", "agogo",
                                       "triangle", "vibra", "vibraslap", "castanet", "chime", "chimes", "bell", "bells",
                                       "rims", "tambo", "tambourines", "cowbells", "darbuka", "djembes" })) {
        return SampleCategory::Percussion;
    }

    // 9. Full Drums / Breaks / Grooves (a "synth fill" or "full vocal" is not drums)
    if (!hasAnyToken(words, rawLower, { "synth", "synths", "bass", "vocal", "vocals", "vox" }) &&
        (hasAnyToken(words, rawLower, { "full", "drumloop", "drumloops", "break", "breaks", "breakbeat", "groove", "grooves",
                                       "fill", "fills", "drumfill", "drumfills", "beat", "beats", "drums" }) ||
        hasTwoTokenPhrase(words, "drum", "loop") || hasTwoTokenPhrase(words, "drum", "loops") ||
        hasTwoTokenPhrase(words, "full", "drum") || hasTwoTokenPhrase(words, "full", "drums"))) {
        return SampleCategory::FullDrums;
    }

    // a "sub riser" or "bass downlifter" is an effect
    if (hasAnyToken(words, rawLower, { "riser", "risers", "uplifter", "uplifters", "downlifter", "downlifters", "downer", "downers", "subdrop" }))
        return SampleCategory::FxRisers;

    // 10. 808 & Sub
    if (hasAnyToken(words, rawLower, { "808", "808s", "sub", "subs", "subbass", "sub808", "909sub", "reese" }) ||
        hasTwoTokenPhrase(words, "sub", "bass")) {
        return SampleCategory::Sub808;
    }

    // 11. Bass
    if (hasAnyToken(words, rawLower, { "bass", "basses", "bassline", "basslines", "bs", "ba", "wobble", "growl", "donk", "acid" })) {
        return SampleCategory::Bass;
    }

    // 12. Vocals
    if (hasAnyToken(words, rawLower, { "vocal", "vocals", "vox", "acapella", "acapellas", "chant", "chants",
                                       "phrase", "phrases", "spoken", "word", "words", "choir", "hook", "hooks",
                                       "adlib", "adlibs", "breath", "breaths", "whisper", "singing", "verse", "chorus" })) {
        return SampleCategory::Vocals;
    }

    // 13. FX & Risers
    if (hasAnyToken(words, rawLower, { "fx", "sfx", "riser", "risers", "sweep", "sweeps", "uplifter", "uplifters",
                                       "downlifter", "downlifters", "impact", "impacts", "boom", "subdrop", "drop",
                                       "whoosh", "swish", "noise", "whitenoise", "atmos", "atmosphere", "ambient",
                                       "texture", "textures", "drone", "drones", "reverse", "transition", "transitions",
                                       "laser", "zap", "siren", "horn", "foley", "glitch", "stutter", "vinyl", "crackle" })) {
        return SampleCategory::FxRisers;
    }

    // 14. Synths & Leads
    if (hasAnyToken(words, rawLower, { "synth", "synths", "lead", "leads", "ld", "pad", "pads", "arp", "arps",
                                       "chord", "chords", "pluck", "plucks", "stab", "stabs", "melody", "melodic",
                                       "seq", "sequence", "sequences", "supersaw", "saw", "poly", "anthem", "riff",
                                       "sy", "pl", "pd", "earcandy" })) {
        return SampleCategory::Synths;
    }

    // 15. Instruments
    if (hasAnyToken(words, rawLower, { "guitar", "guitars", "gtr", "piano", "pianos", "keys", "key", "rhodes",
                                       "wurli", "organ", "organs", "brass", "trumpet", "sax", "saxophone", "flute",
                                       "violin", "cello", "strings", "harp", "marimba", "kalimba", "mallet", "mallets",
                                       "steeldrum", "ukulele", "acoustic", "epiano" })) {
        return SampleCategory::Instruments;
    }

    if (hasAnyToken(words, rawLower, { "closed" })) return SampleCategory::Hats; // "Closed 3"

    outMatched = false;
    return SampleCategory::Other;
}

SampleCategory classifyFromAudioFeatures(const AudioFeatures& f) {
    if (!f.valid) return SampleCategory::Other;

    // Multiple rhythmic onsets over >= 1.2s -> likely rhythmic drum/top loop
    if (f.durationSec >= 1.4 && f.onsetCount >= 4) {
        if (f.subRatio > 0.25f) return SampleCategory::FullDrums;
        if (f.highRatio > 0.35f) return SampleCategory::Tops;
        return SampleCategory::FullDrums;
    }

    // Short percussive sounds
    if (f.durationSec < 1.15) {
        if (f.subRatio > 0.40f && f.attackMs < 35.0f)
            return SampleCategory::Kicks;
        if (f.centroidHz > 4200.0f && f.highRatio > 0.38f && f.decay20dBMs < 600.0f)
            return SampleCategory::Hats;
        if ((f.midRatio + f.highRatio) > 0.50f && f.tonality < 0.48f) {
            return f.lowMidRatio > 0.14f ? SampleCategory::Snares : SampleCategory::Claps;
        }
        if (f.lowMidRatio > 0.38f && f.tonality > 0.45f)
            return SampleCategory::Toms;
    }

    // Longer cymbals / crashes
    if (f.durationSec >= 1.15 && f.centroidHz > 3800.0f && f.highRatio > 0.42f && f.tonality < 0.40f)
        return SampleCategory::Percussion;

    // Sustained bass / 808 / synths
    if ((f.subRatio + f.lowMidRatio) > 0.52f && f.tonality > 0.50f)
        return f.subRatio > 0.44f ? SampleCategory::Sub808 : SampleCategory::Bass;

    if (f.tonality > 0.55f && f.midRatio > 0.32f)
        return SampleCategory::Synths;

    return SampleCategory::Other;
}

SampleForm detectForm(const std::vector<std::string>& folderWords,
                      const std::vector<std::string>& folderRaw,
                      const std::vector<std::string>& fileWords,
                      const std::vector<std::string>& fileRaw,
                      SampleCategory cat,
                      const HeaderInfo& hdr,
                      const AudioFeatures* features) {
    // 1. Explicit filename cue beats everything except short-duration one-shot guard
    const bool fileExplicitLoop = hasAnyToken(fileWords, fileRaw, {
        "loop", "loops", "toploop", "toploops", "drumloop", "drumloops", "hatloop", "hatloops",
        "groove", "grooves", "break", "breaks", "breakbeat", "stem", "stems", "bar", "bars"
    });
    const bool fileExplicitOneShot = hasAnyToken(fileWords, fileRaw, {
        "oneshot", "oneshots", "shot", "shots", "hit", "hits", "single", "singles", "stabs"
    }) || hasTwoTokenPhrase(fileWords, "one", "shot") || hasTwoTokenPhrase(fileWords, "one", "shots") ||
       hasTwoTokenPhrase(fileWords, "1", "shot") || hasTwoTokenPhrase(fileWords, "single", "hit");

    const bool folderExplicitLoop = hasAnyToken(folderWords, folderRaw, {
        "loop", "loops", "toploop", "toploops", "drumloop", "drumloops", "grooves", "breaks", "stems"
    });
    const bool folderExplicitOneShot = hasAnyToken(folderWords, folderRaw, {
        "oneshot", "oneshots", "shot", "shots", "hit", "hits", "single", "singles"
    }) || hasTwoTokenPhrase(folderWords, "one", "shot") || hasTwoTokenPhrase(folderWords, "one", "shots") ||
       hasTwoTokenPhrase(folderWords, "1", "shot") || hasTwoTokenPhrase(folderWords, "single", "hit");

    double dur = hdr.durationSec;
    if (features && features->valid && features->durationSec > 0.0)
        dur = features->durationSec;

    // Short duration guard (< 1.15s) overrides misleading folder or BPM tags for single drum hits
    if (dur > 0.0 && dur < 1.15) {
        if (!fileExplicitLoop && (cat == SampleCategory::Kicks || cat == SampleCategory::Snares ||
                                  cat == SampleCategory::Claps || cat == SampleCategory::Hats ||
                                  cat == SampleCategory::Toms || cat == SampleCategory::Percussion ||
                                  cat == SampleCategory::Sub808)) {
            return SampleForm::OneShot;
        }
    }

    if (fileExplicitOneShot && !fileExplicitLoop) return SampleForm::OneShot;
    if (fileExplicitLoop && !fileExplicitOneShot) return SampleForm::Loop;

    if (folderExplicitOneShot && !folderExplicitLoop) return SampleForm::OneShot;
    if (folderExplicitLoop && !folderExplicitOneShot) return SampleForm::Loop;

    if (hdr.acidLoopHint == 1) return SampleForm::Loop;
    if (hdr.acidLoopHint == 0) return SampleForm::OneShot;

    if (cat == SampleCategory::Tops || cat == SampleCategory::FullDrums)
        return SampleForm::Loop;

    if (cat == SampleCategory::FxRisers)
        return SampleForm::OneShot;

    if (features && features->valid) {
        if (dur >= 1.5 && features->onsetCount >= 3)
            return SampleForm::Loop;
        if (dur > 0.0 && dur < 1.2)
            return SampleForm::OneShot;
    }

    // Final duration heuristic if no tag or folder cue exists
    if (dur >= 2.2 && (cat == SampleCategory::Bass || cat == SampleCategory::Synths ||
                       cat == SampleCategory::Instruments || cat == SampleCategory::Vocals)) {
        return SampleForm::Loop;
    }

    return SampleForm::OneShot;
}

} // namespace

bool isSupportedAudioExtension(const std::string& extWithDot) {
    std::string e = toLower(extWithDot);
    return e == ".wav" || e == ".aif" || e == ".aiff" || e == ".flac" ||
           e == ".mp3" || e == ".m4a" || e == ".aac" || e == ".ogg" || e == ".caf";
}

bool parseICloudPlaceholder(const std::string& fileName, std::string& outRealName, std::string& outExt) {
    if (fileName.size() <= 9) return false; // needs `.X.wav.icloud`
    if (fileName.front() != '.') return false;
    if (!endsWithIgnoreCase(fileName, ".icloud")) return false;

    std::string inner = fileName.substr(1, fileName.size() - 8); // strip leading '.' and trailing '.icloud'
    auto dot = inner.rfind('.');
    if (dot == std::string::npos) return false;
    std::string ext = toLower(inner.substr(dot));
    if (!isSupportedAudioExtension(ext)) return false;

    outRealName = inner;
    outExt = ext;
    return true;
}

std::string makeSampleId(const std::string& filePath) {
    // 64-bit FNV-1a hash formatted as 16 lowercase hex chars (stable across scans and sessions)
    std::uint64_t h = 14695981039346656037ull;
    for (unsigned char c : filePath) {
        h ^= c;
        h *= 1099511628211ull;
    }
    static constexpr char kHex[] = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i) {
        out[static_cast<std::size_t>(i)] = kHex[h & 0xFu];
        h >>= 4;
    }
    return out;
}

// ============================================================================
// Subtypes
// ============================================================================

namespace {

struct SubRow {
    SampleCategory category; // Count: every category
    const char* name;
    const char* cues;        // words in a file or folder name; "a+b" = those words in a row; plurals match too
};

using C = SampleCategory;
constexpr SubRow kSubRows[] = {
    { C::Kicks, "Punchy", "punch punchy knock hard tight" },
    { C::Kicks, "Toppy", "top toppy click clicky snappy bright" },
    { C::Kicks, "Smooth", "smooth soft warm round clean" },
    { C::Kicks, "Subby", "sub subby boom boomy low deep" },
    { C::Kicks, "Distorted", "dist distorted distortion dirty crunch crunchy industrial saturated gritty" },
    { C::Kicks, "Rumble", "rumble" },
    { C::Kicks, "808 / 909", "808 909 707 606 analog analogue" },
    { C::Kicks, "Acoustic", "acoustic live vinyl" },
    { C::Kicks, "Rolls & Fills", "roll fill build buildup" },

    { C::Snares, "Tight", "tight short snappy" },
    { C::Snares, "Fat", "fat phat thick big heavy" },
    { C::Snares, "Crisp", "crisp bright crack sharp" },
    { C::Snares, "Long", "long reverb verb room hall" },
    { C::Snares, "Balanced", "" },
    { C::Snares, "Rolls & Builds", "roll build buildup riser fill" },
    { C::Snares, "Ghost", "ghost" },
    { C::Snares, "Brushed", "brush brushed" },
    { C::Snares, "Layered", "layer layered stack stacked" },
    { C::Snares, "Distorted", "dist distorted distortion dirty crunch crunchy industrial" },
    { C::Snares, "808 / 909", "808 909 707 606 analog analogue" },
    { C::Snares, "Acoustic", "acoustic live" },

    { C::Claps, "Thin", "thin small light tight" },
    { C::Claps, "Flat", "flat" },
    { C::Claps, "Fat", "fat phat thick big heavy" },
    { C::Claps, "Crisp", "crisp bright crack sharp" },
    { C::Claps, "Roomy", "room roomy reverb verb hall" },
    { C::Claps, "Snaps", "snap fingersnap finger" },
    { C::Claps, "Layered", "layer layered stack stacked snare" },
    { C::Claps, "Rolls & Builds", "roll build buildup riser fill" },
    { C::Claps, "Distorted", "dist distorted distortion dirty crunch crunchy" },
    { C::Claps, "808 / 909", "808 909 707 606 analog analogue" },

    { C::Hats, "Closed Hats", "closed closedhat ch" },
    { C::Hats, "Open Hats", "open openhat oh" },
    { C::Hats, "Pedal Hats", "pedal pedalhat foot" },
    { C::Hats, "Hi-Hats", "" },
    { C::Hats, "Rolls", "roll triplet" },
    { C::Hats, "Shuffled", "shuffle shuffled swing" },

    { C::Percussion, "Tambourines", "tamb tambo tambourine tamborine" },
    { C::Percussion, "Cowbells", "cowbell cow+bell" },
    { C::Percussion, "Cymbals", "cymbal cym crash crashe ride splash china gong" },
    { C::Percussion, "Crashes", "crash crashe" },
    { C::Percussion, "Rides", "ride" },
    { C::Percussion, "Rim Shots", "rim rimshot sidestick crossstick side+stick" },
    { C::Percussion, "Shakers", "shaker shk shake maraca cabasa" },
    { C::Percussion, "Congas", "conga" },
    { C::Percussion, "Bongos", "bongo" },
    { C::Percussion, "Claves", "clave" },
    { C::Percussion, "Wood Blocks", "woodblock wood wooden block" },
    { C::Percussion, "Timbales", "timbale" },
    { C::Percussion, "Djembes & Tablas", "djembe tabla darbuka" },
    { C::Percussion, "Bells & Chimes", "bell chime triangle agogo" },
    { C::Percussion, "Guiros", "guiro" },
    { C::Percussion, "Latin", "latin" },
    { C::Percussion, "Tribal", "tribal afro ethnic" },
    { C::Percussion, "Metallic", "metal metallic tin glass" },
    { C::Percussion, "Electronic", "electric electronic electro digital synth" },
    { C::Percussion, "High Percussion", "high" },
    { C::Percussion, "Mid Percussion", "mid" },
    { C::Percussion, "Low Percussion", "low" },

    { C::Toms, "High Toms", "high hi" },
    { C::Toms, "Mid Toms", "mid" },
    { C::Toms, "Low Toms", "low lo" },
    { C::Toms, "Floor Toms", "floor floortom" },
    { C::Toms, "Rolls & Fills", "roll fill" },
    { C::Toms, "With Tops", "top" },
    { C::Toms, "Electronic", "electric electronic electro synth 808 909" },
    { C::Toms, "Acoustic", "acoustic live" },

    { C::Tops, "With Hats", "hat hihat" },
    { C::Tops, "With Percussion", "perc percussion" },
    { C::Tops, "With Shakers", "shaker" },
    { C::Tops, "With Claps", "clap snare" },
    { C::Tops, "Grooves", "groove shuffle swing" },
    { C::Tops, "Busy", "busy full" },
    { C::Tops, "Steady", "" },
    { C::Tops, "Stripped", "stripped minimal" },

    { C::FullDrums, "Fills", "fill drumfill" },
    { C::FullDrums, "Short Fills", "short+fill short+drum+fill" },
    { C::FullDrums, "Long Fills", "long+fill long+drum+fill" },
    { C::FullDrums, "Breaks", "break breakbeat amen" },
    { C::FullDrums, "Grooves", "groove" },
    { C::FullDrums, "Builds", "build buildup roll" },
    { C::FullDrums, "Full Loops", "full" },
    { C::FullDrums, "With Kick", "" },
    { C::FullDrums, "No Kick", "no+kick" },

    { C::Sub808, "808s", "808" },
    { C::Sub808, "Subs", "sub subbass" },
    { C::Sub808, "Reese", "reese" },
    { C::Sub808, "Clean", "clean sine" },
    { C::Sub808, "Distorted", "dist distorted distortion dirty crunch" },
    { C::Sub808, "Slides", "slide glide" },

    { C::Bass, "Acid", "acid 303" },
    { C::Bass, "Rolling", "rolling roller" },
    { C::Bass, "Mid Bass", "mid midbass" },
    { C::Bass, "Sub Bass", "sub deep" },
    { C::Bass, "Warm", "warm" },
    { C::Bass, "Plucky", "pluck plucky" },
    { C::Bass, "Stabs", "stab" },
    { C::Bass, "Donk", "donk" },
    { C::Bass, "Wobble", "wobble wub" },
    { C::Bass, "Growl", "growl" },
    { C::Bass, "Reese", "reese" },
    { C::Bass, "Offbeat", "offbeat" },
    { C::Bass, "Synth Bass", "synth analog analogue" },
    { C::Bass, "Slap & Live", "slap slapped electric live finger acoustic" },
    { C::Bass, "Distorted", "dist distorted distortion dirty" },

    { C::Synths, "Leads", "lead ld" },
    { C::Synths, "Pads", "pad pd" },
    { C::Synths, "Arps", "arp arpeggio" },
    { C::Synths, "Chords", "chord" },
    { C::Synths, "Plucks", "pluck plucky pl" },
    { C::Synths, "Stabs", "stab" },
    { C::Synths, "Sequences", "seq sequence" },
    { C::Synths, "Melodies", "melody melodic melodie riff" },
    { C::Synths, "Poly", "poly" },
    { C::Synths, "Wubs", "wub wobble" },
    { C::Synths, "Saws", "saw supersaw" },
    { C::Synths, "Ear Candy", "earcandy ear+candy" },
    { C::Synths, "Fills", "fill" },
    { C::Synths, "Short", "" },
    { C::Synths, "Sustained", "" },
    { C::Synths, "Bright", "bright" },
    { C::Synths, "Warm", "warm" },
    { C::Synths, "Dark", "dark" },

    { C::Vocals, "Hooks", "hook" },
    { C::Vocals, "Phrases", "phrase" },
    { C::Vocals, "Ad-Libs", "adlib ad+lib" },
    { C::Vocals, "Chops", "chop chopped" },
    { C::Vocals, "Chants", "chant shout crowd" },
    { C::Vocals, "Acapellas", "acapella acappella" },
    { C::Vocals, "Verses", "verse" },
    { C::Vocals, "Spoken", "spoken word speech talk" },
    { C::Vocals, "Breaths & Whispers", "breath whisper sigh" },
    { C::Vocals, "Choirs", "choir" },
    { C::Vocals, "Vocal FX", "fx" },
    { C::Vocals, "Male", "male" },
    { C::Vocals, "Female", "female" },
    { C::Vocals, "Dry", "dry" },
    { C::Vocals, "Wet", "wet" },

    { C::FxRisers, "Risers", "riser rise rising uplifter uplift build buildup tension up" },
    { C::FxRisers, "Downers", "downer downlifter downlift down fall falling" },
    { C::FxRisers, "Impacts", "impact hit boom slam" },
    { C::FxRisers, "Sub Drops", "subdrop sub+drop" },
    { C::FxRisers, "Sweeps", "sweep" },
    { C::FxRisers, "Whooshes", "whoosh woosh swish" },
    { C::FxRisers, "Atmospheres", "atmo atmos atmosphere athmosphere ambient ambience" },
    { C::FxRisers, "Textures & Drones", "texture drone" },
    { C::FxRisers, "Noise", "noise whitenoise" },
    { C::FxRisers, "Glitches", "glitch glitchy stutter" },
    { C::FxRisers, "Lasers & Zaps", "laser zap zip" },
    { C::FxRisers, "Sirens & Horns", "siren horn alarm" },
    { C::FxRisers, "Reverses", "reverse reversed rev" },
    { C::FxRisers, "Transitions", "transition" },
    { C::FxRisers, "Foley & Vinyl", "foley vinyl crackle" },
    { C::FxRisers, "Sequences", "seq sequence" },

    { C::Instruments, "Pianos", "piano" },
    { C::Instruments, "Electric Pianos", "rhodes wurli epiano" },
    { C::Instruments, "Organs", "organ" },
    { C::Instruments, "Guitars", "guitar gtr ukulele" },
    { C::Instruments, "Strings", "string violin cello" },
    { C::Instruments, "Brass", "brass trumpet trombone horn" },
    { C::Instruments, "Woodwinds", "sax saxophone flute clarinet" },
    { C::Instruments, "Mallets", "marimba kalimba mallet steeldrum" },
    { C::Instruments, "Harps", "harp" },
    { C::Instruments, "Bright", "bright" },
    { C::Instruments, "Warm", "warm" },
    { C::Instruments, "Dark", "dark" },

    { C::Other, "Full Tracks", "remix mashup bootleg extended edit mix mixes" },

    { C::Count, "Mono", "mono" },
    { C::Count, "Stereo", "stereo" },
    { C::Count, "Wide", "wide widened" },
    { C::Count, "Full-Length", "" }, // a minute or longer: stems and bounces
    { C::Count, "Unsorted", "" },
    { C::Count, "Not Downloaded", "" },
};

bool cuesMatch(const char* cues, const std::vector<std::string>& words, const std::vector<std::string>& rawLower) {
    const auto same = [](const std::string& word, const std::string& cue) { return word == cue || word == cue + "s"; };
    std::istringstream in(cues);
    for (std::string cue; in >> cue;) {
        std::vector<std::string> seq;
        std::istringstream parts(cue);
        for (std::string part; std::getline(parts, part, '+');) seq.push_back(part);
        for (std::size_t i = 0; i + seq.size() <= words.size(); ++i) {
            std::size_t k = 0;
            while (k < seq.size() && same(words[i + k], seq[k])) ++k;
            if (k == seq.size()) return true;
        }
        if (seq.size() == 1) // "oh04", "808"
            for (const auto& r : rawLower)
                if (same(r, cue) || same(stripTrailingDigits(r), cue)) return true;
    }
    return false;
}

// How a sample sounds, when no name says so. Thresholds sit near the quartiles of a 4,400-file house and techno library.
const char* subTypeFromAudio(const SampleRecord& r, const AudioFeatures& f) {
    const bool shot = r.form == SampleForm::OneShot;
    const float top = f.midRatio + f.highRatio;
    switch (r.category) {
        case C::Kicks:
            return top >= 0.015f ? "Toppy" : f.lowMidRatio >= 0.13f ? "Punchy" : f.subRatio >= 0.93f ? "Subby" : "Smooth";
        case C::Snares:
            return f.highRatio >= 0.35f ? "Crisp" : f.lowMidRatio >= 0.72f ? "Fat" : !shot ? "Balanced" : f.decay20dBMs < 130.0f ? "Tight" : "Long";
        case C::Claps:
            return f.highRatio >= 0.43f ? "Crisp" : f.lowMidRatio >= 0.12f ? "Fat" : f.lowMidRatio < 0.01f ? "Thin" : "Flat";
        case C::Hats:
            return !shot ? "Hi-Hats" : f.decay20dBMs < 150.0f ? "Closed Hats" : "Open Hats";
        case C::Percussion:
            if (shot && f.centroidHz >= 4000.0f && f.decay20dBMs >= 500.0f && f.tonality < 0.92f) return "Cymbals";
            return f.centroidHz >= 4000.0f ? "High Percussion" : f.centroidHz >= 700.0f ? "Mid Percussion" : "Low Percussion";
        case C::Toms:
            return f.centroidHz >= 250.0f ? "High Toms" : f.centroidHz >= 110.0f ? "Mid Toms" : "Low Toms";
        case C::Tops:
            return f.onsetCount >= 7 ? "Busy" : f.onsetCount >= 3 ? "Steady" : "Stripped";
        case C::FullDrums:
            return f.subRatio >= 0.08f ? "With Kick" : "No Kick";
        case C::Sub808:
            return top >= 0.02f ? "Distorted" : "Clean";
        case C::Bass:
            return f.subRatio >= 0.65f ? "Sub Bass" : top >= 0.06f ? "Mid Bass" : "Warm";
        case C::Synths:
            if (shot) return f.decay20dBMs < 600.0f ? "Short" : "Sustained";
            [[fallthrough]];
        case C::Instruments:
            return f.centroidHz >= 1000.0f ? "Bright" : f.centroidHz >= 400.0f ? "Warm" : "Dark";
        case C::FxRisers: { // where the loudest moment sits tells a riser from a downer
            const double peak = f.attackMs / 1000.0 / std::max(0.05, f.durationSec);
            if (peak >= 0.55) return "Risers";
            if (peak > 0.25) return nullptr;
            return f.decay20dBMs < 1200.0f ? "Impacts" : "Downers";
        }
        default:
            return nullptr;
    }
}

} // namespace

std::vector<std::string> subTypesFor(SampleCategory category) {
    std::vector<std::string> out;
    for (const auto& row : kSubRows)
        if ((category == C::Count || row.category == category || row.category == C::Count) &&
            std::find(out.begin(), out.end(), row.name) == out.end())
            out.push_back(row.name);
    return out;
}

bool isWidthSubType(const std::string& s) { return s == "Mono" || s == "Stereo" || s == "Wide"; }

std::vector<std::string> detectSubTypes(const SampleRecord& rec, const AudioFeatures* features) {
    std::vector<std::string> out, width;
    const AudioFeatures* audio = features != nullptr && features->valid ? features : nullptr;

    // Nearest name that says something wins: the file, its folder, the folder above (never past the source)
    fs::path dir = fs::path(rec.filePath).parent_path();
    const fs::path root = fs::path(rec.sourceRoot).lexically_normal();
    std::string name = rec.displayName;
    for (int level = 0; level < 3; ++level) {
        const std::string clean = withoutPackNoise(name);
        const auto words = tokenizeWords(clean);
        const auto raw = tokenizeRaw(toLower(clean));
        const bool needType = out.empty(), needWidth = width.empty();
        for (const auto& row : kSubRows) {
            auto& dst = row.category == rec.category ? out : width;
            if (row.category != rec.category && row.category != C::Count) continue;
            if ((&dst == &out ? needType : needWidth) && cuesMatch(row.cues, words, raw)) dst.push_back(row.name);
        }
        if (dir.empty() || dir == root || dir == dir.root_path()) break;
        name = dir.filename().string();
        dir = dir.parent_path();
    }

    const bool fullLength = rec.durationSec >= 60.0;
    if (fullLength) {
        const char* label = rec.category == C::Other ? "Full Tracks" : "Full-Length";
        if (std::find(out.begin(), out.end(), label) == out.end()) out.push_back(label);
    } else if (out.empty()) {
        if (rec.category == C::Vocals && rec.durationSec > 0.0) out.push_back(rec.durationSec < 1.2 ? "Chops" : "Phrases");
        else if (const char* heard = audio != nullptr ? subTypeFromAudio(rec, *audio) : nullptr) out.push_back(heard);
        else if (rec.category == C::Hats) out.push_back("Hi-Hats");
    }

    if (width.empty()) {
        if (audio != nullptr && audio->sideRatio >= 0.0f)
            width.push_back(audio->sideRatio < 0.003f ? "Mono" : audio->sideRatio < 0.15f ? "Stereo" : "Wide");
        else if (rec.numChannels > 0)
            width.push_back(rec.numChannels == 1 ? "Mono" : "Stereo");
    }
    if (out.empty()) out.push_back(rec.cloudOnly ? "Not Downloaded" : "Unsorted");
    out.insert(out.end(), width.begin(), width.end());
    return out;
}

SampleRecord classifySample(const std::string& filePath,
                            const std::string& sourceRoot,
                            const std::string& sourceLabel,
                            bool cloudOnly,
                            const HeaderInfo& hdr,
                            const AudioFeatures* features) {
    SampleRecord rec;
    rec.id = makeSampleId(filePath);
    rec.filePath = filePath;
    rec.sourceRoot = sourceRoot;
    rec.sourceLabel = sourceLabel;
    rec.cloudOnly = cloudOnly;

    fs::path fp(filePath);
    std::string rawFileName = fp.filename().string();
    std::string realFileName = rawFileName;
    std::string realExt = toLower(fp.extension().string());

    if (cloudOnly) {
        std::string parsedName, parsedExt;
        if (parseICloudPlaceholder(rawFileName, parsedName, parsedExt)) {
            realFileName = parsedName;
            realExt = parsedExt;
        }
    }

    auto dotPos = realFileName.rfind('.');
    rec.displayName = (dotPos != std::string::npos) ? realFileName.substr(0, dotPos) : realFileName;
    rec.extension = realExt;

    // Build relative directory components from sourceRoot
    std::vector<std::string> relDirs;
    {
        fs::path parentDir = fp.parent_path();
        std::string parentStr = parentDir.string();
        std::string rootStr = fs::path(sourceRoot).lexically_normal().string();
        while (!rootStr.empty() && (rootStr.back() == '/' || rootStr.back() == '\\'))
            rootStr.pop_back();

        std::string relStr = parentStr;
        if (!rootStr.empty() && parentStr.size() >= rootStr.size() &&
            parentStr.compare(0, rootStr.size(), rootStr) == 0) {
            relStr = parentStr.substr(rootStr.size());
        }
        auto segs = splitPath(relStr);

        // Strip Splice/iCloud boilerplate prefixes (`Sounds/packs/`, `packs/`, `Mobile Documents/com~apple~CloudDocs/`)
        std::size_t idx = 0;
        if (idx + 1 < segs.size() && toLower(segs[idx]) == "mobile documents" &&
            toLower(segs[idx + 1]).find("clouddocs") != std::string::npos) {
            idx += 2;
        }
        if (idx < segs.size() && toLower(segs[idx]) == "sounds") ++idx;
        if (idx < segs.size() && toLower(segs[idx]) == "packs") ++idx;
        while (idx < segs.size() && isGenericContainerFolder(segs[idx])) ++idx;

        for (; idx < segs.size(); ++idx)
            relDirs.push_back(segs[idx]);
    }

    // Separate structural/pack folders from trailing form/category folders
    std::vector<std::string> packPathDirs;
    std::vector<std::string> catFolderSegs;
    for (std::size_t i = 0; i < relDirs.size(); ++i) {
        const auto& seg = relDirs[i];
        if (!packPathDirs.empty() && isFormOrCategoryFolder(seg)) {
            // Once we hit a structural folder after pack folders, treat this and subsequent dirs as structural
            for (std::size_t j = i; j < relDirs.size(); ++j)
                catFolderSegs.push_back(relDirs[j]);
            break;
        }
        if (isFormOrCategoryFolder(seg) && i + 1 == relDirs.size() && relDirs.size() == 1) {
            catFolderSegs.push_back(seg);
        } else {
            packPathDirs.push_back(seg);
        }
    }

    // Splice often duplicates the pack slug directory (`packs/KSHMR_Vol_4/KSHMR_Vol_4/...`)
    if (packPathDirs.size() >= 2 && toLower(packPathDirs[0]) == toLower(packPathDirs[1])) {
        packPathDirs.erase(packPathDirs.begin() + 1);
    }

    // Extract Author & Pack from `packPathDirs`, filename prefix, and header tags
    std::string rawAuthor;
    std::string rawPack;

    auto trySplitAuthorPack = [&](const std::string& folder) -> bool {
        // 1. `<Author> - <Pack>` or `<Author> — <Pack>`
        for (const char* sep : { " - ", " — ", " – ", "_-_" }) {
            auto p = folder.find(sep);
            if (p != std::string::npos && p > 0 && p + std::strlen(sep) < folder.size()) {
                rawAuthor = trim(folder.substr(0, p));
                rawPack = trim(folder.substr(p + std::strlen(sep)));
                return true;
            }
        }
        // 2. `[Author] Pack`
        if (!folder.empty() && folder[0] == '[') {
            auto close = folder.find(']');
            if (close != std::string::npos && close > 1 && close + 1 < folder.size()) {
                rawAuthor = trim(folder.substr(1, close - 1));
                rawPack = trim(folder.substr(close + 1));
                return true;
            }
        }
        // 3. `<Author> Presents <Pack>`
        {
            std::string low = toLower(folder);
            auto p = low.find(" presents ");
            if (p != std::string::npos && p > 0) {
                rawAuthor = trim(folder.substr(0, p));
                rawPack = trim(folder.substr(p + 10));
                return true;
            }
        }
        // 4. `<Pack> by <Author>`
        {
            std::string low = toLower(folder);
            auto p = low.rfind(" by ");
            if (p != std::string::npos && p > 2 && p + 4 < folder.size()) {
                rawPack = trim(folder.substr(0, p));
                rawAuthor = trim(folder.substr(p + 4));
                return true;
            }
        }
        return false;
    };

    if (packPathDirs.size() >= 2) {
        const std::size_t n = packPathDirs.size();
        const std::string& pLast = packPathDirs[n - 1];
        const std::string& pPrev = packPathDirs[n - 2];

        if (trySplitAuthorPack(pLast)) {
            // e.g. `iCloud/Tech House Kits/KSHMR - Tech House Vol 1`
        } else if (trySplitAuthorPack(pPrev)) {
            // e.g. `Author - Pack/CD1`
            if (isGenericContainerFolder(rawPack)) rawPack = pLast;
        } else if (auto knownLast = matchKnownMultiWordAuthor(pLast); !knownLast.empty() && n == 2 &&
                   toLower(pPrev).find("pack") == std::string::npos && toLower(pPrev).find("kit") == std::string::npos) {
            rawAuthor = pPrev;
            rawPack = pLast;
        } else {
            // Prefer explicit `<Parent>/<Pack>` using the innermost two pack folders
            // unless `pPrev` is itself a generic folder like `Drum Kits` and `pLast` embeds a known author.
            auto knownInLast = matchKnownMultiWordAuthor(pLast);
            if (!knownInLast.empty() && (toLower(pPrev).find("kit") != std::string::npos ||
                                         toLower(pPrev).find("genre") != std::string::npos ||
                                         toLower(pPrev).find("house") != std::string::npos ||
                                         toLower(pPrev).find("techno") != std::string::npos)) {
                rawAuthor = knownInLast;
                rawPack = pLast;
            } else {
                rawAuthor = pPrev;
                rawPack = pLast;
            }
        }
    } else if (packPathDirs.size() == 1) {
        const std::string& p0 = packPathDirs[0];
        if (!trySplitAuthorPack(p0)) {
            rawPack = p0;
            rawAuthor = matchKnownMultiWordAuthor(p0);
        }
    }

    // Filename prefix vendor check (huge accuracy boost on Splice!)
    std::vector<std::string> fileRawTokens = tokenizeRaw(rec.displayName);
    if (rawAuthor.empty() && !fileRawTokens.empty()) {
        std::string firstLow = toLower(fileRawTokens[0]);
        if (auto v = lookupVendorByCode(firstLow); !v.empty()) {
            rawAuthor = v;
        } else if (fileRawTokens.size() >= 2) {
            // Check 2-token vendor codes like `Sample_Magic` or `Black_Octopus`
            std::string two = firstLow + toLower(fileRawTokens[1]);
            if (auto v2 = lookupVendorByCode(two); !v2.empty()) rawAuthor = v2;
        }
    }

    // Header artist / product tags as backup
    if (rawAuthor.empty() && !hdr.artist.empty()) rawAuthor = hdr.artist;
    if (rawPack.empty() && !hdr.product.empty()) rawPack = hdr.product;

    rec.author = cleanAuthorDisplayName(rawAuthor);
    if (rec.author.empty()) rec.author = "Unsorted Author";

    rec.packName = cleanPackDisplayName(rawPack, rec.author);
    if (rec.packName.empty()) {
        if (!packPathDirs.empty()) rec.packName = cleanPackDisplayName(packPathDirs.back(), "");
        if (rec.packName.empty()) rec.packName = "Loose Samples";
    }

    // Pack grouping key based on pack directory on disk (or author+pack if flat)
    if (!packPathDirs.empty()) {
        std::string pk = sourceRoot;
        for (const auto& d : packPathDirs) pk += "/" + d;
        rec.packKey = pk;
    } else {
        rec.packKey = sourceRoot + "/" + rec.author + "/" + rec.packName;
    }

    // Detect Pack Type from pack folder hierarchy + header genre + filename context
    std::string packContext;
    for (const auto& d : packPathDirs) packContext += d + " ";
    packContext += rec.packName + " " + rec.displayName;
    rec.packType = detectPackType(packContext, hdr.genre);

    // Tokenize folders vs filename separately so filename specificity wins over generic folder names
    std::string folderCombined;
    for (const auto& d : catFolderSegs) folderCombined += d + " ";
    if (folderCombined.empty()) {
        for (const auto& d : packPathDirs) folderCombined += d + " ";
    }

    const std::string cleanName = withoutPackNoise(rec.displayName);
    auto fileWords = tokenizeWords(cleanName);
    auto fileRawLower = tokenizeRaw(toLower(cleanName));
    folderCombined = withoutPackNoise(folderCombined);
    auto folderWords = tokenizeWords(folderCombined);
    auto folderRawLower = tokenizeRaw(toLower(folderCombined));

    // Category: Filename -> Folder -> Audio Feature Fallback -> Other
    bool matched = looksLikeTrackTitle(rec.displayName);
    SampleCategory cat = SampleCategory::Other;
    if (!matched) cat = classifyCategoryFromTokens(fileWords, fileRawLower, matched);
    if (!matched) cat = classifyCategoryFromTokens(folderWords, folderRawLower, matched);
    if (!matched) // only the pack name says anything
        cat = classifyCategoryFromTokens(tokenizeWords(rec.displayName), tokenizeRaw(toLower(rec.displayName)), matched);
    if (!matched && features != nullptr && features->valid) {
        cat = classifyFromAudioFeatures(*features);
    }
    rec.category = cat;

    // Form: Loops vs One-Shots
    rec.form = detectForm(folderWords, folderRawLower, fileWords, fileRawLower, rec.category, hdr, features);

    // Duration & audio metadata
    rec.sampleRate = hdr.sampleRate;
    rec.numChannels = hdr.numChannels;
    rec.bitsPerSample = hdr.bitsPerSample;
    rec.durationSec = hdr.durationSec;
    if (rec.durationSec <= 0.0 && features != nullptr && features->valid && features->durationSec > 0.0)
        rec.durationSec = features->durationSec;

    // BPM & Musical Key
    rec.bpm = parseBpmFromTokens(fileRawTokens, fileWords, hdr, rec.form, rec.durationSec);
    rec.musicalKey = parseKeyFromTokens(fileRawTokens, hdr);

    rec.subTypes = detectSubTypes(rec, features);
    rec.classifierVersion = kClassifierVersion;
    return rec;
}

void refinePackMetadata(std::vector<SampleRecord>& records) {
    struct PackVotes {
        std::map<std::string, int> authorVotes;
        std::map<std::string, int> typeVotes;
        std::map<std::string, int> keyVotes; // key = category / musical hints unused, mostly author & packType
        std::string bestPackName;
    };

    std::unordered_map<std::string, PackVotes> byPack;
    for (const auto& r : records) {
        if (r.hasUserOverride) continue;
        auto& pv = byPack[r.packKey];
        if (!r.author.empty() && r.author != "Unsorted Author")
            pv.authorVotes[r.author] += 1;
        if (!r.packType.empty() && r.packType != "General")
            pv.typeVotes[r.packType] += 1;
        if (pv.bestPackName.empty() && !r.packName.empty() && r.packName != "Loose Samples")
            pv.bestPackName = r.packName;
    }

    auto pickWinner = [](const std::map<std::string, int>& votes) -> std::string {
        std::string best;
        int bestCount = 0;
        for (const auto& kv : votes) {
            if (kv.second > bestCount) {
                bestCount = kv.second;
                best = kv.first;
            }
        }
        return best;
    };

    for (auto& r : records) {
        if (r.hasUserOverride) continue;
        auto it = byPack.find(r.packKey);
        if (it == byPack.end()) continue;
        const auto& pv = it->second;

        // If individual file fell back to Unsorted Author (or had conflicting sparse tags), adopt majority pack author
        if (r.author == "Unsorted Author" || pv.authorVotes.size() > 1) {
            auto winAuthor = pickWinner(pv.authorVotes);
            if (!winAuthor.empty()) {
                r.author = winAuthor;
                if (!pv.bestPackName.empty())
                    r.packName = cleanPackDisplayName(pv.bestPackName, winAuthor);
            }
        }
        if (r.packType == "General") {
            auto winType = pickWinner(pv.typeVotes);
            if (!winType.empty()) r.packType = winType;
        }
    }
}

} // namespace vaultz
