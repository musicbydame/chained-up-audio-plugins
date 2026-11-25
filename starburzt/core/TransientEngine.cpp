#include "TransientEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace starburzt {

using umbra::BinWindow;
using umbra::computeWindows;
using umbra::logBox;
using umbra::powToDb;

namespace {
constexpr double kFloorDb = -140.0;
constexpr double kRiseSeconds = 0.030;   // reference rise: how long a new onset keeps standing out
constexpr double kFallSeconds = 0.008;   // reference fall: decays never read as onsets
constexpr double kGateRangeDb = 70.0;    // bins this far under the loudest bin are ignored (noise floor)
} // namespace

void TransientEngine::prepare(double sampleRate, int numChannels, Window window, bool hiRes) {
    fs_ = sampleRate;
    numCh_ = std::clamp(numChannels, 1, kMaxChannels);
    maxN_ = windowSizeFor(Window::Long, sampleRate);
    const int maxK = maxN_ / 2;

    fft_.prepare(maxN_);
    for (auto& ch : ch_) {
        ch.inFifo.assign((size_t) maxN_, 0.0f);
        ch.outAcc.assign((size_t) maxN_, 0.0f);
        ch.outBuf.assign((size_t) maxN_ / 4, 0.0f);
        ch.dry.assign((size_t) maxN_, 0.0f);
        ch.re.assign((size_t) maxK + 1, 0.0f);
        ch.im.assign((size_t) maxK + 1, 0.0f);
        for (auto* v : { &ch.P, &ch.Pl, &ch.ref, &ch.amt }) v->assign((size_t) maxK + 1, 0.0);
    }
    window_v_.assign((size_t) maxN_, 0.0f);
    frame_.assign((size_t) maxN_, 0.0f);
    for (auto* v : { &curveDb_, &weight_, &rel_, &listen_, &L_, &tgt_, &tgtS_, &anaIn_, &anaOut_, &anaG_ })
        v->assign((size_t) maxK + 1, 0.0);
    prefix_.assign((size_t) maxK + 2, 0.0);
    detWin_.assign((size_t) maxK + 1, BinWindow { 1, 1 });
    maskWin_.assign((size_t) maxK + 1, BinWindow { 1, 1 });
    pointMap_.assign((size_t) Frame::kPoints, PointMap {});
    setWindow(window, hiRes);
}

void TransientEngine::setWindow(Window w, bool hiRes) {
    window_ = w;
    hiRes_ = hiRes;
    N_ = windowSizeFor(w, fs_);
    H_ = N_ / (hiRes ? 8 : 4);
    K_ = N_ / 2;
    configureForSize();
    reset();
}

void TransientEngine::configureForSize() {
    fft_.setSize(N_);
    double sum = 0.0;
    for (int i = 0; i < N_; ++i) {
        // periodic sqrt-Hann: analysis x synthesis = Hann, which sums to N / (2H) at hop H
        window_v_[(size_t) i] = (float) std::sqrt(0.5 - 0.5 * std::cos(2.0 * M_PI * i / N_));
        sum += window_v_[(size_t) i];
    }
    olaScale_ = (float) (2.0 * H_ / N_);
    spectrumNorm_ = 1.0 / ((sum * 0.5) * (sum * 0.5)); // a full-scale sine at a bin centre reads 0 dB

    const double binHz = fs_ / N_;
    for (int i = 0; i < Frame::kPoints; ++i) {
        const double f = Frame::pointHz(i);
        const double ratio = std::pow((double) umbra::AnalysisFrame::kMaxHz / umbra::AnalysisFrame::kMinHz, 0.5 / (Frame::kPoints - 1));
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
    hopsPerPublish_ = std::max(1, (int) std::lround(0.006 * fs_ / H_));
    mappingDirty_ = curveDirty_ = true;
}

void TransientEngine::reset() {
    for (auto& ch : ch_) {
        for (auto* v : { &ch.inFifo, &ch.outAcc, &ch.outBuf, &ch.dry }) std::fill(v->begin(), v->end(), 0.0f);
        for (auto* v : { &ch.P, &ch.Pl, &ch.ref, &ch.amt }) std::fill(v->begin(), v->end(), 0.0);
        ch.primed = false;
    }
    pos_ = 0;
    dryPos_ = 0;
    hopsSincePublish_ = 0;
    std::fill(anaIn_.begin(), anaIn_.end(), 0.0);
    std::fill(anaOut_.begin(), anaOut_.end(), 0.0);
    std::fill(anaG_.begin(), anaG_.end(), 0.0);
    histG_ = 0.0;
    histL_ = -120.0;
    mix_.set(params_.mix);
    delta_.set(params_.delta ? 1.0 : 0.0);
    trim_.set(std::pow(10.0, params_.trimDb / 20.0));
    listenMix_.set(params_.listenBand >= 0 ? 1.0 : 0.0);
}

void TransientEngine::setParams(const Params& p) {
    const int ramp = std::max(1, (int) (0.02 * fs_)); // 20 ms
    mix_.to(std::clamp(p.mix, 0.0f, 1.0f), ramp);
    delta_.to(p.delta ? 1.0 : 0.0, ramp);
    trim_.to(std::pow(10.0, p.trimDb / 20.0), ramp);
    listenMix_.to(p.listenBand >= 0 ? 1.0 : 0.0, ramp);
    if (p.curve != params_.curve || p.listenBand != params_.listenBand) curveDirty_ = true;
    if (p.sharpness != params_.sharpness || p.decay != params_.decay || p.decayTilt != params_.decayTilt
        || p.sensitivity != params_.sensitivity)
        mappingDirty_ = true;
    params_ = p;
}

void TransientEngine::updateMapping() {
    const auto& p = params_;
    const double binHz = fs_ / N_;
    if (mappingDirty_) {
        // bandwidth of each cut / boost: 3 octaves at sharpness 0 down to ~1/8 octave at 10
        const double detOct = 3.0 * std::pow(2.0, -(double) p.sharpness / 2.2);
        computeWindows(detWin_.data(), K_, detOct, 1);
        computeWindows(maskWin_.data(), K_, detOct * 0.5, 1);
        theta_ = 1.0 + 1.7 * (10.0 - std::clamp((double) p.sensitivity, 0.0, 10.0));
        knee_ = 5.0;
        aRise_ = 1.0 - std::exp(-H_ / (fs_ * kRiseSeconds));
        aFall_ = 1.0 - std::exp(-H_ / (fs_ * kFallSeconds));
        // decay: 0 = only the onset, then about 7 ms (1), 76 ms (5), 1.4 s (10); lf/hf skews it
        const double d = std::clamp((double) p.decay, 0.0, 10.0);
        const double tilt = (std::clamp((double) p.decayTilt, 0.0, 10.0) - 5.0) / 5.0;
        for (int k = 0; k <= K_; ++k) {
            if (d <= 0.0) { rel_[(size_t) k] = 0.0; continue; }
            const double f = std::max(20.0, k * binHz);
            const double oct = std::clamp(std::log2(f / 1000.0) / 4.3, -1.0, 1.0);
            const double tau = 0.004 * std::pow(2.0, d * 0.85) * std::pow(2.0, tilt * 1.6 * oct);
            rel_[(size_t) k] = std::exp(-H_ / (fs_ * tau));
        }
        mappedFrom_ = p;
        mappingDirty_ = false;
    }
    if (curveDirty_) {
        for (int k = 0; k <= K_; ++k) {
            const double f = std::max(1.0, k * binHz);
            const double c = curveDb(p.curve, f);
            curveDb_[(size_t) k] = std::clamp(c, -60.0, 24.0);
            weight_[(size_t) k] = std::min(4.0, std::pow(10.0, c / 20.0));
            listen_[(size_t) k] = listenWeight(p.curve, p.listenBand, f);
        }
        curveDirty_ = false;
    }
}

void TransientEngine::process(float* const* io, int numChannels, int numSamples) {
    const bool stereo = numCh_ == 2 && numChannels >= 2;
    const bool encodeMS = stereo && params_.stereo == StereoMode::MS;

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

            float w0 = ch_[0].outBuf[(size_t) (pos_ + i)], w1 = stereo ? ch_[1].outBuf[(size_t) (pos_ + i)] : 0.0f;
            if (encodeMS) { const float l = w0 + w1, r = w0 - w1; w0 = l; w1 = r; }

            const float d0 = ch_[0].dry[(size_t) dryPos_];
            ch_[0].dry[(size_t) dryPos_] = in0;
            float d1 = 0.0f;
            if (stereo) { d1 = ch_[1].dry[(size_t) dryPos_]; ch_[1].dry[(size_t) dryPos_] = in1; }
            if (++dryPos_ >= N_) dryPos_ = 0;

            // wet path: trim, parallel mix, then delta (what the processing added or removed).
            // Band listen: the wet path already carries only the delta in that band.
            const double mix = mix_.next(), del = delta_.next(), trim = trim_.next(), lis = listenMix_.next();
            auto out = [&](double d, double w) {
                const double m = d + mix * (trim * w - d);
                const double normal = m + del * ((m - d) - m);
                return (float) (normal + lis * (w - normal));
            };
            io[0][s] = out(d0, w0);
            if (stereo) io[1][s] = out(d1, w1);
        }
        pos_ += chunk;
        done += chunk;
        if (pos_ == H_) {
            processFrame();
            pos_ = 0;
        }
    }
}

void TransientEngine::processFrame() {
    if (mappingDirty_ || curveDirty_) updateMapping();

    const int N = N_, K = K_, H = H_, C = numCh_;
    const bool stereo = C == 2;
    const auto& p = params_;
    const bool listening = p.listenBand >= 0;

    // 1. analysis + detection power
    for (int c = 0; c < C; ++c) {
        auto& ch = ch_[(size_t) c];
        for (int i = 0; i < N; ++i) frame_[(size_t) i] = ch.inFifo[(size_t) i] * window_v_[(size_t) i];
        fft_.forward(frame_.data(), ch.re.data(), ch.im.data());
        for (int k = 0; k <= K; ++k)
            ch.P[(size_t) k] = (double) ch.re[(size_t) k] * ch.re[(size_t) k] + (double) ch.im[(size_t) k] * ch.im[(size_t) k];
    }

    // 2. stereo link: each channel's detection blended toward the per-bin max
    const double lambda = std::clamp((double) p.link, 0.0, 1.0);
    for (int c = 0; c < C; ++c) {
        auto& ch = ch_[(size_t) c];
        if (stereo && lambda > 0.0) {
            const auto& o = ch_[(size_t) (1 - c)];
            for (int k = 0; k <= K; ++k) {
                const double m = std::max(ch.P[(size_t) k], o.P[(size_t) k]);
                ch.Pl[(size_t) k] = (1.0 - lambda) * ch.P[(size_t) k] + lambda * m;
            }
        } else {
            std::copy(ch.P.begin(), ch.P.begin() + K + 1, ch.Pl.begin());
        }
    }

    const double sign = p.mode == Mode::Cut ? -1.0 : 1.0;
    const double depth = std::clamp((double) p.depth, 0.0, 24.0);
    double hopIn = 0.0, hopOut = 0.0;

    for (int c = 0; c < C; ++c) {
        auto& ch = ch_[(size_t) c];
        const double bal = std::clamp((double) (c == 0 ? p.balanceA : p.balanceB), 0.0, 1.0);

        // 3. detector: smooth across frequency (the cut's bandwidth), level in dB, onset vs reference
        logBox(ch.Pl.data(), tgtS_.data(), K, detWin_.data(), prefix_.data());
        double maxL = kFloorDb;
        for (int k = 1; k <= K; ++k) {
            const double l = std::max(kFloorDb, powToDb(tgtS_[(size_t) k] * spectrumNorm_));
            L_[(size_t) k] = l;
            maxL = std::max(maxL, l);
        }
        L_[0] = L_[1];
        if (!ch.primed) {
            std::copy(L_.begin(), L_.begin() + K + 1, ch.ref.begin());
            ch.primed = true;
        }
        for (int k = 0; k <= K; ++k) {
            const double l = L_[(size_t) k];
            double& r = ch.ref[(size_t) k];
            const double onset = l - r;
            r += (l - r) * (onset > 0.0 ? aRise_ : aFall_);
            const double excess = onset - theta_ + 0.5 * std::clamp(curveDb_[(size_t) k], -30.0, 12.0);
            const double gate = std::clamp((l - (maxL - kGateRangeDb)) / 10.0, 0.0, 1.0) * std::clamp((l + 100.0) / 10.0, 0.0, 1.0);
            tgt_[(size_t) k] = excess > 0.0 ? depth * weight_[(size_t) k] * gate * (1.0 - std::exp(-excess / knee_)) : 0.0;
        }
        // 4. the cut / boost shape: spread each detection over its bandwidth
        logBox(tgt_.data(), tgtS_.data(), K, maskWin_.data(), prefix_.data());

        // 5. instant attack, decay per bin, apply as real (zero-phase) gains
        for (int k = 0; k <= K; ++k) {
            const double t = tgtS_[(size_t) k];
            double& a = ch.amt[(size_t) k];
            a = t >= a ? t : t + (a - t) * rel_[(size_t) k];
            if (a < 1e-9) a = 0.0;
            const double gdb = sign * a * bal;
            const double lin = std::pow(10.0, gdb / 20.0);
            const double pin = ch.P[(size_t) k];
            hopIn += pin;
            hopOut += pin * lin * lin;
            anaIn_[(size_t) k] = std::max(anaIn_[(size_t) k], pin);
            anaOut_[(size_t) k] = std::max(anaOut_[(size_t) k], pin * lin * lin);
            if (std::abs(gdb) > std::abs(anaG_[(size_t) k])) anaG_[(size_t) k] = gdb;
            const double scale = listening ? (lin - 1.0) * listen_[(size_t) k] : lin;
            ch.re[(size_t) k] = (float) (ch.re[(size_t) k] * scale);
            ch.im[(size_t) k] = (float) (ch.im[(size_t) k] * scale);
        }

        // 6. inverse FFT, synthesis window, overlap-add
        fft_.inverse(ch.re.data(), ch.im.data(), frame_.data());
        std::memmove(ch.outAcc.data(), ch.outAcc.data() + H, sizeof(float) * (size_t) (N - H));
        std::fill(ch.outAcc.begin() + (N - H), ch.outAcc.begin() + N, 0.0f);
        for (int i = 0; i < N; ++i) ch.outAcc[(size_t) i] += frame_[(size_t) i] * window_v_[(size_t) i] * olaScale_;
        std::copy(ch.outAcc.begin(), ch.outAcc.begin() + H, ch.outBuf.begin());
        std::memmove(ch.inFifo.data(), ch.inFifo.data() + H, sizeof(float) * (size_t) (N - H));
    }

    // activity: how much this hop changed the energy, and the input level
    const double change = hopIn > 1e-20 ? powToDb(hopOut / hopIn) : 0.0;
    if (std::abs(change) > std::abs(histG_)) histG_ = change;
    histL_ = std::max(histL_, powToDb(hopIn * spectrumNorm_ / C));
    publishIfDue();
}

void TransientEngine::publishIfDue() {
    if (++hopsSincePublish_ < hopsPerPublish_) return;
    hopsSincePublish_ = 0;

    const int slot = histEnd_ % Frame::kHist;
    histRingG_[slot] = (float) histG_;
    histRingL_[slot] = (float) histL_;
    ++histEnd_;
    histG_ = 0.0;
    histL_ = -120.0;

    auto& f = tap_.back();
    for (int i = 0; i < Frame::kPoints; ++i) {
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
                if (std::abs(anaG_[(size_t) k]) > std::abs(g)) g = anaG_[(size_t) k];
            }
        }
        f.inputDb[i]  = (float) powToDb(pin * spectrumNorm_);
        f.outputDb[i] = (float) powToDb(pout * spectrumNorm_);
        f.gainDb[i]   = (float) g;
    }
    // newest kHist entries, oldest first
    const int n = std::min(histEnd_, Frame::kHist);
    for (int i = 0; i < Frame::kHist; ++i) {
        const int e = histEnd_ - Frame::kHist + i;
        const bool valid = i >= Frame::kHist - n;
        f.histGain[i] = valid ? histRingG_[e % Frame::kHist] : 0.0f;
        f.histLevel[i] = valid ? histRingL_[e % Frame::kHist] : -120.0f;
    }
    f.histEnd = histEnd_;
    f.seq = ++seq_;
    tap_.publish();

    std::fill(anaIn_.begin(), anaIn_.begin() + K_ + 1, 0.0);
    std::fill(anaOut_.begin(), anaOut_.begin() + K_ + 1, 0.0);
    std::fill(anaG_.begin(), anaG_.begin() + K_ + 1, 0.0);
}

} // namespace starburzt
