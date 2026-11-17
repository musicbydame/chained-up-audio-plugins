#pragma once
// A ducking curve you can draw: points (time 0..1 of the curve length, duck amount 0..1) joined
// by segments that each bend between a steep, fast move and a slow, gradual one.
//
// Fixed-size storage (no allocation), so presets can be built on the audio thread.

#include <array>
#include <string>

namespace tranzit {

enum class Curve;

struct CurvePoint {
    float t = 0;        // 0..1 of the curve length
    float v = 0;        // duck amount: 0 = untouched, 1 = full depth
    float tension = 0;  // bend of the segment to the next point, -1..1 (0 = straight line)
};

struct CurveShape {
    static constexpr int kMaxPoints = 24, kTableSize = 256;

    std::array<CurvePoint, kMaxPoints> pts {};
    int count = 0;

    // Duck amount at t (0..1). Past the last point the curve holds the last value.
    float eval(float t) const;
    void toTable(float* table) const; // kTableSize evenly spaced values over 0..1

    // The bend of one segment: u in 0..1 -> 0..1. tension > 0 starts slowly and finishes fast;
    // tension < 0 moves fast first and settles gradually (exponential-style).
    static float bend(float u, float tension);
    // The tension that makes a segment from v0 to v1 pass through vMid at its halfway point.
    static float tensionThrough(float v0, float v1, float vMid);

    // Editing. Points stay sorted; the first point sits at t = 0 and the last at t = 1.
    int add(float t, float v);           // returns the new index, or -1 if full
    bool remove(int i);                  // the end points can't be removed
    void move(int i, float t, float v);  // t is kept between the neighbours
    void setTension(int i, float k);     // bend of segment i (from point i to i + 1)

    static CurveShape preset(Curve c);
    std::string toString() const;
    static bool fromString(const std::string& s, CurveShape& out);
};

} // namespace tranzit
