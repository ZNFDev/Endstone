// net.minecraft.pathfinding.NodeProcessor: how a kind of mob (walker, swimmer, flyer) discovers neighbouring nodes
#pragma once

#include <memory>
#include <unordered_map>

#include "core/Types.hpp"
#include "pathfinding/PathMob.hpp"
#include "pathfinding/PathPoint.hpp"

namespace mc {
class World;
}

namespace mc::pathfinding {

class NodeProcessor {
public:
    virtual ~NodeProcessor() = default;

    virtual void init(const World& world, PathMob& mob) {
        world_ = &world;
        mob_ = &mob;
        points_.clear();
        sizeX_ = static_cast<int>(std::floor(mob.width() + 1.0f));
        sizeY_ = static_cast<int>(std::floor(mob.height() + 1.0f));
        sizeZ_ = static_cast<int>(std::floor(mob.width() + 1.0f));
    }
    virtual void postProcess() { world_ = nullptr; mob_ = nullptr; }

    virtual PathPoint* getStart() = 0;
    virtual FlaggedPathPoint makeTarget(double x, double y, double z) = 0;               // func_224768_a
    virtual int findNeighbours(PathPoint** out, PathPoint& from) = 0;                    // func_222859_a: fills out[], returns count
    virtual PathNodeType nodeTypeAt(int x, int y, int z) = 0;                            // getPathNodeType(IBlockReader, x, y, z)

    // getPathNodeType(world, x, y, z) for callers outside a search (the processor only holds the world during findPath)
    PathNodeType nodeTypeAtIn(const World& w, int x, int y, int z) {
        const World* old = world_;
        world_ = &w;
        const PathNodeType t = nodeTypeAt(x, y, z);
        world_ = old;
        return t;
    }
    void setCanEnterDoors(bool v) { canEnterDoors_ = v; }
    void setCanOpenDoors(bool v) { canOpenDoors_ = v; }
    void setCanSwim(bool v) { canSwim_ = v; }
    bool canEnterDoors() const { return canEnterDoors_; }
    bool canOpenDoors() const { return canOpenDoors_; }
    bool canSwim() const { return canSwim_; }

protected:
    // NodeProcessor.openPoint: one pooled node per cell; pointers stay valid until the next init()
    PathPoint* openPoint(int x, int y, int z) {
        auto& slot = points_[PathPoint::makeHash(x, y, z)];
        if (!slot) slot = std::make_unique<PathPoint>(x, y, z);
        return slot.get();
    }

    const World* world_ = nullptr;
    PathMob* mob_ = nullptr;
    std::unordered_map<int, std::unique_ptr<PathPoint>> points_;
    int sizeX_ = 0, sizeY_ = 0, sizeZ_ = 0;
    bool canEnterDoors_ = false, canOpenDoors_ = false, canSwim_ = false;
};

}  // namespace mc::pathfinding
