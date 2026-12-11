#pragma once

#include <cstddef>
#include <string>

namespace vaultz {

struct HeaderInfo {
    double durationSec = 0.0;
    int sampleRate = 0;
    int numChannels = 0;
    int bitsPerSample = 0;

    std::string artist;
    std::string product;
    std::string genre;
    std::string comment;
    std::string keyTag;
    double bpmTag = 0.0;
    int acidLoopHint = -1; // -1 = none, 0 = one-shot, 1 = loop
};

struct AudioFeatures {
    bool valid = false;
    double durationSec = 0.0;
    float attackMs = 0.0f;
    float decay20dBMs = 0.0f;
    int onsetCount = 0;
    float subRatio = 0.0f;    // < 110 Hz
    float lowMidRatio = 0.0f; // 110..500 Hz
    float midRatio = 0.0f;    // 500..3200 Hz
    float highRatio = 0.0f;   // >= 3200 Hz
    float centroidHz = 0.0f;
    float zcr = 0.0f;
    float tonality = 0.0f;    // spectral flatness complement (0 = noisy, 1 = tonal)
    float sideRatio = -1.0f;  // side / (mid + side) energy: 0 = mono, 0.5 = fully wide, -1 = unknown
};

/// Fast header-only binary probe (reads <= 64 KB) for WAV, AIFF/AIFC, FLAC, and MP3.
HeaderInfo probeAudioHeader(const std::string& filePath);

/// Compute acoustic descriptors on a mono PCM buffer using shared/dsp/Fft.
AudioFeatures analyzeAudioFeatures(const float* mono, std::size_t count, double sampleRate);

/// Quick PCM reader for WAV and AIFF files (16/24/32-bit, 32-bit float): tone, envelope and stereo width of the first seconds.
AudioFeatures extractFeaturesQuick(const std::string& filePath, double maxSeconds = 2.5);

} // namespace vaultz
