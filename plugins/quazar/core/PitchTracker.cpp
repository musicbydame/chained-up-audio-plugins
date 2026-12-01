#include "PitchTracker.h"

#include <algorithm>
#include <cmath>

namespace quazar {

namespace {
constexpr double kPi = 3.14159265358979323846;
} // namespace

// ------------------------------------------------------------------------------------ biquads (RBJ cookbook)

void Biquad::setLowpass(double fs, double hz, double q) {
    const double w = 2 * kPi * std::min(hz, fs * 0.49) / fs, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
    b0 = (1 - c) / 2 / a0; b1 = (1 - c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
}
void Biquad::setHighpass(double fs, double hz, double q) {
    const double w = 2 * kPi * std::min(hz, fs * 0.49) / fs, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
    b0 = (1 + c) / 2 / a0; b1 = -(1 + c) / a0; b2 = b0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
}
void Biquad::setBandpass(double fs, double hz, double q) {
    const double w = 2 * kPi * std::min(hz, fs * 0.49) / fs, c = std::cos(w), al = std::sin(w) / (2 * q), a0 = 1 + al;
    b0 = al / a0; b1 = 0; b2 = -al / a0; a1 = -2 * c / a0; a2 = (1 - al) / a0;
}
void Biquad::setPeak(double fs, double hz, double q, double gainDb) {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2 * kPi * std::min(hz, fs * 0.49) / fs, c = std::cos(w), al = std::sin(w) / (2 * q);
    const double a0 = 1 + al / A;
    b0 = (1 + al * A) / a0; b1 = -2 * c / a0; b2 = (1 - al * A) / a0; a1 = -2 * c / a0; a2 = (1 - al / A) / a0;
}
void Biquad::setLowShelf(double fs, double hz, double gainDb) {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2 * kPi * hz / fs, c = std::cos(w), s = std::sin(w);
    const double al = s / 2 * std::sqrt(2.0), sq = 2 * std::sqrt(A) * al;
    const double a0 = (A + 1) + (A - 1) * c + sq;
    b0 = A * ((A + 1) - (A - 1) * c + sq) / a0; b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0; b2 = A * ((A + 1) - (A - 1) * c - sq) / a0;
    a1 = -2 * ((A - 1) + (A + 1) * c) / a0; a2 = ((A + 1) + (A - 1) * c - sq) / a0;
}
void Biquad::setHighShelf(double fs, double hz, double gainDb) {
    const double A = std::pow(10.0, gainDb / 40.0), w = 2 * kPi * std::min(hz, fs * 0.45) / fs, c = std::cos(w), s = std::sin(w);
    const double al = s / 2 * std::sqrt(2.0), sq = 2 * std::sqrt(A) * al;
    const double a0 = (A + 1) - (A - 1) * c + sq;
    b0 = A * ((A + 1) + (A - 1) * c + sq) / a0; b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0; b2 = A * ((A + 1) + (A - 1) * c - sq) / a0;
    a1 = 2 * ((A - 1) - (A + 1) * c) / a0; a2 = ((A + 1) - (A - 1) * c - sq) / a0;
}

// ------------------------------------------------------------------------------------ tracker

void PitchTracker::prepare(double sampleRate) {
    fs = sampleRate;
    dec = std::max(1, (int) std::lround(sampleRate / 11025.0));
    fsDec = sampleRate / dec;
    // anti-alias: 4th order Butterworth at 0.35 of the decimated rate (plenty above 1 kHz pitches)
    aa[0].setLowpass(fs, fsDec * 0.35, 0.5411961);
    aa[1].setLowpass(fs, fsDec * 0.35, 1.3065630);
    ring.assign(kRing, 0.0f);
    frame.assign(kFft, 0.0f);
    bufA.assign(kFft, 0.0f);
    reA.assign(kFft / 2 + 1, 0.0f); imA.assign(kFft / 2 + 1, 0.0f);
    reB.assign(kFft / 2 + 1, 0.0f); imB.assign(kFft / 2 + 1, 0.0f);
    corr.assign(kFft, 0.0f);
    diff.assign(kMaxLag + 1, 0.0f);
    fft.prepare(kFft);
    fft.setSize(kFft);
    reset();
}

void PitchTracker::reset() {
    for (auto& b : aa) b.reset();
    std::fill(ring.begin(), ring.end(), 0.0f);
    decPos = hopPos = ringPos = filled = 0;
    historyCount = 0;
    est = {};
}

void PitchTracker::setRange(float lo, float hi) {
    minHz = std::max(lo, (float) (fsDec / kMaxLag) + 1.0f);
    maxHz = std::min(hi, (float) fsDec * 0.25f);
}

void PitchTracker::push(const float* x, int n) {
    for (int i = 0; i < n; ++i) {
        const float y = aa[1].process(aa[0].process(x[i]));
        if (++decPos < dec) continue;
        decPos = 0;
        ring[(size_t) ringPos] = y;
        ringPos = (ringPos + 1) % kRing;
        filled = std::min(filled + 1, kRing);
        if (++hopPos >= kHop) {
            hopPos = 0;
            if (filled == kRing) analyse();
        }
    }
}

void PitchTracker::analyse() {
    // newest first, so the window is the newest kWindow samples and each lag reaches back from
    // there: a new note is read as soon as it fills window + one period
    for (int j = 0; j < kRing; ++j) frame[(size_t) j] = ring[(size_t) ((ringPos - 1 - j + 2 * kRing) % kRing)];
    std::fill(frame.begin() + kRing, frame.end(), 0.0f);

    // signal level gate: nothing to track in near silence
    double e0 = 0.0;
    for (int j = 0; j < kWindow; ++j) e0 += (double) frame[(size_t) j] * frame[(size_t) j];
    const double rms = std::sqrt(e0 / kWindow);
    if (rms < 1e-3) { est.voiced = false; est.confidence = 0.0f; historyCount = 0; return; }

    // r(tau) = sum_{j<W} x[j] x[j+tau] via FFT: conj(FFT(x[0..W))) * FFT(x[0..W+maxLag))
    std::fill(bufA.begin(), bufA.end(), 0.0f);
    std::copy(frame.begin(), frame.begin() + kWindow, bufA.begin());
    fft.forward(bufA.data(), reA.data(), imA.data());
    fft.forward(frame.data(), reB.data(), imB.data());
    for (size_t k = 0; k < reA.size(); ++k) {
        const float r = reA[k] * reB[k] + imA[k] * imB[k];
        const float i = reA[k] * imB[k] - imA[k] * reB[k];
        reA[k] = r; imA[k] = i;
    }
    fft.inverse(reA.data(), imA.data(), corr.data());

    // d(tau) = e0 + e_tau - 2 r(tau), e_tau = energy of x[tau..tau+W)
    double eTau = e0;
    diff[0] = 0.0f;
    double running = 0.0;
    const int lagMin = std::max(2, (int) std::floor(fsDec / maxHz));
    const int lagMax = std::min(kMaxLag - 1, (int) std::ceil(fsDec / minHz));
    for (int tau = 1; tau <= lagMax + 1 && tau <= kMaxLag; ++tau) {
        eTau += (double) frame[(size_t) (tau + kWindow - 1)] * frame[(size_t) (tau + kWindow - 1)]
              - (double) frame[(size_t) (tau - 1)] * frame[(size_t) (tau - 1)];
        const double d = std::max(0.0, e0 + eTau - 2.0 * corr[(size_t) tau]);
        running += d;
        diff[(size_t) tau] = running > 0.0 ? (float) (d * tau / running) : 1.0f; // cumulative mean normalised
    }

    // first dip under the threshold, walked down to its minimum; else the best overall
    int best = -1;
    for (int tau = lagMin; tau <= lagMax; ++tau) {
        if (diff[(size_t) tau] < threshold) {
            while (tau + 1 <= lagMax && diff[(size_t) (tau + 1)] < diff[(size_t) tau]) ++tau;
            best = tau;
            break;
        }
    }
    if (best < 0) {
        best = lagMin;
        for (int tau = lagMin; tau <= lagMax; ++tau)
            if (diff[(size_t) tau] < diff[(size_t) best]) best = tau;
    }
    const float dBest = diff[(size_t) best];
    const bool voiced = dBest < threshold * 2.0f;
    est.confidence = std::clamp(1.0f - dBest, 0.0f, 1.0f);
    est.voiced = voiced;
    if (!voiced) { historyCount = 0; return; }

    // parabolic refinement
    double lag = best;
    if (best > 1 && best < kMaxLag) {
        const double a = diff[(size_t) (best - 1)], b = diff[(size_t) best], c = diff[(size_t) (best + 1)];
        const double den = a - 2 * b + c;
        if (std::abs(den) > 1e-12) lag += std::clamp(0.5 * (a - c) / den, -0.5, 0.5);
    }
    const float hz = (float) (fsDec / lag);

    // median of three
    history[0] = history[1]; history[1] = history[2]; history[2] = hz;
    historyCount = std::min(historyCount + 1, 3);
    if (historyCount < 3) { est.hz = hz; return; }
    float s[3] = { history[0], history[1], history[2] };
    std::sort(s, s + 3);
    // all three within a semitone: a steady or gliding note, so take the newest (no median lag);
    // otherwise one of them slipped (an octave error, a transient): the median throws it out
    est.hz = s[2] < s[0] * 1.0594631f ? hz : s[1];
}

const char* noteName(float hz, int& octave, float& cents) {
    static const char* names[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    if (hz <= 0.0f) { octave = 0; cents = 0; return "-"; }
    const double midi = 69.0 + 12.0 * std::log2(hz / 440.0);
    const int n = (int) std::lround(midi);
    cents = (float) ((midi - n) * 100.0);
    octave = n / 12 - 1;
    return names[((n % 12) + 12) % 12];
}

} // namespace quazar
