#pragma once
// Lines the bass up with the kick. Recoil only outputs the bass, so the bass is what turns: 0..180
// degrees through a first-order all-pass (the angle is exact at kRefHz), 180..360 the same with the
// polarity flipped. The two halves meet without a step, so any change glides all the way round.
//
// It also measures how the low ends of the kick and the bass meet while the kick sounds:
//   match = 2 * sum(kick * bass) / (sum(kick^2) + sum(bass^2))
// -1 they cancel, +1 they add up, 0 neutral. A bass that is ducked away under the kick reads near
// 0: it can't cancel anything.

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>

namespace recoil {

class PhaseAlign {
public:
    static constexpr double kRefHz = 60.0;
    static constexpr int kSnap = 240;             // ~80 ms of the low end around a kick
    static constexpr int kSnapLead = 60;          // the first ~20 ms only settle the filter
    static constexpr double kSnapRate = 3000.0;   // near enough at every sample rate, for drawing

    // An angle gliding to its target the short way round. The engine and the editor both use it.
    struct Glide {
        double goal = 0, mid = 0, now = 0; // degrees, unwrapped
        void snap(double deg) { goal = mid = now = deg; }
        void aim(double deg);
        void step(double dt, bool slow);   // slow: Auto's glide
        bool moving() const { return now != goal; }
    };

    void prepare(double sampleRate);
    void reset(double targetDeg);
    // Once per control interval, before its samples.
    // autoWaits: Auto's answer couldn't be used now (bypassed, exporting), so it doesn't look for one.
    void tick(double targetDeg, bool autoOn, bool autoWaits, double dt);
    bool active() const { return active_; }       // false until the next tick: process() would change nothing
    bool measuring() const { return measuring_; } // false: analyse() has nothing to do
    // While active, one sample; f is its position 0..1 in the interval, first marks the interval's first sample.
    double process(int channel, double x, double f, bool first);
    // The match over the last ~15 ms, for the graphs: as it is and with the bass turned 90 degrees,
    // which together give it at any angle; and how loud the kick is against its peak. -127..127.
    struct Local {
        std::int8_t at0 = 0, at90 = 0, kick = 0;
        float match(float cosine, float sine) const { return std::clamp(((float) at0 * cosine + (float) at90 * sine) / 127.0f, -1.0f, 1.0f); }
        float level() const { return (float) kick / 127.0f; }
    };
    Local local() const { return local_; } // audio thread
    // Mono, lined up in time: the kick, the bass as it came in, and after ducking (not turned).
    void analyse(const float* kick, const float* in, const float* ducked, int n);

    // A session was loaded with Auto on: hold the angle it was saved with instead of listening again.
    // With false, forget that: Auto went off, maybe with no audio running to notice it.
    void holdAuto(bool on) { hold_.store(on); suggestion_.store(-1); if (!on) autoOff_.store(true); }
    // Message thread: the angle Auto wants (0..359), or -1 for nothing new.
    int takeSuggestion() { return suggestion_.exchange(-1); }

    // The editor is open and shows the readings. Without it, and with Auto off, nothing is measured.
    void watch(bool on) { watched_.store(on); }

    // ---- UI (any thread) ----
    float preMatch() const { return pre_.load(std::memory_order_relaxed); }
    // After the duck, with the bass turned to deg: known for every angle, so a reading can follow a glide.
    float postMatch(double deg) const;
    bool hearsKick() const { return kickOn_.load(std::memory_order_relaxed); }
    bool listening() const { return listening_.load(std::memory_order_relaxed); }
    void snapshot(float* kick, float* bass) const; // kSnap each; the bass is ducked, not turned
    static void turn(const float* in, float* out, int n, double deg, double sampleRate);

private:
    static double gain(double deg, double tanRef); // the all-pass's low-pass gain, deg 0..180
    static constexpr int kAngles = 12;             // every 15 degrees; the flipped half mirrors them
    struct Low { double s1 = 0, s2 = 0; };
    double low(Low&, double x) const;
    void clearMeasurement();
    void clearSignal();
    void measure(double k, double in, double ducked);
    void onKick();
    double matchAt(double deg) const;

    double fs_ = 48000.0, tan_ = 0.004;
    // the turn
    Glide glide_;
    double target_ = 0.0;
    int half_ = 0;                       // which 180 degree half `now` is in; odd is flipped
    double sign_ = 1.0, g0_ = 1.0, g1_ = 1.0;
    bool active_ = false, woke_ = false, swap_ = false, up_ = true;
    double oldSign_ = 1.0, oldG_ = 1.0;
    double s_[2] {}, bump_[2] {}, bumpDecay_ = 0.0;

    // the measurement, at about 3 kHz
    double la1_ = 0, la2_ = 0, la3_ = 0;
    Low lowKick_, lowIn_, lowDuck_;
    int every_ = 16, count_ = 0;
    double envRel_ = 0, peakRel_ = 0, leakSlow_ = 0, leakFast_ = 0;
    double env_ = 0, peak_ = 0;
    bool open_ = false;
    int sinceKick_ = 0, quiet_ = 0;
    double angleGain_[kAngles] {}, angleState_[kAngles] {}, kb_[kAngles] {}, kk_ = 0, bb_ = 0;
    Local local_;
    double leakLocal_ = 0, lKk_ = 0, lBb_ = 0, lKb_ = 0, lKb90_ = 0;
    double fKk_ = 0, fIn_ = 0, fKin_ = 0, fBb_ = 0, fKb_[kAngles] {};
    float ringKick_[kSnap] {}, ringBass_[kSnap] {};
    int ringPos_ = 0;

    bool measuring_ = false, auto_ = false, settled_ = false;
    bool carried_ = false;               // some of the measurement is from before a reset
    int cut_ = 0;                        // a reset cut a kick short: opening again before this runs out is still that kick
    int kicks_ = 0, worse_ = 0, best_ = 0; // best_: the angle that adds up best, 0..359
    std::atomic<bool> watched_ { false }, hold_ { false }, autoOff_ { false }, kickOn_ { false }, listening_ { false };
    std::atomic<int> suggestion_ { -1 };
    std::atomic<float> pre_ { 0.0f };
    std::array<std::atomic<float>, kAngles> post_ {};
    std::array<std::atomic<float>, kSnap> snapKick_ {}, snapBass_ {};
};

} // namespace recoil
