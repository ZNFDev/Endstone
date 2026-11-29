#pragma once
#include <cmath>

#include "core/MathHelper.hpp"
#include "core/Types.hpp"
#include "world/World.hpp"

namespace mc::client {

struct RayHit {
    bool hit = false;
    BlockPos block;      // the block that was hit
    BlockPos previous;   // the empty cell in front of the hit face (where a block would be placed)
    int face = 0;        // Face enum: which face of `block` was hit
    double hx = 0, hy = 0, hz = 0;  // hit point (world coordinates) on that face
};

// Amanatides & Woo voxel traversal.
inline RayHit raycast(const World& world, double ox, double oy, double oz, double dx, double dy, double dz,
                      double maxDist) {
    RayHit result;
    int x = math::floorInt(ox), y = math::floorInt(oy), z = math::floorInt(oz);
    const int sx = dx > 0 ? 1 : -1, sy = dy > 0 ? 1 : -1, sz = dz > 0 ? 1 : -1;
    const double inf = 1e30;
    const double tdx = dx != 0 ? std::fabs(1.0 / dx) : inf;
    const double tdy = dy != 0 ? std::fabs(1.0 / dy) : inf;
    const double tdz = dz != 0 ? std::fabs(1.0 / dz) : inf;
    double tx = dx != 0 ? ((dx > 0 ? x + 1 - ox : ox - x) * tdx) : inf;
    double ty = dy != 0 ? ((dy > 0 ? y + 1 - oy : oy - y) * tdy) : inf;
    double tz = dz != 0 ? ((dz > 0 ? z + 1 - oz : oz - z) * tdz) : inf;

    BlockPos prev{x, y, z};
    int lastFace = FaceUp;
    double tEnter = 0.0;
    for (int i = 0; i < 256; ++i) {
        const BlockId id = world.getBlock(x, y, z);
        if (blockInfo(id).targetable) {
            result = {true, {x, y, z}, prev, lastFace, ox + dx * tEnter, oy + dy * tEnter, oz + dz * tEnter};
            return result;
        }
        prev = {x, y, z};
        double t;
        if (tx <= ty && tx <= tz) { t = tx; x += sx; tx += tdx; lastFace = sx > 0 ? FaceWest : FaceEast; }
        else if (ty <= tz)        { t = ty; y += sy; ty += tdy; lastFace = sy > 0 ? FaceDown : FaceUp; }
        else                      { t = tz; z += sz; tz += tdz; lastFace = sz > 0 ? FaceNorth : FaceSouth; }
        tEnter = t;
        if (t > maxDist) break;
    }
    return result;
}

}  // namespace mc::client
