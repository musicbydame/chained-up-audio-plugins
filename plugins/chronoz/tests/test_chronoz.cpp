#include "ChronozEngine.h"
#include "TestHarness.h"
#include "VocalAnalyzer.h"
#include "VocalStretcher.h"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {

constexpr double kTwoPi = 6.28318530717958647692;

// Synthesize a realistic acapella phrase with consonant-to-vowel syllables at specified P-center timestamps.
chronoz::AudioData makeSyntheticVocal(double fs, double durationSec, const std::vector<double>& syllableTimes, double f0Base = 210.0) {
    chronoz::AudioData a;
    a.sampleRate = fs;
    const int n = (int) std::llround(durationSec * fs);
    a.left.assign((size_t) n, 0.0f);
    a.right.assign((size_t) n, 0.0f);

    qt::Rng rng(42);
    for (size_t si = 0; si < syllableTimes.size(); ++si) {
        const double pCenter = syllableTimes[si];
        const double f0 = f0Base * (1.0 + 0.08 * std::sin((double) si * 1.3));
        // Brief unvoiced consonant 30ms before P-center, then strong voiced formant vowel right at P-center
        const int cStart = std::max(0, (int) std::llround((pCenter - 0.032) * fs));
        const int vStart = std::max(0, (int) std::llround((pCenter - 0.008) * fs));
        const int vEnd = std::min(n, (int) std::llround((pCenter + 0.24) * fs));

        // Consonant sibilant burst (high-passed noise)
        double prevNoise = 0.0;
        for (int i = cStart; i < vStart && i < n; ++i) {
            const double u = (double) (i - cStart) / std::max(1, vStart - cStart);
            const double noise = rng.bipolar();
            const double hp = noise - prevNoise;
            prevNoise = noise;
            const float s = (float) (0.06 * hp * std::sin(3.14159265 * u));
            a.left[(size_t) i] += s;
            a.right[(size_t) i] += s;
        }

        // Voiced vowel with formants at 720 Hz and 1350 Hz
        double ph = 0.0;
        for (int i = vStart; i < vEnd; ++i) {
            const double t = (double) (i - vStart) / fs;
            ph += kTwoPi * f0 / fs;
            double v = 0.0;
            for (int h = 1; h <= 16; ++h) {
                const double fh = h * f0;
                const double form = std::exp(-0.5 * std::pow(std::log2(fh / 720.0) / 0.32, 2.0))
                                  + 0.65 * std::exp(-0.5 * std::pow(std::log2(fh / 1350.0) / 0.28, 2.0));
                v += form * std::sin(h * ph) / (double) h;
            }
            const double env = std::min(1.0, t / 0.012) * std::exp(-t * 9.5);
            const float s = (float) (0.45 * v * env);
            a.left[(size_t) i] += s;
            a.right[(size_t) i] += s * 0.96f;
        }
    }
    return a;
}

bool allFinite(const chronoz::AudioData& a) {
    for (float x : a.left) if (!std::isfinite(x)) return false;
    for (float x : a.right) if (!std::isfinite(x)) return false;
    return true;
}

double peakAbs(const chronoz::AudioData& a) {
    double p = 0.0;
    for (float x : a.left) p = std::max(p, (double) std::abs(x));
    for (float x : a.right) p = std::max(p, (double) std::abs(x));
    return p;
}

} // namespace

TEST(filename_bpm_parser) {
    CHECK(std::abs(chronoz::parseBpmHintFromFilename("my_acapella_128bpm.wav") - 128.0) < 0.01);
    CHECK(std::abs(chronoz::parseBpmHintFromFilename("Hook - 124 BPM Am.aiff") - 124.0) < 0.01);
    CHECK(std::abs(chronoz::parseBpmHintFromFilename("vocal_bpm_140.wav") - 140.0) < 0.01);
    CHECK(chronoz::parseBpmHintFromFilename("random_vocal_take.wav") == 0.0);
}

TEST(tempo_detection_clean_vocals) {
    const double fs = 48000.0;
    const double testBpms[] = { 96.0, 124.0, 128.0, 140.0 };
    for (double trueBpm : testBpms) {
        const double T = 60.0 / trueBpm;
        const double leadIn = 0.35; // leading silence before beat 1
        std::vector<double> times;
        // 4 bars (16 beats) with a realistic house/pop vocal rhythm (beats + some 8ths)
        for (int b = 0; b < 16; ++b) {
            times.push_back(leadIn + b * T);
            if (b % 2 == 1) times.push_back(leadIn + (b + 0.5) * T);
        }
        auto vocal = makeSyntheticVocal(fs, leadIn + 16.5 * T, times);
        auto res = chronoz::analyzeVocal(vocal);
        NOTE("true=%.1f detected=%.2f conf=%.2f downbeat=%.3f (lead=%.3f)",
             trueBpm, res.detectedBpm, res.confidence, res.downbeatSec, leadIn);
        CHECK_MSG(std::abs(res.detectedBpm - trueBpm) < 1.2,
                  "expected %.1f got %.2f", trueBpm, res.detectedBpm);
        CHECK(res.confidence > 0.35);
    }
}

TEST(rubato_vocal_locks_to_metronome) {
    const double fs = 48000.0;
    const double nominalBpm = 118.0;
    const double T = 60.0 / nominalBpm;
    const double targetBpm = 128.0;

    // Create a human-drifting vocal (rushes & drags up to ±40ms off the 118 BPM grid!)
    std::vector<double> driftedTimes;
    for (int b = 0; b < 16; ++b) {
        const double drift = 0.038 * std::sin((double) b * 0.65);
        driftedTimes.push_back(0.25 + b * T + drift);
    }
    auto vocal = makeSyntheticVocal(fs, 0.25 + 17.0 * T, driftedTimes);

    chronoz::AnalysisConfig cfg;
    cfg.gridSnap = chronoz::GridSnap::Auto;
    cfg.tighten = 1.0f;
    auto res = chronoz::analyzeVocal(vocal, cfg);

    chronoz::StretchConfig scfg;
    scfg.engine = chronoz::StretchEngine::VocalPro;
    scfg.targetBpm = targetBpm;
    auto warped = chronoz::stretchVocal(vocal, res.markers, res.totalBeats, scfg);

    CHECK(!warped.empty());
    CHECK(allFinite(warped));
    CHECK(peakAbs(warped) > 0.10 && peakAbs(warped) < 2.0);

    // Re-analyze the WARPED output: its P-centers must now hit dead-on the 128 BPM metronome!
    chronoz::AnalysisConfig verifyCfg;
    verifyCfg.bpmOverride = targetBpm;
    verifyCfg.gridSnap = chronoz::GridSnap::Off;
    auto verify = chronoz::analyzeVocal(warped, verifyCfg);

    NOTE("rubato 118->128: preErr=%.2fms postErr=%.2fms verifiedAt128=%.2fms",
         res.preWarpAvgErrorMs, res.postWarpAvgErrorMs, verify.preWarpAvgErrorMs);
    CHECK_MSG(res.postWarpAvgErrorMs < res.preWarpAvgErrorMs,
              "postErr=%.2f should beat preErr=%.2f", res.postWarpAvgErrorMs, res.preWarpAvgErrorMs);
    CHECK_MSG(verify.preWarpAvgErrorMs < 14.0,
              "warped vocal should lock to 128 BPM metronome, got %.2fms avg error", verify.preWarpAvgErrorMs);
}

TEST(all_stretch_engines_and_pitch_shift) {
    const double fs = 48000.0;
    const double srcBpm = 100.0;
    const double T = 60.0 / srcBpm;
    std::vector<double> times;
    for (int b = 0; b < 8; ++b) times.push_back(0.10 + b * T);
    auto vocal = makeSyntheticVocal(fs, 0.10 + 8.5 * T, times);
    auto res = chronoz::analyzeVocal(vocal);

    const double targetBpm = 132.0;
    const int expectedSamples = (int) std::llround(res.totalBeats * (60.0 / targetBpm) * fs);

    const chronoz::StretchEngine engines[] = {
        chronoz::StretchEngine::VocalPro,
        chronoz::StretchEngine::Solo,
        chronoz::StretchEngine::Complex
    };
    for (auto eng : engines) {
        chronoz::StretchConfig scfg;
        scfg.engine = eng;
        scfg.targetBpm = targetBpm;
        auto out = chronoz::stretchVocal(vocal, res.markers, res.totalBeats, scfg);
        CHECK(allFinite(out));
        CHECK(std::abs(out.numSamples() - expectedSamples) <= 4);
        CHECK(peakAbs(out) > 0.10 && peakAbs(out) < 2.0);
    }

    // Pitch +3 semitones with formant preservation must keep exact same bar length!
    chronoz::StretchConfig pcfg;
    pcfg.engine = chronoz::StretchEngine::VocalPro;
    pcfg.targetBpm = targetBpm;
    pcfg.pitchSemitones = 3.0f;
    pcfg.formantShift = -2.0f;
    pcfg.preserveFormants = true;
    auto pitched = chronoz::stretchVocal(vocal, res.markers, res.totalBeats, pcfg);
    CHECK(allFinite(pitched));
    CHECK(std::abs(pitched.numSamples() - expectedSamples) <= 4);
    CHECK(peakAbs(pitched) > 0.08 && peakAbs(pitched) < 2.5);

    // Pure time-warp (pitch=0, formant=0) must differ from pitched output while matching exact sample length
    chronoz::StretchConfig pureCfg;
    pureCfg.engine = chronoz::StretchEngine::VocalPro;
    pureCfg.targetBpm = targetBpm;
    auto pure = chronoz::stretchVocal(vocal, res.markers, res.totalBeats, pureCfg);
    CHECK(pure.numSamples() == pitched.numSamples());
    CHECK(qt::errorDb(pitched.left.data(), pure.left.data(), (size_t) pure.numSamples()) > -6.0);
}

TEST(realtime_engine_sync_and_metronome) {
    chronoz::ChronozEngine eng;
    eng.prepare(48000.0, 512);

    chronoz::WarpedClip clip;
    clip.bpm = 128.0;
    clip.totalBeats = 8.0;
    clip.audio.sampleRate = 48000.0;
    const int n = (int) std::llround(8.0 * (60.0 / 128.0) * 48000.0);
    clip.audio.left.assign((size_t) n, 0.25f);
    clip.audio.right.assign((size_t) n, 0.25f);
    eng.setClip(&clip);

    std::vector<float> L(512, 0.0f), R(512, 0.0f);
    chronoz::PlayParams p;
    p.dawSync = true;
    p.hostPlaying = true;
    p.hostBpm = 128.0;
    p.hostPpq = 0.0;
    p.metronomeOn = true;
    p.metronomeGain = 0.5f;
    eng.process(L.data(), R.data(), 512, p);

    double maxVal = 0.0;
    for (float x : L) maxVal = std::max(maxVal, (double) std::abs(x));
    CHECK(maxVal > 0.30); // clip + metronome click at beat 0
    CHECK(eng.ui.playing.load());
    CHECK(eng.ui.metronomeBeat.load() == 0);
}
