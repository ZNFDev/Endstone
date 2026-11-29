// What the path finder needs to know about the mob it is routing (MobEntity in vanilla). MobEntity will implement this.
#pragma once

#include "pathfinding/PathNodeType.hpp"

namespace mc::pathfinding {

class PathMob {
public:
    virtual ~PathMob() = default;
    virtual float width() const = 0;
    virtual float height() const = 0;
    virtual double posX() const = 0;
    virtual double posY() const = 0;
    virtual double posZ() const = 0;
    virtual double boxMinY() const = 0;                                // getBoundingBox().minY
    virtual bool onGround() const = 0;
    virtual bool isInWater() const = 0;
    virtual double boxMinX() const = 0;
    virtual double boxMaxX() const = 0;
    virtual double boxMinZ() const = 0;
    virtual double boxMaxZ() const = 0;
    virtual float stepHeight() const = 0;
    virtual int maxFallHeight() const = 0;                             // MobEntity.getMaxFallHeight
    virtual float pathPriority(PathNodeType t) const = 0;              // MobEntity.getPathPriority
    virtual void setPathPriority(PathNodeType t, float v) = 0;
};

}  // namespace mc::pathfinding
