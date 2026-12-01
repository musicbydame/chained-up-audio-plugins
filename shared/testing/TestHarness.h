#pragma once
// Minimal test harness: no dependencies.

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <vector>

namespace qt {

struct Test { const char* name; std::function<void()> fn; };
inline std::vector<Test>& registry() { static std::vector<Test> r; return r; }
inline int& failures() { static int f = 0; return f; }
inline std::string& current() { static std::string s; return s; }

struct Reg { Reg(const char* n, std::function<void()> f) { registry().push_back({ n, std::move(f) }); } };

#define QT_CAT2(a, b) a##b
#define QT_CAT(a, b) QT_CAT2(a, b)
#define TEST(name) \
    static void QT_CAT(test_, name)(); \
    static qt::Reg QT_CAT(reg_, name)(#name, QT_CAT(test_, name)); \
    static void QT_CAT(test_, name)()

#define CHECK(cond) do { if (!(cond)) { ++qt::failures(); \
    std::printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)

#define CHECK_MSG(cond, ...) do { if (!(cond)) { ++qt::failures(); \
    std::printf("  FAIL %s:%d: %s -- ", __FILE__, __LINE__, #cond); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

#define NOTE(...) do { std::printf("  "); std::printf(__VA_ARGS__); std::printf("\n"); } while (0)

// Deterministic PRNG (mulberry32, same as the JS reference).
struct Rng {
    uint32_t s;
    explicit Rng(uint32_t seed) : s(seed) {}
    double next() {
        s += 0x6d2b79f5u;
        uint32_t t = s;
        t = (t ^ (t >> 15)) * (1u | t);
        t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
        return (double) (t ^ (t >> 14)) / 4294967296.0;
    }
    double bipolar() { return next() * 2.0 - 1.0; }
};

inline double errorDb(const float* a, const float* ref, size_t n) {
    double e = 0, s = 0;
    for (size_t i = 0; i < n; ++i) { const double d = (double) a[i] - ref[i]; e += d * d; s += (double) ref[i] * ref[i]; }
    return 10.0 * std::log10(e / (s + 1e-300) + 1e-300);
}

} // namespace qt
