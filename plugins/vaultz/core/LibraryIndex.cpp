#include "LibraryIndex.h"
#include "SampleClassifier.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <sstream>

namespace fs = std::filesystem;

namespace vaultz {
namespace {

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool matchBpmRange(double bpm, int rangeIdx) {
    if (rangeIdx <= 0) return true;
    if (bpm <= 0.0) return false;
    switch (rangeIdx) {
        case 1: return bpm < 100.0;
        case 2: return bpm >= 100.0 && bpm < 120.0;
        case 3: return bpm >= 120.0 && bpm <= 132.0;
        case 4: return bpm > 132.0 && bpm <= 150.0;
        case 5: return bpm > 150.0;
        default: return true;
    }
}

std::vector<std::string> splitSearchTerms(const std::string& q) {
    std::vector<std::string> terms;
    std::string cur;
    for (char c : q) {
        if (std::isspace(static_cast<unsigned char>(c))) {
            if (!cur.empty()) {
                terms.push_back(toLower(cur));
                cur.clear();
            }
        } else {
            cur.push_back(c);
        }
    }
    if (!cur.empty()) terms.push_back(toLower(cur));
    return terms;
}

std::string joinSubTypes(const SampleRecord& r) {
    std::string out;
    for (const auto& t : r.subTypes) out += (out.empty() ? "" : ", ") + t;
    return out;
}

bool hasSubType(const SampleRecord& r, const std::string& t) {
    return std::find(r.subTypes.begin(), r.subTypes.end(), t) != r.subTypes.end();
}

bool matchesSearch(const SampleRecord& r, const std::vector<std::string>& terms) {
    if (terms.empty()) return true;
    std::string hay = toLower(r.displayName + " " + r.author + " " + r.packName + " " +
                              r.packType + " " + categoryName(r.category) + " " + joinSubTypes(r) + " " +
                              formName(r.form) + " " + r.musicalKey + " " + r.sourceLabel);
    if (r.bpm > 0.0) hay += " " + std::to_string(static_cast<int>(r.bpm + 0.5)) + " bpm";
    for (const auto& t : terms) {
        if (hay.find(t) == std::string::npos) return false;
    }
    return true;
}

// ============================================================================
// Minimal deterministic JSON serializer & parser (no external dependencies)
// ============================================================================

std::string jsonEscape(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    out.push_back('"');
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    out.push_back('"');
    return out;
}

bool writeTextAtomic(const std::string& path, const std::string& content) {
    std::error_code ec;
    fs::path p(path);
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    fs::path tmp = p;
    tmp += ".tmp";
    {
        std::ofstream os(tmp, std::ios::binary | std::ios::trunc);
        if (!os) return false;
        os.write(content.data(), static_cast<std::streamsize>(content.size()));
        if (!os.good()) return false;
    }
    fs::rename(tmp, p, ec);
    if (ec) {
        fs::remove(tmp, ec);
        return false;
    }
    return true;
}

struct JsonCursor {
    const std::string& src;
    std::size_t pos = 0;

    void skipWs() {
        while (pos < src.size() && std::isspace(static_cast<unsigned char>(src[pos]))) ++pos;
    }
    bool consume(char c) {
        skipWs();
        if (pos < src.size() && src[pos] == c) { ++pos; return true; }
        return false;
    }
    char peek() {
        skipWs();
        return pos < src.size() ? src[pos] : '\0';
    }
    bool parseString(std::string& out) {
        skipWs();
        if (pos >= src.size() || src[pos] != '"') return false;
        ++pos;
        out.clear();
        while (pos < src.size()) {
            char c = src[pos++];
            if (c == '"') return true;
            if (c == '\\' && pos < src.size()) {
                char esc = src[pos++];
                switch (esc) {
                    case '"':  out.push_back('"'); break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/'); break;
                    case 'b':  out.push_back('\b'); break;
                    case 'f':  out.push_back('\f'); break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    case 'u':
                        if (pos + 4 <= src.size()) {
                            unsigned int code = 0;
                            for (int k = 0; k < 4; ++k) {
                                char h = src[pos++];
                                code <<= 4;
                                if (h >= '0' && h <= '9') code |= static_cast<unsigned>(h - '0');
                                else if (h >= 'a' && h <= 'f') code |= static_cast<unsigned>(10 + h - 'a');
                                else if (h >= 'A' && h <= 'F') code |= static_cast<unsigned>(10 + h - 'A');
                            }
                            if (code < 0x80) out.push_back(static_cast<char>(code));
                            else out.push_back('?');
                        }
                        break;
                    default: out.push_back(esc); break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }
    bool parseNumberToken(std::string& tok) {
        skipWs();
        std::size_t start = pos;
        while (pos < src.size()) {
            char c = src[pos];
            if (std::isdigit(static_cast<unsigned char>(c)) || c == '-' || c == '+' || c == '.' || c == 'e' || c == 'E')
                ++pos;
            else
                break;
        }
        tok = src.substr(start, pos - start);
        return !tok.empty();
    }
    bool parseBool(bool& out) {
        skipWs();
        if (src.compare(pos, 4, "true") == 0) { pos += 4; out = true; return true; }
        if (src.compare(pos, 5, "false") == 0) { pos += 5; out = false; return true; }
        return false;
    }
    void skipValue() {
        skipWs();
        if (pos >= src.size()) return;
        char c = src[pos];
        if (c == '"') { std::string dummy; parseString(dummy); return; }
        if (c == '{') {
            ++pos;
            if (consume('}')) return;
            while (pos < src.size()) {
                std::string k;
                if (!parseString(k) || !consume(':')) return;
                skipValue();
                if (!consume(',')) { consume('}'); return; }
            }
            return;
        }
        if (c == '[') {
            ++pos;
            if (consume(']')) return;
            while (pos < src.size()) {
                skipValue();
                if (!consume(',')) { consume(']'); return; }
            }
            return;
        }
        while (pos < src.size() && src[pos] != ',' && src[pos] != '}' && src[pos] != ']' &&
               !std::isspace(static_cast<unsigned char>(src[pos]))) {
            ++pos;
        }
    }
};

std::string readFileString(const std::string& path) {
    std::ifstream is(path, std::ios::binary | std::ios::ate);
    if (!is) return {};
    auto sz = is.tellg();
    if (sz <= 0) return {};
    std::string data(static_cast<std::size_t>(sz), '\0');
    is.seekg(0, std::ios::beg);
    is.read(&data[0], sz);
    return data;
}

} // namespace

void LibraryIndex::clear() {
    records_.clear();
    idToIndex_.clear();
}

void LibraryIndex::setRecords(std::vector<SampleRecord> records) {
    records_ = std::move(records);
    reapplyOverrides();
}

const SampleRecord* LibraryIndex::findById(const std::string& id) const {
    auto it = idToIndex_.find(id);
    if (it == idToIndex_.end()) return nullptr;
    return &records_[static_cast<std::size_t>(it->second)];
}

int LibraryIndex::indexById(const std::string& id) const {
    auto it = idToIndex_.find(id);
    return it == idToIndex_.end() ? -1 : it->second;
}

void LibraryIndex::setSources(std::vector<SourceFolder> sources) {
    sources_ = std::move(sources);
}

bool LibraryIndex::addSource(const SourceFolder& s) {
    std::string normNew = fs::path(s.path).lexically_normal().string();
    while (normNew.size() > 1 && (normNew.back() == '/' || normNew.back() == '\\'))
        normNew.pop_back();
    for (const auto& ex : sources_) {
        std::string normEx = fs::path(ex.path).lexically_normal().string();
        while (normEx.size() > 1 && (normEx.back() == '/' || normEx.back() == '\\'))
            normEx.pop_back();
        if (normEx == normNew) return false;
    }
    SourceFolder copy = s;
    copy.path = normNew;
    if (copy.label.empty()) copy.label = fs::path(normNew).filename().string();
    sources_.push_back(std::move(copy));
    return true;
}

void LibraryIndex::removeSource(std::size_t index) {
    if (index < sources_.size()) sources_.erase(sources_.begin() + static_cast<std::ptrdiff_t>(index));
}

bool LibraryIndex::matchesCommonFilters(const SampleRecord& r, const FilterState& s) const {
    if (s.hideCloudOnly && r.cloudOnly) return false;
    if (s.favoritesOnly && !r.favorite) return false;
    if (!s.selectedPackType.empty() && r.packType != s.selectedPackType) return false;
    if (!s.keyFilter.empty() && r.musicalKey != s.keyFilter) return false;
    if (!matchBpmRange(r.bpm, s.bpmRangeIdx)) return false;
    auto terms = splitSearchTerms(s.searchQuery);
    return matchesSearch(r, terms);
}

std::vector<FacetItem> LibraryIndex::authors(const FilterState& state) const {
    std::map<std::string, int> counts;
    int total = 0;
    auto terms = splitSearchTerms(state.searchQuery);
    for (const auto& r : records_) {
        if (state.hideCloudOnly && r.cloudOnly) continue;
        if (state.favoritesOnly && !r.favorite) continue;
        if (!state.selectedPackType.empty() && r.packType != state.selectedPackType) continue;
        if (!state.keyFilter.empty() && r.musicalKey != state.keyFilter) continue;
        if (!matchBpmRange(r.bpm, state.bpmRangeIdx)) continue;
        if (!matchesSearch(r, terms)) continue;
        counts[r.author] += 1;
        ++total;
    }

    std::vector<FacetItem> out;
    out.push_back({ "All Authors", "", total, -1 });
    for (const auto& kv : counts) {
        out.push_back({ kv.first, "", kv.second, -1 });
    }
    return out;
}

std::vector<FacetItem> LibraryIndex::packs(const FilterState& state) const {
    struct PackInfo { std::string packType; int count = 0; };
    std::map<std::string, PackInfo> counts;
    int total = 0;
    auto terms = splitSearchTerms(state.searchQuery);
    for (const auto& r : records_) {
        if (state.hideCloudOnly && r.cloudOnly) continue;
        if (state.favoritesOnly && !r.favorite) continue;
        if (!state.selectedPackType.empty() && r.packType != state.selectedPackType) continue;
        if (!state.keyFilter.empty() && r.musicalKey != state.keyFilter) continue;
        if (!matchBpmRange(r.bpm, state.bpmRangeIdx)) continue;
        if (!matchesSearch(r, terms)) continue;
        if (!state.selectedAuthor.empty() && r.author != state.selectedAuthor) continue;
        auto& info = counts[r.packName];
        if (info.packType.empty() || info.packType == "General") info.packType = r.packType;
        info.count += 1;
        ++total;
    }

    std::vector<FacetItem> out;
    out.push_back({ "All Packs", "", total, -1 });
    for (const auto& kv : counts) {
        out.push_back({ kv.first, kv.second.packType, kv.second.count, -1 });
    }
    return out;
}

std::vector<FacetItem> LibraryIndex::forms(const FilterState& state) const {
    int nLoops = 0, nOneShots = 0;
    auto terms = splitSearchTerms(state.searchQuery);
    for (const auto& r : records_) {
        if (state.hideCloudOnly && r.cloudOnly) continue;
        if (state.favoritesOnly && !r.favorite) continue;
        if (!state.selectedPackType.empty() && r.packType != state.selectedPackType) continue;
        if (!state.keyFilter.empty() && r.musicalKey != state.keyFilter) continue;
        if (!matchBpmRange(r.bpm, state.bpmRangeIdx)) continue;
        if (!matchesSearch(r, terms)) continue;
        if (!state.selectedAuthor.empty() && r.author != state.selectedAuthor) continue;
        if (!state.selectedPack.empty() && r.packName != state.selectedPack) continue;
        if (r.form == SampleForm::Loop) ++nLoops;
        else ++nOneShots;
    }

    std::vector<FacetItem> out;
    out.push_back({ "All Folders", "", nLoops + nOneShots, -1 });
    out.push_back({ "Loops", "LOOP", nLoops, static_cast<int>(SampleForm::Loop) });
    out.push_back({ "One-Shots", "1-SHOT", nOneShots, static_cast<int>(SampleForm::OneShot) });
    return out;
}

std::vector<FacetItem> LibraryIndex::categories(const FilterState& state) const {
    constexpr int kCatCount = static_cast<int>(SampleCategory::Count);
    int counts[kCatCount] = {};
    int total = 0;
    auto terms = splitSearchTerms(state.searchQuery);
    for (const auto& r : records_) {
        if (state.hideCloudOnly && r.cloudOnly) continue;
        if (state.favoritesOnly && !r.favorite) continue;
        if (!state.selectedPackType.empty() && r.packType != state.selectedPackType) continue;
        if (!state.keyFilter.empty() && r.musicalKey != state.keyFilter) continue;
        if (!matchBpmRange(r.bpm, state.bpmRangeIdx)) continue;
        if (!matchesSearch(r, terms)) continue;
        if (!state.selectedAuthor.empty() && r.author != state.selectedAuthor) continue;
        if (!state.selectedPack.empty() && r.packName != state.selectedPack) continue;
        if (state.formFilter >= 0 && static_cast<int>(r.form) != state.formFilter) continue;
        int cIdx = static_cast<int>(r.category);
        if (cIdx >= 0 && cIdx < kCatCount) counts[cIdx] += 1;
        ++total;
    }

    std::vector<FacetItem> out;
    out.push_back({ "All Types", "", total, -1 });
    for (int i = 0; i < kCatCount; ++i) {
        if (counts[i] > 0 || i == state.categoryFilter) { // the selection stays visible when nothing matches
            out.push_back({ categoryName(static_cast<SampleCategory>(i)), "", counts[i], i });
        }
    }
    return out;
}

std::vector<FacetItem> LibraryIndex::subTypes(const FilterState& state) const {
    FilterState all = state;
    all.subTypeFilter.clear();
    std::unordered_map<std::string, int> counts;
    const auto matches = matchingIndices(all, false);
    for (int i : matches)
        for (const auto& t : records_[static_cast<std::size_t>(i)].subTypes) ++counts[t];

    std::vector<FacetItem> out;
    out.push_back({ "All Subtypes", "", static_cast<int>(matches.size()), -1 });
    const auto category = state.categoryFilter >= 0 ? static_cast<SampleCategory>(state.categoryFilter) : SampleCategory::Count;
    for (const auto& name : subTypesFor(category))
        if (const int n = counts[name]; n > 0 || name == state.subTypeFilter) out.push_back({ name, "", n, -1 });
    return out;
}

std::vector<int> LibraryIndex::matchingIndices(const FilterState& state, bool sorted) const {
    std::vector<int> out;
    out.reserve(records_.size());
    auto terms = splitSearchTerms(state.searchQuery);
    for (int i = 0; i < static_cast<int>(records_.size()); ++i) {
        const auto& r = records_[static_cast<std::size_t>(i)];
        if (state.hideCloudOnly && r.cloudOnly) continue;
        if (state.favoritesOnly && !r.favorite) continue;
        if (!state.selectedPackType.empty() && r.packType != state.selectedPackType) continue;
        if (!state.keyFilter.empty() && r.musicalKey != state.keyFilter) continue;
        if (!matchBpmRange(r.bpm, state.bpmRangeIdx)) continue;
        if (!state.selectedAuthor.empty() && r.author != state.selectedAuthor) continue;
        if (!state.selectedPack.empty() && r.packName != state.selectedPack) continue;
        if (state.formFilter >= 0 && static_cast<int>(r.form) != state.formFilter) continue;
        if (state.categoryFilter >= 0 && static_cast<int>(r.category) != state.categoryFilter) continue;
        if (!state.subTypeFilter.empty() && !hasSubType(r, state.subTypeFilter)) continue;
        if (!matchesSearch(r, terms)) continue;
        out.push_back(i);
    }

    if (!sorted) return out;

    auto cmp = [&](int ia, int ib) {
        const auto& a = records_[static_cast<std::size_t>(ia)];
        const auto& b = records_[static_cast<std::size_t>(ib)];
        int res = 0;
        switch (state.sortBy) {
            case SortBy::Author:
                res = toLower(a.author).compare(toLower(b.author));
                break;
            case SortBy::Pack:
                res = toLower(a.packName).compare(toLower(b.packName));
                break;
            case SortBy::Category:
                res = static_cast<int>(a.category) - static_cast<int>(b.category);
                if (res == 0) res = joinSubTypes(a).compare(joinSubTypes(b));
                break;
            case SortBy::Bpm:
                if (a.bpm != b.bpm) res = a.bpm < b.bpm ? -1 : 1;
                break;
            case SortBy::Duration:
                if (a.durationSec != b.durationSec) res = a.durationSec < b.durationSec ? -1 : 1;
                break;
            case SortBy::Favorites:
                if (a.favorite != b.favorite) res = a.favorite ? -1 : 1;
                break;
            case SortBy::Name:
            default:
                break;
        }
        if (res == 0) res = toLower(a.displayName).compare(toLower(b.displayName));
        if (res == 0) res = a.filePath.compare(b.filePath);
        return state.sortAscending ? (res < 0) : (res > 0);
    };
    std::sort(out.begin(), out.end(), cmp);
    return out;
}

std::vector<std::string> LibraryIndex::uniquePackTypes() const {
    std::set<std::string> s;
    for (const auto& r : records_) {
        if (!r.packType.empty()) s.insert(r.packType);
    }
    return { s.begin(), s.end() };
}

std::vector<std::string> LibraryIndex::uniqueKeys() const {
    std::set<std::string> s;
    for (const auto& r : records_) {
        if (!r.musicalKey.empty()) s.insert(r.musicalKey);
    }
    return { s.begin(), s.end() };
}

int LibraryIndex::authorCount() const {
    std::set<std::string> s;
    for (const auto& r : records_) s.insert(r.author);
    return static_cast<int>(s.size());
}

int LibraryIndex::packCount() const {
    std::set<std::string> s;
    for (const auto& r : records_) s.insert(r.author + "|" + r.packName);
    return static_cast<int>(s.size());
}

int LibraryIndex::loopCount() const {
    int n = 0;
    for (const auto& r : records_) if (r.form == SampleForm::Loop) ++n;
    return n;
}

int LibraryIndex::oneShotCount() const {
    int n = 0;
    for (const auto& r : records_) if (r.form == SampleForm::OneShot) ++n;
    return n;
}

int LibraryIndex::cloudOnlyCount() const {
    int n = 0;
    for (const auto& r : records_) if (r.cloudOnly) ++n;
    return n;
}

bool LibraryIndex::needsResort() const {
    return std::any_of(records_.begin(), records_.end(), [](const SampleRecord& r) { return r.classifierVersion < kClassifierVersion; });
}

void LibraryIndex::applyOverrideToRecord(SampleRecord& r, const SampleOverride& ov) {
    if (ov.hasAuthor && !ov.author.empty()) r.author = ov.author;
    if (ov.hasPackName && !ov.packName.empty()) r.packName = ov.packName;
    if (ov.hasPackType && !ov.packType.empty()) r.packType = ov.packType;
    if (ov.hasForm) r.form = ov.form;
    if (ov.hasCategory && r.category != ov.category) {
        r.category = ov.category;
        r.subTypes = detectSubTypes(r, nullptr); // the old type's subtypes mean nothing here
    }
    if (ov.hasSubType) { // replaces the detected character, keeps the measured width
        std::vector<std::string> subs { ov.subType };
        for (const auto& t : r.subTypes)
            if (isWidthSubType(t) && t != ov.subType) subs.push_back(t);
        r.subTypes = std::move(subs);
    }
    if (ov.hasBpm) r.bpm = ov.bpm;
    if (ov.hasMusicalKey) r.musicalKey = ov.musicalKey;
    if (ov.hasFavorite) r.favorite = ov.favorite;
    r.hasUserOverride = ov.hasAuthor || ov.hasPackName || ov.hasPackType || ov.hasForm ||
                        ov.hasCategory || ov.hasSubType || ov.hasBpm || ov.hasMusicalKey;
}

void LibraryIndex::reapplyOverrides() {
    idToIndex_.clear();
    idToIndex_.reserve(records_.size());
    for (int i = 0; i < static_cast<int>(records_.size()); ++i) {
        auto& r = records_[static_cast<std::size_t>(i)];
        idToIndex_[r.id] = i;
        auto it = overrides_.find(r.id);
        if (it != overrides_.end()) applyOverrideToRecord(r, it->second);
    }
}

void LibraryIndex::setSampleOverride(const std::string& sampleId, const SampleOverride& ov) {
    auto& dst = overrides_[sampleId];
    if (ov.hasAuthor) { dst.hasAuthor = true; dst.author = ov.author; }
    if (ov.hasPackName) { dst.hasPackName = true; dst.packName = ov.packName; }
    if (ov.hasPackType) { dst.hasPackType = true; dst.packType = ov.packType; }
    if (ov.hasForm) { dst.hasForm = true; dst.form = ov.form; }
    if (ov.hasCategory) { dst.hasCategory = true; dst.category = ov.category; }
    if (ov.hasSubType) { dst.hasSubType = true; dst.subType = ov.subType; }
    if (ov.hasBpm) { dst.hasBpm = true; dst.bpm = ov.bpm; }
    if (ov.hasMusicalKey) { dst.hasMusicalKey = true; dst.musicalKey = ov.musicalKey; }
    if (ov.hasFavorite) { dst.hasFavorite = true; dst.favorite = ov.favorite; }

    int idx = indexById(sampleId);
    if (idx >= 0) applyOverrideToRecord(records_[static_cast<std::size_t>(idx)], dst);
}

void LibraryIndex::setPackOverride(const std::string& oldAuthor,
                                   const std::string& oldPack,
                                   const std::string& newAuthor,
                                   const std::string& newPack,
                                   const std::string& newPackType) {
    for (auto& r : records_) {
        if (r.author == oldAuthor && r.packName == oldPack) {
            SampleOverride ov;
            if (!newAuthor.empty()) { ov.hasAuthor = true; ov.author = newAuthor; }
            if (!newPack.empty()) { ov.hasPackName = true; ov.packName = newPack; }
            if (!newPackType.empty()) { ov.hasPackType = true; ov.packType = newPackType; }
            setSampleOverride(r.id, ov);
        }
    }
}

bool LibraryIndex::toggleFavorite(const std::string& sampleId) {
    int idx = indexById(sampleId);
    if (idx < 0) return false;
    bool next = !records_[static_cast<std::size_t>(idx)].favorite;
    SampleOverride ov;
    ov.hasFavorite = true;
    ov.favorite = next;
    setSampleOverride(sampleId, ov);
    return next;
}

// ============================================================================
// JSON Serialization
// ============================================================================

bool LibraryIndex::saveLibraryJson(const std::string& path) const {
    std::ostringstream ss;
    ss << "{\n  \"version\": 1,\n  \"records\": [\n";
    for (std::size_t i = 0; i < records_.size(); ++i) {
        const auto& r = records_[i];
        ss << "    {"
           << "\"id\":" << jsonEscape(r.id) << ","
           << "\"filePath\":" << jsonEscape(r.filePath) << ","
           << "\"displayName\":" << jsonEscape(r.displayName) << ","
           << "\"extension\":" << jsonEscape(r.extension) << ","
           << "\"sourceRoot\":" << jsonEscape(r.sourceRoot) << ","
           << "\"sourceLabel\":" << jsonEscape(r.sourceLabel) << ","
           << "\"packKey\":" << jsonEscape(r.packKey) << ","
           << "\"author\":" << jsonEscape(r.author) << ","
           << "\"packName\":" << jsonEscape(r.packName) << ","
           << "\"packType\":" << jsonEscape(r.packType) << ","
           << "\"form\":" << static_cast<int>(r.form) << ","
           << "\"category\":" << static_cast<int>(r.category) << ","
           << "\"subTypes\":" << jsonEscape(joinSubTypes(r)) << ","
           << "\"classifierVersion\":" << r.classifierVersion << ","
           << "\"bpm\":" << r.bpm << ","
           << "\"musicalKey\":" << jsonEscape(r.musicalKey) << ","
           << "\"durationSec\":" << r.durationSec << ","
           << "\"sampleRate\":" << r.sampleRate << ","
           << "\"numChannels\":" << r.numChannels << ","
           << "\"bitsPerSample\":" << r.bitsPerSample << ","
           << "\"fileSizeBytes\":" << r.fileSizeBytes << ","
           << "\"mtimeEpochMs\":" << r.mtimeEpochMs << ","
           << "\"cloudOnly\":" << (r.cloudOnly ? "true" : "false") << ","
           << "\"favorite\":" << (r.favorite ? "true" : "false")
           << "}";
        if (i + 1 < records_.size()) ss << ",";
        ss << "\n";
    }
    ss << "  ]\n}\n";
    return writeTextAtomic(path, ss.str());
}

bool LibraryIndex::loadLibraryJson(const std::string& path) {
    std::string raw = readFileString(path);
    if (raw.empty()) return false;
    JsonCursor c { raw, 0 };
    if (!c.consume('{')) return false;

    std::vector<SampleRecord> loaded;
    while (true) {
        std::string key;
        if (!c.parseString(key) || !c.consume(':')) break;
        if (key == "records" && c.consume('[')) {
            if (!c.consume(']')) {
                while (true) {
                    if (!c.consume('{')) break;
                    SampleRecord r;
                    while (true) {
                        std::string fk;
                        if (!c.parseString(fk) || !c.consume(':')) break;
                        std::string sval, ntok;
                        bool bval = false;
                        if (fk == "id" && c.parseString(sval)) r.id = sval;
                        else if (fk == "filePath" && c.parseString(sval)) r.filePath = sval;
                        else if (fk == "displayName" && c.parseString(sval)) r.displayName = sval;
                        else if (fk == "extension" && c.parseString(sval)) r.extension = sval;
                        else if (fk == "sourceRoot" && c.parseString(sval)) r.sourceRoot = sval;
                        else if (fk == "sourceLabel" && c.parseString(sval)) r.sourceLabel = sval;
                        else if (fk == "packKey" && c.parseString(sval)) r.packKey = sval;
                        else if (fk == "author" && c.parseString(sval)) r.author = sval;
                        else if (fk == "packName" && c.parseString(sval)) r.packName = sval;
                        else if (fk == "packType" && c.parseString(sval)) r.packType = sval;
                        else if (fk == "musicalKey" && c.parseString(sval)) r.musicalKey = sval;
                        else if (fk == "form" && c.parseNumberToken(ntok)) r.form = static_cast<SampleForm>(std::stoi(ntok));
                        else if (fk == "category" && c.parseNumberToken(ntok)) {
                            if (int ci = savedCategory(std::stoi(ntok)); ci >= 0) r.category = static_cast<SampleCategory>(ci);
                        } else if (fk == "classifierVersion" && c.parseNumberToken(ntok)) r.classifierVersion = std::stoi(ntok);
                        else if (fk == "subTypes" && c.parseString(sval)) {
                            for (std::size_t a = 0; a < sval.size();) {
                                const std::size_t b = std::min(sval.find(", ", a), sval.size());
                                r.subTypes.push_back(sval.substr(a, b - a));
                                a = b + 2;
                            }
                        } else if (fk == "bpm" && c.parseNumberToken(ntok)) r.bpm = std::stod(ntok);
                        else if (fk == "durationSec" && c.parseNumberToken(ntok)) r.durationSec = std::stod(ntok);
                        else if (fk == "sampleRate" && c.parseNumberToken(ntok)) r.sampleRate = std::stoi(ntok);
                        else if (fk == "numChannels" && c.parseNumberToken(ntok)) r.numChannels = std::stoi(ntok);
                        else if (fk == "bitsPerSample" && c.parseNumberToken(ntok)) r.bitsPerSample = std::stoi(ntok);
                        else if (fk == "fileSizeBytes" && c.parseNumberToken(ntok)) r.fileSizeBytes = std::stoull(ntok);
                        else if (fk == "mtimeEpochMs" && c.parseNumberToken(ntok)) r.mtimeEpochMs = std::stoll(ntok);
                        else if (fk == "cloudOnly" && c.parseBool(bval)) r.cloudOnly = bval;
                        else if (fk == "favorite" && c.parseBool(bval)) r.favorite = bval;
                        else c.skipValue();

                        if (!c.consume(',')) { c.consume('}'); break; }
                    }
                    if (!r.filePath.empty()) {
                        if (r.id.empty()) r.id = makeSampleId(r.filePath);
                        loaded.push_back(std::move(r));
                    }
                    if (!c.consume(',')) { c.consume(']'); break; }
                }
            }
        } else {
            c.skipValue();
        }
        if (!c.consume(',')) { c.consume('}'); break; }
    }

    setRecords(std::move(loaded));
    return true;
}

bool LibraryIndex::saveOverridesJson(const std::string& path) const {
    std::ostringstream ss;
    ss << "{\n  \"version\": 1,\n  \"overrides\": [\n";
    std::size_t idx = 0;
    for (const auto& kv : overrides_) {
        const auto& ov = kv.second;
        ss << "    {\"id\":" << jsonEscape(kv.first);
        if (ov.hasAuthor)     ss << ",\"author\":" << jsonEscape(ov.author);
        if (ov.hasPackName)   ss << ",\"packName\":" << jsonEscape(ov.packName);
        if (ov.hasPackType)   ss << ",\"packType\":" << jsonEscape(ov.packType);
        if (ov.hasForm)       ss << ",\"form\":" << static_cast<int>(ov.form);
        if (ov.hasCategory)   ss << ",\"category\":" << static_cast<int>(ov.category);
        if (ov.hasSubType)    ss << ",\"subType\":" << jsonEscape(ov.subType);
        if (ov.hasBpm)        ss << ",\"bpm\":" << ov.bpm;
        if (ov.hasMusicalKey) ss << ",\"musicalKey\":" << jsonEscape(ov.musicalKey);
        if (ov.hasFavorite)   ss << ",\"favorite\":" << (ov.favorite ? "true" : "false");
        ss << "}";
        if (++idx < overrides_.size()) ss << ",";
        ss << "\n";
    }
    ss << "  ]\n}\n";
    return writeTextAtomic(path, ss.str());
}

bool LibraryIndex::loadOverridesJson(const std::string& path) {
    std::string raw = readFileString(path);
    if (raw.empty()) return false;
    JsonCursor c { raw, 0 };
    if (!c.consume('{')) return false;

    std::unordered_map<std::string, SampleOverride> loaded;
    while (true) {
        std::string key;
        if (!c.parseString(key) || !c.consume(':')) break;
        if (key == "overrides" && c.consume('[')) {
            if (!c.consume(']')) {
                while (true) {
                    if (!c.consume('{')) break;
                    std::string id;
                    SampleOverride ov;
                    while (true) {
                        std::string fk;
                        if (!c.parseString(fk) || !c.consume(':')) break;
                        std::string sval, ntok;
                        bool bval = false;
                        if (fk == "id" && c.parseString(sval)) id = sval;
                        else if (fk == "author" && c.parseString(sval)) { ov.hasAuthor = true; ov.author = sval; }
                        else if (fk == "packName" && c.parseString(sval)) { ov.hasPackName = true; ov.packName = sval; }
                        else if (fk == "packType" && c.parseString(sval)) { ov.hasPackType = true; ov.packType = sval; }
                        else if (fk == "musicalKey" && c.parseString(sval)) { ov.hasMusicalKey = true; ov.musicalKey = sval; }
                        else if (fk == "subType" && c.parseString(sval)) { ov.hasSubType = true; ov.subType = sval; }
                        else if (fk == "form" && c.parseNumberToken(ntok)) {
                            ov.hasForm = true;
                            ov.form = static_cast<SampleForm>(std::stoi(ntok));
                        } else if (fk == "category" && c.parseNumberToken(ntok)) {
                            if (int ci = savedCategory(std::stoi(ntok)); ci >= 0) {
                                ov.hasCategory = true;
                                ov.category = static_cast<SampleCategory>(ci);
                            }
                        } else if (fk == "bpm" && c.parseNumberToken(ntok)) {
                            ov.hasBpm = true;
                            ov.bpm = std::stod(ntok);
                        } else if (fk == "favorite" && c.parseBool(bval)) {
                            ov.hasFavorite = true;
                            ov.favorite = bval;
                        } else {
                            c.skipValue();
                        }
                        if (!c.consume(',')) { c.consume('}'); break; }
                    }
                    if (!id.empty()) loaded[id] = ov;
                    if (!c.consume(',')) { c.consume(']'); break; }
                }
            }
        } else {
            c.skipValue();
        }
        if (!c.consume(',')) { c.consume('}'); break; }
    }

    overrides_ = std::move(loaded);
    reapplyOverrides();
    return true;
}

bool LibraryIndex::saveSourcesJson(const std::string& path) const {
    std::ostringstream ss;
    ss << "{\n  \"version\": 1,\n  \"sources\": [\n";
    for (std::size_t i = 0; i < sources_.size(); ++i) {
        const auto& s = sources_[i];
        ss << "    {\"path\":" << jsonEscape(s.path)
           << ",\"label\":" << jsonEscape(s.label)
           << ",\"enabled\":" << (s.enabled ? "true" : "false") << "}";
        if (i + 1 < sources_.size()) ss << ",";
        ss << "\n";
    }
    ss << "  ]\n}\n";
    return writeTextAtomic(path, ss.str());
}

bool LibraryIndex::loadSourcesJson(const std::string& path) {
    std::string raw = readFileString(path);
    if (raw.empty()) return false;
    JsonCursor c { raw, 0 };
    if (!c.consume('{')) return false;

    std::vector<SourceFolder> loaded;
    while (true) {
        std::string key;
        if (!c.parseString(key) || !c.consume(':')) break;
        if (key == "sources" && c.consume('[')) {
            if (!c.consume(']')) {
                while (true) {
                    if (!c.consume('{')) break;
                    SourceFolder s;
                    while (true) {
                        std::string fk;
                        if (!c.parseString(fk) || !c.consume(':')) break;
                        std::string sval;
                        bool bval = true;
                        if (fk == "path" && c.parseString(sval)) s.path = sval;
                        else if (fk == "label" && c.parseString(sval)) s.label = sval;
                        else if (fk == "enabled" && c.parseBool(bval)) s.enabled = bval;
                        else c.skipValue();
                        if (!c.consume(',')) { c.consume('}'); break; }
                    }
                    if (!s.path.empty()) loaded.push_back(std::move(s));
                    if (!c.consume(',')) { c.consume(']'); break; }
                }
            }
        } else {
            c.skipValue();
        }
        if (!c.consume(',')) { c.consume('}'); break; }
    }

    sources_ = std::move(loaded);
    return true;
}

} // namespace vaultz
