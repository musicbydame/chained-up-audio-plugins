#include "SeizmicFavorites.h"

#include <cmath>

namespace seizmic {

namespace {
bool nearlyEqual(float a, float b) { return std::abs(a - b) < 0.015f; }

bool keptEqual(const std::vector<KeptNote>& a, const std::vector<KeptNote>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].step != b[i].step || a[i].midi != b[i].midi || a[i].slide != b[i].slide
            || a[i].suppressed != b[i].suppressed || a[i].customLength != b[i].customLength)
            return false;
        if (a[i].customLength && std::abs(a[i].lengthBeats - b[i].lengthBeats) > 0.01)
            return false;
    }
    return true;
}
} // namespace

bool FavoriteEntry::matchesSignature(const GenParams& p, const std::vector<KeptNote>& kept) const {
    return styleId == juce::String(styleInfo(p.style).id)
        && seed == p.clampedSeed()
        && key == wrap12(p.key)
        && scaleId == juce::String(seizmic::scaleId(p.scale))
        && octaveIndex == std::clamp(p.octaveIndex, 0, 2)
        && rangeOctaves == std::clamp(p.rangeOctaves, 1, 3)
        && bars == p.clampedBars()
        && nearlyEqual(density, p.density)
        && nearlyEqual(length, p.length)
        && nearlyEqual(slide, p.slide)
        && nearlyEqual(swing, p.swing)
        && fromMidi == p.fromMidi
        && (!fromMidi || nearlyEqual(vary, p.vary))
        && keptEqual(keptNotes, kept);
}

juce::File FavoritesStore::storeFile() {
    auto base = juce::File::getSpecialLocation(juce::File::userApplicationDataDirectory);
#if JUCE_MAC
    base = base.getChildFile("Application Support");
#endif
    return base.getChildFile("Chained Up Audio").getChildFile("SEIZMIC").getChildFile("favorites.json");
}

juce::String FavoritesStore::serializeKeptNotes(const std::vector<KeptNote>& kept) {
    juce::String out;
    for (const auto& k : kept) {
        if (out.isNotEmpty()) out << ";";
        out << k.step << "," << k.midi << "," << juce::String(k.lengthBeats, 4) << ","
            << juce::String(k.velocity, 3) << "," << (k.slide ? 1 : 0) << ","
            << (k.customLength ? 1 : 0) << "," << (k.suppressed ? 1 : 0);
    }
    return out;
}

std::vector<KeptNote> FavoritesStore::deserializeKeptNotes(const juce::String& text) {
    std::vector<KeptNote> out;
    if (text.trim().isEmpty()) return out;
    juce::StringArray tokens;
    tokens.addTokens(text, ";", "");
    for (const auto& tok : tokens) {
        juce::StringArray parts;
        parts.addTokens(tok, ",", "");
        if (parts.size() < 7) continue;
        KeptNote k;
        k.step = juce::jlimit(0, 63, parts[0].getIntValue());
        k.midi = juce::jlimit(0, 127, parts[1].getIntValue());
        k.lengthBeats = juce::jlimit(0.05, 4.0, parts[2].getDoubleValue());
        k.velocity = juce::jlimit(0.05f, 1.0f, parts[3].getFloatValue());
        k.slide = parts[4].getIntValue() != 0;
        k.customLength = parts[5].getIntValue() != 0;
        k.suppressed = parts[6].getIntValue() != 0;
        out.push_back(k);
    }
    return out;
}

FavoritesStore::FavoritesStore() {
    reload();
}

void FavoritesStore::reload() {
    items.clear();
    const auto f = storeFile();
    if (!f.existsAsFile()) return;
    const auto parsed = juce::JSON::parse(f);
    auto* arr = parsed.getArray();
    if (arr == nullptr) return;
    for (const auto& v : *arr) {
        auto* obj = v.getDynamicObject();
        if (obj == nullptr) continue;
        FavoriteEntry e;
        e.id = obj->getProperty("id").toString();
        e.name = obj->getProperty("name").toString();
        e.styleId = obj->getProperty("style").toString();
        e.seed = (uint32_t) juce::jlimit(1, 999999, (int) obj->getProperty("seed"));
        e.key = wrap12((int) obj->getProperty("key"));
        e.scaleId = obj->getProperty("scale").toString();
        e.octaveIndex = juce::jlimit(0, 2, (int) obj->getProperty("octave"));
        e.rangeOctaves = juce::jlimit(1, 3, (int) obj->getProperty("range"));
        e.bars = (int) obj->getProperty("bars");
        if (e.bars != 1 && e.bars != 2 && e.bars != 4) e.bars = 2;
        e.density = juce::jlimit(0.0f, 1.0f, (float) (double) obj->getProperty("density"));
        e.length = juce::jlimit(0.0f, 1.0f, (float) (double) obj->getProperty("length"));
        e.slide = juce::jlimit(0.0f, 1.0f, (float) (double) obj->getProperty("slide"));
        e.swing = juce::jlimit(0.0f, 1.0f, (float) (double) obj->getProperty("swing"));
        e.fromMidi = (bool) obj->getProperty("fromMidi");
        e.vary = juce::jlimit(0.0f, 1.0f, (float) (double) obj->getProperty("vary"));
        e.keptNotes = deserializeKeptNotes(obj->getProperty("kept").toString());
        if (e.name.isEmpty())
            e.name = juce::String(styleInfo(styleFromId(e.styleId.toStdString())).shortName) + " #" + juce::String(e.seed);
        items.push_back(std::move(e));
    }
}

bool FavoritesStore::save() const {
    const auto f = storeFile();
    if (!f.getParentDirectory().createDirectory()) return false;
    juce::Array<juce::var> arr;
    for (const auto& e : items) {
        auto* obj = new juce::DynamicObject();
        obj->setProperty("id", e.id);
        obj->setProperty("name", e.name);
        obj->setProperty("style", e.styleId);
        obj->setProperty("seed", (int) e.seed);
        obj->setProperty("key", e.key);
        obj->setProperty("scale", e.scaleId);
        obj->setProperty("octave", e.octaveIndex);
        obj->setProperty("range", e.rangeOctaves);
        obj->setProperty("bars", e.bars);
        obj->setProperty("density", (double) e.density);
        obj->setProperty("length", (double) e.length);
        obj->setProperty("slide", (double) e.slide);
        obj->setProperty("swing", (double) e.swing);
        obj->setProperty("fromMidi", e.fromMidi);
        obj->setProperty("vary", (double) e.vary);
        obj->setProperty("kept", serializeKeptNotes(e.keptNotes));
        arr.add(juce::var(obj));
    }
    const auto json = juce::JSON::toString(juce::var(arr), false);
    return f.replaceWithText(json);
}

int FavoritesStore::findMatchingIndex(const GenParams& p, const std::vector<KeptNote>& kept) const {
    for (int i = 0; i < (int) items.size(); ++i)
        if (items[(size_t) i].matchesSignature(p, kept)) return i;
    return -1;
}

bool FavoritesStore::isStarred(const GenParams& p, const std::vector<KeptNote>& kept) const {
    return findMatchingIndex(p, kept) >= 0;
}

bool FavoritesStore::toggleStar(const GenParams& p, const std::vector<KeptNote>& kept) {
    const int idx = findMatchingIndex(p, kept);
    if (idx >= 0) {
        items.erase(items.begin() + idx);
        save();
        return false;
    }
    FavoriteEntry e;
    e.id = juce::Uuid().toString();
    e.styleId = styleInfo(p.style).id;
    e.seed = p.clampedSeed();
    e.key = wrap12(p.key);
    e.scaleId = seizmic::scaleId(p.scale);
    e.octaveIndex = std::clamp(p.octaveIndex, 0, 2);
    e.rangeOctaves = std::clamp(p.rangeOctaves, 1, 3);
    e.bars = p.clampedBars();
    e.density = p.density;
    e.length = p.length;
    e.slide = p.slide;
    e.swing = p.swing;
    e.fromMidi = p.fromMidi;
    e.vary = p.vary;
    e.keptNotes = kept;
    e.name = juce::String(styleInfo(p.style).shortName) + "  "
           + juce::String(keyName(e.key)) + " " + juce::String(scaleDef(p.scale).shortName)
           + "  #" + juce::String(e.seed);
    items.insert(items.begin(), std::move(e));
    if (items.size() > 64) items.resize(64);
    save();
    return true;
}

bool FavoritesStore::removeAt(int index) {
    if (index < 0 || index >= (int) items.size()) return false;
    items.erase(items.begin() + index);
    return save();
}

} // namespace seizmic
