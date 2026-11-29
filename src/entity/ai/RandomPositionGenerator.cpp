#include "entity/ai/RandomPositionGenerator.hpp"

#include <cmath>

#include "world/World.hpp"

namespace mc::entity::ai::RandomPositionGenerator {

namespace {
using WeightFn = std::function<double(const BlockPos&)>;
constexpr double kHalfPi = double(3.14159265f / 2.0f);
inline int fl(double v) { return static_cast<int>(std::floor(v)); }

std::optional<BlockPos> randomOffset(JavaRandom& r, int xz, int y, const std::optional<Vec3d>& vec, double angle) {  // getBlockPos
    if (vec && !(angle >= 3.14159265358979)) {
        const double d3 = std::atan2(vec->z, vec->x) - double(3.14159265f / 2.0f);
        const double d4 = d3 + double(2.0f * r.nextFloat() - 1.0f) * angle;
        const double d0 = std::sqrt(r.nextDouble()) * double(1.41421354f) * double(xz);
        const double d1 = -d0 * std::sin(d4), d2 = d0 * std::cos(d4);
        if (std::fabs(d1) > double(xz) || std::fabs(d2) > double(xz)) return std::nullopt;
        const int l = r.nextInt(2 * y + 1) - y;
        return BlockPos{fl(d1), l, fl(d2)};
    }
    const int i = r.nextInt(2 * xz + 1) - xz, j = r.nextInt(2 * y + 1) - y, k = r.nextInt(2 * xz + 1) - xz;
    return BlockPos{i, j, k};
}

BlockPos moveAboveSolid(const BlockPos& p, CreatureEntity& c) {
    if (!blockInfo(c.world->getBlock(p.x, p.y, p.z)).collidable) return p;
    BlockPos b{p.x, p.y + 1, p.z};
    while (b.y < kChunkHeight && blockInfo(c.world->getBlock(b.x, b.y, b.z)).collidable) ++b.y;
    return b;
}

std::optional<Vec3d> generate(CreatureEntity& c, int xz, int y, const std::optional<Vec3d>& vec, bool skipAboveSolid, double angle, const WeightFn& weight) {
    pathfinding::PathNavigator* nav = c.getNavigator();
    JavaRandom& random = c.getRNG();
    bool restrictToHome = false;
    if (c.detachHome()) {  // hasHome
        const BlockPos& h = c.getHomePosition();
        const double a = h.x + 0.5 - c.posX, b = h.y + 0.5 - c.posY, d = h.z + 0.5 - c.posZ;
        const double lim = double(c.getMaximumHomeDistance() + float(xz)) + 1.0;
        restrictToHome = a * a + b * b + d * d < lim * lim;
    }
    bool found = false;
    double best = -std::numeric_limits<double>::infinity();
    BlockPos result{fl(c.posX), fl(c.posY), fl(c.posZ)};
    for (int i = 0; i < 10; ++i) {
        std::optional<BlockPos> o = randomOffset(random, xz, y, vec, angle);
        if (!o) continue;
        int j = o->x, k = o->y, l = o->z;
        if (c.detachHome() && xz > 1) {
            const BlockPos& h = c.getHomePosition();
            if (c.posX > double(h.x)) j -= random.nextInt(xz / 2); else j += random.nextInt(xz / 2);
            if (c.posZ > double(h.z)) l -= random.nextInt(xz / 2); else l += random.nextInt(xz / 2);
        }
        BlockPos p{fl(double(j) + c.posX), fl(double(k) + c.posY), fl(double(l) + c.posZ)};
        if ((!restrictToHome || c.isWithinHomeDistanceFromPosition(p)) && nav && nav->canEntityStandOnPos(p)) {
            if (!skipAboveSolid) {
                p = moveAboveSolid(p, c);
                if (fluidState(c.world->getBlock(p.x, p.y, p.z)).type == FluidType::Water) continue;
            }
            const double d1 = weight(p);
            if (d1 > best) { best = d1; result = p; found = true; }
        }
    }
    if (!found) return std::nullopt;
    return Vec3d(result.x, result.y, result.z);
}

std::optional<Vec3d> block(CreatureEntity& c, int xz, int y, const std::optional<Vec3d>& vec) {  // findRandomTargetBlock
    return generate(c, xz, y, vec, true, kHalfPi, [&](const BlockPos& p) { return double(c.getBlockPathWeight(p)); });
}
}  // namespace

std::optional<Vec3d> findRandomTarget(CreatureEntity& c, int xz, int y) { return block(c, xz, y, std::nullopt); }

std::optional<Vec3d> getLandPos(CreatureEntity& c, int xz, int y) {
    return generate(c, xz, y, std::nullopt, false, 0.0, [&](const BlockPos& p) { return double(c.getBlockPathWeight(p)); });
}

std::optional<Vec3d> findRandomTargetBlockTowards(CreatureEntity& c, int xz, int y, const Vec3d& t) {
    return block(c, xz, y, Vec3d(t.x - c.posX, t.y - c.posY, t.z - c.posZ));
}

std::optional<Vec3d> findRandomTargetTowardsScaled(CreatureEntity& c, int xz, int y, const Vec3d& t, double angle) {
    return generate(c, xz, y, Vec3d(t.x - c.posX, t.y - c.posY, t.z - c.posZ), true, angle, [&](const BlockPos& p) { return double(c.getBlockPathWeight(p)); });
}

std::optional<Vec3d> findRandomTargetBlockAwayFrom(CreatureEntity& c, int xz, int y, const Vec3d& from) {
    return block(c, xz, y, Vec3d(c.posX - from.x, c.posY - from.y, c.posZ - from.z));
}

}  // namespace mc::entity::ai::RandomPositionGenerator
