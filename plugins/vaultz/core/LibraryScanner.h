#pragma once

#include "LibraryIndex.h"

#include <atomic>
#include <functional>
#include <string>
#include <vector>

namespace vaultz {

struct ScanProgress {
    int filesDiscovered = 0;
    int filesProcessed = 0;
    int cacheHits = 0;
    int cloudPlaceholders = 0;
    std::string currentFolder;
};

struct ScanResult {
    bool cancelled = false;
    int totalScanned = 0;
    int cacheHits = 0;
    int newlyProbed = 0;
    int cloudPlaceholders = 0;
    std::vector<SampleRecord> records;
};

class LibraryScanner {
public:
    using ProgressCallback = std::function<void(const ScanProgress&)>;

    static ScanResult scan(const std::vector<SourceFolder>& sources,
                           const LibraryIndex* existingCache,
                           std::atomic<bool>& cancelFlag,
                           const ProgressCallback& onProgress = {});
};

} // namespace vaultz
