// net.minecraft.util.math.AxisAlignedBB (immutable box); ray tracing keeps vanilla's face-by-face slab test
#pragma once

#include <algorithm>
#include <optional>

#include "core/Types.hpp"
#include "util/math/Vec3d.hpp"

namespace mc::util {

struct AxisAlignedBB {
    double minX, minY, minZ, maxX, maxY, maxZ;

    AxisAlignedBB() : minX(0), minY(0), minZ(0), maxX(0), maxY(0), maxZ(0) {}
    AxisAlignedBB(double x1, double y1, double z1, double x2, double y2, double z2)
        : minX(std::min(x1, x2)), minY(std::min(y1, y2)), minZ(std::min(z1, z2)), maxX(std::max(x1, x2)), maxY(std::max(y1, y2)), maxZ(std::max(z1, z2)) {}
    explicit AxisAlignedBB(const BlockPos& p) : AxisAlignedBB(p.x, p.y, p.z, p.x + 1, p.y + 1, p.z + 1) {}
    AxisAlignedBB(const Vec3d& a, const Vec3d& b) : AxisAlignedBB(a.x, a.y, a.z, b.x, b.y, b.z) {}

    // Direction.Axis coordinate access: 0 = x, 1 = y, 2 = z
    double getMin(int axis) const { return axis == 0 ? minX : (axis == 1 ? minY : minZ); }
    double getMax(int axis) const { return axis == 0 ? maxX : (axis == 1 ? maxY : maxZ); }

    AxisAlignedBB contract(double x, double y, double z) const {
        double a = minX, b = minY, c = minZ, d = maxX, e = maxY, f = maxZ;
        if (x < 0) a -= x; else if (x > 0) d -= x;
        if (y < 0) b -= y; else if (y > 0) e -= y;
        if (z < 0) c -= z; else if (z > 0) f -= z;
        return {a, b, c, d, e, f};
    }
    AxisAlignedBB expand(double x, double y, double z) const {
        double a = minX, b = minY, c = minZ, d = maxX, e = maxY, f = maxZ;
        if (x < 0) a += x; else if (x > 0) d += x;
        if (y < 0) b += y; else if (y > 0) e += y;
        if (z < 0) c += z; else if (z > 0) f += z;
        return {a, b, c, d, e, f};
    }
    AxisAlignedBB expand(const Vec3d& v) const { return expand(v.x, v.y, v.z); }
    AxisAlignedBB grow(double x, double y, double z) const { return {minX - x, minY - y, minZ - z, maxX + x, maxY + y, maxZ + z}; }
    AxisAlignedBB grow(double v) const { return grow(v, v, v); }
    AxisAlignedBB shrink(double v) const { return grow(-v); }
    AxisAlignedBB intersect(const AxisAlignedBB& o) const {
        return {std::max(minX, o.minX), std::max(minY, o.minY), std::max(minZ, o.minZ), std::min(maxX, o.maxX), std::min(maxY, o.maxY), std::min(maxZ, o.maxZ)};
    }
    AxisAlignedBB unionBox(const AxisAlignedBB& o) const {
        return {std::min(minX, o.minX), std::min(minY, o.minY), std::min(minZ, o.minZ), std::max(maxX, o.maxX), std::max(maxY, o.maxY), std::max(maxZ, o.maxZ)};
    }
    AxisAlignedBB offset(double x, double y, double z) const { return {minX + x, minY + y, minZ + z, maxX + x, maxY + y, maxZ + z}; }
    AxisAlignedBB offset(const BlockPos& p) const { return offset(p.x, p.y, p.z); }
    AxisAlignedBB offset(const Vec3d& v) const { return offset(v.x, v.y, v.z); }

    bool intersects(double x1, double y1, double z1, double x2, double y2, double z2) const {
        return minX < x2 && maxX > x1 && minY < y2 && maxY > y1 && minZ < z2 && maxZ > z1;
    }
    bool intersects(const AxisAlignedBB& o) const { return intersects(o.minX, o.minY, o.minZ, o.maxX, o.maxY, o.maxZ); }
    bool intersects(const Vec3d& a, const Vec3d& b) const {
        return intersects(std::min(a.x, b.x), std::min(a.y, b.y), std::min(a.z, b.z), std::max(a.x, b.x), std::max(a.y, b.y), std::max(a.z, b.z));
    }
    bool contains(double x, double y, double z) const { return x >= minX && x < maxX && y >= minY && y < maxY && z >= minZ && z < maxZ; }
    bool contains(const Vec3d& v) const { return contains(v.x, v.y, v.z); }
    double getXSize() const { return maxX - minX; }
    double getYSize() const { return maxY - minY; }
    double getZSize() const { return maxZ - minZ; }
    double getAverageEdgeLength() const { return (getXSize() + getYSize() + getZSize()) / 3.0; }
    bool hasNaN() const { return std::isnan(minX) || std::isnan(minY) || std::isnan(minZ) || std::isnan(maxX) || std::isnan(maxY) || std::isnan(maxZ); }
    Vec3d getCenter() const { return {minX + (maxX - minX) * 0.5, minY + (maxY - minY) * 0.5, minZ + (maxZ - minZ) * 0.5}; }
    bool operator==(const AxisAlignedBB& o) const { return minX == o.minX && minY == o.minY && minZ == o.minZ && maxX == o.maxX && maxY == o.maxY && maxZ == o.maxZ; }

    // AxisAlignedBB.rayTrace: the entry point of a segment into the box, if any
    std::optional<Vec3d> rayTrace(const Vec3d& from, const Vec3d& to) const {
        double t = 1.0;
        const double dx = to.x - from.x, dy = to.y - from.y, dz = to.z - from.z;
        const int face = trace(*this, from, t, -1, dx, dy, dz);
        if (face < 0) return std::nullopt;
        return from.add(t * dx, t * dy, t * dz);
    }
    // Same, but reports which face was hit (Face enum order: down, up, north, south, west, east) and the hit fraction
    int rayTraceFace(const Vec3d& from, const Vec3d& to, double& fraction) const {
        fraction = 1.0;
        return trace(*this, from, fraction, -1, to.x - from.x, to.y - from.y, to.z - from.z);
    }

private:
    static int slab(double& best, int facing, double d, double e, double f, double plane, double lo1, double hi1, double lo2, double hi2, int dir, double s0, double s1, double s2) {
        const double t = (plane - s0) / d;
        const double a = s1 + t * e, b = s2 + t * f;
        if (0.0 < t && t < best && lo1 - 1.0E-7 < a && a < hi1 + 1.0E-7 && lo2 - 1.0E-7 < b && b < hi2 + 1.0E-7) { best = t; return dir; }
        return facing;
    }
    static int trace(const AxisAlignedBB& b, const Vec3d& s, double& best, int facing, double dx, double dy, double dz) {
        if (dx > 1.0E-7) facing = slab(best, facing, dx, dy, dz, b.minX, b.minY, b.maxY, b.minZ, b.maxZ, FaceWest, s.x, s.y, s.z);
        else if (dx < -1.0E-7) facing = slab(best, facing, dx, dy, dz, b.maxX, b.minY, b.maxY, b.minZ, b.maxZ, FaceEast, s.x, s.y, s.z);
        if (dy > 1.0E-7) facing = slab(best, facing, dy, dz, dx, b.minY, b.minZ, b.maxZ, b.minX, b.maxX, FaceDown, s.y, s.z, s.x);
        else if (dy < -1.0E-7) facing = slab(best, facing, dy, dz, dx, b.maxY, b.minZ, b.maxZ, b.minX, b.maxX, FaceUp, s.y, s.z, s.x);
        if (dz > 1.0E-7) facing = slab(best, facing, dz, dx, dy, b.minZ, b.minX, b.maxX, b.minY, b.maxY, FaceNorth, s.z, s.x, s.y);
        else if (dz < -1.0E-7) facing = slab(best, facing, dz, dx, dy, b.maxZ, b.minX, b.maxX, b.minY, b.maxY, FaceSouth, s.z, s.x, s.y);
        return facing;
    }
};

}  // namespace mc::util
