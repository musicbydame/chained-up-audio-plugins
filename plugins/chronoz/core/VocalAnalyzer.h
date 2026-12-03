#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace chronoz {

struct AudioData {
    std::vector<float> left;
    std::vector<float> right;
    double sampleRate = 48000.0;

    bool empty() const { return left.empty(); }
    int numSamples() const { return (int) left.size(); }
    double durationSeconds() const { return sampleRate > 0.0 ? (double) left.size() / sampleRate : 0.0; }
};

struct SyllableOnset {
    double consonantSec = 0.0; // start of consonant/syllable energy
    double pCenterSec = 0.0;   // perceptual center (vowel nucleus attack where the ear hears the beat)
    double strength = 0.0;     // normalized rhythmic salience [0, 1]
    bool voiced = true;
};

struct WarpMarker {
    double srcSec = 0.0;       // time in source acapella (seconds)
    double targetBeat = 0.0;   // musical beat in output grid (0.0 = Bar 1 Beat 1)
    bool locked = false;       // pinned anchor
    bool userEdited = false;   // manually placed or dragged by user
};

enum class GridSnap {
    Off = 0,       // Global constant-BPM warp + Bar 1.1.1 phase alignment
    Beat = 1,      // Viterbi beat-tracked 1/4-note metronome lock
    Eighth = 2,    // Beat-tracked + 1/8-note P-center snap
    Sixteenth = 3, // Beat-tracked + 1/16-note P-center snap
    Auto = 4       // Smart Vocal Lock: Viterbi beat lock + high-confidence P-center subdivision snap
};

struct AnalysisConfig {
    double bpmOverride = 0.0;         // >0: use this exact source BPM instead of auto-detect
    double bpmHint = 0.0;             // >0: filename hint used only as gentle octave tie-breaker
    double bpmMultiplier = 1.0;       // 0.5 (half), 1.0 (normal), 2.0 (double)
    double phaseOffsetBeats = 0.0;    // user grid shift in beats (e.g. -0.25, +0.25, +1.0)
    double downbeatOverrideSec = -1.0;// >=0: force Bar 1 Beat 1 at this source timestamp
    GridSnap gridSnap = GridSnap::Auto;
    float tighten = 1.0f;             // 0..1: blend between human timing (0) and dead-on metronome (1)
    float swing = 0.0f;               // 0..1: 16th-note swing pocket
};

struct AnalysisResult {
    double detectedBpm = 120.0;
    double effectiveSourceBpm = 120.0;
    double confidence = 0.0;          // 0..1 tempo confidence
    double downbeatSec = 0.0;         // Bar 1 Beat 1 in source audio
    double totalBeats = 16.0;         // rounded to whole bars for seamless looping
    std::vector<SyllableOnset> onsets;
    std::vector<WarpMarker> markers;  // strictly monotonic in srcSec & targetBeat
    std::vector<float> noveltyCurve;  // vocal P-center novelty curve (for diagnostics/display)
    double noveltyHopSec = 0.005;
    double preWarpAvgErrorMs = 0.0;
    double postWarpAvgErrorMs = 0.0;
};

// Parse an optional BPM hint from a filename (e.g. "vocal_128bpm.wav" or "hook 124.wav").
// Returns 0.0 if none found.
double parseBpmHintFromFilename(const std::string& filename);

// Full vocal analysis: extracts vocal P-centers, detects exact tempo & Bar 1.1.1 phase,
// runs Viterbi beat tracking for rubato/human drift, and generates a monotonic WarpMarker map.
AnalysisResult analyzeVocal(const AudioData& audio, const AnalysisConfig& cfg = {});

// Recompute warp markers from an existing analysis when only gridSnap/tighten/swing/phase/bpmMultiplier
// or user-edited markers change (much faster than re-running STFT onset extraction).
void rebuildWarpMarkers(const AudioData& audio, AnalysisResult& res, const AnalysisConfig& cfg,
                        const std::vector<WarpMarker>& userMarkers = {});

// Ensure markers are strictly sorted, monotonic, non-degenerate, and cover [0, totalBeats].
void sanitizeMarkers(std::vector<WarpMarker>& markers, double durationSec, double sourceBpm, double& totalBeats);

} // namespace chronoz
