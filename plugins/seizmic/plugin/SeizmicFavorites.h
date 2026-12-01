#pragma once
// Per-machine JSON favorites store for SEIZMIC & SEIZMIC FX.
// Stored at ~/Library/Application Support/Chained Up Audio/SEIZMIC/favorites.json on macOS.
// Accessed exclusively from the JUCE message thread.

#include "Pattern.h"

#include <juce_core/juce_core.h>

#include <vector>

namespace seizmic {

struct FavoriteEntry {
    juce::String id;           // Unique stable identifier
    juce::String name;         // Human-readable label, e.g. "TECH HOUSE · F Minor · #482913"
    juce::String styleId;      // Stable style ID ("tech_house", etc.)
    uint32_t seed = 482913;
    int key = 0;
    juce::String scaleId = "minor";
    int octaveIndex = 1;       // 0=C1, 1=C2, 2=C3
    int rangeOctaves = 2;      // 1..3
    int bars = 2;              // 1, 2, 4
    float density = 0.50f;
    float length = 0.35f;
    float slide = 0.25f;
    float swing = 0.0f;
    bool fromMidi = false;
    float vary = 0.35f;
    std::vector<KeptNote> keptNotes;

    bool matchesSignature(const GenParams& p, const std::vector<KeptNote>& kept) const;
};

class FavoritesStore {
public:
    FavoritesStore();

    void reload();
    bool save() const;

    const std::vector<FavoriteEntry>& entries() const { return items; }
    bool isStarred(const GenParams& p, const std::vector<KeptNote>& kept) const;
    int findMatchingIndex(const GenParams& p, const std::vector<KeptNote>& kept) const;

    // Toggles favorite status for the supplied state; returns true if now starred.
    bool toggleStar(const GenParams& p, const std::vector<KeptNote>& kept);
    bool removeAt(int index);

    static juce::File storeFile();
    static juce::String serializeKeptNotes(const std::vector<KeptNote>& kept);
    static std::vector<KeptNote> deserializeKeptNotes(const juce::String& text);

private:
    std::vector<FavoriteEntry> items;
};

} // namespace seizmic
