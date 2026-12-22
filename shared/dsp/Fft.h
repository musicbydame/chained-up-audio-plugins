#pragma once
// Real FFT wrapper with a normalised interface.
//   forward(): N real samples  -> K+1 complex bins (true DFT, no scaling), K = N/2
//   inverse(): K+1 complex bins -> N real samples (true inverse DFT, includes 1/N)
// Backends: Apple Accelerate (vDSP) on Apple platforms, a portable radix-2 FFT elsewhere.
// Define VELVET_FFT_PORTABLE to force the portable backend (used by the tests).

#include <cstddef>
#include <memory>
#include <vector>

namespace velvet {

class Fft {
public:
    Fft();
    ~Fft();
    Fft(const Fft&) = delete;
    Fft& operator=(const Fft&) = delete;

    // Allocates. maxN must be a power of two >= 16. Call setSize() afterwards.
    void prepare(int maxN);
    // No allocation; n must be a power of two in [16, maxN].
    void setSize(int n);
    int size() const { return n_; }

    void forward(const float* time, float* re, float* im);
    void inverse(const float* re, const float* im, float* time);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
    int n_ = 0;
};

} // namespace velvet
