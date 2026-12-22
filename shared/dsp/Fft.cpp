#include "Fft.h"

#include <cassert>
#include <cmath>
#include <cstdint>

#if defined(__APPLE__) && !defined(VELVET_FFT_PORTABLE)
  #define VELVET_USE_VDSP 1
  #include <Accelerate/Accelerate.h>
#else
  #define VELVET_USE_VDSP 0
#endif

namespace velvet {

static int log2i(int n) { int l = 0; while ((1 << l) < n) ++l; return l; }

#if VELVET_USE_VDSP

struct Fft::Impl {
    FFTSetup setup = nullptr;
    // vDSP can take different (last-bit different) paths depending on alignment, so the work
    // buffers are 64-byte aligned: the same input always gives the same output.
    std::vector<float> storage;
    float* re = nullptr;
    float* im = nullptr;
    int maxN = 0;
    ~Impl() { if (setup) vDSP_destroy_fftsetup(setup); }
};

Fft::Fft() : impl_(new Impl) {}
Fft::~Fft() = default;

void Fft::prepare(int maxN) {
    assert(maxN >= 16 && (maxN & (maxN - 1)) == 0);
    if (impl_->setup) vDSP_destroy_fftsetup(impl_->setup);
    impl_->setup = vDSP_create_fftsetup((vDSP_Length) log2i(maxN), FFT_RADIX2);
    impl_->storage.assign((size_t) maxN + 32, 0.0f);
    auto* base = impl_->storage.data();
    const auto mis = (reinterpret_cast<std::uintptr_t>(base) / sizeof(float)) % 16;
    impl_->re = base + (mis == 0 ? 0 : 16 - mis);
    impl_->im = impl_->re + maxN / 2 + (16 - (maxN / 2) % 16) % 16;
    impl_->maxN = maxN;
    n_ = maxN;
}

void Fft::setSize(int n) {
    assert(n >= 16 && n <= impl_->maxN && (n & (n - 1)) == 0);
    n_ = n;
}

void Fft::forward(const float* time, float* re, float* im) {
    const int K = n_ / 2;
    DSPSplitComplex s { impl_->re, impl_->im };
    vDSP_ctoz(reinterpret_cast<const DSPComplex*>(time), 2, &s, 1, (vDSP_Length) K);
    vDSP_fft_zrip(impl_->setup, &s, 1, (vDSP_Length) log2i(n_), FFT_FORWARD);
    // vDSP returns 2x the DFT, with DC in realp[0] and Nyquist in imagp[0].
    re[0] = 0.5f * s.realp[0]; im[0] = 0.0f;
    re[K] = 0.5f * s.imagp[0]; im[K] = 0.0f;
    for (int k = 1; k < K; ++k) { re[k] = 0.5f * s.realp[k]; im[k] = 0.5f * s.imagp[k]; }
}

void Fft::inverse(const float* re, const float* im, float* time) {
    const int K = n_ / 2;
    DSPSplitComplex s { impl_->re, impl_->im };
    s.realp[0] = re[0];
    s.imagp[0] = re[K];
    for (int k = 1; k < K; ++k) { s.realp[k] = re[k]; s.imagp[k] = im[k]; }
    vDSP_fft_zrip(impl_->setup, &s, 1, (vDSP_Length) log2i(n_), FFT_INVERSE);
    vDSP_ztoc(&s, 1, reinterpret_cast<DSPComplex*>(time), 2, (vDSP_Length) K);
    const float scale = 1.0f / (float) n_;
    vDSP_vsmul(time, 1, &scale, time, 1, (vDSP_Length) n_);
}

#else // portable backend: complex radix-2 FFT of size N/2 plus real-signal packing

struct Fft::Impl {
    int maxN = 0;
    std::vector<double> cosT, sinT;   // twiddles for size maxN/2 complex FFT (and maxN real)
    std::vector<float> zr, zi;        // work buffers, size maxN/2
    std::vector<int> rev;

    void complexFft(float* xr, float* xi, int M, bool inv) {
        // bit reversal for size M
        const int levels = log2i(M);
        for (int i = 0; i < M; ++i) {
            int r = 0;
            for (int b = 0; b < levels; ++b) r |= ((i >> b) & 1) << (levels - 1 - b);
            if (r > i) { std::swap(xr[i], xr[r]); std::swap(xi[i], xi[r]); }
        }
        const int tableN = maxN; // cosT/sinT index k corresponds to angle 2*pi*k/maxN
        const double sgn = inv ? 1.0 : -1.0;
        for (int size = 2; size <= M; size <<= 1) {
            const int half = size >> 1, step = tableN / size;
            for (int i = 0; i < M; i += size) {
                for (int j = 0, k = 0; j < half; ++j, k += step) {
                    const double wr = cosT[(size_t) k], wi = sgn * sinT[(size_t) k];
                    const int a = i + j, b = a + half;
                    const double tr = xr[b] * wr - xi[b] * wi, ti = xr[b] * wi + xi[b] * wr;
                    xr[b] = (float) (xr[a] - tr); xi[b] = (float) (xi[a] - ti);
                    xr[a] = (float) (xr[a] + tr); xi[a] = (float) (xi[a] + ti);
                }
            }
        }
    }
};

Fft::Fft() : impl_(new Impl) {}
Fft::~Fft() = default;

void Fft::prepare(int maxN) {
    assert(maxN >= 16 && (maxN & (maxN - 1)) == 0);
    auto& I = *impl_;
    I.maxN = maxN;
    I.cosT.resize((size_t) maxN / 2);
    I.sinT.resize((size_t) maxN / 2);
    for (int k = 0; k < maxN / 2; ++k) {
        const double a = 2.0 * M_PI * k / maxN;
        I.cosT[(size_t) k] = std::cos(a);
        I.sinT[(size_t) k] = std::sin(a);
    }
    I.zr.assign((size_t) maxN / 2, 0.0f);
    I.zi.assign((size_t) maxN / 2, 0.0f);
    n_ = maxN;
}

void Fft::setSize(int n) {
    assert(n >= 16 && n <= impl_->maxN && (n & (n - 1)) == 0);
    n_ = n;
}

void Fft::forward(const float* time, float* re, float* im) {
    auto& I = *impl_;
    const int N = n_, M = N / 2, stride = I.maxN / N;
    float* zr = I.zr.data(); float* zi = I.zi.data();
    for (int n = 0; n < M; ++n) { zr[n] = time[2 * n]; zi[n] = time[2 * n + 1]; }
    I.complexFft(zr, zi, M, false);
    for (int k = 0; k <= M; ++k) {
        const int a = k % M, b = (M - k) % M;
        const double er = 0.5 * (zr[a] + zr[b]), ei = 0.5 * (zi[a] - zi[b]);
        const double orr = 0.5 * (zi[a] + zi[b]), oi = -0.5 * (zr[a] - zr[b]);
        // twiddle W^k = exp(-2*pi*i*k/N); table index k*stride over maxN, k <= N/2
        double wr, wi;
        const int ti = k * stride;
        if (ti < I.maxN / 2) { wr = I.cosT[(size_t) ti]; wi = -I.sinT[(size_t) ti]; }
        else { wr = -1.0; wi = 0.0; } // k == N/2
        re[k] = (float) (er + wr * orr - wi * oi);
        im[k] = (float) (ei + wr * oi + wi * orr);
    }
    im[0] = 0.0f; im[M] = 0.0f;
}

void Fft::inverse(const float* re, const float* im, float* time) {
    auto& I = *impl_;
    const int N = n_, M = N / 2, stride = I.maxN / N;
    float* zr = I.zr.data(); float* zi = I.zi.data();
    for (int k = 0; k < M; ++k) {
        // E = (X[k] + conj(X[M-k]))/2, O = (X[k] - conj(X[M-k])) / (2 W^k), Z = E + iO
        const double xr = re[k], xi = im[k], yr = re[M - k], yi = -im[M - k];
        const double er = 0.5 * (xr + yr), ei = 0.5 * (xi + yi);
        const double dr = 0.5 * (xr - yr), di = 0.5 * (xi - yi);
        const int ti = k * stride;
        const double wr = I.cosT[(size_t) ti], wi = I.sinT[(size_t) ti]; // 1/W^k = exp(+2*pi*i*k/N)
        const double orr = dr * wr - di * wi, oi = dr * wi + di * wr;
        zr[k] = (float) (er - oi);
        zi[k] = (float) (ei + orr);
    }
    I.complexFft(zr, zi, M, true);
    const float scale = 1.0f / (float) M;
    for (int n = 0; n < M; ++n) { time[2 * n] = zr[n] * scale; time[2 * n + 1] = zi[n] * scale; }
}

#endif

} // namespace velvet
