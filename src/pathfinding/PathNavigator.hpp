// net.minecraft.pathfinding.PathNavigator and its four subclasses: Ground, Climber (spiders), Swimmer, Flying.
// A navigator finds a Path with its PathFinder and feeds the next waypoint to the mob's MovementController each tick.
// Differences from vanilla: game time is the navigator's own tick counter, material "solid" is BlockInfo.collidable,
// and block ray casts are a voxel walk over collidable blocks.
#pragma once

#include <memory>
#include <vector>

#include "core/Types.hpp"
#include "pathfinding/NodeProcessor.hpp"
#include "pathfinding/Path.hpp"
#include "util/math/Vec3d.hpp"
#include "pathfinding/PathFinder.hpp"

namespace mc { class World; }
namespace mc::entity { class MobEntity; class Entity; }

namespace mc::pathfinding {

namespace util = mc::util;

class PathNavigator {
public:
    PathNavigator(entity::MobEntity& mob, World& world);
    virtual ~PathNavigator() = default;

    const BlockPos* getTargetPos() const { return hasTarget_ ? &targetPos_ : nullptr; }
    void setSpeed(double s) { speed_ = s; }
    float getPathSearchRange() const;
    bool canUpdatePathOnTimeout() const { return tryUpdatePath_; }
    void updatePath();

    std::unique_ptr<Path> getPathToXYZ(double x, double y, double z, int accuracy) { return getPathToPos({int(std::floor(x)), int(std::floor(y)), int(std::floor(z))}, accuracy); }
    virtual std::unique_ptr<Path> getPathToPos(const BlockPos& pos, int accuracy);
    virtual std::unique_ptr<Path> getPathToEntityLiving(entity::Entity& e, int accuracy);
    std::unique_ptr<Path> getPathToAny(const std::vector<BlockPos>& targets, int accuracy) { return findPath(targets, 8, false, accuracy); }
    bool tryMoveToXYZ(double x, double y, double z, double speed) { return setPath(getPathToXYZ(x, y, z, 1), speed); }
    virtual bool tryMoveToEntityLiving(entity::Entity& e, double speed);
    bool setPath(std::unique_ptr<Path> path, double speed);
    const Path* getPath() const { return currentPath_.get(); }

    virtual void tick();
    bool noPath() const { return !currentPath_ || currentPath_->isFinished(); }
    void clearPath() { currentPath_.reset(); }
    virtual bool canEntityStandOnPos(const BlockPos& pos) const;
    NodeProcessor* getNodeProcessor() { return nodeProcessor_; }
    virtual void setCanSwim(bool v) { nodeProcessor_->setCanSwim(v); }
    bool getCanSwim() const { return nodeProcessor_->canSwim(); }
    void func_220970_c(const BlockPos& p);  // re-path when the target moved close to the end of the path

protected:
    void setFinder(std::unique_ptr<NodeProcessor> proc);  // subclasses call this from their constructors (no virtual calls in ctors)
    std::unique_ptr<Path> findPath(const std::vector<BlockPos>& targets, int extraRange, bool aboveEntity, int accuracy);
    virtual util::Vec3d getEntityPosition() const = 0;
    virtual bool canNavigate() const = 0;
    virtual bool isDirectPathBetweenPoints(const util::Vec3d& a, const util::Vec3d& b, int sx, int sy, int sz) const = 0;
    virtual void pathFollow();
    virtual void checkForStuck(const util::Vec3d& pos);
    virtual void trimPath();
    bool isInLiquid() const;
    static long long millis();

    entity::MobEntity& entity_;
    World& world_;
    std::unique_ptr<Path> currentPath_;
    double speed_ = 0;
    int totalTicks_ = 0, ticksAtLastPos_ = 0;
    util::Vec3d lastPosCheck_, timeoutCachedNode_;
    long long timeoutTimer_ = 0, lastTimeoutCheck_ = 0;
    double timeoutLimit_ = 0;
    float maxDistanceToWaypoint_ = 0.5f;
    bool tryUpdatePath_ = false;
    long long lastTimeUpdated_ = -100;
    NodeProcessor* nodeProcessor_ = nullptr;
    BlockPos targetPos_{};
    bool hasTarget_ = false;
    int targetAccuracy_ = 0;
    std::unique_ptr<PathFinder> pathFinder_;
};

class GroundPathNavigator : public PathNavigator {
public:
    GroundPathNavigator(entity::MobEntity& mob, World& world);
    std::unique_ptr<Path> getPathToPos(const BlockPos& pos, int accuracy) override;
    std::unique_ptr<Path> getPathToEntityLiving(entity::Entity& e, int accuracy) override;
    void setBreakDoors(bool v) { nodeProcessor_->setCanOpenDoors(v); }
    bool getEnterDoors() const { return nodeProcessor_->canEnterDoors(); }
    void setAvoidSun(bool v) { shouldAvoidSun_ = v; }

protected:
    util::Vec3d getEntityPosition() const override;
    bool canNavigate() const override;
    void trimPath() override;
    bool isDirectPathBetweenPoints(const util::Vec3d& a, const util::Vec3d& b, int sx, int sy, int sz) const override;

private:
    int getPathablePosY() const;
    bool isSafeToStandAt(int x, int y, int z, int sx, int sy, int sz, const util::Vec3d& v, double dx, double dz) const;
    bool isPositionClear(int x, int y, int z, int sx, int sy, int sz, const util::Vec3d& v, double dx, double dz) const;
    bool shouldAvoidSun_ = false;
};

class ClimberPathNavigator : public GroundPathNavigator {
public:
    using GroundPathNavigator::GroundPathNavigator;
    std::unique_ptr<Path> getPathToPos(const BlockPos& pos, int accuracy) override;
    std::unique_ptr<Path> getPathToEntityLiving(entity::Entity& e, int accuracy) override;
    bool tryMoveToEntityLiving(entity::Entity& e, double speed) override;
    void tick() override;

private:
    BlockPos target_{};
    bool hasTarget2_ = false;
};

class SwimmerPathNavigator : public PathNavigator {
public:
    SwimmerPathNavigator(entity::MobEntity& mob, World& world, bool allowBreach);  // allowBreach: dolphins may leave the water
    void setCanSwim(bool) override {}
    bool canEntityStandOnPos(const BlockPos& pos) const override;
    void tick() override;

protected:
    util::Vec3d getEntityPosition() const override;
    bool canNavigate() const override { return allowBreach_ || isInLiquid(); }
    void pathFollow() override;
    void checkForStuck(const util::Vec3d& pos) override;
    bool isDirectPathBetweenPoints(const util::Vec3d& a, const util::Vec3d& b, int sx, int sy, int sz) const override;

private:
    bool allowBreach_;
};

class FlyingPathNavigator : public PathNavigator {
public:
    FlyingPathNavigator(entity::MobEntity& mob, World& world);
    std::unique_ptr<Path> getPathToEntityLiving(entity::Entity& e, int accuracy) override;
    void tick() override;
    void setCanOpenDoors(bool v) { nodeProcessor_->setCanOpenDoors(v); }
    void setCanEnterDoors(bool v) { nodeProcessor_->setCanEnterDoors(v); }
    bool canEntityStandOnPos(const BlockPos& pos) const override;

protected:
    util::Vec3d getEntityPosition() const override;
    bool canNavigate() const override { return getCanSwim() && isInLiquid() ? true : true; }  // !isPassenger(): riding is not ported yet
    bool isDirectPathBetweenPoints(const util::Vec3d& a, const util::Vec3d& b, int sx, int sy, int sz) const override;
};

}  // namespace mc::pathfinding
