#pragma once

#include "SampleTypes.h"

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace vaultz {

struct ExportProgress {
    int total = 0;
    int processed = 0;
    std::string currentFile;
};

struct ExportStats {
    bool cancelled = false;
    int total = 0;
    int hardlinked = 0;
    int copied = 0;
    int skippedExisting = 0;
    int skippedCloudOnly = 0;
    int failed = 0;
    std::string destRoot;
    std::string lastError;
};

class LibraryExporter {
public:
    using ProgressCallback = std::function<void(const ExportProgress&)>;

    /// Compute the relative destination path for a sample under the requested layout.
    static std::string relativeTargetPath(const SampleRecord& r, ExportLayout layout);

    /// Sanitize a single directory/file component so it is safe on macOS/Windows filesystems.
    static std::string sanitizePathComponent(const std::string& raw);

    /// Non-destructive export of `records` into `destRoot`. Never modifies or deletes source files.
    static ExportStats exportOrganized(const std::vector<SampleRecord>& records,
                                       const std::string& destRoot,
                                       ExportLayout layout,
                                       ExportMode mode,
                                       std::atomic<bool>& cancelFlag,
                                       const ProgressCallback& onProgress = {});
};

} // namespace vaultz
