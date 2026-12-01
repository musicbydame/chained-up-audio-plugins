#pragma once
// Small filters for FUZION: RBJ biquads, a one-pole, and an IIR Hilbert pair.

#include <cmath>

namespace fuzion {

constexpr double kPi = 3.14159265358979323846;

// Transposed direct form II biquad (RBJ cookbook coefficients).
struct Biquad {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    double z1 = 0, z2 = 0;

    enum class Type { Lowpass, Highpass, Allpass, Bandpass };

    void set(Type t, double fs, double hz, double q) {
        const double w = 2.0 * kPi * std::fmin(hz, 0.49 * fs) / fs;
        const double c = std::cos(w), s = std::sin(w), alpha = s / (2.0 * q);
        double B0, B1, B2;
        const double A0 = 1.0 + alpha, A1 = -2.0 * c, A2 = 1.0 - alpha;
        switch (t) {
            case Type::Lowpass:  B0 = (1.0 - c) * 0.5; B1 = 1.0 - c; B2 = B0; break;
            case Type::Highpass: B0 = (1.0 + c) * 0.5; B1 = -(1.0 + c); B2 = B0; break;
            case Type::Allpass:  B0 = 1.0 - alpha; B1 = -2.0 * c; B2 = 1.0 + alpha; break;
            case Type::Bandpass: B0 = alpha; B1 = 0.0; B2 = -alpha; break; // 0 dB peak
        }
        b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
    }
    void copyCoefficients(const Biquad& o) { b0 = o.b0; b1 = o.b1; b2 = o.b2; a1 = o.a1; a2 = o.a2; }
    void reset() { z1 = z2 = 0; }
    inline double process(double x) {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

// First-order high-pass (for the stereo taper on the side signal).
struct OnePoleHp {
    double a = 0, x1 = 0, y1 = 0;
    void set(double fs, double hz) { a = std::exp(-2.0 * kPi * std::fmin(hz, 0.45 * fs) / fs); }
    void reset() { x1 = y1 = 0; }
    inline double process(double x) {
        const double y = a * (y1 + x - x1);
        x1 = x;
        y1 = y;
        return y;
    }
};

// Two allpass chains whose outputs are 90 degrees apart over the audio band (Olli Niemitalo's
// polyphase IIR Hilbert design). i() is the "in phase" output, q() the quadrature one; both have
// the same flat magnitude. Rotating a signal by theta: cos(theta) * i + sin(theta) * q.
class Hilbert {
public:
    void reset() {
        for (auto& s : st) s = {};
        delayed = 0;
    }
    // returns {in-phase, quadrature}
    inline void process(double x, double& iOut, double& qOut) {
        static constexpr double kA[4] = { 0.6923878 * 0.6923878, 0.9360654322959 * 0.9360654322959, 0.9882295226860 * 0.9882295226860,
                                          0.9987488452737 * 0.9987488452737 };
        static constexpr double kB[4] = { 0.4021921162426 * 0.4021921162426, 0.8561710882420 * 0.8561710882420,
                                          0.9722909545651 * 0.9722909545651, 0.9952884791278 * 0.9952884791278 };
        double a = x, b = x;
        for (int k = 0; k < 4; ++k) a = st[k].run(a, kA[k]);
        for (int k = 0; k < 4; ++k) b = st[4 + k].run(b, kB[k]);
        iOut = delayed; // the first chain one sample late
        delayed = a;
        qOut = b;
    }

private:
    struct Section {
        double x1 = 0, x2 = 0, y1 = 0, y2 = 0;
        inline double run(double x, double c) {
            const double y = c * (x + y2) - x2;
            x2 = x1; x1 = x;
            y2 = y1; y1 = y;
            return y;
        }
    };
    Section st[8];
    double delayed = 0;
};

inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
inline double gainToDb(double g) { return 20.0 * std::log10(std::fmax(g, 1e-12)); }
inline double coef(double fs, double ms) { return ms <= 0.0 ? 0.0 : std::exp(-1.0 / (fs * ms * 0.001)); }

} // namespace fuzion
