#include "pathfinding/WalkNodeProcessor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#include "world/Block.hpp"
#include "world/Fluids.hpp"
#include "world/World.hpp"

namespace mc::pathfinding {

namespace {
inline int fl(double v) { return static_cast<int>(std::floor(v)); }
}  // namespace

void WalkNodeProcessor::init(const World& world, PathMob& mob) {
    NodeProcessor::init(world, mob);
    avoidsWater_ = mob.pathPriority(PathNodeType::Water);
}

void WalkNodeProcessor::postProcess() {
    if (mob_) mob_->setPathPriority(PathNodeType::Water, avoidsWater_);
    NodeProcessor::postProcess();
}

bool WalkNodeProcessor::isWaterAt(int x, int y, int z) const { return fluidState(world_->getBlock(x, y, z)).type == FluidType::Water; }

bool WalkNodeProcessor::allowsLandMovement(int x, int y, int z) const {  // BlockState.allowsMovement(LAND): not an opaque cube
    return !blockInfo(world_->getBlock(x, y, z)).opaque;
}

double WalkNodeProcessor::groundY(const World& world, int x, int y, int z) {
    return (y - 1) + (blockInfo(world.getBlock(x, y - 1, z)).collidable ? 1.0 : 0.0);
}

double WalkNodeProcessor::groundY(int x, int y, int z) const { return groundY(*world_, x, y, z); }

bool WalkNodeProcessor::boxesEmpty(double x0, double y0, double z0, double x1, double y1, double z1) const {
    for (int bx = fl(x0); bx <= fl(x1); ++bx)
        for (int by = fl(y0); by <= fl(y1); ++by)
            for (int bz = fl(z0); bz <= fl(z1); ++bz)
                if (blockInfo(world_->getBlock(bx, by, bz)).collidable) return false;
    return true;
}

PathPoint* WalkNodeProcessor::getStart() {
    int i;
    PathMob& e = *mob_;
    if (canSwim() && e.isInWater()) {
        i = fl(e.boxMinY());
        while (fluidState(world_->getBlock(fl(e.posX()), i, fl(e.posZ()))).type == FluidType::Water) ++i;
        --i;
    } else if (e.onGround()) {
        i = fl(e.boxMinY() + 0.5);
    } else {
        int y = fl(e.posY());
        while (y > 0) {
            const BlockId b = world_->getBlock(fl(e.posX()), y, fl(e.posZ()));
            if (!(isAir(b) || allowsLandMovement(fl(e.posX()), y, fl(e.posZ())))) break;
            --y;
        }
        i = y + 1;
    }
    const int bx = fl(e.posX()), bz = fl(e.posZ());
    const PathNodeType t = nodeTypeForMob(bx, i, bz);
    if (e.pathPriority(t) < 0.0f) {  // standing in something it avoids: try the four corners of its box
        const int cx[2] = {fl(e.boxMinX()), fl(e.boxMaxX())}, cz[2] = {fl(e.boxMinZ()), fl(e.boxMaxZ())};
        std::set<std::pair<int, int>> corners;
        for (int a : cx) for (int b : cz) corners.insert({a, b});
        for (const auto& c : corners)
            if (e.pathPriority(nodeTypeForMob(c.first, i, c.second)) >= 0.0f) return openPoint(c.first, i, c.second);
    }
    return openPoint(bx, i, bz);
}

FlaggedPathPoint WalkNodeProcessor::makeTarget(double x, double y, double z) {
    return FlaggedPathPoint(*openPoint(fl(x), fl(y), fl(z)));
}

bool WalkNodeProcessor::diagonalOk(const PathPoint& from, const PathPoint* a, const PathPoint* b, const PathPoint* d) const {
    if (!d || !b || !a) return false;
    if (d->visited) return false;
    if (b->y <= from.y && a->y <= from.y)
        return d->costMalus >= 0.0f && (b->y < from.y || b->costMalus >= 0.0f) && (a->y < from.y || a->costMalus >= 0.0f);
    return false;
}

int WalkNodeProcessor::findNeighbours(PathPoint** out, PathPoint& p) {
    int n = 0, step = 0;
    if (mob_->pathPriority(nodeTypeForMob(p.x, p.y + 1, p.z)) >= 0.0f) step = fl(std::max(1.0f, mob_->stepHeight()));
    const double d0 = groundY(p.x, p.y, p.z);
    auto ok = [](const PathPoint* q) { return q && !q->visited && q->costMalus >= 0.0f; };
    PathPoint* south = safePoint(p.x, p.y, p.z + 1, step, d0, 0, 1);
    if (ok(south)) out[n++] = south;
    PathPoint* west = safePoint(p.x - 1, p.y, p.z, step, d0, -1, 0);
    if (ok(west)) out[n++] = west;
    PathPoint* east = safePoint(p.x + 1, p.y, p.z, step, d0, 1, 0);
    if (ok(east)) out[n++] = east;
    PathPoint* north = safePoint(p.x, p.y, p.z - 1, step, d0, 0, -1);
    if (ok(north)) out[n++] = north;
    PathPoint* nw = safePoint(p.x - 1, p.y, p.z - 1, step, d0, 0, -1);
    if (diagonalOk(p, west, north, nw)) out[n++] = nw;
    PathPoint* ne = safePoint(p.x + 1, p.y, p.z - 1, step, d0, 0, -1);
    if (diagonalOk(p, east, north, ne)) out[n++] = ne;
    PathPoint* sw = safePoint(p.x - 1, p.y, p.z + 1, step, d0, 0, 1);
    if (diagonalOk(p, west, south, sw)) out[n++] = sw;
    PathPoint* se = safePoint(p.x + 1, p.y, p.z + 1, step, d0, 0, 1);
    if (diagonalOk(p, east, south, se)) out[n++] = se;
    return n;
}

PathPoint* WalkNodeProcessor::safePoint(int x, int y, int z, int stepHeight, double groundYIn, int fx, int fz) {
    PathPoint* pp = nullptr;
    const double d0 = groundY(x, y, z);
    if (d0 - groundYIn > 1.125) return nullptr;
    PathNodeType t = nodeTypeForMob(x, y, z);
    float f = mob_->pathPriority(t);
    const double half = mob_->width() / 2.0;
    if (f >= 0.0f) {
        pp = openPoint(x, y, z);
        pp->nodeType = t;
        pp->costMalus = std::max(pp->costMalus, f);
    }
    if (t == PathNodeType::Walkable) return pp;
    if ((!pp || pp->costMalus < 0.0f) && stepHeight > 0 && t != PathNodeType::Fence && t != PathNodeType::Trapdoor) {
        pp = safePoint(x, y + 1, z, stepHeight - 1, groundYIn, fx, fz);
        if (pp && (pp->nodeType == PathNodeType::Open || pp->nodeType == PathNodeType::Walkable) && mob_->width() < 1.0f) {
            const double cx = (x - fx) + 0.5, cz = (z - fz) + 0.5;
            const double y0 = groundY(fl(cx), y + 1, fl(cz)) + 0.001;
            const double y1 = mob_->height() + groundY(pp->x, pp->y, pp->z) - 0.002;
            if (!boxesEmpty(cx - half, y0, cz - half, cx + half, y1, cz + half)) pp = nullptr;
        }
    }
    if (t == PathNodeType::Water && !canSwim()) {
        if (nodeTypeForMob(x, y - 1, z) != PathNodeType::Water) return pp;
        while (y > 0) {
            --y;
            t = nodeTypeForMob(x, y, z);
            if (t != PathNodeType::Water) return pp;
            pp = openPoint(x, y, z);
            pp->nodeType = t;
            pp->costMalus = std::max(pp->costMalus, mob_->pathPriority(t));
        }
    }
    if (t == PathNodeType::Open) {
        if (!boxesEmpty(x - half + 0.5, y + 0.001, z - half + 0.5, x + half + 0.5, static_cast<float>(y) + mob_->height(), z + half + 0.5)) return nullptr;
        if (mob_->width() >= 1.0f && nodeTypeForMob(x, y - 1, z) == PathNodeType::Blocked) {
            pp = openPoint(x, y, z);
            pp->nodeType = PathNodeType::Walkable;
            pp->costMalus = std::max(pp->costMalus, f);
            return pp;
        }
        int fall = 0;
        const int top = y;
        while (t == PathNodeType::Open) {
            --y;
            if (y < 0) {
                PathPoint* q = openPoint(x, top, z);
                q->nodeType = PathNodeType::Blocked;
                q->costMalus = -1.0f;
                return q;
            }
            PathPoint* q = openPoint(x, y, z);
            if (fall++ >= mob_->maxFallHeight()) {
                q->nodeType = PathNodeType::Blocked;
                q->costMalus = -1.0f;
                return q;
            }
            t = nodeTypeForMob(x, y, z);
            f = mob_->pathPriority(t);
            if (t != PathNodeType::Open && f >= 0.0f) {
                pp = q;
                q->nodeType = t;
                q->costMalus = std::max(q->costMalus, f);
                break;
            }
            if (f < 0.0f) {
                q->nodeType = PathNodeType::Blocked;
                q->costMalus = -1.0f;
                return q;
            }
        }
    }
    return pp;
}

PathNodeType WalkNodeProcessor::nodeTypeForMob(int x, int y, int z) {
    return nodeTypeFor(x, y, z, sizeX_, sizeY_, sizeZ_, canOpenDoors_, canEnterDoors_);
}

PathNodeType WalkNodeProcessor::doorAdjusted(bool canOpen, bool canEnter, int mx, int my, int mz, PathNodeType t) const {
    if (t == PathNodeType::DoorWoodClosed && canOpen && canEnter) t = PathNodeType::Walkable;
    if (t == PathNodeType::DoorOpen && !canEnter) t = PathNodeType::Blocked;
    if (t == PathNodeType::Rail && !isA(blockInfo(world_->getBlock(mx, my, mz)), "AbstractRailBlock") &&
        !isA(blockInfo(world_->getBlock(mx, my - 1, mz)), "AbstractRailBlock"))
        t = PathNodeType::Fence;
    if (t == PathNodeType::Leaves) t = PathNodeType::Blocked;
    return t;
}

PathNodeType WalkNodeProcessor::nodeTypeFor(int x, int y, int z, int xs, int ys, int zs, bool canOpen, bool canEnter) {
    std::set<PathNodeType> seen;
    PathNodeType first = PathNodeType::Blocked;
    const int mx = fl(mob_->posX()), my = fl(mob_->posY()), mz = fl(mob_->posZ());
    for (int i = 0; i < xs; ++i)
        for (int j = 0; j < ys; ++j)
            for (int k = 0; k < zs; ++k) {
                PathNodeType t = doorAdjusted(canOpen, canEnter, mx, my, mz, nodeTypeAt(x + i, y + j, z + k));
                if (i == 0 && j == 0 && k == 0) first = t;
                seen.insert(t);
            }
    if (seen.count(PathNodeType::Fence)) return PathNodeType::Fence;
    PathNodeType best = PathNodeType::Blocked;
    for (PathNodeType t : seen) {  // EnumSet iterates in ordinal order, as std::set does for this enum
        if (mob_->pathPriority(t) < 0.0f) return t;
        if (mob_->pathPriority(t) >= mob_->pathPriority(best)) best = t;
    }
    if (first == PathNodeType::Open && mob_->pathPriority(best) == 0.0f) return PathNodeType::Open;
    return best;
}

PathNodeType WalkNodeProcessor::nodeTypeAt(int x, int y, int z) {
    PathNodeType t = rawNodeType(x, y, z);
    if (t == PathNodeType::Open && y >= 1) {
        const BlockInfo& below = blockInfo(world_->getBlock(x, y - 1, z));
        const std::string& bn = stateDesc(world_->getBlock(x, y - 1, z)).name;
        const PathNodeType b = rawNodeType(x, y - 1, z);
        t = (b != PathNodeType::Walkable && b != PathNodeType::Open && b != PathNodeType::Water && b != PathNodeType::Lava) ? PathNodeType::Walkable : PathNodeType::Open;
        (void)below;
        if (b == PathNodeType::DamageFire || bn == "magma_block" || bn == "campfire") t = PathNodeType::DamageFire;
        if (b == PathNodeType::DamageCactus) t = PathNodeType::DamageCactus;
        if (b == PathNodeType::DamageOther) t = PathNodeType::DamageOther;
    }
    return neighbourAdjusted(x, y, z, t);
}

PathNodeType WalkNodeProcessor::neighbourAdjusted(int x, int y, int z, PathNodeType t) const {  // checkNeighborBlocks
    if (t == PathNodeType::Walkable) {
        for (int i = -1; i <= 1; ++i)
            for (int j = -1; j <= 1; ++j) {
                if (i == 0 && j == 0) continue;
                const std::string& n = stateDesc(world_->getBlock(x + i, y, z + j)).name;
                if (n == "cactus") t = PathNodeType::DangerCactus;
                else if (n == "fire") t = PathNodeType::DangerFire;
                else if (n == "sweet_berry_bush") t = PathNodeType::DangerOther;
            }
    }
    return t;
}

PathNodeType WalkNodeProcessor::rawNodeType(int x, int y, int z) const {  // getPathNodeTypeRaw
    const BlockId id = world_->getBlock(x, y, z);
    if (isAir(id)) return PathNodeType::Open;
    const BlockInfo& info = blockInfo(id);
    const StateDesc& sd = stateDesc(id);
    const std::string& n = sd.name;
    auto prop = [&](const char* k) { auto it = sd.props.find(k); return it == sd.props.end() ? std::string() : it->second; };
    if (isA(info, "TrapDoorBlock") || n == "lily_pad") return PathNodeType::Trapdoor;
    if (n == "fire") return PathNodeType::DamageFire;
    if (n == "cactus") return PathNodeType::DamageCactus;
    if (n == "sweet_berry_bush") return PathNodeType::DamageOther;
    const bool door = isA(info, "DoorBlock"), open = prop("open") == "true";
    if (door && std::strcmp(info.material, "WOOD") == 0 && !open) return PathNodeType::DoorWoodClosed;
    if (door && std::strcmp(info.material, "IRON") == 0 && !open) return PathNodeType::DoorIronClosed;
    if (door && open) return PathNodeType::DoorOpen;
    if (isA(info, "AbstractRailBlock")) return PathNodeType::Rail;
    if (isA(info, "LeavesBlock")) return PathNodeType::Leaves;
    if (isA(info, "FenceBlock") || isA(info, "WallBlock") || (isA(info, "FenceGateBlock") && !open)) return PathNodeType::Fence;
    const FluidState fs = fluidState(id);
    if (fs.type == FluidType::Water) return PathNodeType::Water;
    if (fs.type == FluidType::Lava) return PathNodeType::Lava;
    return allowsLandMovement(x, y, z) ? PathNodeType::Open : PathNodeType::Blocked;
}

}  // namespace mc::pathfinding
