#include "pathfinding/SwimNodeProcessor.hpp"

#include <algorithm>
#include <cmath>

#include "world/Block.hpp"
#include "world/Fluids.hpp"
#include "world/World.hpp"

namespace mc::pathfinding {

namespace {
inline int fl(double v) { return static_cast<int>(std::floor(v)); }
constexpr int kDir[6][3] = {{0, -1, 0}, {0, 1, 0}, {0, 0, -1}, {0, 0, 1}, {-1, 0, 0}, {1, 0, 0}};  // Direction.values()
}  // namespace

PathPoint* SwimNodeProcessor::getStart() { return openRaw(fl(mob_->boxMinX()), fl(mob_->boxMinY() + 0.5), fl(mob_->boxMinZ())); }

FlaggedPathPoint SwimNodeProcessor::makeTarget(double x, double y, double z) {
    return FlaggedPathPoint(*openRaw(fl(x - mob_->width() / 2.0), fl(y + 0.5), fl(z - mob_->width() / 2.0)));
}

int SwimNodeProcessor::findNeighbours(PathPoint** out, PathPoint& p) {
    int n = 0;
    for (const auto& d : kDir) {
        PathPoint* q = waterNode(p.x + d[0], p.y + d[1], p.z + d[2]);
        if (q && !q->visited) out[n++] = q;
    }
    return n;
}

// air above water is a BREACH, water is WATER, everything else blocks
PathNodeType SwimNodeProcessor::nodeTypeAt(int x, int y, int z) {
    const BlockId id = world_->getBlock(x, y, z);
    const bool noFluid = fluidState(id).type == FluidType::Empty;
    if (noFluid && isWaterAt(x, y - 1, z) && isAir(id)) return PathNodeType::Breach;
    return !noFluid && isWaterAt(x, y, z) ? PathNodeType::Water : PathNodeType::Blocked;
}

PathPoint* SwimNodeProcessor::waterNode(int x, int y, int z) {
    const PathNodeType t = isFree(x, y, z);
    return (!allowBreach_ || t != PathNodeType::Breach) && t != PathNodeType::Water ? nullptr : typedOpen(x, y, z);
}

PathPoint* SwimNodeProcessor::typedOpen(int x, int y, int z) {
    PathPoint* pp = nullptr;
    const PathNodeType t = nodeTypeAt(x, y, z);
    const float f = mob_->pathPriority(t);
    if (f >= 0.0f) {
        pp = openRaw(x, y, z);
        pp->nodeType = t;
        pp->costMalus = std::max(pp->costMalus, f);
        if (fluidState(world_->getBlock(x, y, z)).type == FluidType::Empty) pp->costMalus += 8.0f;
    }
    return pp;
}

PathNodeType SwimNodeProcessor::isFree(int x, int y, int z) {
    for (int i = x; i < x + sizeX_; ++i)
        for (int j = y; j < y + sizeY_; ++j)
            for (int k = z; k < z + sizeZ_; ++k) {
                const BlockId id = world_->getBlock(i, j, k);
                const bool noFluid = fluidState(id).type == FluidType::Empty;
                if (noFluid && isWaterAt(i, j - 1, k) && isAir(id)) return PathNodeType::Breach;
                if (!isWaterAt(i, j, k)) return PathNodeType::Blocked;
            }
    return PathNodeType::Water;  // the last cell passed the water test above, as vanilla's final allowsMovement(WATER) does
}

}  // namespace mc::pathfinding
