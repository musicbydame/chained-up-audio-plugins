#include "Player.h"

#include <algorithm>
#include <cmath>

namespace pryzm {

namespace {
constexpr double kTwoPi = 6.283185307179586;

inline float blep(double t, double dt) {
    if (t < dt) { t /= dt; return (float) (t + t - t * t - 1.0); }
    if (t > 1.0 - dt) { t = (t - 1.0) / dt; return (float) (t * t + t + t + 1.0); }
    return 0.0f;
}
inline float saw(double ph, double dt) { return (float) (2.0 * ph - 1.0) - blep(ph, dt); }
inline float onePole(float fc, double fs) { return (float) (1.0 - std::exp(-kTwoPi * std::min<double>(fc, fs * 0.45) / fs)); }
} // namespace

void Synth::prepare(double sampleRate) {
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    kill();
}

void Synth::kill() {
    for (auto& v : voices) v = Voice {};
}

void Synth::allOff() {
    for (auto& v : voices) v.held = false;
}

int Synth::activeVoices() const {
    int n = 0;
    for (const auto& v : voices) n += v.on ? 1 : 0;
    return n;
}

void Synth::noteOn(int midi, float velocity, bool bass) {
    // a free voice, else the quietest released one, else the oldest
    Voice* pick = nullptr;
    for (auto& v : voices)
        if (!v.on) { pick = &v; break; }
    if (pick == nullptr)
        for (auto& v : voices)
            if (!v.held && (pick == nullptr || v.env < pick->env)) pick = &v;
    if (pick == nullptr)
        for (auto& v : voices)
            if (pick == nullptr || v.age < pick->age) pick = &v;
    Voice& v = *pick;
    v = Voice {};
    v.on = v.held = true;
    v.bass = bass;
    v.midi = midi;
    v.vel = std::clamp(velocity, 0.0f, 1.0f);
    v.inc = 440.0 * std::pow(2.0, (midi - 69) / 12.0) / fs;
    v.sound = sound;
    v.age = ++clock;
    v.modEnv = 1.0f;
    v.fenv = 1.0f;
    v.ph[1] = 0.33; v.ph[2] = 0.71; // spread the detuned saws
    panFlip = 1.0f - panFlip;
    v.pan = bass ? 0.5f : 0.5f + (panFlip > 0.5f ? 0.14f : -0.14f) * (float) std::clamp((midi - 48) / 36.0, 0.2, 1.0);
}

void Synth::noteOff(int midi, bool bass) {
    for (auto& v : voices)
        if (v.on && v.held && v.midi == midi && v.bass == bass) v.held = false;
}

void Synth::render(float* l, float* r, int n) {
    for (auto& v : voices) {
        if (!v.on) continue;
        const double dt = v.inc;
        // per-sound envelope speeds
        float att = 0.0f, dec = 1.0f, rel = 0.0f, gain = 0.1f;
        if (v.bass) { att = onePole(1.0f / 0.005f, fs); rel = (float) std::exp(-1.0 / (0.12 * fs)); gain = 0.2f; }
        else switch (v.sound) {
            case Sound::Pad: att = onePole(1.0f / 0.06f, fs); rel = (float) std::exp(-1.0 / (0.45 * fs)); gain = 0.075f; break;
            case Sound::Keys: att = onePole(1.0f / 0.002f, fs); dec = (float) std::exp(-1.0 / (1.8 * fs)); rel = (float) std::exp(-1.0 / (0.25 * fs)); gain = 0.13f; break;
            case Sound::Pluck: case Sound::Count: att = onePole(1.0f / 0.002f, fs); dec = (float) std::exp(-1.0 / (0.55 * fs)); rel = (float) std::exp(-1.0 / (0.15 * fs)); gain = 0.1f; break;
        }
        const float modDecay = (float) std::exp(-1.0 / (0.3 * fs)), fDecay = (float) std::exp(-1.0 / (0.18 * fs));
        const float gl = std::sqrt(1.0f - v.pan), gr = std::sqrt(v.pan);
        for (int i = 0; i < n; ++i) {
            // envelope
            if (v.held) {
                if (v.sound == Sound::Pad || v.bass) v.env += (1.0f - v.env) * att;
                else {
                    if (v.attacking && v.env < 0.98f) v.env += (1.0f - v.env) * att;
                    else { v.attacking = false; v.env *= dec; }
                }
            } else {
                v.env *= rel;
            }
            float s;
            if (v.bass) {
                const float sine = (float) std::sin(kTwoPi * v.ph[0]);
                const float sw = saw(v.ph[0], dt);
                v.lp1 += (0.25f * sw - v.lp1) * onePole(320.0f, fs);
                s = sine * 0.8f + v.lp1;
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
            } else if (v.sound == Sound::Pad) {
                const double d1 = dt * 0.99538, d2 = dt * 1.00405; // -8 / +7 cents
                float x = saw(v.ph[0], dt) + saw(v.ph[1], d1) + saw(v.ph[2], d2);
                x += 0.6f * (float) std::sin(kTwoPi * v.ph[3]);
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                v.ph[1] += d1; if (v.ph[1] >= 1.0) v.ph[1] -= 1.0;
                v.ph[2] += d2; if (v.ph[2] >= 1.0) v.ph[2] -= 1.0;
                v.ph[3] += dt * 0.5; if (v.ph[3] >= 1.0) v.ph[3] -= 1.0;
                v.fenv *= fDecay;
                const float fc = 700.0f + 1500.0f * v.vel + 900.0f * v.fenv;
                const float a = onePole(fc, fs);
                v.lp1 += (x - v.lp1) * a;
                v.lp2 += (v.lp1 - v.lp2) * a;
                s = v.lp2;
            } else if (v.sound == Sound::Keys) {
                v.modEnv *= modDecay;
                const double mod = std::sin(kTwoPi * v.ph[1]) * (0.4 + 1.8 * v.modEnv * v.vel);
                const float tine = (float) std::sin(kTwoPi * v.ph[2]) * 0.18f * v.modEnv * v.modEnv;
                s = (float) std::sin(kTwoPi * v.ph[0] + mod) + tine;
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                v.ph[1] += dt; if (v.ph[1] >= 1.0) v.ph[1] -= 1.0;
                v.ph[2] += dt * 14.0; if (v.ph[2] >= 1.0) v.ph[2] -= std::floor(v.ph[2]);
            } else {
                v.fenv *= fDecay;
                const float x = saw(v.ph[0], dt) + 0.5f * saw(v.ph[1], dt * 1.003);
                v.ph[0] += dt; if (v.ph[0] >= 1.0) v.ph[0] -= 1.0;
                v.ph[1] += dt * 1.003; if (v.ph[1] >= 1.0) v.ph[1] -= 1.0;
                const float a = onePole(350.0f + 4200.0f * v.fenv * v.fenv * (0.5f + 0.5f * v.vel), fs);
                v.lp1 += (x - v.lp1) * a;
                v.lp2 += (v.lp1 - v.lp2) * a;
                s = v.lp2;
            }
            const float out = s * v.env * gain * (0.45f + 0.55f * v.vel);
            l[i] += out * gl;
            r[i] += out * gr;
        }
        if (!v.held && v.env < 1e-4f) v.on = false;
        if (v.held && v.env < 1e-5f && v.sound != Sound::Pad && !v.bass) v.on = false; // decayed away
    }
}

void Player::prepare(double sampleRate) {
    fs = sampleRate > 0.0 ? sampleRate : 48000.0;
    syn.prepare(fs);
    nActive = 0;
    last = -1.0;
}

void Player::stop() {
    syn.allOff();
    nActive = 0;
    last = -1.0;
}

void Player::fire(double from, double to) {
    if (data == nullptr || data->events.empty()) return;
    const auto& ev = data->events;
    auto it = std::lower_bound(ev.begin(), ev.end(), from, [](const NoteEvent& e, double b) { return e.start < b - 1e-9; });
    for (; it != ev.end() && it->start < to - 1e-9; ++it) {
        // retrigger: release the same note first
        for (int i = 0; i < nActive; ++i)
            if (active[(size_t) i].midi == it->midi && active[(size_t) i].bass == it->bass) {
                syn.noteOff(it->midi, it->bass);
                active[(size_t) i] = active[(size_t) --nActive];
                break;
            }
        syn.noteOn(it->midi, it->velocity, it->bass);
        if (nActive < (int) active.size()) active[(size_t) nActive++] = { it->midi, it->bass, it->length };
    }
}

void Player::process(float* l, float* r, int n, double startBeat, double bpm, bool jump, bool withAudio, float chordGain, float audioGain, double audioBpm) {
    if (jump) { syn.allOff(); nActive = 0; }
    const double bps = std::max(1.0, bpm) / 60.0 / fs; // beats per sample
    const double loop = data != nullptr ? std::max(0.25, data->loopBeats) : 16.0;
    constexpr int kChunk = 32;
    float bufL[kChunk], bufR[kChunk];
    for (int off = 0; off < n; off += kChunk) {
        const int len = std::min(kChunk, n - off);
        const double b0 = startBeat + off * bps, b1 = b0 + len * bps;
        // note-offs: active lengths count down in beats
        for (int i = 0; i < nActive;) {
            auto& a = active[(size_t) i];
            a.end -= len * bps;
            if (a.end <= 0.0) { syn.noteOff(a.midi, a.bass); a = active[(size_t) --nActive]; }
            else ++i;
        }
        if (data != nullptr && b0 >= 0.0) {
            const double p0 = std::fmod(b0, loop), p1 = p0 + (b1 - b0);
            fire(p0, std::min(p1, loop));
            if (p1 > loop) fire(0.0, p1 - loop);
        }
        std::fill(bufL, bufL + len, 0.0f);
        std::fill(bufR, bufR + len, 0.0f);
        syn.render(bufL, bufR, len);
        for (int i = 0; i < len; ++i) { l[off + i] += bufL[i] * chordGain; r[off + i] += bufR[i] * chordGain; }
        if (withAudio && data != nullptr && data->clip != nullptr && !data->clip->mono.empty() && b0 >= 0.0) {
            const auto& a0 = data->clip->mono;
            const double secPerBeat = 60.0 / std::max(1.0, audioBpm > 0.0 ? audioBpm : bpm);
            for (int i = 0; i < len; ++i) {
                const double beat = std::fmod(b0 + i * bps, loop);
                const double pos = beat * secPerBeat * data->clip->rate;
                const size_t k = (size_t) pos;
                if (k + 1 >= a0.size()) continue;
                const float fr = (float) (pos - (double) k);
                const float v = (a0[k] + (a0[k + 1] - a0[k]) * fr) * audioGain;
                l[off + i] += v;
                r[off + i] += v;
            }
        }
    }
    last = startBeat + n * bps;
}

} // namespace pryzm
