#include "CurveShape.h"
#include "Ducker.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <sstream>

namespace tranzit {

namespace {
constexpr float kBendMax = 8.0f; // tension 1 -> exponent 8: a very steep corner
inline float clamp01(float x) { return std::clamp(x, 0.0f, 1.0f); }
} // namespace

float CurveShape::bend(float u, float tension) {
    u = clamp01(u);
    const float c = std::clamp(tension, -1.0f, 1.0f) * kBendMax;
    if (std::fabs(c) < 1e-3f) return u;
    return (std::exp(c * u) - 1.0f) / (std::exp(c) - 1.0f);
}

float CurveShape::tensionThrough(float v0, float v1, float vMid) {
    if (std::fabs(v1 - v0) < 1e-4f) return 0.0f;
    const float s = std::clamp((vMid - v0) / (v1 - v0), 0.01f, 0.99f);
    // bend(0.5) = 1 / (1 + e^(c/2))  ->  c = 2 ln(1/s - 1)
    return std::clamp(2.0f * std::log(1.0f / s - 1.0f) / kBendMax, -1.0f, 1.0f);
}

float CurveShape::eval(float t) const {
    if (count <= 0) return 0.0f;
    if (t <= pts[0].t) return pts[0].v;
    for (int i = 0; i + 1 < count; ++i) {
        const auto& a = pts[(size_t) i];
        const auto& b = pts[(size_t) i + 1];
        if (t <= b.t) {
            const float span = b.t - a.t;
            const float u = span > 1e-6f ? (t - a.t) / span : 1.0f;
            return a.v + (b.v - a.v) * bend(u, a.tension);
        }
    }
    return pts[(size_t) count - 1].v;
}

void CurveShape::toTable(float* table) const {
    for (int i = 0; i < kTableSize; ++i) table[i] = eval((float) i / (float) (kTableSize - 1));
}

int CurveShape::add(float t, float v) {
    if (count >= kMaxPoints) return -1;
    t = std::clamp(t, 0.001f, 0.999f);
    int at = 1;
    while (at < count && pts[(size_t) at].t < t) ++at;
    if (at >= count) at = count - 1; // never after the last point
    // the new point inherits the bend of the segment it splits
    const float k = pts[(size_t) at - 1].tension;
    for (int i = count; i > at; --i) pts[(size_t) i] = pts[(size_t) i - 1];
    pts[(size_t) at] = { t, clamp01(v), k };
    ++count;
    return at;
}

bool CurveShape::remove(int i) {
    if (i <= 0 || i >= count - 1) return false;
    for (int k = i; k + 1 < count; ++k) pts[(size_t) k] = pts[(size_t) k + 1];
    --count;
    return true;
}

void CurveShape::move(int i, float t, float v) {
    if (i < 0 || i >= count) return;
    auto& p = pts[(size_t) i];
    p.v = clamp01(v);
    if (i == 0) p.t = 0.0f;
    else if (i == count - 1) p.t = 1.0f;
    else p.t = std::clamp(t, pts[(size_t) i - 1].t + 0.002f, pts[(size_t) i + 1].t - 0.002f);
}

void CurveShape::setTension(int i, float k) {
    if (i >= 0 && i + 1 < count) pts[(size_t) i].tension = std::clamp(k, -1.0f, 1.0f);
}

CurveShape CurveShape::preset(Curve c) {
    CurveShape s;
    auto P = [&](float t, float v, float k = 0.0f) { s.pts[(size_t) s.count++] = { t, v, k }; };
    switch (c) {
        case Curve::Follow:
        case Curve::Pump:   P(0, 1, -0.32f); P(1, 0); break;                        // quick dip, gradual return
        case Curve::Smooth: P(0, 1, 0.3f); P(0.5f, 0.5f, -0.3f); P(1, 0); break;    // S-shaped
        case Curve::Tight:  P(0, 1); P(0.2f, 1, 0.35f); P(0.42f, 0.5f, -0.35f); P(0.62f, 0); P(1, 0); break;
        case Curve::Linear: P(0, 1); P(1, 0); break;
        case Curve::Short:  P(0, 1); P(0.06f, 1, -0.45f); P(0.36f, 0); P(1, 0); break;
        case Curve::Long:   P(0, 1); P(0.55f, 1, 0.3f); P(0.78f, 0.5f, -0.3f); P(1, 0); break;
        case Curve::Swell:  P(0, 0, -0.3f); P(0.12f, 1, -0.25f); P(1, 0); break;
        case Curve::Gate:   P(0, 1); P(0.85f, 1, 0.3f); P(0.925f, 0.5f, -0.3f); P(1, 0); break;
        case Curve::Custom:
        case Curve::Count:  P(0, 1, -0.32f); P(1, 0); break;
    }
    return s;
}

std::string CurveShape::toString() const {
    std::ostringstream os;
    os.precision(5);
    for (int i = 0; i < count; ++i) {
        const auto& p = pts[(size_t) i];
        os << p.t << ',' << p.v << ',' << p.tension << (i + 1 < count ? ";" : "");
    }
    return os.str();
}

bool CurveShape::fromString(const std::string& str, CurveShape& out) {
    CurveShape s;
    std::istringstream is(str);
    std::string item;
    while (std::getline(is, item, ';')) {
        float t = 0, v = 0, k = 0;
        if (std::sscanf(item.c_str(), "%f,%f,%f", &t, &v, &k) != 3 || s.count >= kMaxPoints) return false;
        s.pts[(size_t) s.count++] = { clamp01(t), clamp01(v), std::clamp(k, -1.0f, 1.0f) };
    }
    if (s.count < 2) return false;
    s.pts[0].t = 0.0f;
    s.pts[(size_t) s.count - 1].t = 1.0f;
    for (int i = 1; i < s.count; ++i)
        if (s.pts[(size_t) i].t < s.pts[(size_t) i - 1].t) return false;
    out = s;
    return true;
}

} // namespace tranzit
