#pragma once

#include "SampleTypes.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace vaultz {

struct FilterState {
    std::string searchQuery;
    std::string selectedAuthor;   // empty = All Authors
    std::string selectedPack;     // empty = All Packs
    std::string selectedPackType; // empty = All Pack Types
    int formFilter = -1;          // -1 = All, 0 = One-Shots, 1 = Loops
    int categoryFilter = -1;      // -1 = All, >=0 = SampleCategory enum index
    std::string subTypeFilter;    // empty = All Subtypes
    std::string keyFilter;        // empty = All Keys
    int bpmRangeIdx = 0;          // 0=All, 1=<100, 2=100-120, 3=120-132, 4=132-150, 5=150+
    bool favoritesOnly = false;
    bool hideCloudOnly = false;
    SortBy sortBy = SortBy::Name;
    bool sortAscending = true;
};

struct FacetItem {
    std::string name;
    std::string detail; // e.g., Pack Type for packs, or short hint
    int count = 0;
    int enumId = -1;
};

class LibraryIndex {
public:
    void clear();
    void setRecords(std::vector<SampleRecord> records);
    const std::vector<SampleRecord>& records() const { return records_; }
    std::vector<SampleRecord>& mutableRecords() { return records_; }

    const SampleRecord* findById(const std::string& id) const;
    int indexById(const std::string& id) const;

    // ---- Source folders ----
    void setSources(std::vector<SourceFolder> sources);
    const std::vector<SourceFolder>& sources() const { return sources_; }
    bool addSource(const SourceFolder& s);
    void removeSource(std::size_t index);

    // ---- Faceted hierarchy queries ----
    std::vector<FacetItem> authors(const FilterState& state) const;
    std::vector<FacetItem> packs(const FilterState& state) const;
    std::vector<FacetItem> forms(const FilterState& state) const;
    std::vector<FacetItem> categories(const FilterState& state) const;
    std::vector<FacetItem> subTypes(const FilterState& state) const;
    std::vector<int> matchingIndices(const FilterState& state, bool sorted = true) const;

    // ---- Global summaries for filter dropdowns ----
    std::vector<std::string> uniquePackTypes() const;
    std::vector<std::string> uniqueKeys() const;
    int totalCount() const { return static_cast<int>(records_.size()); }
    int authorCount() const;
    int packCount() const;
    int loopCount() const;
    int oneShotCount() const;
    int cloudOnlyCount() const;
    bool needsResort() const; // some records were classified by an older version

    // ---- User metadata overrides & favorites ----
    void setSampleOverride(const std::string& sampleId, const SampleOverride& ov);
    void setPackOverride(const std::string& oldAuthor,
                         const std::string& oldPack,
                         const std::string& newAuthor,
                         const std::string& newPack,
                         const std::string& newPackType);
    bool toggleFavorite(const std::string& sampleId);
    void reapplyOverrides();

    const std::unordered_map<std::string, SampleOverride>& overrides() const { return overrides_; }

    // ---- Persistence (pure C++ atomic JSON files) ----
    bool saveLibraryJson(const std::string& path) const;
    bool loadLibraryJson(const std::string& path);
    bool saveOverridesJson(const std::string& path) const;
    bool loadOverridesJson(const std::string& path);
    bool saveSourcesJson(const std::string& path) const;
    bool loadSourcesJson(const std::string& path);

private:
    bool matchesCommonFilters(const SampleRecord& r, const FilterState& s) const;
    void applyOverrideToRecord(SampleRecord& r, const SampleOverride& ov);

    std::vector<SampleRecord> records_;
    std::unordered_map<std::string, int> idToIndex_;
    std::unordered_map<std::string, SampleOverride> overrides_;
    std::vector<SourceFolder> sources_;
};

} // namespace vaultz
