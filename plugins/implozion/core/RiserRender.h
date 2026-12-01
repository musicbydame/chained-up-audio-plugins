#pragma once
// IMPLOZION's riser: the reverb of a hit, played backwards so it swells into the hit.
//
// The reverb is a synthesised impulse response (not an algorithmic loop): per channel, white
// noise is split into six bands, each band decays at its own rate (highs faster when darker),
// with optional early reflections and decorrelated left/right. The tail starts at full level
// (a few ms of smoothing only): reversed, that is the riser's loudest point, right on the hit.
// That gives dense, smooth tails with no metallic ringing. Rendering is offline (any thread but
// the audio thread): the hit is convolved with the IR by FFT, the tail is reversed so it ends on
// the hit's onset, then shaped (tension, filter sweep, low cut) and set to a level relative to
// the hit, so every riser comes out at the same place in the mix.

#include "Fft.h"

#include <cstdint>
#include <vector>

namespace implozion {

enum class Space { Hall, Plate, Cathedral, Room, Dark, Shimmer, Air, Count };
enum class Fx { Off, Chorus, Flanger, Telephone, LoFi, Underwater, PitchRise, PingPong, Count };
enum class TremShape { Smooth, Gate, Ramp };

struct RenderParams {
    Space space = Space::Hall;
    float decaySec = 3.5f;  // RT60 in the mids, before the space's own scaling
    float tone = 0.0f;      // -1 dark .. +1 bright
    float width = 0.8f;     // 0 mono .. 1 fully decorrelated
    float tension = 0.0f;   // 0 natural swell .. 1 held back until the end
    float sweep = 0.0f;     // 0 off .. 1 a low pass opens from ~180 Hz across the riser
    float lowCutHz = 150.0f;
    float levelDb = 0.0f;   // riser level relative to the hit (0 = a little under the hit)
    // creative effect on the riser
    Fx fx = Fx::Off;
    float fxAmount = 0.5f;  // 0..1
    // tremolo, locked so a pulse lands on the hit
    float tremDepth = 0.0f; // 0 off .. 1 full
    double tremBeats = 0.25; // one cycle, in beats, at the hit (1/16 = 0.25)
    TremShape tremShape = TremShape::Smooth;
    float tremAccel = 0.0f; // 0 steady .. 1 starts at a quarter of the rate and speeds up into the hit
    double bpm = 120.0;
};


struct Riser {
    std::vector<float> ch[2];
    int length() const { return (int) ch[0].size(); }
};

// The effects and tremolo on their own (used by render; exposed for tests). The riser ends at
// the hit, so synced patterns are measured back from its last sample.
void applyFx(Riser&, const RenderParams&, double fs);
void applyTremolo(Riser&, const RenderParams&, double fs);

// Mean RT60 of a space's mid band for the given decay setting (for display / tests).
float effectiveDecay(const RenderParams&);

class RiserRenderer {
public:
    // source: the hit, `preroll` samples before its onset then the hit itself (srcLen in total).
    // The riser is `riserLen` samples and ends exactly where the hit's onset is. Allocates.
    void render(const float* const* source, int srcCh, int srcLen, int preroll, double fs, int riserLen, const RenderParams&,
                Riser& out);

    // The impulse response the renderer would use (two channels, `len` samples). For tests.
    static void synthesiseIr(const RenderParams&, double fs, int len, std::vector<float>& left, std::vector<float>& right,
                             uint32_t seed = 0x1D1A5u);

private:
    struct IrKey {
        int space = -1, len = 0, fftSize = 0;
        float decay = 0, tone = 0;
        double fs = 0;
        bool operator==(const IrKey& o) const {
            auto same = [](double a, double b) { return !(a < b) && !(b < a); };
            return space == o.space && len == o.len && fftSize == o.fftSize && same(decay, o.decay) && same(tone, o.tone) && same(fs, o.fs);
        }
    };
    // Kept between renders: the IR's spectrum (re-rendering with other settings reuses it) and the
    // FFT setup. The work buffers are per render, so an idle renderer holds only these.
    IrKey cached;
    std::vector<float> irRe[2], irIm[2];
    umbra::Fft fft;
    int fftMax = 0;
};

} // namespace implozion
