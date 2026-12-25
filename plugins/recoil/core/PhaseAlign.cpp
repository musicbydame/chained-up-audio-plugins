#include "PhaseAlign.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace recoil {

void PhaseAlign::Glide::aim(double deg) { goal = deg + 360.0 * std::nearbyint((mid - deg) / 360.0); }

void PhaseAlign::Glide::step(double dt, bool slow) {
    if (!moving()) return;
    // two one-poles: it eases in as well as out. By hand ~0.4 s, Auto ~0.9 s
    const double a = 1.0 - std::exp(-dt / (slow ? 0.16 : 0.07));
    mid += (goal - mid) * a;
    now += (mid - now) * a;
    if (std::fabs(goal - now) < 0.01 && std::fabs(goal - mid) < 0.01) mid = now = goal;
}

double PhaseAlign::gain(double deg, double tanRef) {
    return deg <= 0.0 ? 1.0 : tanRef / (tanRef + std::tan(std::min(deg, 179.99) * M_PI / 360.0));
}

void PhaseAlign::prepare(double fs) {
    if (fs != fs_) clearMeasurement();
    fs_ = fs;
    tan_ = std::tan(M_PI * kRefHz / fs);
    bumpDecay_ = std::exp(-1.0 / (fs * 0.005));
    // 150 Hz Butterworth low-pass: where a kick and a bass can cancel
    const double g = std::tan(M_PI * 150.0 / fs), k = std::sqrt(2.0);
    la1_ = 1.0 / (1.0 + g * (g + k));
    la2_ = g * la1_;
    la3_ = g * la2_;
    every_ = std::max(1, (int) std::lround(fs / kSnapRate));
    const double dt = every_ / fs;
    envRel_ = std::exp(-dt / 0.025);
    peakRel_ = std::exp(-dt / 3.0);
    leakSlow_ = std::exp(-dt / 1.2); // counted only while a kick sounds: about 8 kicks
    leakFast_ = std::exp(-dt / 0.3);
    leakLocal_ = std::exp(-dt / 0.015);
    for (int i = 0; i < kAngles; ++i) angleGain_[i] = gain(15.0 * i, std::tan(M_PI * kRefHz * dt));
}

void PhaseAlign::reset(double targetDeg) {
    target_ = std::fmod(targetDeg, 360.0);
    glide_.snap(target_);
    half_ = (int) std::floor(target_ / 180.0);
    sign_ = half_ & 1 ? -1.0 : 1.0;
    g0_ = g1_ = gain(target_ - 180.0 * half_, tan_);
    active_ = sign_ < 0.0 || g1_ != 1.0;
    swap_ = false;
    s_[0] = s_[1] = bump_[0] = bump_[1] = 0.0;
    // Hosts reset on every start, stop or loop: while Auto listens, the kicks it heard still count.
    if (!auto_ || settled_ || hold_.load() || autoOff_.load()) return clearMeasurement();
    if (open_) cut_ = (int) (0.05 * kSnapRate);
    clearSignal();
    carried_ = true;
}

void PhaseAlign::clearMeasurement() {
    clearSignal();
    peak_ = kk_ = bb_ = 0.0;
    std::fill(std::begin(kb_), std::end(kb_), 0.0);
    kicks_ = cut_ = 0;
    carried_ = false;
}

// The audio running through and the readings, but not what Auto has learnt.
void PhaseAlign::clearSignal() {
    lowKick_ = lowIn_ = lowDuck_ = {};
    count_ = 0;
    env_ = 0.0;
    open_ = false;
    sinceKick_ = quiet_ = 0;
    std::fill(std::begin(angleState_), std::end(angleState_), 0.0);
    fKk_ = fIn_ = fKin_ = fBb_ = 0.0;
    std::fill(std::begin(fKb_), std::end(fKb_), 0.0);
    local_ = {};
    lKk_ = lBb_ = lKb_ = lKb90_ = 0.0;
    kickOn_.store(false);
    pre_.store(0.0f);
    for (auto& v : post_) v.store(0.0f);
}

void PhaseAlign::tick(double targetDeg, bool autoOn, bool autoWaits, double dt) {
    if (autoOff_.exchange(false)) auto_ = false;
    if (autoOn != auto_) {
        auto_ = autoOn;
        if (carried_) clearMeasurement(); // a new request: nothing from before a reset
        settled_ = false;
        worse_ = 0;
        suggestion_.store(-1);
    }
    if (auto_ && hold_.exchange(false)) settled_ = true;
    if (const bool on = auto_ || watched_.load(std::memory_order_relaxed); on != measuring_) {
        measuring_ = on;
        clearMeasurement();
    }
    if (autoWaits) kicks_ = worse_ = 0;
    // four whole kicks are enough; with the editor open they were heard before Auto was clicked
    if (auto_ && !settled_ && kicks_ >= 5) {
        settled_ = true;
        if (matchAt(best_) - matchAt(target_) >= 0.12) suggestion_.store(best_); // worth about half a dB of low end
    }
    listening_.store(auto_ && !settled_, std::memory_order_relaxed);

    const double t = std::fmod(targetDeg, 360.0);
    if (t != target_) { target_ = t; glide_.aim(t); }

    g0_ = g1_;
    swap_ = false;
    if (glide_.moving()) {
        glide_.step(dt, auto_);
        const int half = (int) std::floor(glide_.now / 180.0);
        g1_ = gain(glide_.now - 180.0 * half, tan_);
        if (half != half_) { // over a seam: the same sound from the other half's filter
            swap_ = true;
            up_ = half > half_;
            oldSign_ = sign_;
            oldG_ = g0_;
            sign_ = half & 1 ? -1.0 : 1.0;
            g0_ = up_ ? 1.0 : 0.0;
            half_ = half;
        }
        if (!glide_.moving()) { // arrived: back to 0..360
            const int turns = (int) std::floor(glide_.now / 360.0);
            glide_.snap(target_);
            half_ -= 2 * turns;
        }
    }
    const bool was = active_;
    active_ = swap_ || sign_ < 0.0 || g0_ != 1.0 || g1_ != 1.0 || bump_[0] != 0.0 || bump_[1] != 0.0;
    woke_ = active_ && !was;
}

double PhaseAlign::process(int c, double x, double f, bool first) {
    double& s = s_[c];
    if (woke_ && first) s = x; // at 0 degrees the filter's state is its input
    double& bump = bump_[c];
    if (swap_ && first) {
        const double before = oldSign_ * (2.0 * (s + oldG_ * (x - s)) - x);
        s = up_ ? x : 0.0;
        bump += before - sign_ * (2.0 * (s + g0_ * (x - s)) - x); // what still differs fades out
    }
    const double g = g0_ + (g1_ - g0_) * f;
    double y;
    if (g == 1.0) {
        s = x;
        y = sign_ * x;
    } else {
        const double v = (x - s) * g, lp = s + v;
        s = lp + v;
        y = sign_ * (2.0 * lp - x);
    }
    y += bump;
    bump *= bumpDecay_;
    if (std::fabs(bump) < 1e-9) bump = 0.0;
    return y;
}

void PhaseAlign::turn(const float* in, float* out, int n, double deg, double fs) {
    deg = std::fmod(std::fmod(deg, 360.0) + 360.0, 360.0);
    const double sign = deg >= 180.0 ? -1.0 : 1.0;
    const double g = gain(deg >= 180.0 ? deg - 180.0 : deg, std::tan(M_PI * kRefHz / fs));
    double s = 0.0;
    for (int i = 0; i < n; ++i) {
        const double v = (in[i] - s) * g, lp = s + v;
        s = lp + v;
        out[i] = (float) (sign * (2.0 * lp - in[i]));
    }
}

double PhaseAlign::low(Low& l, double x) const {
    const double v3 = x - l.s2, v1 = la1_ * l.s1 + la2_ * v3, v2 = l.s2 + la2_ * l.s1 + la3_ * v3;
    l.s1 = 2.0 * v1 - l.s1;
    l.s2 = 2.0 * v2 - l.s2;
    return v2;
}

void PhaseAlign::analyse(const float* kick, const float* in, const float* ducked, int n) {
    for (int i = 0; i < n; ++i) {
        const double k = low(lowKick_, kick[i]), a = low(lowIn_, in[i]), d = low(lowDuck_, ducked[i]);
        if (++count_ < every_) continue;
        count_ = 0;
        measure(k, a, d);
    }
}

void PhaseAlign::measure(double k, double in, double ducked) {
    ringKick_[ringPos_] = (float) k;
    ringBass_[ringPos_] = (float) ducked;
    ringPos_ = (ringPos_ + 1) % kSnap;

    if (cut_ > 0) --cut_;
    env_ = std::max(std::fabs(k), env_ * envRel_);
    peak_ = std::max(env_, peak_ * peakRel_);
    const bool open = peak_ > 0.003 && env_ > peak_ * (open_ ? 0.15 : 0.35);
    if (open && !open_) {
        onKick();
        kickOn_.store(true, std::memory_order_relaxed);
        sinceKick_ = 1;
        quiet_ = 0;
    } else if (!open && ++quiet_ > (int) (2.5 * kSnapRate)) {
        kickOn_.store(false, std::memory_order_relaxed);
        quiet_ = 0;
    }
    open_ = open;
    if (sinceKick_ > 0 && ++sinceKick_ > kSnap - kSnapLead) { // the drawn part starts at the kick
        sinceKick_ = 0;
        for (int i = 0; i < kSnap; ++i) {
            const int at = (ringPos_ + i) % kSnap;
            snapKick_[(size_t) i].store(ringKick_[at], std::memory_order_relaxed);
            snapBass_[(size_t) i].store(ringBass_[at], std::memory_order_relaxed);
        }
    }

    double turned[kAngles];
    for (int i = 0; i < kAngles; ++i) {
        const double v = (ducked - angleState_[i]) * angleGain_[i], lp = angleState_[i] + v;
        angleState_[i] = i == 0 ? ducked : lp + v;
        turned[i] = 2.0 * lp - ducked;
    }
    lKk_ = lKk_ * leakLocal_ + k * k;
    lBb_ = lBb_ * leakLocal_ + ducked * ducked;
    lKb_ = lKb_ * leakLocal_ + k * turned[0];
    lKb90_ = lKb90_ * leakLocal_ + k * turned[kAngles / 2];
    const double to = 2.0 * 127.0 / std::max(1e-9, lKk_ + lBb_);
    local_.at0 = (std::int8_t) std::clamp(lKb_ * to, -127.0, 127.0);
    local_.at90 = (std::int8_t) std::clamp(lKb90_ * to, -127.0, 127.0);
    local_.kick = (std::int8_t) (peak_ > 0.003 ? 127.0 * env_ / peak_ : 0.0);
    if (!open) return;

    kk_ = kk_ * leakSlow_ + k * k;
    bb_ = bb_ * leakSlow_ + ducked * ducked;
    for (int i = 0; i < kAngles; ++i) kb_[i] = kb_[i] * leakSlow_ + k * turned[i];

    fKk_ = fKk_ * leakFast_ + k * k;
    fIn_ = fIn_ * leakFast_ + in * in;
    fKin_ = fKin_ * leakFast_ + k * in;
    fBb_ = fBb_ * leakFast_ + ducked * ducked;
    pre_.store((float) (2.0 * fKin_ / std::max(1e-12, fKk_ + fIn_)), std::memory_order_relaxed);
    for (int i = 0; i < kAngles; ++i) {
        fKb_[i] = fKb_[i] * leakFast_ + k * turned[i];
        post_[(size_t) i].store((float) (2.0 * fKb_[i] / std::max(1e-12, fKk_ + fBb_)), std::memory_order_relaxed);
    }
}

// Between the 15 degree steps; at(0..11) are the first half turn, the second mirrors them.
template <class At>
static double betweenAngles(double deg, int steps, At at) {
    const double x = (deg - 360.0 * std::floor(deg / 360.0)) / 180.0 * steps;
    const int i = (int) std::floor(x);
    auto turned = [&](int j) { j %= 2 * steps; return j < steps ? (double) at(j) : -(double) at(j - steps); };
    return turned(i) + (turned(i + 1) - turned(i)) * (x - i);
}

double PhaseAlign::matchAt(double deg) const {
    return 2.0 * betweenAngles(deg, kAngles, [this](int i) { return kb_[i]; }) / std::max(1e-12, kk_ + bb_);
}

float PhaseAlign::postMatch(double deg) const {
    return (float) betweenAngles(deg, kAngles, [this](int i) { return post_[(size_t) i].load(std::memory_order_relaxed); });
}

// A new kick starts: find the best angle from what the kicks before it showed.
void PhaseAlign::onKick() {
    if (cut_ == 0) kicks_ = std::min(kicks_ + 1, 5);
    cut_ = 0;
    if (kk_ <= 0.0) return;
    int best = 0;
    for (int i = 1; i < 2 * kAngles; ++i)
        if (matchAt(15.0 * i) > matchAt(15.0 * best)) best = i;
    // the peak between the 15 degree steps, from a parabola through the best three
    const double a = matchAt(15.0 * (best + 2 * kAngles - 1)), b = matchAt(15.0 * best), c = matchAt(15.0 * (best + 1));
    const double bend = a - 2.0 * b + c;
    const double deg = 15.0 * (best + (bend < 0.0 ? std::clamp(0.5 * (a - c) / bend, -0.5, 0.5) : 0.0));
    best_ = ((int) std::lround(deg) + 360) % 360;
    if (!auto_ || !settled_) return;
    const double gained = matchAt(15.0 * best) - matchAt(target_);
    // hold, unless it stays clearly worse than it could be for four kicks
    worse_ = gained > 0.25 ? worse_ + 1 : 0;
    if (worse_ < 4) return;
    worse_ = 0;
    suggestion_.store(best_);
}

void PhaseAlign::snapshot(float* kick, float* bass) const {
    for (int i = 0; i < kSnap; ++i) {
        kick[i] = snapKick_[(size_t) i].load(std::memory_order_relaxed);
        bass[i] = snapBass_[(size_t) i].load(std::memory_order_relaxed);
    }
}

} // namespace recoil
