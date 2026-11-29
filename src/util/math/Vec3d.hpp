// net.minecraft.util.math.Vec3d (immutable double vector)
#pragma once

#include <cmath>

namespace mc::util {

struct Vec3d {
    double x = 0, y = 0, z = 0;
    static const Vec3d ZERO;
    constexpr Vec3d() = default;
    constexpr Vec3d(double x_, double y_, double z_) : x(x_), y(y_), z(z_) {}
    Vec3d subtractReverse(const Vec3d& v) const { return {v.x - x, v.y - y, v.z - z}; }
    Vec3d normalize() const {
        const double d = std::sqrt(x * x + y * y + z * z);
        return d < 1.0E-4 ? Vec3d{} : Vec3d{x / d, y / d, z / d};
    }
    double dotProduct(const Vec3d& v) const { return x * v.x + y * v.y + z * v.z; }
    Vec3d crossProduct(const Vec3d& v) const { return {y * v.z - z * v.y, z * v.x - x * v.z, x * v.y - y * v.x}; }
    Vec3d subtract(const Vec3d& v) const { return {x - v.x, y - v.y, z - v.z}; }
    Vec3d subtract(double a, double b, double c) const { return {x - a, y - b, z - c}; }
    Vec3d add(const Vec3d& v) const { return {x + v.x, y + v.y, z + v.z}; }
    Vec3d add(double a, double b, double c) const { return {x + a, y + b, z + c}; }
    double distanceTo(const Vec3d& v) const { return std::sqrt(squareDistanceTo(v)); }
    double squareDistanceTo(const Vec3d& v) const { const double a = v.x - x, b = v.y - y, c = v.z - z; return a * a + b * b + c * c; }
    double squareDistanceTo(double a, double b, double c) const { const double d = a - x, e = b - y, f = c - z; return d * d + e * e + f * f; }
    Vec3d scale(double f) const { return {x * f, y * f, z * f}; }
    Vec3d inverse() const { return scale(-1.0); }
    Vec3d mul(const Vec3d& v) const { return {x * v.x, y * v.y, z * v.z}; }
    Vec3d mul(double a, double b, double c) const { return {x * a, y * b, z * c}; }
    double length() const { return std::sqrt(x * x + y * y + z * z); }
    double lengthSquared() const { return x * x + y * y + z * z; }
    Vec3d rotatePitch(float pitch) const {  // radians
        const float f = std::cos(pitch), f1 = std::sin(pitch);
        return {x, y * double(f) + z * double(f1), z * double(f) - y * double(f1)};
    }
    Vec3d rotateYaw(float yaw) const {
        const float f = std::cos(yaw), f1 = std::sin(yaw);
        return {x * double(f) + z * double(f1), y, z * double(f) - x * double(f1)};
    }
    bool operator==(const Vec3d& o) const { return x == o.x && y == o.y && z == o.z; }
};
inline const Vec3d Vec3d::ZERO{0, 0, 0};

}  // namespace mc::util
