#pragma once

#include "AudioHeaderProbe.h"
#include "SampleTypes.h"

#include <string>
#include <vector>

namespace vaultz {

/// Raise when the sorting rules change, so libraries indexed by an older version are sorted again.
inline constexpr int kClassifierVersion = 1;

/// Subtypes of one category in display order, then the ones every category shares (Mono, Stereo, Wide...).
/// SampleCategory::Count lists every subtype there is.
std::vector<std::string> subTypesFor(SampleCategory category);

/// Subtypes of a classified record: names first (file, then its two parent folders), then how it sounds.
/// Width comes from the audio when there is any. Without a cue or audio: "Not Downloaded" or "Unsorted".
std::vector<std::string> detectSubTypes(const SampleRecord& rec, const AudioFeatures* features);

bool isWidthSubType(const std::string& subType);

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
