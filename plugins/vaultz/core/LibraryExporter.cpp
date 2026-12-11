#include "LibraryExporter.h"

#include <cctype>
#include <filesystem>

namespace fs = std::filesystem;

namespace vaultz {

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

        // Check if target already exists; if identical, skip cleanly; if collision with another sample, disambiguate
        bool skipThis = false;
        if (fs::exists(target, ec)) {
            if (fs::equivalent(src, target, ec)) {
                skipThis = true;
            } else {
                ec.clear();
                auto srcSz = fs::file_size(src, ec);
                auto tgtSz = fs::file_size(target, ec);
                if (!ec && srcSz == tgtSz) {
                    skipThis = true;
                } else {
                    ec.clear();
                    std::string stem = target.stem().string();
                    std::string ext = target.extension().string();
                    fs::path dir = target.parent_path();
                    for (int n = 2; n < 1000; ++n) {
                        fs::path candidate = dir / (stem + "_" + std::to_string(n) + ext);
                        if (!fs::exists(candidate, ec)) {
                            target = candidate;
                            break;
                        }
                        if (fs::equivalent(src, candidate, ec)) {
                            skipThis = true;
                            break;
                        }
                        ec.clear();
                    }
                }
            }
        }

        if (skipThis) {
            ++stats.skippedExisting;
            ++prog.processed;
            if (onProgress && (prog.processed % 16) == 0) onProgress(prog);
            continue;
        }

        bool done = false;
        if (mode == ExportMode::HardlinkOrCopy) {
            fs::create_hard_link(src, target, ec);
            if (!ec) {
                ++stats.hardlinked;
                done = true;
            } else {
                ec.clear();
            }
        }

        if (!done) {
            fs::copy_file(src, target, fs::copy_options::overwrite_existing, ec);
            if (!ec) {
                ++stats.copied;
                done = true;
            } else {
                ++stats.failed;
                stats.lastError = ec.message();
                ec.clear();
            }
        }

        ++prog.processed;
        if (onProgress && (prog.processed % 16) == 0) onProgress(prog);
    }

    if (onProgress) onProgress(prog);
    return stats;
}

} // namespace vaultz
