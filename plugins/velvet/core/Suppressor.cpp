#include "Suppressor.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace velvet {

void Suppressor::prepare(double sampleRate, int numChannels, Quality quality) {
    fs_ = sampleRate;
    numCh_ = std::clamp(numChannels, 1, kMaxChannels);
    maxN_ = fftSizeFor(Quality::High, sampleRate);
    const int maxK = maxN_ / 2;

    fft_.prepare(maxN_);
    for (auto& ch : ch_) {
        ch.inFifo.assign((size_t) maxN_, 0.0f);
        ch.scFifo.assign((size_t) maxN_, 0.0f);
        ch.outAcc.assign((size_t) maxN_, 0.0f);
        ch.outBuf.assign((size_t) maxN_ / 4, 0.0f);
        ch.dry.assign((size_t) maxN_, 0.0f);
        ch.re.assign((size_t) maxK + 1, 0.0f);
        ch.im.assign((size_t) maxK + 1, 0.0f);
        for (auto* v : { &ch.P, &ch.Pl, &ch.G }) v->assign((size_t) maxK + 1, 0.0);
    }
    for (auto* v : { &sx_.envelope, &sx_.targetGain }) v->assign((size_t) maxK + 1, 0.0);
    window_.assign((size_t) maxN_, 0.0f);
    frame_.assign((size_t) maxN_, 0.0f);
    scRe_.assign((size_t) maxK + 1, 0.0f);
    scIm_.assign((size_t) maxK + 1, 0.0f);
    prefix_.assign((size_t) maxK + 2, 0.0);
    focus_.assign((size_t) maxK + 1, 0.0);
    anaIn_.assign((size_t) maxK + 1, 0.0);
    anaOut_.assign((size_t) maxK + 1, 0.0);
    anaG_.assign((size_t) maxK + 1, 0.0);
    deque_.assign((size_t) maxK + 1, 0);
    envWin_.assign((size_t) maxK + 1, BinWindow { 1, 1 });
    maskWin_.assign((size_t) maxK + 1, BinWindow { 1, 1 });
    pointMap_.assign((size_t) AnalysisFrame::kPoints, PointMap {});

    setQuality(quality);
}

void Suppressor::setQuality(Quality q) {
    quality_ = q;
    N_ = fftSizeFor(q, fs_);
    H_ = N_ / 4;
    K_ = N_ / 2;
    configureForSize();
    reset();
}

void Suppressor::configureForSize() {
    fft_.setSize(N_);
    double sum = 0.0;
    for (int i = 0; i < N_; ++i) {
        // periodic sqrt-Hann: analysis * synthesis = Hann, which sums to 2 at 75% overlap
        window_[(size_t) i] = (float) std::sqrt(0.5 - 0.5 * std::cos(2.0 * M_PI * i / N_));
        sum += window_[(size_t) i];
    }
    // A full-scale sine at a bin centre reads 0 dB on the display.
    spectrumNorm_ = 1.0 / ((sum * 0.5) * (sum * 0.5));

    const double binHz = fs_ / N_;
    for (int i = 0; i < AnalysisFrame::kPoints; ++i) {
        const double f = AnalysisFrame::pointHz(i);
        const double ratio = std::pow((double) AnalysisFrame::kMaxHz / AnalysisFrame::kMinHz,
                                      0.5 / (AnalysisFrame::kPoints - 1));
        const double ka = f / ratio / binHz, kb = f * ratio / binHz;
        PointMap pm {};
        if (kb - ka < 1.0) {
            const double kc = std::min((double) K_ - 1, f / binHz);
            pm.k0 = (int) std::floor(kc);
            pm.k1 = pm.k0 + 1;
            pm.frac = kc - pm.k0;
            pm.interp = true;
        } else {
            pm.k0 = std::clamp((int) std::ceil(ka), 0, K_);
            pm.k1 = std::clamp((int) std::floor(kb), pm.k0, K_);
            pm.interp = false;
        }
        pointMap_[(size_t) i] = pm;
    }
    mappingDirty_ = true;
}

void Suppressor::reset() {
    for (auto& ch : ch_) {
        std::fill(ch.inFifo.begin(), ch.inFifo.end(), 0.0f);
        std::fill(ch.scFifo.begin(), ch.scFifo.end(), 0.0f);
        std::fill(ch.outAcc.begin(), ch.outAcc.end(), 0.0f);
        std::fill(ch.outBuf.begin(), ch.outBuf.end(), 0.0f);
        std::fill(ch.dry.begin(), ch.dry.end(), 0.0f);
        for (auto* v : { &ch.P, &ch.Pl, &ch.G }) std::fill(v->begin(), v->end(), 0.0);
    }
    pos_ = 0;
    dryPos_ = 0;
    mix_.set(params_.mix);
    delta_.set(params_.delta ? 1.0 : 0.0);
    outGain_.set(std::pow(10.0, params_.outputDb / 20.0));
}

void Suppressor::setParams(const SuppressorParams& p) {
    const int ramp = std::max(1, (int) (0.02 * fs_)); // 20 ms
    mix_.to(std::clamp(p.mix, 0.0f, 1.0f), ramp);
    delta_.to(p.delta ? 1.0 : 0.0, ramp);
    outGain_.to(std::pow(10.0, p.outputDb / 20.0), ramp);
    params_ = p;
}

void Suppressor::updateMapping() {
    const auto& p = params_;
    const bool first = mappingDirty_;
    mp_ = mapParams(p);
    if (first || p.sharpness != mappedFrom_.sharpness) {
        const int envHalf = std::max(1, (int) std::lround((MappedParams::envMinHz / 2.0) * N_ / fs_));
        computeWindows(envWin_.data(), K_, mp_.envOct, envHalf);
        computeWindows(maskWin_.data(), K_, mp_.maskOct, 2);
    }
    if (first || p.focusLoHz != mappedFrom_.focusLoHz || p.focusHiHz != mappedFrom_.focusHiHz || p.skirtOct != mappedFrom_.skirtOct) {
        for (int k = 0; k <= K_; ++k) focus_[(size_t) k] = rangeWeight(k * fs_ / N_, mp_.fLo, mp_.fHi, mp_.skirt);
    }
    aDet_ = std::exp(-H_ / (fs_ * MappedParams::detTau));
    aAtt_ = std::exp(-H_ / (fs_ * mp_.attack));
    aRel_ = std::exp(-H_ / (fs_ * mp_.release));
    mappedFrom_ = p;
    mappingDirty_ = false;
}

void Suppressor::process(float* const* io, int numChannels, const float* const* sc, int numScChannels, int numSamples) {
    // The caller must pass the channel count given to prepare().
    const bool stereo = numCh_ == 2 && numChannels >= 2;
    const bool encodeMS = stereo && params_.stereo != StereoMode::LR;
    scActive_ = params_.sidechain && sc != nullptr && numScChannels > 0;

    int done = 0;
    while (done < numSamples) {
        const int chunk = std::min(numSamples - done, H_ - pos_);
        const int fifoBase = N_ - H_ + pos_;
        for (int i = 0; i < chunk; ++i) {
            const int s = done + i;
            const float in0 = io[0][s], in1 = stereo ? io[1][s] : 0.0f;
            float e0 = in0, e1 = in1;
            if (encodeMS) { e0 = 0.5f * (in0 + in1); e1 = 0.5f * (in0 - in1); }
            ch_[0].inFifo[(size_t) (fifoBase + i)] = e0;
            if (stereo) ch_[1].inFifo[(size_t) (fifoBase + i)] = e1;

            if (scActive_) {
                const float s0 = sc[0][s], s1 = numScChannels > 1 ? sc[1][s] : s0;
                float c0 = s0, c1 = s1;
                if (encodeMS) { c0 = 0.5f * (s0 + s1); c1 = 0.5f * (s0 - s1); }
                ch_[0].scFifo[(size_t) (fifoBase + i)] = c0;
                if (stereo) ch_[1].scFifo[(size_t) (fifoBase + i)] = c1;
            }

            // wet (encoded) -> decoded
            float w0 = ch_[0].outBuf[(size_t) (pos_ + i)], w1 = stereo ? ch_[1].outBuf[(size_t) (pos_ + i)] : 0.0f;
            if (encodeMS) { const float l = w0 + w1, r = w0 - w1; w0 = l; w1 = r; }

            // dry, delayed by exactly N
            const float d0 = ch_[0].dry[(size_t) dryPos_];
            ch_[0].dry[(size_t) dryPos_] = in0;
            float d1 = 0.0f;
            if (stereo) { d1 = ch_[1].dry[(size_t) dryPos_]; ch_[1].dry[(size_t) dryPos_] = in1; }
            if (++dryPos_ >= N_) dryPos_ = 0;

            const double mix = mix_.next(), del = delta_.next(), g = outGain_.next();
            const double m0 = d0 + mix * (w0 - d0);
            io[0][s] = (float) (g * (m0 + del * ((d0 - m0) - m0)));
            if (stereo) {
                const double m1 = d1 + mix * (w1 - d1);
                io[1][s] = (float) (g * (m1 + del * ((d1 - m1) - m1)));
            }
        }
        pos_ += chunk;
        done += chunk;
        if (pos_ == H_) {
            processFrame();
            pos_ = 0;
        }
    }
}

void Suppressor::computeTarget(Channel& ch) {
    const int K = K_;
    const double* P = ch.Pl.data();
    auto& x = sx_;
    logBox(P, x.envelope.data(), K, envWin_.data(), prefix_.data());
    const double cm = std::pow(10.0, MappedParams::clipMargin / 10.0);
    for (int k = 0; k <= K; ++k) x.envelope[(size_t) k] = std::min(P[k], x.envelope[(size_t) k] * cm);
    logBox(x.envelope.data(), x.targetGain.data(), K, envWin_.data(), prefix_.data());
    for (int k = 0; k <= K; ++k) {
        // Below the envelope the positive threshold guarantees zero gain reduction.
        if (focus_[(size_t) k] <= 0.0 || P[k] <= x.targetGain[(size_t) k]) {
            x.targetGain[(size_t) k] = 0.0;
            continue;
        }
        const double ex = powToDb(P[k]) - powToDb(x.targetGain[(size_t) k]) - mp_.theta;
        x.targetGain[(size_t) k] = gainCurve(ex, mp_.depth, mp_.knee) * focus_[(size_t) k];
    }
    logMin(x.targetGain.data(), x.envelope.data(), K, maskWin_.data(), deque_.data());
    logBox(x.envelope.data(), x.targetGain.data(), K, maskWin_.data(), prefix_.data());
    // re-apply the range after mask smoothing so widened cuts never spill past the edges
    for (int k = 0; k <= K; ++k) if (focus_[(size_t) k] <= 0.0) x.targetGain[(size_t) k] = 0.0;
}

void Suppressor::processFrame() {
    if (mappingDirty_ || !(params_.sharpness == mappedFrom_.sharpness && params_.focusLoHz == mappedFrom_.focusLoHz
                           && params_.focusHiHz == mappedFrom_.focusHiHz && params_.skirtOct == mappedFrom_.skirtOct && params_.attackMs == mappedFrom_.attackMs
                           && params_.releaseMs == mappedFrom_.releaseMs && params_.depth == mappedFrom_.depth
                           && params_.selectivity == mappedFrom_.selectivity && params_.mode == mappedFrom_.mode))
        updateMapping();

    const int N = N_, K = K_, H = H_;
    const int C = numCh_;
    const bool stereo = C == 2;
    bool active[kMaxChannels] = { false, false };
    for (int c = 0; c < C; ++c) {
        if (!params_.enabled) continue;
        if (!stereo || params_.stereo == StereoMode::LR || params_.stereo == StereoMode::MS) active[c] = true;
        else if (params_.stereo == StereoMode::Mid) active[c] = c == 0;
        else active[c] = c == 1;
    }

    // 1. analysis FFT + detection power, integrated over ~15 ms
    for (int c = 0; c < C; ++c) {
        auto& ch = ch_[(size_t) c];
        for (int i = 0; i < N; ++i) frame_[(size_t) i] = ch.inFifo[(size_t) i] * window_[(size_t) i];
        fft_.forward(frame_.data(), ch.re.data(), ch.im.data());
        const float* dr = ch.re.data();
        const float* di = ch.im.data();
        if (scActive_) {
            for (int i = 0; i < N; ++i) frame_[(size_t) i] = ch.scFifo[(size_t) i] * window_[(size_t) i];
            fft_.forward(frame_.data(), scRe_.data(), scIm_.data());
            dr = scRe_.data();
            di = scIm_.data();
        }
        for (int k = 0; k <= K; ++k) {
            const double p = (double) dr[k] * dr[k] + (double) di[k] * di[k];
            ch.P[(size_t) k] = aDet_ * ch.P[(size_t) k] + (1.0 - aDet_) * p;
        }
    }

    // 2. stereo link: blend each channel's detection toward the per-bin max
    const double lambda = std::clamp((double) params_.link, 0.0, 1.0);
    const bool sharedMask = stereo && active[0] && active[1] && lambda == 1.0;
    if (sharedMask) {
        for (int k = 0; k <= K; ++k)
            ch_[0].Pl[(size_t) k] = std::max(ch_[0].P[(size_t) k], ch_[1].P[(size_t) k]);
    } else if (stereo && active[0] && active[1] && lambda > 0.0) {
        for (int k = 0; k <= K; ++k) {
            const double m = std::max(ch_[0].P[(size_t) k], ch_[1].P[(size_t) k]);
            ch_[0].Pl[(size_t) k] = (1.0 - lambda) * ch_[0].P[(size_t) k] + lambda * m;
            ch_[1].Pl[(size_t) k] = (1.0 - lambda) * ch_[1].P[(size_t) k] + lambda * m;
        }
    } else {
        for (int c = 0; c < C; ++c) std::copy(ch_[c].P.begin(), ch_[c].P.begin() + K + 1, ch_[c].Pl.begin());
    }

    const bool analyse = analysisEnabled_.load(std::memory_order_relaxed);
    if (analyse) {
        std::fill(anaIn_.begin(), anaIn_.begin() + K + 1, 0.0);
        std::fill(anaOut_.begin(), anaOut_.begin() + K + 1, 0.0);
        std::fill(anaG_.begin(), anaG_.begin() + K + 1, 0.0);
    }

    for (int c = 0; c < C; ++c) {
        auto& ch = ch_[(size_t) c];
        // 3. target gain mask into the shared scratch (inactive channels release toward 0 dB =
        //    perfect reconstruction)
        // Fully linked channels share the target, but keep independent attack/release
        // histories so changing Link during playback remains sample-identical.
        if (!active[c]) std::fill(sx_.targetGain.begin(), sx_.targetGain.begin() + K + 1, 0.0);
        else if (c == 0 || !sharedMask) computeTarget(ch);

        // 4. per-bin attack/release, 5. apply real zero-phase gains
        for (int k = 0; k <= K; ++k) {
            const double gs = sx_.targetGain[(size_t) k], gp = ch.G[(size_t) k];
            const double a = gs < gp ? aAtt_ : aRel_;
            double g = a * gp + (1.0 - a) * gs;
            if (g > -1e-12) g = 0.0; // keep the smoothers out of denormal range on silence
            ch.G[(size_t) k] = g;
            const double lin = g == 0.0 ? 1.0 : std::pow(10.0, g / 20.0);
            if (analyse) {
                const double pin = (double) ch.re[(size_t) k] * ch.re[(size_t) k] + (double) ch.im[(size_t) k] * ch.im[(size_t) k];
                anaIn_[(size_t) k] = std::max(anaIn_[(size_t) k], pin);
                anaOut_[(size_t) k] = std::max(anaOut_[(size_t) k], pin * lin * lin);
                anaG_[(size_t) k] = std::min(anaG_[(size_t) k], g);
            }
            ch.re[(size_t) k] = (float) (ch.re[(size_t) k] * lin);
            ch.im[(size_t) k] = (float) (ch.im[(size_t) k] * lin);
        }

        // 6. inverse FFT, synthesis window, overlap-add
        fft_.inverse(ch.re.data(), ch.im.data(), frame_.data());
        std::memmove(ch.outAcc.data(), ch.outAcc.data() + H, sizeof(float) * (size_t) (N - H));
        std::fill(ch.outAcc.begin() + (N - H), ch.outAcc.begin() + N, 0.0f);
        for (int i = 0; i < N; ++i) ch.outAcc[(size_t) i] += frame_[(size_t) i] * window_[(size_t) i] * 0.5f;
        std::copy(ch.outAcc.begin(), ch.outAcc.begin() + H, ch.outBuf.begin());

        std::memmove(ch.inFifo.data(), ch.inFifo.data() + H, sizeof(float) * (size_t) (N - H));
        if (scActive_) std::memmove(ch.scFifo.data(), ch.scFifo.data() + H, sizeof(float) * (size_t) (N - H));
    }

    if (analyse) publishAnalysis();
}

void Suppressor::publishAnalysis() {
    auto& f = tap_.back();
    for (int i = 0; i < AnalysisFrame::kPoints; ++i) {
        const auto& pm = pointMap_[(size_t) i];
        double pin, pout, g;
        if (pm.interp) {
            const double t = pm.frac;
            pin  = anaIn_[(size_t) pm.k0] * (1 - t) + anaIn_[(size_t) pm.k1] * t;
            pout = anaOut_[(size_t) pm.k0] * (1 - t) + anaOut_[(size_t) pm.k1] * t;
            g    = anaG_[(size_t) pm.k0] * (1 - t) + anaG_[(size_t) pm.k1] * t;
        } else {
            pin = 0; pout = 0; g = 0;
            for (int k = pm.k0; k <= pm.k1; ++k) {
                pin = std::max(pin, anaIn_[(size_t) k]);
                pout = std::max(pout, anaOut_[(size_t) k]);
                g = std::min(g, anaG_[(size_t) k]);
            }
        }
        f.inputDb[i]  = (float) powToDb(pin * spectrumNorm_);
        f.outputDb[i] = (float) powToDb(pout * spectrumNorm_);
        f.gainDb[i]   = (float) g;
    }
    f.seq = ++seq_;
    tap_.publish();
}

} // namespace velvet
