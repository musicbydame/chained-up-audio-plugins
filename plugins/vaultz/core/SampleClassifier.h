#pragma once

#include "AudioHeaderProbe.h"
#include "SampleTypes.h"

#include <string>
#include <vector>

namespace vaultz {

/// True if the extension (case-insensitive, with leading dot) is a supported audio sample extension.
bool isSupportedAudioExtension(const std::string& extWithDot);

/// Inspect a filename/path for macOS iCloud evicted placeholders (e.g., `.Kick_01.wav.icloud`).
/// Sets outRealName to `Kick_01.wav` and outExt to `.wav` when true; returns false for regular files.
bool parseICloudPlaceholder(const std::string& fileName, std::string& outRealName, std::string& outExt);

/// Extract clean Author, Pack, Pack Type, Loops/One-Shots, Category, BPM, Key from path, header tags, and optional audio features.
SampleRecord classifySample(const std::string& filePath,
                            const std::string& sourceRoot,
                            const std::string& sourceLabel,
                            bool cloudOnly,
                            const HeaderInfo& hdr,
                            const AudioFeatures* features = nullptr);

/// Unify pack-level metadata (author, packName, packType) across records belonging to the same pack.
void refinePackMetadata(std::vector<SampleRecord>& records);

/// Generate a deterministic stable ID from a canonical file path.
std::string makeSampleId(const std::string& filePath);

} // namespace vaultz
