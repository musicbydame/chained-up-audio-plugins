#pragma once
// Loudness as ITU-R BS.1770-4 / EBU R128 measure it: K-weighting, 400 ms blocks every 100 ms,
// an absolute gate at -70 LUFS and a relative gate 10 LU under the ungated level.
// No JUCE: the plug-in and the tests share it.

#include <vector>

namespace eclipze {

inline constexpr double kSilenceLufs = -200.0;

// The two-stage K-weighting filter (high shelf + high pass) for one channel, at any sample rate.
class KWeighting {
public:
    void prepare(double sampleRate);
    void reset() { s1 = {}; s2 = {}; }
    float process(float x) {
        const double y1 = b1[0] * x + s1.z1;
        s1.z1 = b1[1] * x - a1[0] * y1 + s1.z2;
        s1.z2 = b1[2] * x - a1[1] * y1;
        const double y2 = b2[0] * y1 + s2.z1;
        s2.z1 = b2[1] * y1 - a2[0] * y2 + s2.z2;
        s2.z2 = b2[2] * y1 - a2[1] * y2;
        return (float) y2;
    }

private:
    struct State { double z1 = 0, z2 = 0; };
    double b1[3] {}, a1[2] {}, b2[3] {}, a2[2] {};
    State s1, s2;
};

// Power (mean square, summed over channels) to LUFS and back.
double powerToLufs(double power);
double lufsToPower(double lufs);

// Gated loudness of a list of 400 ms block powers: -70 LUFS absolute gate, then -10 LU relative.
// Returns kSilenceLufs when no block passes.
double gatedLoudness(const double* blockPowers, int count);

// A streaming meter. Mono input counts as dual mono, so a mono mix reads like the same mix in stereo.
class LoudnessMeter {
public:
    void prepare(double sampleRate, double maxWindowSeconds = 60.0);
    void reset();
    void setWindowSeconds(double seconds); // the sliding window windowLufs() gates over
    void process(const float* const* channels, int numChannels, int numSamples);

    double windowLufs() const { return window; }       // gated, over the sliding window
    double shortTermLufs() const { return shortTerm; }  // ungated, last 3 s
    double momentaryLufs() const { return momentary; }  // last 400 ms
    double windowSecondsFilled() const;                 // how much of the window has signal in it so far

private:
    void endSubBlock();

    KWeighting k[2];
    double fs = 48000.0;
    int subLen = 4800;          // 100 ms
    int subPos = 0;
    double subAcc = 0.0;
    std::vector<double> sub;    // ring of 100 ms powers
    int subWrite = 0, subCount = 0;
    int windowSubs = 100;       // the window in 100 ms steps
    double window = kSilenceLufs, shortTerm = kSilenceLufs, momentary = kSilenceLufs;
    std::vector<double> scratch;
    int filledBlocks = 0;
};

// Integrated loudness of a whole file (gated over all of it).
double integratedLoudness(const float* const* channels, int numChannels, long numSamples, double sampleRate);

// Level matching: the louder side comes down to the quieter one, so nothing is pushed toward clipping.
struct MatchGains { double mixDb = 0.0, refDb = 0.0; };
MatchGains matchGains(double mixLufs, double refLufs, double maxCutDb = 30.0);

} // namespace eclipze
