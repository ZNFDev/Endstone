#include "pathfinding/FlyingNodeProcessor.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <set>

#include "world/Block.hpp"
#include "world/Fluids.hpp"
#include "world/World.hpp"

namespace mc::pathfinding {

namespace { inline int fl(double v) { return static_cast<int>(std::floor(v)); } }

void FlyingNodeProcessor::init(const World& world, PathMob& mob) {
    WalkNodeProcessor::init(world, mob);
    avoidsWater_ = mob.pathPriority(PathNodeType::Water);
}

void FlyingNodeProcessor::postProcess() {
    if (mob_) mob_->setPathPriority(PathNodeType::Water, avoidsWater_);
    NodeProcessor::postProcess();
}

PathPoint* FlyingNodeProcessor::getStart() {
    PathMob& e = *mob_;
    int i;
    if (canSwim() && e.isInWater()) {
        i = fl(e.boxMinY());
        while (world_->getBlock(fl(e.posX()), i, fl(e.posZ())) == BlockId::Water) ++i;
    } else {
        i = fl(e.boxMinY() + 0.5);
    }
    const int bx = fl(e.posX()), bz = fl(e.posZ());
    if (e.pathPriority(nodeTypeFor(bx, i, bz, sizeX_, sizeY_, sizeZ_, canOpenDoors_, canEnterDoors_)) < 0.0f) {
        const int cx[2] = {fl(e.boxMinX()), fl(e.boxMaxX())}, cz[2] = {fl(e.boxMinZ()), fl(e.boxMaxZ())};
        std::set<std::pair<int, int>> corners;
        for (int a : cx) for (int b : cz) corners.insert({a, b});
        for (const auto& c : corners)
            if (e.pathPriority(nodeTypeFor(c.first, i, c.second, sizeX_, sizeY_, sizeZ_, canOpenDoors_, canEnterDoors_)) >= 0.0f) return openRaw(c.first, i, c.second);
    }
    return openRaw(bx, i, bz);
}

FlaggedPathPoint FlyingNodeProcessor::makeTarget(double x, double y, double z) { return FlaggedPathPoint(*openRaw(fl(x), fl(y), fl(z))); }

PathPoint* FlyingNodeProcessor::typedOpen(int x, int y, int z) {
    PathPoint* pp = nullptr;
    const PathNodeType t = nodeTypeFor(x, y, z, sizeX_, sizeY_, sizeZ_, canOpenDoors_, canEnterDoors_);
    const float f = mob_->pathPriority(t);
    if (f >= 0.0f) {
        pp = openRaw(x, y, z);
        pp->nodeType = t;
        pp->costMalus = std::max(pp->costMalus, f);
        if (t == PathNodeType::Walkable) pp->costMalus += 1.0f;
    }
    return pp;
}

int FlyingNodeProcessor::findNeighbours(PathPoint** out, PathPoint& p) {
    int n = 0;
    auto add = [&](PathPoint* q) { if (q && !q->visited) out[n++] = q; };
    PathPoint* s = typedOpen(p.x, p.y, p.z + 1);
    PathPoint* w = typedOpen(p.x - 1, p.y, p.z);
    PathPoint* e = typedOpen(p.x + 1, p.y, p.z);
    PathPoint* no = typedOpen(p.x, p.y, p.z - 1);
    PathPoint* up = typedOpen(p.x, p.y + 1, p.z);
    PathPoint* dn = typedOpen(p.x, p.y - 1, p.z);
    for (PathPoint* q : {s, w, e, no, up, dn}) add(q);
    auto blocked = [](PathPoint* q) { return q == nullptr || q->costMalus != 0.0f; };
    const bool fN = blocked(no), fS = blocked(s), fE = blocked(e), fW = blocked(w), fU = blocked(up), fD = blocked(dn);
    if (fN && fW) add(typedOpen(p.x - 1, p.y, p.z - 1));
    if (fN && fE) add(typedOpen(p.x + 1, p.y, p.z - 1));
    if (fS && fW) add(typedOpen(p.x - 1, p.y, p.z + 1));
    if (fS && fE) add(typedOpen(p.x + 1, p.y, p.z + 1));
    if (fN && fU) add(typedOpen(p.x, p.y + 1, p.z - 1));
    if (fS && fU) add(typedOpen(p.x, p.y + 1, p.z + 1));
    if (fE && fU) add(typedOpen(p.x + 1, p.y + 1, p.z));
    if (fW && fU) add(typedOpen(p.x - 1, p.y + 1, p.z));
    if (fN && fD) add(typedOpen(p.x, p.y - 1, p.z - 1));
    if (fS && fD) add(typedOpen(p.x, p.y - 1, p.z + 1));
    if (fE && fD) add(typedOpen(p.x + 1, p.y - 1, p.z));
    if (fW && fD) add(typedOpen(p.x - 1, p.y - 1, p.z));
    return n;
}

PathNodeType FlyingNodeProcessor::nodeTypeAt(int x, int y, int z) {
    PathNodeType t = rawNodeType(x, y, z);
    if (t == PathNodeType::Open && y >= 1) {
        const std::string& bn = stateDesc(world_->getBlock(x, y - 1, z)).name;
        const PathNodeType b = rawNodeType(x, y - 1, z);
        if (b == PathNodeType::DamageFire || bn == "magma_block" || b == PathNodeType::Lava || bn == "campfire") t = PathNodeType::DamageFire;
        else if (b == PathNodeType::DamageCactus) t = PathNodeType::DamageCactus;
        else if (b == PathNodeType::DamageOther) t = PathNodeType::DamageOther;
        else t = (b != PathNodeType::Walkable && b != PathNodeType::Open && b != PathNodeType::Water) ? PathNodeType::Walkable : PathNodeType::Open;
    }
    return neighbourAdjusted(x, y, z, t);
}

}  // namespace mc::pathfinding
