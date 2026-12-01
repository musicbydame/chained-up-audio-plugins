#pragma once
// Monophonic pitch tracking for QUAZAR: YIN (de Cheveigné & Kawahara, 2002) on a decimated copy
// of the input, with the difference function computed by FFT so it can run every few ms.
//
//   input -> 4th-order low pass -> decimate to ~11-12 kHz -> ring of 1024 samples
//   every hop (48 decimated samples, ~4 ms): YIN over the newest 320 samples (~27 ms) with lags up to 512
//   -> first dip of the normalised difference under the threshold, parabolic refinement
//   -> median of the last three estimates when they disagree (kills one-off octave slips);
//      when they agree within a semitone, the newest (no lag on slides and vibrato)
//
// No JUCE: the plug-in and the tests share it.

#include "Fft.h"

#include <vector>

namespace quazar {

struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;
    float process(float x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return (float) y;
    }
    void reset() { z1 = z2 = 0; }
    void setLowpass(double fs, double hz, double q);
    void setHighpass(double fs, double hz, double q);
    void setBandpass(double fs, double hz, double q);  // 0 dB peak
    void setPeak(double fs, double hz, double q, double gainDb);
    void setLowShelf(double fs, double hz, double gainDb);
    void setHighShelf(double fs, double hz, double gainDb);
    // Keeps the state: for filters retuned while running.
    void copyCoefficients(const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
};

struct PitchEstimate {
    float hz = 0.0f;         // last voiced pitch (kept through unvoiced stretches)
    float confidence = 0.0f; // 1 - YIN's normalised difference at the chosen lag
    bool voiced = false;
};

class PitchTracker {
public:
    void prepare(double sampleRate);
    void reset();
    void setRange(float minHz, float maxHz);
    void setThreshold(float yinThreshold) { threshold = yinThreshold; } // ~0.05 strict .. 0.4 loose
    void push(const float* mono, int n); // runs an analysis at every hop it crosses
    const PitchEstimate& estimate() const { return est; }
    int decimation() const { return dec; }

    static constexpr int kWindow = 320, kMaxLag = 512, kRing = kWindow + kMaxLag, kFft = 2048, kHop = 48;

private:
    void analyse();

    double fs = 48000.0, fsDec = 12000.0;
    int dec = 4, decPos = 0, hopPos = 0, ringPos = 0, filled = 0;
    Biquad aa[2];
    std::vector<float> ring, frame, bufA, reA, imA, reB, imB, corr, diff;
    umbra::Fft fft;
    float minHz = 30.0f, maxHz = 500.0f, threshold = 0.15f;
    float history[3] = { 0, 0, 0 };
    int historyCount = 0;
    PitchEstimate est;
};

const char* noteName(float hz, int& octave, float& cents); // "E", 1, -3.2 for 41.0 Hz

} // namespace quazar
