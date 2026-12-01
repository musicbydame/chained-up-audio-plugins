#pragma once
// De-master: an approximate undo of mastering on a reference track.
//
// A master's limiter and clipper flatten the peaks that start each hit, and its bus compression
// evens out loud and quiet sections. Neither can be undone exactly (the original peaks are gone),
// so this rebuilds them by ear:
//  - transient restore: where a fast envelope rises above a slow one (the start of a hit), the
//    signal is turned up, by more the bigger the jump, so hits stand out again
//  - expansion: a passage quieter than the recent loud sections is pushed down a little, giving
//    back some of the movement the bus compressor took away (loud sections stay where they are)
// A short lookahead delay lets each boost start just before its hit. Steady sounds (a held bass
// note, a pad) sit below the restore's knee and pass unchanged.

#include <vector>

namespace eclipze {

class DeMaster {
public:
    static constexpr double kLookaheadMs = 3.0;
    static constexpr double kMaxBoostDb = 12.0;

    void prepare(double sampleRate, int numChannels);
    void reset();
    void setAmount(float amount01) { amount = amount01 < 0.0f ? 0.0f : amount01 > 1.0f ? 1.0f : amount01; }
    float getAmount() const { return amount; }
    int latencySamples() const { return delay; }

    // In place. Amount 0 is the input delayed by latencySamples(), bit for bit.
    void process(float* const* channels, int numChannels, int numSamples);

    float lastGainDb() const { return lastDb; } // the gain on the last sample, for the meter

private:
    double fs = 48000.0;
    int numCh = 2, delay = 0, writePos = 0;
    std::vector<float> line[2];
    float amount = 0.0f, lastDb = 0.0f;
    // envelopes (linear peak followers) and the smoothed gain
    double fastEnv = 0, slowEnv = 0, slowDb = -120, longDb = -120, gainDb = 0;
    double fastAtt = 0, fastRel = 0, slowAtt = 0, slowRel = 0, levelCoef = 0, longAtt = 0, longCoef = 0, gainAtt = 0, gainRel = 0;
};

} // namespace eclipze
