#include "TestHarness.h"
#include "AuditionEngine.h"
#include "AudioHeaderProbe.h"
#include "LibraryExporter.h"
#include "LibraryIndex.h"
#include "LibraryScanner.h"
#include "SampleClassifier.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

struct TempDirGuard {
    fs::path path;
    explicit TempDirGuard(const std::string& name) {
        path = fs::temp_directory_path() / ("vaultz_test_" + name);
        std::error_code ec;
        fs::remove_all(path, ec);
        fs::create_directories(path, ec);
    }
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

void writeLe16(std::vector<std::uint8_t>& v, std::uint16_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
}

void writeLe32(std::vector<std::uint8_t>& v, std::uint32_t x) {
    v.push_back(static_cast<std::uint8_t>(x & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 8) & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 16) & 0xFF));
    v.push_back(static_cast<std::uint8_t>((x >> 24) & 0xFF));
}

void writeTag(std::vector<std::uint8_t>& v, const char* s) {
    for (int i = 0; i < 4; ++i) v.push_back(static_cast<std::uint8_t>(s[i]));
}

void writeTestWav(const fs::path& filePath,
                  const std::vector<float>& mono,
                  int sampleRate = 48000,
                  const std::string& artist = {},
                  const std::string& product = {},
                  int acidLoop = -1,
                  float acidBpm = 126.0f) {
    std::error_code ec;
    fs::create_directories(filePath.parent_path(), ec);

    std::vector<std::uint8_t> body;
    writeTag(body, "WAVE");

    // fmt chunk
    writeTag(body, "fmt ");
    writeLe32(body, 16);
    writeLe16(body, 1); // PCM
    writeLe16(body, 1); // mono
    writeLe32(body, static_cast<std::uint32_t>(sampleRate));
    writeLe32(body, static_cast<std::uint32_t>(sampleRate * 2));
    writeLe16(body, 2);
    writeLe16(body, 16);

    // Optional LIST/INFO
    if (!artist.empty() || !product.empty()) {
        std::vector<std::uint8_t> info;
        writeTag(info, "INFO");
        auto pushInfo = [&](const char* tag, const std::string& val) {
            if (val.empty()) return;
            writeTag(info, tag);
            std::uint32_t sz = static_cast<std::uint32_t>(val.size() + 1);
            writeLe32(info, sz);
            for (char c : val) info.push_back(static_cast<std::uint8_t>(c));
            info.push_back(0);
            if (sz & 1u) info.push_back(0);
        };
        pushInfo("IART", artist);
        pushInfo("IPRD", product);
        writeTag(body, "LIST");
        writeLe32(body, static_cast<std::uint32_t>(info.size()));
        body.insert(body.end(), info.begin(), info.end());
    }

    // Optional ACID chunk (24 bytes total payload)
    if (acidLoop >= 0) {
        writeTag(body, "acid");
        writeLe32(body, 24);
        std::uint32_t flags = acidLoop == 0 ? 1u : 0u; // bit 0 = 1 -> one-shot, 0 -> loop
        writeLe32(body, flags);
        writeLe16(body, 60);
        writeLe16(body, 0);
        writeLe32(body, 0);
        writeLe32(body, 8);
        writeLe16(body, 4); // meter denom
        writeLe16(body, 4); // meter num
        std::uint32_t bpmBits = 0;
        std::memcpy(&bpmBits, &acidBpm, 4);
        writeLe32(body, bpmBits);
    }

    // data chunk
    writeTag(body, "data");
    std::uint32_t dataBytes = static_cast<std::uint32_t>(mono.size() * 2);
    writeLe32(body, dataBytes);
    for (float s : mono) {
        float cl = std::max(-1.0f, std::min(1.0f, s));
        std::int16_t pcm = static_cast<std::int16_t>(std::llround(cl * 32767.0f));
        writeLe16(body, static_cast<std::uint16_t>(pcm));
    }

    std::vector<std::uint8_t> riff;
    writeTag(riff, "RIFF");
    writeLe32(riff, static_cast<std::uint32_t>(body.size()));
    riff.insert(riff.end(), body.begin(), body.end());

    std::ofstream os(filePath, std::ios::binary | std::ios::trunc);
    os.write(reinterpret_cast<const char*>(riff.data()), static_cast<std::streamsize>(riff.size()));
}

bool hasSub(const vaultz::SampleRecord& r, const char* s) {
    return std::find(r.subTypes.begin(), r.subTypes.end(), s) != r.subTypes.end();
}

} // namespace

TEST(SpliceAndVendorPrefixClassification) {
    vaultz::HeaderInfo hdr;
    hdr.durationSec = 3.81;
    hdr.sampleRate = 48000;

    auto r1 = vaultz::classifySample(
        "/Users/test/Splice/Sounds/packs/Toolroom_Mark_Knight_House_Essentials/Drums/Drum_Loops/TR_MK_126_Top_Loop_01.wav",
        "/Users/test/Splice/Sounds", "Splice", false, hdr);
    CHECK(r1.author == "Toolroom");
    CHECK(r1.packName == "Mark Knight House Essentials");
    CHECK(r1.packType == "House");
    CHECK(r1.form == vaultz::SampleForm::Loop);
    CHECK(r1.category == vaultz::SampleCategory::Tops);
    CHECK(std::abs(r1.bpm - 126.0) < 0.1);

    hdr.durationSec = 0.38;
    auto r2 = vaultz::classifySample(
        "/Users/test/Splice/Sounds/packs/Sounds_of_KSHMR_Vol_4/Drums/Kicks/KSHMR_Kick_01_F.wav",
        "/Users/test/Splice/Sounds", "Splice", false, hdr);
    CHECK(r2.author == "KSHMR");
    CHECK(r2.packName == "Sounds of KSHMR Vol 4");
    CHECK(r2.form == vaultz::SampleForm::OneShot);
    CHECK(r2.category == vaultz::SampleCategory::Kicks);

    hdr.durationSec = 0.41;
    auto r3 = vaultz::classifySample(
        "/Users/test/Splice/Sounds/packs/Midnight_Tech_House/Hits/SM_Kick_126_Punch.wav",
        "/Users/test/Splice/Sounds", "Splice", false, hdr);
    CHECK(r3.author == "Sample Magic");
    CHECK(r3.packType == "Tech House");
    CHECK(r3.form == vaultz::SampleForm::OneShot); // Short duration guard overrides BPM number on kick one-shot
    CHECK(r3.category == vaultz::SampleCategory::Kicks);
}

TEST(ICloudDriveAndEvictedPlaceholderParsing) {
    std::string realName, realExt;
    CHECK(vaultz::parseICloudPlaceholder(".DECAP_808_Clean_Cm.wav.icloud", realName, realExt));
    CHECK(realName == "DECAP_808_Clean_Cm.wav");
    CHECK(realExt == ".wav");
    CHECK(!vaultz::parseICloudPlaceholder(".DS_Store", realName, realExt));
    CHECK(!vaultz::parseICloudPlaceholder(".notes.txt.icloud", realName, realExt));

    vaultz::HeaderInfo emptyHdr;
    auto r = vaultz::classifySample(
        "/Users/test/Library/Mobile Documents/com~apple~CloudDocs/Sample Packs/DECAP/Drums That Knock Vol. 9/One-Shots/808s/.DECAP_808_Clean_Cm.wav.icloud",
        "/Users/test/Library/Mobile Documents/com~apple~CloudDocs", "iCloud Drive", true, emptyHdr);
    CHECK(r.cloudOnly);
    CHECK(r.displayName == "DECAP_808_Clean_Cm");
    CHECK(r.extension == ".wav");
    CHECK(r.author == "DECAP");
    CHECK(r.packName == "Drums That Knock Vol. 9");
    CHECK(r.form == vaultz::SampleForm::OneShot);
    CHECK(r.category == vaultz::SampleCategory::Sub808);
    CHECK(r.musicalKey == "Cm");
}

TEST(WordBoundaryTokenizationSafety) {
    vaultz::HeaderInfo hdr;
    hdr.durationSec = 0.45;

    // `bottom` must NOT match `tom`; `what` must NOT match `hat`; `chord`/`chant` must NOT match `ch`
    auto bottom = vaultz::classifySample("/packs/KSHMR/Vol 4/bottom_fx_hit.wav", "/packs", "Test", false, hdr);
    CHECK(bottom.category != vaultz::SampleCategory::Toms);
    CHECK(bottom.category == vaultz::SampleCategory::FxRisers);

    auto what = vaultz::classifySample("/packs/KSHMR/Vol 4/what_vocal_shout.wav", "/packs", "Test", false, hdr);
    CHECK(what.category != vaultz::SampleCategory::Hats);
    CHECK(what.category == vaultz::SampleCategory::Vocals);

    auto chord = vaultz::classifySample("/packs/Sample Magic/Deep House/chord_stab_F#m.wav", "/packs", "Test", false, hdr);
    CHECK(chord.category != vaultz::SampleCategory::Hats);
    CHECK(chord.category == vaultz::SampleCategory::Synths);
    CHECK(chord.musicalKey == "F#m");

    auto bd = vaultz::classifySample("/packs/Riemann/Techno/bassdrum_01.wav", "/packs", "Test", false, hdr);
    CHECK(bd.category == vaultz::SampleCategory::Kicks);

    // Exact abbreviated token + trailing index must still match
    auto hh = vaultz::classifySample("/packs/Sample Magic/Tech House/ch04.wav", "/packs", "Test", false, hdr);
    CHECK(hh.category == vaultz::SampleCategory::Hats);
}

TEST(AllCategoriesAndPackRefinement) {
    vaultz::HeaderInfo hdr;
    hdr.durationSec = 0.4;
    auto clp = vaultz::classifySample("/src/ArtistA/PackA/One-Shots/handclap_02.wav", "/src", "Test", false, hdr);
    auto snr = vaultz::classifySample("/src/ArtistA/PackA/One-Shots/snare_05.wav", "/src", "Test", false, hdr);
    auto prc = vaultz::classifySample("/src/ArtistA/PackA/One-Shots/conga_hit_01.wav", "/src", "Test", false, hdr);
    auto cym = vaultz::classifySample("/src/ArtistA/PackA/One-Shots/crash_cymbal_01.wav", "/src", "Test", false, hdr);
    auto tom = vaultz::classifySample("/src/ArtistA/PackA/One-Shots/floor_tom_02.wav", "/src", "Test", false, hdr);
    auto inst = vaultz::classifySample("/src/ArtistA/PackA/Loops/piano_124bpm_Am.wav", "/src", "Test", false, hdr);
    CHECK(clp.category == vaultz::SampleCategory::Claps);
    CHECK(snr.category == vaultz::SampleCategory::Snares);
    CHECK(prc.category == vaultz::SampleCategory::Percussion);
    CHECK(cym.category == vaultz::SampleCategory::Percussion);
    CHECK(hasSub(cym, "Cymbals") && hasSub(cym, "Crashes"));
    CHECK(tom.category == vaultz::SampleCategory::Toms);
    CHECK(inst.category == vaultz::SampleCategory::Instruments);
    CHECK(inst.form == vaultz::SampleForm::Loop);

    // Pack metadata refinement unifies sparse files within same pack
    std::vector<vaultz::SampleRecord> batch;
    batch.push_back(vaultz::classifySample("/src/packs/PML_Melodic_Techno_Vol_2/Kicks/PML_Kick_01.wav", "/src", "Test", false, hdr));
    batch.push_back(vaultz::classifySample("/src/packs/PML_Melodic_Techno_Vol_2/Hats/Hat_01.wav", "/src", "Test", false, hdr));
    vaultz::refinePackMetadata(batch);
    CHECK(batch[0].author == "Production Music Live");
    CHECK(batch[1].author == "Production Music Live");
    CHECK(batch[0].packType == "Melodic Techno");
    CHECK(batch[1].packType == "Melodic Techno");
}

TEST(HeaderProbeAndAudioFeatureFallback) {
    TempDirGuard tmp("probe");
    const int sr = 48000;

    // 1. Synthesize a 0.35s 55 Hz kick WAV with generic filename `audio_001.wav` + RIFF INFO + ACID one-shot
    std::vector<float> kick(static_cast<std::size_t>(sr * 0.35), 0.0f);
    for (std::size_t i = 0; i < kick.size(); ++i) {
        double t = static_cast<double>(i) / sr;
        double f = 55.0 + 110.0 * std::exp(-t * 35.0);
        kick[i] = static_cast<float>(0.85 * std::exp(-t * 9.0) * std::sin(6.2831853 * f * t));
    }
    const fs::path kickPath = tmp.path / "MysteryPack" / "audio_001.wav";
    writeTestWav(kickPath, kick, sr, "TestMaker", "Club Kit", 0, 128.0f);

    auto hdrKick = vaultz::probeAudioHeader(kickPath.string());
    CHECK(hdrKick.sampleRate == sr);
    CHECK(hdrKick.numChannels == 1);
    CHECK(hdrKick.bitsPerSample == 16);
    CHECK(hdrKick.artist == "TestMaker");
    CHECK(hdrKick.product == "Club Kit");
    CHECK(hdrKick.acidLoopHint == 0);
    CHECK(std::abs(hdrKick.durationSec - 0.35) < 0.02);

    auto featKick = vaultz::extractFeaturesQuick(kickPath.string());
    CHECK(featKick.valid);
    CHECK(featKick.subRatio > 0.45f);
    auto rKick = vaultz::classifySample(kickPath.string(), tmp.path.string(), "Test", false, hdrKick, &featKick);
    CHECK(rKick.category == vaultz::SampleCategory::Kicks);
    CHECK(rKick.form == vaultz::SampleForm::OneShot);

    // 2. Synthesize a short bright high-hat WAV with generic filename `audio_002.wav`
    std::vector<float> hat(static_cast<std::size_t>(sr * 0.14), 0.0f);
    qt::Rng rng(99);
    float prev = 0.0f;
    for (std::size_t i = 0; i < hat.size(); ++i) {
        double t = static_cast<double>(i) / sr;
        float w = static_cast<float>(rng.bipolar());
        float hp = w - 0.95f * prev; // simple high-pass bright noise
        prev = w;
        hat[i] = static_cast<float>(0.6 * std::exp(-t * 28.0)) * hp;
    }
    const fs::path hatPath = tmp.path / "MysteryPack" / "audio_002.wav";
    writeTestWav(hatPath, hat, sr);
    auto hdrHat = vaultz::probeAudioHeader(hatPath.string());
    auto featHat = vaultz::extractFeaturesQuick(hatPath.string());
    auto rHat = vaultz::classifySample(hatPath.string(), tmp.path.string(), "Test", false, hdrHat, &featHat);
    CHECK(rHat.category == vaultz::SampleCategory::Hats);
}

TEST(LibraryIndexHierarchyOverridesAndJsonRoundTrip) {
    TempDirGuard tmp("index");

    vaultz::HeaderInfo hdr;
    hdr.durationSec = 0.4;
    std::vector<vaultz::SampleRecord> recs;
    recs.push_back(vaultz::classifySample("/root/KSHMR/Vol 4/One-Shots/Kicks/KSHMR_Kick_01.wav", "/root", "Splice", false, hdr));
    recs.push_back(vaultz::classifySample("/root/KSHMR/Vol 4/One-Shots/Snares/KSHMR_Snare_02.wav", "/root", "Splice", false, hdr));
    hdr.durationSec = 3.8;
    recs.push_back(vaultz::classifySample("/root/Toolroom/Tech House Vol 1/Loops/Tops/TR_126_Top_01.wav", "/root", "Splice", false, hdr));

    vaultz::LibraryIndex idx;
    idx.setSources({ { "/root", "Splice", true } });
    idx.setRecords(recs);

    CHECK(idx.totalCount() == 3);
    CHECK(idx.authorCount() == 2);
    CHECK(idx.packCount() == 2);

    vaultz::FilterState fs;
    CHECK(idx.authors(fs).size() == 3); // All + KSHMR + Toolroom
    fs.selectedAuthor = "KSHMR";
    CHECK(idx.packs(fs).size() == 2); // All + Vol 4
    CHECK(idx.forms(fs)[2].count == 2); // One-Shots == 2
    CHECK(idx.matchingIndices(fs).size() == 2);

    // Multi-token search
    vaultz::FilterState searchFs;
    searchFs.searchQuery = "126 top";
    auto sHits = idx.matchingIndices(searchFs);
    CHECK(sHits.size() == 1);
    CHECK(idx.records()[static_cast<std::size_t>(sHits[0])].author == "Toolroom");

    // Favorite & Sample Override persistence
    const std::string kickId = recs[0].id;
    CHECK(idx.toggleFavorite(kickId));
    vaultz::SampleOverride ov;
    ov.hasCategory = true;
    ov.category = vaultz::SampleCategory::Sub808;
    idx.setSampleOverride(kickId, ov);
    CHECK(idx.findById(kickId)->category == vaultz::SampleCategory::Sub808);
    CHECK(idx.findById(kickId)->favorite == true);

    const std::string libPath = (tmp.path / "library.json").string();
    const std::string ovPath = (tmp.path / "overrides.json").string();
    const std::string srcPath = (tmp.path / "sources.json").string();
    CHECK(idx.saveLibraryJson(libPath));
    CHECK(idx.saveOverridesJson(ovPath));
    CHECK(idx.saveSourcesJson(srcPath));

    vaultz::LibraryIndex idx2;
    CHECK(idx2.loadSourcesJson(srcPath));
    CHECK(idx2.loadOverridesJson(ovPath));
    CHECK(idx2.loadLibraryJson(libPath));
    CHECK(idx2.sources().size() == 1);
    CHECK(idx2.totalCount() == 3);
    CHECK(idx2.findById(kickId)->category == vaultz::SampleCategory::Sub808);
    CHECK(idx2.findById(kickId)->favorite == true);
}

TEST(ScannerIncrementalCacheAndExporterNonDestructive) {
    TempDirGuard tmp("scan_export");
    const fs::path srcDir = tmp.path / "Src";
    const fs::path destDir = tmp.path / "Exported";

    std::vector<float> pulse(24000, 0.0f);
    for (int i = 0; i < 4000; ++i) pulse[static_cast<std::size_t>(i)] = 0.5f * std::sin(0.05f * i);

    const fs::path p1 = srcDir / "KSHMR" / "Vol 4" / "One-Shots" / "Kicks" / "KSHMR_Kick_01.wav";
    const fs::path p2 = srcDir / "Toolroom" / "Tech House Essentials" / "Loops" / "Tops" / "TR_126_Top_01.wav";
    const fs::path pCloud = srcDir / "DECAP" / "Knocks" / "Snares" / ".DECAP_Snare_01.wav.icloud";
    const fs::path pJunk1 = srcDir / ".DS_Store";
    const fs::path pJunk2 = srcDir / "KSHMR" / "Vol 4" / "._KSHMR_Kick_01.wav";
    const fs::path pJunk3 = srcDir / "KSHMR" / "Vol 4" / "KSHMR_Kick_01.wav.asd";

    writeTestWav(p1, pulse, 48000);
    writeTestWav(p2, std::vector<float>(96000, 0.2f), 48000);
    {
        std::error_code ec;
        fs::create_directories(pCloud.parent_path(), ec);
        std::ofstream os(pCloud, std::ios::binary); os << "icloud-placeholder";
        std::ofstream j1(pJunk1, std::ios::binary); j1 << "ds";
        std::ofstream j2(pJunk2, std::ios::binary); j2 << "appledouble";
        std::ofstream j3(pJunk3, std::ios::binary); j3 << "ableton-asd";
    }

    std::vector<vaultz::SourceFolder> srcs { { srcDir.string(), "TestSrc", true } };
    std::atomic<bool> cancel { false };

    auto res1 = vaultz::LibraryScanner::scan(srcs, nullptr, cancel);
    CHECK(!res1.cancelled);
    CHECK(res1.totalScanned == 3);
    CHECK(res1.newlyProbed == 3);
    CHECK(res1.cloudPlaceholders == 1);

    // Second scan using cache hits 100% cache reuse
    vaultz::LibraryIndex cacheIdx;
    cacheIdx.setRecords(res1.records);
    auto res2 = vaultz::LibraryScanner::scan(srcs, &cacheIdx, cancel);
    CHECK(res2.totalScanned == 3);
    CHECK(res2.cacheHits == 3);
    CHECK(res2.newlyProbed == 0);

    // Non-destructive organized export
    auto stats = vaultz::LibraryExporter::exportOrganized(
        res1.records, destDir.string(),
        vaultz::ExportLayout::AuthorPackBracketType,
        vaultz::ExportMode::CopyOnly, cancel);
    CHECK(!stats.cancelled);
    CHECK(stats.copied == 2);
    CHECK(stats.skippedCloudOnly == 1);
    CHECK(stats.failed == 0);

    // Original source files remain completely intact
    CHECK(fs::exists(p1));
    CHECK(fs::exists(p2));
    CHECK(fs::exists(pCloud));

    const std::size_t kick = static_cast<std::size_t>(std::find_if(res1.records.begin(), res1.records.end(), [](const vaultz::SampleRecord& r) {
        return r.category == vaultz::SampleCategory::Kicks; }) - res1.records.begin());
    // A library sorted by an older version is sorted again instead of reused
    CHECK(!cacheIdx.needsResort());
    cacheIdx.mutableRecords()[0].classifierVersion = 0;
    CHECK(cacheIdx.needsResort());
    CHECK(vaultz::LibraryScanner::scan(srcs, &cacheIdx, cancel).newlyProbed == 1);

    // Organized folder hierarchy exists at exact expected structure
    CHECK(fs::exists(destDir / "KSHMR" / "Vol 4" / "One-Shots" / "Kicks" / res1.records[kick].subTypes[0] / "KSHMR_Kick_01.wav"));
    CHECK(fs::exists(destDir / "Toolroom" / "Tech House Essentials [Tech House]" / "Loops" / "Tops" / "Stripped" / "TR_126_Top_01.wav"));
}

TEST(ExporterPreservesEqualSizeCollisionsAndRecognisesRepeatedCopies) {
    using namespace vaultz;
    TempDirGuard tmp("export_collision");
    SampleRecord a;
    a.displayName = "Kick";
    a.extension = ".wav";
    auto b = a;
    a.filePath = (tmp.path / "a.wav").string();
    b.filePath = (tmp.path / "b.wav").string();
    std::ofstream(a.filePath) << "AAAA";
    std::ofstream(b.filePath) << "BBBB";
    std::atomic<bool> cancel {false};
    constexpr auto layout = ExportLayout::AuthorPackBracketType;
    for (auto mode : { ExportMode::CopyOnly, ExportMode::HardlinkOrCopy }) {
        const auto dir = tmp.path / (mode == ExportMode::CopyOnly ? "copies" : "links");
        const auto file = dir / LibraryExporter::relativeTargetPath(a, layout);
        const auto other = file.parent_path() / "Kick_2.wav";
        const auto first = LibraryExporter::exportOrganized({a, b}, dir.string(), layout, mode, cancel);
        CHECK(first.copied + first.hardlinked == 2);
        CHECK(first.failed == 0 && first.skippedExisting == 0);
        const auto again = LibraryExporter::exportOrganized({b, a}, dir.string(), layout, mode, cancel);
        CHECK(again.skippedExisting == 2 && again.failed == 0);
        std::string original, second;
        std::ifstream(file) >> original;
        std::ifstream(other) >> second;
        CHECK(original == "AAAA" && second == "BBBB");

        // A second instance may choose the same name before the first publishes it.
        for (int i = 0; i < 8; ++i) {
            const auto race = dir / std::to_string(i);
            const auto save = [&](const SampleRecord& r) {
                return LibraryExporter::exportOrganized({r}, race.string(), layout, mode, cancel);
            };
            ExportStats left;
            std::thread writer([&] { left = save(a); });
            const auto right = save(b);
            writer.join();
            CHECK(left.failed == 0 && right.failed == 0);
            const auto path = race / LibraryExporter::relativeTargetPath(a, layout);
            std::string x, y;
            std::ifstream(path) >> x;
            std::ifstream(path.parent_path() / "Kick_2.wav") >> y;
            CHECK((x == "AAAA" && y == "BBBB") || (x == "BBBB" && y == "AAAA"));
        }
    }
}

TEST(SubTypesFromNames) {
    vaultz::HeaderInfo hdr;
    const auto at = [&](const std::string& path, bool cloud = false) { return vaultz::classifySample("/src/" + path, "/src", "T", cloud, hdr); };
    using Cat = vaultz::SampleCategory;

    // file name first, then the folders above it; the same for loops
    CHECK(hasSub(at("A/P/Claps/Wide_Clap_01.wav"), "Wide"));
    CHECK(hasSub(at("A/P/Kicks/Kick Punchy 02.wav"), "Punchy"));
    CHECK(hasSub(at("A/P/Open Hats/Hat Loop 03 - 128BPM.wav"), "Open Hats"));
    CHECK(hasSub(at("A/P/Hats/CH04.wav"), "Closed Hats"));
    for (auto [file, sub] : { std::pair { "Tambourine Loop 1", "Tambourines" }, { "Cowbell_3", "Cowbells" }, { "Ride 2", "Cymbals" }, { "Rimshot 4", "Rim Shots" } }) {
        const auto r = at(std::string("A/P/Perc/") + file + ".wav");
        CHECK(r.category == Cat::Percussion);
        CHECK(hasSub(r, sub));
    }

    // risers and downers are told apart and never mixed up with the sound they are made of
    const auto up = at("A/P/FX/Sub Riser 4bar.wav"), down = at("A/P/FX/Downlifter 2.wav");
    CHECK(up.category == Cat::FxRisers && hasSub(up, "Risers") && !hasSub(up, "Downers"));
    CHECK(down.category == Cat::FxRisers && hasSub(down, "Downers") && !hasSub(down, "Risers"));

    // a pack called "Kick & Bass" does not make its vocals kicks, and a finished track is not a drum loop
    CHECK(at("KICK & BASS VOL.1/Vocals/Kick & Bass Vol.1 - Vox 03.wav").category == Cat::Vocals);
    const auto track = at("music/Dame - The Break (Extended Mix).wav");
    CHECK(track.category == Cat::Other && hasSub(track, "Full Tracks"));

    // nothing to go on
    CHECK(at("A/P/Claps/Clap 17.wav", true).subTypes == std::vector<std::string> { "Not Downloaded" });
    CHECK(at("A/P/Claps/Clap 17.wav").subTypes == std::vector<std::string> { "Unsorted" });
}

TEST(SubTypesFromAudio) {
    TempDirGuard tmp("subaudio");
    const int sr = 48000;
    qt::Rng rng(7);
    const auto tone = [&](double seconds, auto fn) {
        std::vector<float> v(static_cast<std::size_t>(sr * seconds));
        for (std::size_t i = 0; i < v.size(); ++i) v[i] = static_cast<float>(fn(static_cast<double>(i) / sr));
        return v;
    };
    writeTestWav(tmp.path / "P" / "Hats" / "Hat 1.wav", tone(0.3, [&](double t) { return 0.6 * std::exp(-t * 60.0) * rng.bipolar(); }));
    writeTestWav(tmp.path / "P" / "Hats" / "Hat 2.wav", tone(1.0, [&](double t) { return 0.6 * std::exp(-t * 4.0) * rng.bipolar(); }));
    writeTestWav(tmp.path / "P" / "FX" / "FX 1.wav", tone(6.0, [&](double t) { return 0.1 * t * rng.bipolar(); }));
    writeTestWav(tmp.path / "P" / "FX" / "FX 2.wav", tone(6.0, [&](double t) { return 0.1 * (6.0 - t) * rng.bipolar(); }));

    std::atomic<bool> cancel { false };
    const auto res = vaultz::LibraryScanner::scan({ { tmp.path.string(), "T", true } }, nullptr, cancel);
    CHECK(res.records.size() == 4);
    for (const auto& r : res.records) {
        CHECK(hasSub(r, "Mono"));
        CHECK(hasSub(r, r.displayName == "Hat 1" ? "Closed Hats" : r.displayName == "Hat 2" ? "Open Hats" : r.displayName == "FX 1" ? "Risers" : "Downers"));
    }

    // AIFF is read too: 16-bit big-endian stereo, right channel inverted
    std::vector<std::uint8_t> aiff;
    const auto be = [&](std::uint32_t x, int bytes) { for (int b = bytes - 1; b >= 0; --b) aiff.push_back(static_cast<std::uint8_t>(x >> (8 * b))); };
    const std::uint32_t frames = 4800;
    writeTag(aiff, "FORM"); be(4 + 26 + 16 + frames * 4, 4); writeTag(aiff, "AIFF");
    writeTag(aiff, "COMM"); be(18, 4); be(2, 2); be(frames, 4); be(16, 2);
    for (std::uint8_t b : { 0x40, 0x0E, 0xBB, 0x80, 0, 0, 0, 0, 0, 0 }) aiff.push_back(b); // 48000 as an 80-bit float
    writeTag(aiff, "SSND"); be(8 + frames * 4, 4); be(0, 4); be(0, 4);
    for (std::uint32_t i = 0; i < frames; ++i) {
        const int v = static_cast<int>(12000.0 * std::sin(0.05 * i));
        be(static_cast<std::uint16_t>(v), 2); be(static_cast<std::uint16_t>(-v / 2), 2);
    }
    const fs::path path = tmp.path / "x.aif";
    { std::ofstream os(path, std::ios::binary); os.write(reinterpret_cast<const char*>(aiff.data()), static_cast<std::streamsize>(aiff.size())); }
    const auto f = vaultz::extractFeaturesQuick(path.string());
    CHECK(f.valid && std::abs(f.durationSec - 0.1) < 1e-3);
    CHECK(std::abs(f.sideRatio - 0.9f) < 0.01f);
}

TEST(SubTypeFilterOverrideAndRoundTrip) {
    TempDirGuard tmp("subindex");
    vaultz::HeaderInfo hdr;
    hdr.numChannels = 1;
    std::vector<vaultz::SampleRecord> recs;
    for (const char* n : { "Thin Clap 1", "Flat Clap 2", "Punchy Kick 1" })
        recs.push_back(vaultz::classifySample(std::string("/root/A/P/One-Shots/") + n + ".wav", "/root", "S", false, hdr));
    vaultz::LibraryIndex idx;
    idx.setRecords(recs);

    vaultz::FilterState fs;
    fs.categoryFilter = static_cast<int>(vaultz::SampleCategory::Claps);
    const auto subs = idx.subTypes(fs);
    CHECK(subs.size() == 4 && subs[0].count == 2); // All, Thin, Flat, Mono
    CHECK(subs[1].name == "Thin" && subs[2].name == "Flat" && subs[3].name == "Mono" && subs[3].count == 2);
    fs.subTypeFilter = "Thin";
    CHECK(idx.matchingIndices(fs).size() == 1);

    // a subtype set by hand keeps the width; changing the type drops subtypes of the old one
    vaultz::SampleOverride ov;
    ov.hasSubType = true;
    ov.subType = "Fat";
    idx.setSampleOverride(recs[0].id, ov);
    CHECK((idx.findById(recs[0].id)->subTypes == std::vector<std::string> { "Fat", "Mono" }));
    vaultz::SampleOverride toSnare;
    toSnare.hasCategory = true;
    toSnare.category = vaultz::SampleCategory::Snares;
    idx.setSampleOverride(recs[1].id, toSnare);
    CHECK(!hasSub(*idx.findById(recs[1].id), "Flat"));

    const std::string lib = (tmp.path / "library.json").string(), ovs = (tmp.path / "overrides.json").string();
    CHECK(idx.saveLibraryJson(lib) && idx.saveOverridesJson(ovs));
    vaultz::LibraryIndex back;
    CHECK(back.loadOverridesJson(ovs) && back.loadLibraryJson(lib));
    CHECK(back.findById(recs[0].id)->subTypes == idx.findById(recs[0].id)->subTypes);
    CHECK(back.findById(recs[2].id)->subTypes == recs[2].subTypes);
    CHECK(!back.needsResort());

    // a file from 2.0.8: no subtypes yet, and Cymbals (5) was its own type
    { std::ofstream os(lib); os << R"({"version":1,"records":[{"id":"a","filePath":"/x/Ride.wav","form":0,"category":5,"bpm":0}]})"; }
    vaultz::LibraryIndex old;
    CHECK(old.loadLibraryJson(lib));
    CHECK(old.needsResort());
    CHECK(old.findById("a")->category == vaultz::SampleCategory::Percussion);
}

TEST(AuditionEnginePassthroughTempoSyncAndBypass) {
    vaultz::AuditionEngine eng;
    eng.prepare(48000.0, 512);

    vaultz::AuditionClip clip;
    clip.sampleRate = 48000.0;
    clip.detectedBpm = 120.0;
    clip.isLoop = true;
    clip.L.assign(24000, 0.5f);
    clip.R.assign(24000, -0.5f);

    eng.setClip(std::make_shared<vaultz::AuditionClip>(std::move(clip)), true);

    std::vector<float> outL(512, 0.1f), outR(512, -0.1f);
    vaultz::AuditionEngine::PlayParams p;
    p.bypassed = false;
    p.tempoSync = true;
    p.targetBpm = 128.0;
    p.auditionGainDb = 0.0f;
    p.outputGainDb = 0.0f;

    eng.process(outL.data(), outR.data(), 512, p);
    CHECK(eng.isPlaying());
    // Passthrough + audition output mixed cleanly
    CHECK(outL[250] > 0.25f);
    CHECK(outR[250] < -0.25f);

    // Bypass preserves passthrough strictly untouched
    std::vector<float> bypL(512, 0.123f), bypR(512, -0.456f);
    p.bypassed = true;
    eng.process(bypL.data(), bypR.data(), 512, p);
    CHECK(!eng.isPlaying());
    CHECK(std::abs(bypL[100] - 0.123f) < 1e-6f);
    CHECK(std::abs(bypR[100] + 0.456f) < 1e-6f);
}

// A replaced clip may only be freed once the audio thread has switched away from it, however
// long the host waits between blocks.
TEST(AuditionEngineKeepsOnlyActiveAndNewestPendingClipWhileSuspended) {
    vaultz::AuditionEngine eng;
    eng.prepare(48000.0, 64);
    auto publish = [&](bool play) {
        auto clip = std::make_shared<vaultz::AuditionClip>();
        clip->L.assign(4800, 0.5f);
        eng.setClip(clip, play);
        return std::weak_ptr<vaultz::AuditionClip>(clip);
    };
    std::vector<float> l(64, 0.0f), r(64, 0.0f);
    vaultz::AuditionEngine::PlayParams p;
    auto active = publish(true);
    eng.process(l.data(), r.data(), 64, p);
    CHECK(eng.isPlaying());

    auto pending = publish(true);
    for (int i = 0; i < 100; ++i) {
        auto next = publish(false);
        CHECK(pending.expired() && !active.expired());
        pending = next;
    }
    eng.process(l.data(), r.data(), 64, p);
    CHECK(!eng.isPlaying()); // newest start flag followed the newest clip
    CHECK(!active.expired()); // no destruction on the audio thread
    eng.setClip(nullptr, false);
    CHECK(active.expired() && !pending.expired());
    eng.process(l.data(), r.data(), 64, p);
    eng.setClip(nullptr, false);
    CHECK(pending.expired());
}
