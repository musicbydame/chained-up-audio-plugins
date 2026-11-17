#include "RefPlayer.h"

#include <algorithm>
#include <cmath>

namespace eclipze {

namespace {
double besselI0(double x) {
    double sum = 1.0, term = 1.0;
    for (int k = 1; k < 40; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < 1e-12 * sum) break;
    }
    return sum;
}
} // namespace

void RefPlayer::prepare(double sourceRate, double hostRate) {
    stepSrc = sourceRate / hostRate;
    // Below the lower of the two Nyquists, with a little room for the transition band.
    const double fc = std::min(1.0, 1.0 / stepSrc) * 0.94;
    const double beta = 8.6, i0b = besselI0(beta), pi = 3.14159265358979323846;
    const int taps = 2 * kHalfTaps;
    table.assign((size_t) (kPhases + 1) * taps, 0.0f);
    for (int p = 0; p <= kPhases; ++p) {
        const double frac = (double) p / kPhases;
        for (int t = 0; t < taps; ++t) {
            const double d = (double) (t - kHalfTaps + 1) - frac; // tap k = t - 15 sits at distance k - frac
            const double sinc = std::abs(d) < 1e-12 ? 1.0 : std::sin(pi * fc * d) / (pi * fc * d);
            const double w = std::abs(d) >= kHalfTaps ? 0.0 : besselI0(beta * std::sqrt(1.0 - (d / kHalfTaps) * (d / kHalfTaps))) / i0b;
            table[(size_t) p * taps + t] = (float) (fc * sinc * w);
        }
    }
}

float RefPlayer::read(const float* x, long len, double pos) const {
    const long i0 = (long) std::floor(pos);
    const double frac = pos - (double) i0;
    const double fp = frac * kPhases;
    const int p = std::min((int) fp, kPhases - 1);
    const float mu = (float) (fp - p);
    const int taps = 2 * kHalfTaps;
    const float* h0 = table.data() + (size_t) p * taps;
    const float* h1 = h0 + taps;
    float acc = 0.0f;
    long idx = i0 - kHalfTaps + 1;
    if (idx >= 0 && idx + taps <= len) {
        for (int t = 0; t < taps; ++t) acc += x[idx + t] * (h0[t] + mu * (h1[t] - h0[t]));
    } else {
        for (int t = 0; t < taps; ++t) {
            long j = (idx + t) % len;
            if (j < 0) j += len;
            acc += x[j] * (h0[t] + mu * (h1[t] - h0[t]));
        }
    }
    return acc;
}

void RefPlayer::render(const RefAudio& a, double seconds, float* const* out, int numOut, int n) const {
    const long len = a.length();
    if (len <= 0) {
        for (int c = 0; c < numOut; ++c) std::fill(out[c], out[c] + n, 0.0f);
        return;
    }
    double pos = std::fmod(seconds * a.sampleRate, (double) len);
    if (pos < 0) pos += (double) len;
    // a tiny negative remainder (e.g. cued to 0:00, where the position is a difference of two
    // nearly equal times) rounds to exactly len when len is added: wrap it, or the exact path
    // below would read one sample past the end
    if (pos >= (double) len) pos = 0.0;
    const int srcCh = a.numChannels();
    const bool exact = stepSrc == 1.0 && pos == std::floor(pos);
    for (int c = 0; c < numOut; ++c) {
        const float* x = a.ch[std::min(c, srcCh - 1)].data();
        if (exact) {
            long j = (long) pos;
            for (int i = 0; i < n; ++i) {
                out[c][i] = x[j];
                if (++j >= len) j = 0;
            }
        } else {
            double q = pos;
            for (int i = 0; i < n; ++i) {
                out[c][i] = read(x, len, q);
                q += stepSrc;
                if (q >= (double) len) q -= (double) len;
            }
        }
    }
}

} // namespace eclipze
