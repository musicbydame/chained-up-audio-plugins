#include "BassSynth.h"

#include <algorithm>
#include <cmath>

namespace seizmic {

namespace {
constexpr double kTwoPi = 6.28318530717958647692;

inline double midiToHz(int midi) {
    return 440.0 * std::pow(2.0, ((double) midi - 69.0) / 12.0);
}

// PolyBLEP antialiasing residual for clean saw/square oscillators at any sample rate.
inline double polyBlep(double t, double dt) {
    if (t < dt) {
        const double x = t / dt;
        return x + x - x * x - 1.0;
    }
    if (t > 1.0 - dt) {
        const double x = (t - 1.0) / dt;
        return x * x + x + x + 1.0;
    }
    return 0.0;
}

inline float softClip(float x) {
    return std::tanh(x);
}
} // namespace

// ============================================================================ MonoBassSynth

void MonoBassSynth::prepare(double sampleRate) {
    fs = std::max(8000.0, sampleRate);
    kill();
}

void MonoBassSynth::reset() {
    kill();
}

void MonoBassSynth::kill() {
    gate = false;
    heldMidi = -1;
    heldCount = 0;
    ampEnv = 0.0f;
    filtEnv = 0.0f;
    fmEnv = 0.0f;
    svfLow = 0.0f;
    svfBand = 0.0f;
    dcX1 = 0.0f;
    dcY1 = 0.0f;
}

void MonoBassSynth::allNotesOff() {
    gate = false;
    heldMidi = -1;
    heldCount = 0;
}

void MonoBassSynth::noteOn(int midi, float vel) {
    const int clamped = std::clamp(midi, 0, 127);
    const bool legato = gate && ampEnv > 0.08f && heldMidi >= 0 && heldMidi != clamped;

    // Push onto mono last-note priority stack
    for (int i = 0; i < heldCount; ++i) {
        if (heldStack[i] == clamped) {
            for (int j = i; j + 1 < heldCount; ++j) heldStack[j] = heldStack[j + 1];
            --heldCount;
            break;
        }
    }
    if (heldCount < 8) heldStack[heldCount++] = clamped;
    else {
        for (int j = 0; j < 7; ++j) heldStack[j] = heldStack[j + 1];
        heldStack[7] = clamped;
    }

    heldMidi = clamped;
    targetHz = midiToHz(clamped);
    velocity = std::clamp(vel, 0.1f, 1.0f);
    gate = true;

    if (!legato) {
        currentHz = targetHz;
        filtEnv = 1.0f;
        fmEnv = 1.0f;
        if (ampEnv < 0.02f) {
            // Reset oscillator phase lightly on fresh attack from silence for consistent sub punch
            phase1 = 0.0;
            phase2 = 0.0;
            phaseMod = 0.0;
        }
    } else {
        // Legato glide: preserve pitch glide sweep and nudge filter gently without hard click
        filtEnv = std::max(filtEnv, 0.45f);
        fmEnv = std::max(fmEnv, 0.35f);
    }
}

void MonoBassSynth::noteOff(int midi) {
    const int clamped = std::clamp(midi, 0, 127);
    for (int i = 0; i < heldCount; ++i) {
        if (heldStack[i] == clamped) {
            for (int j = i; j + 1 < heldCount; ++j) heldStack[j] = heldStack[j + 1];
            --heldCount;
            break;
        }
    }
    if (heldCount > 0) {
        heldMidi = heldStack[heldCount - 1];
        targetHz = midiToHz(heldMidi);
        gate = true;
    } else {
        heldMidi = -1;
        gate = false;
    }
}

void MonoBassSynth::render(float* outL, float* outR, int numSamples, float gain) {
    if (numSamples <= 0) return;

    // Glide time ~48 ms for crisp audible mono-legato house slides
    const double glideCoeff = 1.0 - std::exp(-1.0 / (0.048 * fs));
    const float atkCoeff = 1.0f - std::exp(-1.0f / (float) (0.0025 * fs));
    const float relCoeff = 1.0f - std::exp(-1.0f / (float) (0.028 * fs));
    const float filtDec  = std::exp(-1.0f / (float) ((voice == BassVoice::Acid303 ? 0.14 : 0.11) * fs));
    const float fmDec    = std::exp(-1.0f / (float) (0.085 * fs));
    const float gCoeff   = 1.0f - std::exp(-1.0f / (float) (0.015 * fs));

    for (int i = 0; i < numSamples; ++i) {
        gainSmooth += (gain - gainSmooth) * gCoeff;

        if (!gate && ampEnv < 1e-5f) {
            ampEnv = 0.0f;
            continue;
        }

        // Smooth pitch glide (exponential in Hz)
        currentHz += (targetHz - currentHz) * glideCoeff;
        const double dt = std::clamp(currentHz / fs, 1e-5, 0.45);

        // Envelopes
        if (gate) ampEnv += (1.0f - ampEnv) * atkCoeff;
        else      ampEnv *= (1.0f - relCoeff);
        filtEnv *= filtDec;
        fmEnv   *= fmDec;

        phase1 += dt;
        if (phase1 >= 1.0) phase1 -= 1.0;

        float raw = 0.0f;
        float cutoffHz = 520.0f;
        float reso = 0.25f;

        switch (voice) {
            case BassVoice::DeepSub: {
                // Warm sub sine + clean 2nd & subtle 3rd harmonic so it translates on laptop speakers too
                const double s1 = std::sin(kTwoPi * phase1);
                const double s2 = std::sin(kTwoPi * 2.0 * phase1);
                const double s3 = std::sin(kTwoPi * 3.0 * phase1);
                raw = (float) (0.78 * s1 + 0.22 * s2 + 0.06 * s3);
                cutoffHz = 260.0f + 540.0f * filtEnv * velocity;
                reso = 0.15f;
                break;
            }
            case BassVoice::TechPluck: {
                // Saw + sub-reinforced square through punchy low-pass
                double saw = 2.0 * phase1 - 1.0 - polyBlep(phase1, dt);
                const double sq = (phase1 < 0.5 ? 1.0 : -1.0) + polyBlep(phase1, dt) - polyBlep(std::fmod(phase1 + 0.5, 1.0), dt);
                const double sub = std::sin(kTwoPi * phase1);
                raw = (float) (0.48 * saw + 0.25 * sq + 0.35 * sub);
                cutoffHz = 170.0f + 1950.0f * filtEnv * velocity;
                reso = 0.35f;
                break;
            }
            case BassVoice::LatelyFm: {
                // Classic TX81Z / Lately Bass 2-operator FM punch
                phaseMod += dt * 2.0;
                if (phaseMod >= 1.0) phaseMod -= 1.0;
                const double modIdx = 0.55 + 3.2 * (double) fmEnv * (double) velocity;
                const double mod = std::sin(kTwoPi * phaseMod);
                const double car = std::sin(kTwoPi * phase1 + modIdx * mod);
                const double sub = std::sin(kTwoPi * phase1);
                raw = (float) (0.72 * car + 0.32 * sub);
                cutoffHz = 340.0f + 2200.0f * filtEnv;
                reso = 0.22f;
                break;
            }
            case BassVoice::FifthStab: {
                // Root + perfect 5th (+7 semitones, ratio 1.4983) tech-house organ/stab bass
                const double dt5 = std::clamp(dt * 1.49830707688, 1e-5, 0.45);
                phase2 += dt5;
                if (phase2 >= 1.0) phase2 -= 1.0;
                const double saw1 = 2.0 * phase1 - 1.0 - polyBlep(phase1, dt);
                const double saw5 = 2.0 * phase2 - 1.0 - polyBlep(phase2, dt5);
                const double sub = std::sin(kTwoPi * phase1);
                raw = (float) (0.42 * saw1 + 0.34 * saw5 + 0.35 * sub);
                cutoffHz = 210.0f + 2100.0f * filtEnv * velocity;
                reso = 0.32f;
                break;
            }
            case BassVoice::Acid303: {
                // Resonant saw squelch with high filter resonance
                const double saw = 2.0 * phase1 - 1.0 - polyBlep(phase1, dt);
                raw = (float) (0.85 * saw + 0.20 * std::sin(kTwoPi * phase1));
                cutoffHz = 160.0f + 2800.0f * filtEnv * filtEnv * velocity;
                reso = 0.72f;
                break;
            }
            case BassVoice::UkgWarp:
            default: {
                // Detuned Reese-sub UKG warp bass
                const double dt2 = std::clamp(dt * 1.0065, 1e-5, 0.45);
                phase2 += dt2;
                if (phase2 >= 1.0) phase2 -= 1.0;
                const double s1 = 2.0 * phase1 - 1.0 - polyBlep(phase1, dt);
                const double s2 = 2.0 * phase2 - 1.0 - polyBlep(phase2, dt2);
                const double sub = std::sin(kTwoPi * phase1);
                raw = (float) (0.36 * s1 + 0.36 * s2 + 0.42 * sub);
                cutoffHz = 180.0f + 1400.0f * (0.25f + 0.75f * filtEnv) * velocity;
                reso = 0.45f;
                break;
            }
        }

        // 2-pole Chamberlin SVF low-pass (stable up to ~0.35 fs)
        const float f = std::min(0.65f, 2.0f * std::sin((float) (3.14159265358979 * std::min((double) cutoffHz, fs * 0.24) / fs)));
        const float q = std::max(0.28f, 1.0f - reso * 0.78f);
        svfLow += f * svfBand;
        const float hp = raw - svfLow - q * svfBand;
        svfBand += f * hp;

        // Gentle saturation + DC blocker
        float y = softClip(svfLow * 1.25f) * ampEnv * velocity * gainSmooth * 0.58f;
        const float dc = y - dcX1 + 0.997f * dcY1;
        dcX1 = y;
        dcY1 = dc;

        outL[i] += dc;
        outR[i] += dc;
    }
}

// ============================================================================ DrumGroove

void DrumGroove::prepare(double sampleRate) {
    fs = std::max(8000.0, sampleRate);
    reset();
}

void DrumGroove::reset() {
    kickOn = false;
    kickEnv = 0.0f;
    kickPitchEnv = 0.0f;
    kickClickEnv = 0.0f;
    clapOn = false;
    clapTime = 0.0;
    clapBp1 = clapBp2 = 0.0f;
    hatOn = false;
    hatEnv = 0.0f;
    hatHp1 = hatHp2 = 0.0f;
}

float DrumGroove::nextNoise() {
    noiseState = noiseState * 1664525u + 1013904223u;
    return (float) ((int32_t) (noiseState >> 8)) * (1.0f / 8388608.0f) - 1.0f;
}

void DrumGroove::triggerKick(float vel) {
    kickOn = true;
    kickPhase = 0.0;
    kickEnv = 1.0f;
    kickPitchEnv = 1.0f;
    kickClickEnv = 1.0f;
    kickVel = std::clamp(vel, 0.1f, 1.0f);
}

void DrumGroove::triggerClap(float vel) {
    clapOn = true;
    clapTime = 0.0;
    clapVel = std::clamp(vel, 0.1f, 1.0f);
}

void DrumGroove::triggerHat(bool open, float vel) {
    hatOn = true;
    hatOpen = open;
    hatEnv = 1.0f;
    hatVel = std::clamp(vel, 0.1f, 1.0f);
}

void DrumGroove::render(float* outL, float* outR, int numSamples, float gain) {
    if (numSamples <= 0) return;

    const float kickAmpDec   = std::exp(-1.0f / (float) (0.095 * fs));
    const float kickPitchDec = std::exp(-1.0f / (float) (0.018 * fs));
    const float kickClickDec = std::exp(-1.0f / (float) (0.0022 * fs));
    const float hatClosedDec = std::exp(-1.0f / (float) (0.032 * fs));
    const float hatOpenDec   = std::exp(-1.0f / (float) (0.145 * fs));
    const float gCoeff       = 1.0f - std::exp(-1.0f / (float) (0.015 * fs));
    const double dtSec       = 1.0 / fs;

    // Metallic hat oscillator ratios (808/909-inspired inharmonic cluster)
    static constexpr double kHatHz[4] = { 3120.0, 4180.0, 5690.0, 7420.0 };

    for (int i = 0; i < numSamples; ++i) {
        gainSmooth += (gain - gainSmooth) * gCoeff;
        float sumL = 0.0f, sumR = 0.0f;

        // 1. Kick (tight house 909 kick at ~50 Hz body)
        if (kickOn) {
            const double hz = 50.0 + 185.0 * (double) (kickPitchEnv * kickPitchEnv);
            kickPhase += kTwoPi * hz * dtSec;
            if (kickPhase >= kTwoPi) kickPhase -= kTwoPi;
            const float body = (float) std::sin(kickPhase) * kickEnv;
            const float click = nextNoise() * kickClickEnv * 0.25f;
            const float k = softClip((body + click) * 1.45f) * kickVel * 0.72f;
            sumL += k;
            sumR += k;
            kickEnv *= kickAmpDec;
            kickPitchEnv *= kickPitchDec;
            kickClickEnv *= kickClickDec;
            if (kickEnv < 1e-4f) kickOn = false;
        }

        // 2. Clap (3 micro-bursts + tail around 1.2 kHz)
        if (clapOn) {
            const double t = clapTime;
            float env = 0.0f;
            if (t < 0.011)      env = (float) std::exp(-t / 0.0045);
            else if (t < 0.022) env = (float) std::exp(-(t - 0.011) / 0.0045);
            else if (t < 0.033) env = (float) std::exp(-(t - 0.022) / 0.005);
            else                env = 0.75f * (float) std::exp(-(t - 0.033) / 0.055);

            const float n = nextNoise();
            // Simple resonant bandpass ~1.3 kHz
            const float f = std::min(0.6f, 2.0f * std::sin((float) (3.14159265 * 1350.0 / fs)));
            clapBp1 += f * clapBp2;
            const float hp = n - clapBp1 - 0.55f * clapBp2;
            clapBp2 += f * hp;
            const float c = clapBp2 * env * clapVel * 0.42f;
            sumL += c * 0.96f;
            sumR += c * 1.04f;
            clapTime += dtSec;
            if (clapTime > 0.24) clapOn = false;
        }

        // 3. Offbeat / Swung Hi-Hat
        if (hatOn) {
            float metal = 0.0f;
            for (int h = 0; h < 4; ++h) {
                hatPh[h] += kHatHz[h] * dtSec;
                if (hatPh[h] >= 1.0) hatPh[h] -= 1.0;
                metal += (hatPh[h] < 0.5 ? 1.0f : -1.0f);
            }
            const float raw = 0.65f * nextNoise() + 0.14f * metal;
            // High-pass > 6 kHz
            const float hp = raw - hatHp1 + 0.62f * hatHp2;
            hatHp1 = raw;
            hatHp2 = hp;
            const float hOut = hp * hatEnv * hatVel * 0.26f;
            sumL += hOut * 1.05f;
            sumR += hOut * 0.95f;
            hatEnv *= (hatOpen ? hatOpenDec : hatClosedDec);
            if (hatEnv < 1e-4f) hatOn = false;
        }

        outL[i] += sumL * gainSmooth;
        outR[i] += sumR * gainSmooth;
    }
}

} // namespace seizmic
