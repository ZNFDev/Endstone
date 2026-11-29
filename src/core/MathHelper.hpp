#pragma once
// Subset of net.minecraft.util.math.MathHelper used by world generation / physics.
#include <algorithm>
#include <cmath>
#include <array>
#include <cstdint>

namespace mc::math {

constexpr double kPi = 3.14159265358979323846;
constexpr float kDegToRad = static_cast<float>(kPi / 180.0);

inline int floorInt(double v) {
    int i = static_cast<int>(v);
    return v < i ? i - 1 : i;
}
inline int ceilInt(float v) {
    int i = static_cast<int>(v);
    return v > i ? i + 1 : i;
}
inline int floorDiv(int a, int b) {
    int q = a / b;
    return ((a % b) != 0 && ((a < 0) != (b < 0))) ? q - 1 : q;
}
inline int floorMod(int a, int b) { return a - floorDiv(a, b) * b; }

inline double lerp(double pct, double start, double end) { return start + pct * (end - start); }
inline double lerp2(double px, double py, double a, double b, double c, double d) {
    return lerp(py, lerp(px, a, b), lerp(px, c, d));
}
inline double lerp3(double px, double py, double pz, double v0, double v1, double v2, double v3,
                    double v4, double v5, double v6, double v7) {
    return lerp(pz, lerp2(px, py, v0, v1, v2, v3), lerp2(px, py, v4, v5, v6, v7));
}
inline double clampedLerp(double lower, double upper, double slide) {
    if (slide < 0.0) return lower;
    return slide > 1.0 ? upper : lerp(slide, lower, upper);
}
inline double perlinFade(double t) { return t * t * t * (t * (t * 6.0 - 15.0) + 10.0); }
template <typename T>
inline T clamp(T v, T lo, T hi) { return v < lo ? lo : (v > hi ? hi : v); }

// MathHelper.sin / cos: vanilla uses a 65536-entry lookup table, which world generation (caves,
// canyons) depends on to reproduce the exact same shapes.
inline const std::array<float, 65536>& sinTable() {
    static const std::array<float, 65536> table = [] {
        std::array<float, 65536> t{};
        for (int i = 0; i < 65536; ++i) t[i] = static_cast<float>(std::sin(static_cast<double>(i) * kPi * 2.0 / 65536.0));
        return t;
    }();
    return table;
}
inline float sinF(float v) { return sinTable()[static_cast<int>(v * 10430.378f) & 65535]; }
inline float cosF(float v) { return sinTable()[static_cast<int>(v * 10430.378f + 16384.0f) & 65535]; }

}  // namespace mc::math
