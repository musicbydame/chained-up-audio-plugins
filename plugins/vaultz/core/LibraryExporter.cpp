#include "LibraryExporter.h"
#include "../../../shared/ChainedUpCopy.h"

#include <cctype>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace vaultz {

static bool sameContents(const fs::path& src, const fs::path& target) {
    std::error_code ec;
    if (fs::equivalent(src, target, ec)) return true;
    if (ec || !fs::is_regular_file(target, ec)) return false;
    const auto size = fs::file_size(src, ec);
    if (ec || fs::file_size(target, ec) != size || ec) return false;
    std::ifstream a(src, std::ios::binary), b(target, std::ios::binary);
    if (!a || !b) return false;
    char x[16384], y[16384];
    for (auto remaining = size; remaining > 0;) {
        const auto n = remaining < sizeof(x) ? remaining : sizeof(x);
        if (!a.read(x, n) || !b.read(y, n) || std::memcmp(x, y, n) != 0) return false;
        remaining -= n;
    }
    return true;
}

std::string LibraryExporter::sanitizePathComponent(const std::string& raw) {
    std::string out;
    out.reserve(raw.size());
    for (unsigned char c : raw) {
        if (c < 0x20 || c == '/' || c == '\\' || c == ':' || c == '*' ||
            c == '?' || c == '"' || c == '<' || c == '>' || c == '|') {
            out.push_back('_');
        } else {
            out.push_back(static_cast<char>(c));
        }
    }
    while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    if (out.empty()) out = "Unsorted";
    return out;
}

std::string LibraryExporter::relativeTargetPath(const SampleRecord& r, ExportLayout layout) {
    const std::string author = sanitizePathComponent(r.author.empty() ? "Unsorted Author" : r.author);
    const std::string packBase = sanitizePathComponent(r.packName.empty() ? "Loose Samples" : r.packName);
    const std::string pType = r.packType.empty() ? "General" : r.packType;
    const std::string formDir = formName(r.form);
    const std::string catDir = sanitizePathComponent(categoryName(r.category));
    const std::string subDir = sanitizePathComponent(r.subTypes.empty() ? "Unsorted" : r.subTypes.front());

    std::string fileName = sanitizePathComponent(r.displayName) + r.extension;
    if (fileName.empty()) fileName = "sample.wav";

    fs::path rel;
    if (layout == ExportLayout::AuthorTypePack) {
        rel = fs::path(author) / sanitizePathComponent(pType) / packBase / formDir / catDir / subDir / fileName;
    } else {
        std::string packFolder = packBase;
        if (pType != "General")
            packFolder += " [" + sanitizePathComponent(pType) + "]";
        rel = fs::path(author) / packFolder / formDir / catDir / subDir / fileName;
    }
    return rel.lexically_normal().string();
}

ExportStats LibraryExporter::exportOrganized(const std::vector<SampleRecord>& records,
                                             const std::string& destRoot,
                                             ExportLayout layout,
                                             ExportMode mode,
                                             std::atomic<bool>& cancelFlag,
                                             const ProgressCallback& onProgress) {
    ExportStats stats;
    stats.total = static_cast<int>(records.size());
    stats.destRoot = destRoot;

    std::error_code ec;
    fs::path root(destRoot);
    fs::create_directories(root, ec);
    if (ec) {
        stats.lastError = "Cannot create destination folder: " + ec.message();
        stats.failed = stats.total;
        return stats;
    }

    ExportProgress prog;
    prog.total = stats.total;

    for (const auto& r : records) {
        if (cancelFlag.load(std::memory_order_relaxed)) {
            stats.cancelled = true;
            return stats;
        }

        prog.currentFile = r.displayName + r.extension;
        if (r.cloudOnly) {
            ++stats.skippedCloudOnly;
            ++prog.processed;
            if (onProgress && (prog.processed % 16) == 0) onProgress(prog);
            continue;
        }

        fs::path src(r.filePath);
        if (!fs::exists(src, ec) || !fs::is_regular_file(src, ec)) {
            ++stats.failed;
            ++prog.processed;
            continue;
        }

        fs::path target = root / relativeTargetPath(r, layout);
        fs::create_directories(target.parent_path(), ec);
        if (ec) {
            ++stats.failed;
            stats.lastError = ec.message();
            ec.clear();
            ++prog.processed;
            continue;
        }

        // No overwrite even when two exporters race for the same destination.
        const auto original = target;
        bool done = false;
        for (int n = 1; n < 1000; ++n) {
            if (n > 1)
                target = original.parent_path() / (original.stem().string() + "_" + std::to_string(n) + original.extension().string());
            if (fs::exists(target, ec)) {
                if (!sameContents(src, target)) continue;
                ++stats.skippedExisting;
                done = true;
                break;
            }
            if (ec) break;

            if (mode == ExportMode::HardlinkOrCopy) {
                fs::create_hard_link(src, target, ec);
                if (!ec) {
                    ++stats.hardlinked;
                    done = true;
                    break;
                }
            }
            if (cua::copyNewFile(src, target, ec)) {
                ++stats.copied;
                done = true;
                break;
            }
            if (ec != std::errc::file_exists) break;
        }
        if (!done) {
            ++stats.failed;
            stats.lastError = ec ? ec.message() : "No unused name for " + prog.currentFile;
            ec.clear();
        }

        ++prog.processed;
        if (onProgress && (prog.processed % 16) == 0) onProgress(prog);
    }

    if (onProgress) onProgress(prog);
    return stats;
}

} // namespace vaultz
