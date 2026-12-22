#include "Fft.h"
#include "TestHarness.h"

#include <complex>

using namespace velvet;

namespace {
void checkFft(Fft& fft, int maxN, int n) {
    fft.prepare(maxN);
    fft.setSize(n);
    qt::Rng rng(42u + (uint32_t) n);
    std::vector<float> x((size_t) n), y((size_t) n), re((size_t) n / 2 + 1), im((size_t) n / 2 + 1);
    for (auto& v : x) v = (float) rng.bipolar();
    fft.forward(x.data(), re.data(), im.data());
    double maxErr = 0, maxMag = 0;
    for (int k = 0; k <= n / 2; ++k) {
        std::complex<double> acc = 0;
        for (int t = 0; t < n; ++t) acc += (double) x[(size_t) t] * std::polar(1.0, -2.0 * M_PI * k * t / n);
        maxErr = std::max(maxErr, std::abs(acc - std::complex<double>(re[(size_t) k], im[(size_t) k])));
        maxMag = std::max(maxMag, std::abs(acc));
    }
    CHECK_MSG(maxErr / maxMag < 1e-5, "n=%d forward rel err %g", n, maxErr / maxMag);
    fft.inverse(re.data(), im.data(), y.data());
    const double rt = qt::errorDb(y.data(), x.data(), (size_t) n);
    CHECK_MSG(rt < -120.0, "n=%d round trip %.1f dB", n, rt);
}
} // namespace

TEST(fft_matches_naive_dft) {
    Fft fft;
    for (int n : { 16, 64, 512, 2048 }) checkFft(fft, 4096, n);
}
