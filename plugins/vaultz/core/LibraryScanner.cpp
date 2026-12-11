#include "LibraryScanner.h"
#include "AudioHeaderProbe.h"
#include "SampleClassifier.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <filesystem>
#include <unordered_map>
#include <unordered_set>

#if defined(__APPLE__)
#include <sys/stat.h>
#endif

namespace fs = std::filesystem;

namespace vaultz {
namespace {

std::string toLower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool shouldSkipDirectory(const std::string& name) {
    if (name.empty()) return true;
    if (name[0] == '.' && name != "." && name != "..") return true;
    std::string low = toLower(name);
    return low == "__macosx" || low == ".trash" || low == ".git" || low == "node_modules";
}

bool shouldSkipFileName(const std::string& name) {
    if (name.empty()) return true;
    std::string low = toLower(name);
    if (low == ".ds_store" || low.rfind("._", 0) == 0) return true;
    if (low.size() >= 4 && low.compare(low.size() - 4, 4, ".asd") == 0) return true;
    if (low.size() >= 9 && low.compare(low.size() - 9, 9, ".reapeaks") == 0) return true;
    if (low.size() >= 4 && low.compare(low.size() - 4, 4, ".pkf") == 0) return true;
    return false;
}

std::int64_t toEpochMs(fs::file_time_type ftime) {
    auto sctp = std::chrono::time_point_cast<std::chrono::system_clock::duration>(
        ftime - fs::file_time_type::clock::now() + std::chrono::system_clock::now());
    return std::chrono::duration_cast<std::chrono::milliseconds>(sctp.time_since_epoch()).count();
}

struct DiscoveredFile {
    std::string filePath;
    std::string sourceRoot;
    std::string sourceLabel;
    std::uint64_t fileSize = 0;
    std::int64_t mtimeMs = 0;
    bool cloudOnly = false;
};

} // namespace

ScanResult LibraryScanner::scan(const std::vector<SourceFolder>& sources,
                                const LibraryIndex* existingCache,
                                std::atomic<bool>& cancelFlag,
                                const ProgressCallback& onProgress) {
    ScanResult res;
    ScanProgress prog;

    // Index existing records by filePath for rapid incremental cache hit lookup
    std::unordered_map<std::string, const SampleRecord*> cachedByPath;
    if (existingCache != nullptr) {
        const auto& recs = existingCache->records();
        cachedByPath.reserve(recs.size());
        for (const auto& r : recs) cachedByPath[r.filePath] = &r;
    }

    std::vector<DiscoveredFile> discovered;
    std::unordered_set<std::string> seenPaths;

    for (const auto& src : sources) {
        if (cancelFlag.load(std::memory_order_relaxed)) { res.cancelled = true; return res; }
        if (!src.enabled || src.path.empty()) continue;

        std::error_code ec;
        fs::path root(src.path);
        if (!fs::exists(root, ec) || !fs::is_directory(root, ec)) continue;

        prog.currentFolder = src.label.empty() ? root.filename().string() : src.label;
        if (onProgress) onProgress(prog);

        auto opts = fs::directory_options::skip_permission_denied;
        for (fs::recursive_directory_iterator it(root, opts, ec), end; it != end; it.increment(ec)) {
            if (ec) { ec.clear(); continue; }
            if (cancelFlag.load(std::memory_order_relaxed)) { res.cancelled = true; return res; }

            const auto& entry = *it;
            std::string fname = entry.path().filename().string();

            if (entry.is_directory(ec)) {
                if (shouldSkipDirectory(fname)) {
                    it.disable_recursion_pending();
                }
                continue;
            }
            if (!entry.is_regular_file(ec)) continue;
            if (shouldSkipFileName(fname)) continue;

            std::string ext = toLower(entry.path().extension().string());
            bool cloudOnly = false;
            if (!isSupportedAudioExtension(ext)) {
                std::string realName, realExt;
                if (parseICloudPlaceholder(fname, realName, realExt)) {
                    cloudOnly = true;
                } else {
                    continue;
                }
            }

            std::string normPath = entry.path().lexically_normal().string();
            if (!seenPaths.insert(normPath).second) continue;

#if defined(__APPLE__)
            // File Provider placeholders can retain their normal audio extension.
            if (!cloudOnly) {
                struct stat info {};
                cloudOnly = ::stat(entry.path().c_str(), &info) == 0 &&
                            (info.st_flags & SF_DATALESS) != 0;
            }
#endif

            DiscoveredFile df;
            df.filePath = std::move(normPath);
            df.sourceRoot = src.path;
            df.sourceLabel = src.label.empty() ? root.filename().string() : src.label;
            df.cloudOnly = cloudOnly;
            std::uint64_t fsz = entry.file_size(ec);
            df.fileSize = ec ? 0 : fsz;
            ec.clear();
            auto mt = entry.last_write_time(ec);
            df.mtimeMs = ec ? 0 : toEpochMs(mt);
            ec.clear();

            discovered.push_back(std::move(df));
            prog.filesDiscovered = static_cast<int>(discovered.size());
            if (cloudOnly) ++prog.cloudPlaceholders;
            if (onProgress && (prog.filesDiscovered % 64) == 0) onProgress(prog);
        }
    }

    if (onProgress) onProgress(prog);

    res.records.reserve(discovered.size());
    res.cloudPlaceholders = prog.cloudPlaceholders;

    for (const auto& df : discovered) {
        if (cancelFlag.load(std::memory_order_relaxed)) { res.cancelled = true; return res; }

        auto it = cachedByPath.find(df.filePath);
        if (it != cachedByPath.end()) {
            const SampleRecord* prev = it->second;
            if (prev->fileSizeBytes == df.fileSize && prev->mtimeEpochMs == df.mtimeMs &&
                prev->cloudOnly == df.cloudOnly && prev->sourceRoot == df.sourceRoot &&
                prev->classifierVersion == kClassifierVersion) {
                res.records.push_back(*prev);
                ++res.cacheHits;
                ++prog.cacheHits;
                ++prog.filesProcessed;
                if (onProgress && (prog.filesProcessed % 64) == 0) onProgress(prog);
                continue;
            }
        }

        HeaderInfo hdr;
        if (!df.cloudOnly) {
            hdr = probeAudioHeader(df.filePath);
        }

        SampleRecord rec = classifySample(df.filePath, df.sourceRoot, df.sourceLabel, df.cloudOnly, hdr, nullptr);

        // Listen to local PCM files: subtypes come from the sound when no name gives one, and so does the category.
        // An effect needs its whole length to tell a riser from a downer. A minute or more is a track, not a sample.
        if (!df.cloudOnly && (rec.extension == ".wav" || rec.extension == ".aif" || rec.extension == ".aiff")) {
            const AudioFeatures feats = extractFeaturesQuick(df.filePath, rec.category == SampleCategory::FxRisers ? 30.0 : 2.5);
            if (feats.valid) {
                if (rec.category == SampleCategory::Other && rec.durationSec < 60.0)
                    rec = classifySample(df.filePath, df.sourceRoot, df.sourceLabel, df.cloudOnly, hdr, &feats);
                else
                    rec.subTypes = detectSubTypes(rec, &feats);
            }
        }

        rec.fileSizeBytes = df.fileSize;
        rec.mtimeEpochMs = df.mtimeMs;
        res.records.push_back(std::move(rec));
        ++res.newlyProbed;
        ++prog.filesProcessed;
        if (onProgress && (prog.filesProcessed % 32) == 0) onProgress(prog);
    }

    refinePackMetadata(res.records);
    res.totalScanned = static_cast<int>(res.records.size());
    if (onProgress) onProgress(prog);
    return res;
}

} // namespace vaultz
