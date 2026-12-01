#pragma once
// Plays a decoded reference track at the host's sample rate from any position, so it can follow
// the host's timeline (seek, loop, jump) without a streaming resampler's state. Rate conversion
// is a windowed-sinc read (32 taps, Kaiser), and a same-rate track at whole-sample positions is
// copied bit for bit.

#include <vector>

namespace eclipze {

struct RefAudio {
    std::vector<float> ch[2]; // ch[1] is empty for a mono file
    double sampleRate = 48000.0;
    long length() const { return (long) ch[0].size(); }
    int numChannels() const { return ch[1].empty() ? 1 : 2; }
    double seconds() const { return sampleRate > 0 ? (double) length() / sampleRate : 0.0; }
};

class RefPlayer {
public:
    static constexpr int kHalfTaps = 16, kPhases = 512;

    // hostRate: the rate render() writes at.
    void prepare(double sourceRate, double hostRate);

    // Writes n samples starting at `seconds` into the track (wrapping around its end) into out[0..1].
    // A mono track goes to both outputs.
    void render(const RefAudio&, double seconds, float* const* out, int numOut, int n) const;

    double step() const { return stepSrc; } // source samples per output sample

private:
    float read(const float* x, long len, double pos) const;
    double stepSrc = 1.0;
    std::vector<float> table; // (kPhases + 1) rows of 2 * kHalfTaps
};

} // namespace eclipze
