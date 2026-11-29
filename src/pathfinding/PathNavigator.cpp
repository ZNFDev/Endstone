#include "pathfinding/PathNavigator.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

#include "entity/MobEntity.hpp"
#include "pathfinding/FlyingNodeProcessor.hpp"
#include "pathfinding/SwimNodeProcessor.hpp"
#include "pathfinding/WalkNodeProcessor.hpp"
#include "world/Block.hpp"
#include "world/World.hpp"

namespace mc::pathfinding {

using util::Vec3d;

namespace {
inline int fl(double v) { return static_cast<int>(std::floor(v)); }
bool solidAt(const World& w, int x, int y, int z) { return blockInfo(w.getBlock(x, y, z)).collidable; }  // Material.isSolid
bool airAt(const World& w, int x, int y, int z) { return isAir(w.getBlock(x, y, z)); }
bool skyLightMax(const World& w, int x, int y, int z) { return y >= w.surfaceHeight(x, z) - 1; }

// Walk the voxels a segment passes through; true when none of them blocks (World.rayTraceBlocks with COLLIDER mode)
bool segmentClear(const World& w, const Vec3d& a, const Vec3d& b) {
    int x = fl(a.x), y = fl(a.y), z = fl(a.z);
    const int ex = fl(b.x), ey = fl(b.y), ez = fl(b.z);
    const double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1, sz = dz < 0 ? -1 : 1;
    const double tdx = dx != 0 ? std::fabs(1.0 / dx) : 1e30, tdy = dy != 0 ? std::fabs(1.0 / dy) : 1e30, tdz = dz != 0 ? std::fabs(1.0 / dz) : 1e30;
    double tx = dx != 0 ? ((dx > 0 ? x + 1 - a.x : a.x - x) * tdx) : 1e30;
    double ty = dy != 0 ? ((dy > 0 ? y + 1 - a.y : a.y - y) * tdy) : 1e30;
    double tz = dz != 0 ? ((dz > 0 ? z + 1 - a.z : a.z - z) * tdz) : 1e30;
    for (int guard = 0; guard < 512; ++guard) {
        if (solidAt(w, x, y, z)) return false;
        if (x == ex && y == ey && z == ez) return true;
        if (tx < ty && tx < tz) { tx += tdx; x += sx; }
        else if (ty < tz) { ty += tdy; y += sy; }
        else { tz += tdz; z += sz; }
    }
    return true;
}
bool within(const BlockPos& p, const Vec3d& v, double d) {  // Vec3i.withinDistance(IPosition): measured from the block centre
    const double a = p.x + 0.5 - v.x, b = p.y + 0.5 - v.y, c = p.z + 0.5 - v.z;
    return a * a + b * b + c * c < d * d;
}
}  // namespace

// ---------------------------------------------------------------- PathNavigator
PathNavigator::PathNavigator(entity::MobEntity& mob, World& world) : entity_(mob), world_(world) {}

void PathNavigator::setFinder(std::unique_ptr<NodeProcessor> proc) {
    nodeProcessor_ = proc.get();
    pathFinder_ = std::make_unique<PathFinder>(std::move(proc), fl(getPathSearchRange() * 16.0));
}

float PathNavigator::getPathSearchRange() const { return float(entity_.getAttribute(entity::attr::FOLLOW_RANGE)->value()); }

long long PathNavigator::millis() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void PathNavigator::updatePath() {
    if (totalTicks_ - lastTimeUpdated_ > 20) {
        if (hasTarget_) {
            currentPath_.reset();
            currentPath_ = getPathToPos(targetPos_, targetAccuracy_);
            lastTimeUpdated_ = totalTicks_;
            tryUpdatePath_ = false;
        }
    } else {
        tryUpdatePath_ = true;
    }
}

std::unique_ptr<Path> PathNavigator::getPathToPos(const BlockPos& pos, int accuracy) { return findPath({pos}, 8, false, accuracy); }

std::unique_ptr<Path> PathNavigator::getPathToEntityLiving(entity::Entity& e, int accuracy) {
    return findPath({{fl(e.posX), fl(e.posY), fl(e.posZ)}}, 16, true, accuracy);
}

std::unique_ptr<Path> PathNavigator::findPath(const std::vector<BlockPos>& targets, int extraRange, bool aboveEntity, int accuracy) {
    if (targets.empty() || entity_.posY < 0.0 || !canNavigate()) return nullptr;
    if (currentPath_ && !currentPath_->isFinished() && hasTarget_ && std::find(targets.begin(), targets.end(), targetPos_) != targets.end())
        return std::make_unique<Path>(*currentPath_);  // same destination: keep following (setPath sees an identical path)
    const float f = getPathSearchRange();
    (void)aboveEntity;  // the search region is the whole loaded world here, so the entity-relative box of vanilla is not needed
    (void)extraRange;
    std::unique_ptr<Path> path = pathFinder_->findPath(world_, entity_.pathMob(), targets, f, accuracy);
    if (path) {
        targetPos_ = {path->targetX(), path->targetY(), path->targetZ()};
        hasTarget_ = true;
        targetAccuracy_ = accuracy;
    }
    return path;
}

bool PathNavigator::tryMoveToEntityLiving(entity::Entity& e, double speed) {
    std::unique_ptr<Path> p = getPathToEntityLiving(e, 1);
    return p && setPath(std::move(p), speed);
}

bool PathNavigator::setPath(std::unique_ptr<Path> path, double speed) {
    if (!path) { currentPath_.reset(); return false; }
    if (!path->isSamePath(currentPath_.get())) currentPath_ = std::move(path);
    trimPath();
    if (currentPath_->getCurrentPathLength() <= 0) return false;
    speed_ = speed;
    ticksAtLastPos_ = totalTicks_;
    lastPosCheck_ = getEntityPosition();
    return true;
}

void PathNavigator::tick() {
    ++totalTicks_;
    if (tryUpdatePath_) updatePath();
    if (noPath()) return;
    if (canNavigate()) {
        pathFollow();
    } else if (currentPath_ && currentPath_->getCurrentPathIndex() < currentPath_->getCurrentPathLength()) {
        const Vec3d v = getEntityPosition();
        const Vec3d v1 = currentPath_->getVectorFromIndex(entity_.getWidth(), currentPath_->getCurrentPathIndex());
        if (v.y > v1.y && !entity_.onGround && fl(v.x) == fl(v1.x) && fl(v.z) == fl(v1.z))
            currentPath_->setCurrentPathIndex(currentPath_->getCurrentPathIndex() + 1);
    }
    if (!noPath()) {
        const Vec3d v2 = currentPath_->getPosition(entity_.getWidth());
        const int bx = fl(v2.x), by = fl(v2.y), bz = fl(v2.z);
        const double y = airAt(world_, bx, by - 1, bz) ? v2.y : WalkNodeProcessor::groundY(world_, bx, by, bz);
        entity_.getMoveHelper().setMoveTo(v2.x, y, v2.z, speed_);
    }
}

void PathNavigator::pathFollow() {
    const Vec3d v = getEntityPosition();
    maxDistanceToWaypoint_ = entity_.getWidth() > 0.75f ? entity_.getWidth() / 2.0f : 0.75f - entity_.getWidth() / 2.0f;
    const Vec3d v1 = currentPath_->getCurrentPos();
    if (std::fabs(entity_.posX - (v1.x + 0.5)) < double(maxDistanceToWaypoint_) && std::fabs(entity_.posZ - (v1.z + 0.5)) < double(maxDistanceToWaypoint_) &&
        std::fabs(entity_.posY - v1.y) < 1.0)
        currentPath_->setCurrentPathIndex(currentPath_->getCurrentPathIndex() + 1);
    checkForStuck(v);
}

void PathNavigator::checkForStuck(const Vec3d& pos) {
    if (totalTicks_ - ticksAtLastPos_ > 100) {
        if (pos.squareDistanceTo(lastPosCheck_) < 2.25) clearPath();
        ticksAtLastPos_ = totalTicks_;
        lastPosCheck_ = pos;
    }
    if (currentPath_ && !currentPath_->isFinished()) {
        const Vec3d v = currentPath_->getCurrentPos();
        if (v == timeoutCachedNode_) {
            timeoutTimer_ += millis() - lastTimeoutCheck_;
        } else {
            timeoutCachedNode_ = v;
            const double d0 = pos.distanceTo(timeoutCachedNode_);
            timeoutLimit_ = entity_.getAIMoveSpeed() > 0.0f ? d0 / double(entity_.getAIMoveSpeed()) * 1000.0 : 0.0;
        }
        if (timeoutLimit_ > 0.0 && double(timeoutTimer_) > timeoutLimit_ * 3.0) {
            timeoutCachedNode_ = Vec3d::ZERO;
            timeoutTimer_ = 0;
            timeoutLimit_ = 0.0;
            clearPath();
        }
        lastTimeoutCheck_ = millis();
    }
}

bool PathNavigator::isInLiquid() const { return entity_.isInWater() || entity_.isInLava(); }

void PathNavigator::trimPath() {
    if (!currentPath_) return;
    for (int i = 0; i < currentPath_->getCurrentPathLength(); ++i) {  // cauldrons: the path point sits on top of them
        const PathPoint p = currentPath_->getPathPointFromIndex(i);
        const bool hasNext = i + 1 < currentPath_->getCurrentPathLength();
        if (stateDesc(world_.getBlock(p.x, p.y, p.z)).name == "cauldron") {
            currentPath_->setPoint(i, p.cloneMove(p.x, p.y + 1, p.z));
            if (hasNext) {
                const PathPoint p1 = currentPath_->getPathPointFromIndex(i + 1);
                if (p.y >= p1.y) currentPath_->setPoint(i + 1, p1.cloneMove(p1.x, p.y + 1, p1.z));
            }
        }
    }
}

bool PathNavigator::canEntityStandOnPos(const BlockPos& pos) const {
    const BlockInfo& b = blockInfo(world_.getBlock(pos.x, pos.y - 1, pos.z));
    return b.opaque;
}

void PathNavigator::func_220970_c(const BlockPos& p) {
    (void)p;
    if (currentPath_ && !currentPath_->isFinished() && currentPath_->getCurrentPathLength() != 0) {
        const PathPoint* last = currentPath_->getFinalPathPoint();
        const Vec3d mid((last->x + entity_.posX) / 2.0, (last->y + entity_.posY) / 2.0, (last->z + entity_.posZ) / 2.0);
        if (within(p, mid, double(currentPath_->getCurrentPathLength() - currentPath_->getCurrentPathIndex()))) updatePath();
    }
}

// ---------------------------------------------------------------- GroundPathNavigator
GroundPathNavigator::GroundPathNavigator(entity::MobEntity& mob, World& world) : PathNavigator(mob, world) {
    auto proc = std::make_unique<WalkNodeProcessor>();
    proc->setCanEnterDoors(true);
    setFinder(std::move(proc));
}

bool GroundPathNavigator::canNavigate() const { return entity_.onGround || isInLiquid(); }

Vec3d GroundPathNavigator::getEntityPosition() const { return {entity_.posX, double(getPathablePosY()), entity_.posZ}; }

int GroundPathNavigator::getPathablePosY() const {
    if (entity_.isInWater() && getCanSwim()) {
        int i = fl(entity_.getBoundingBox().minY), j = 0;
        while (world_.getBlock(fl(entity_.posX), i, fl(entity_.posZ)) == BlockId::Water) {
            ++i;
            if (++j > 16) return fl(entity_.getBoundingBox().minY);
        }
        return i;
    }
    return fl(entity_.getBoundingBox().minY + 0.5);
}

std::unique_ptr<Path> GroundPathNavigator::getPathToPos(const BlockPos& posIn, int accuracy) {
    BlockPos pos = posIn;
    if (airAt(world_, pos.x, pos.y, pos.z)) {
        BlockPos b{pos.x, pos.y - 1, pos.z};
        while (b.y > 0 && airAt(world_, b.x, b.y, b.z)) --b.y;
        if (b.y > 0) return PathNavigator::getPathToPos({b.x, b.y + 1, b.z}, accuracy);
        while (b.y < kChunkHeight && airAt(world_, b.x, b.y, b.z)) ++b.y;
        pos = b;
    }
    if (!solidAt(world_, pos.x, pos.y, pos.z)) return PathNavigator::getPathToPos(pos, accuracy);
    BlockPos b{pos.x, pos.y + 1, pos.z};
    while (b.y < kChunkHeight && solidAt(world_, b.x, b.y, b.z)) ++b.y;
    return PathNavigator::getPathToPos(b, accuracy);
}

std::unique_ptr<Path> GroundPathNavigator::getPathToEntityLiving(entity::Entity& e, int accuracy) {
    return getPathToPos({fl(e.posX), fl(e.posY), fl(e.posZ)}, accuracy);
}

void GroundPathNavigator::trimPath() {
    PathNavigator::trimPath();
    if (!shouldAvoidSun_ || !currentPath_) return;
    if (skyLightMax(world_, fl(entity_.posX), fl(entity_.getBoundingBox().minY + 0.5), fl(entity_.posZ))) return;
    for (int i = 0; i < currentPath_->getCurrentPathLength(); ++i) {
        const PathPoint& p = currentPath_->getPathPointFromIndex(i);
        if (skyLightMax(world_, p.x, p.y, p.z)) { currentPath_->truncate(i); return; }
    }
}

bool GroundPathNavigator::isDirectPathBetweenPoints(const Vec3d& a, const Vec3d& b, int sizeX, int sizeY, int sizeZ) const {
    int i = fl(a.x), j = fl(a.z);
    double d0 = b.x - a.x, d1 = b.z - a.z;
    const double d2 = d0 * d0 + d1 * d1;
    if (d2 < 1.0E-8) return false;
    const double d3 = 1.0 / std::sqrt(d2);
    d0 *= d3; d1 *= d3;
    sizeX += 2; sizeZ += 2;
    if (!isSafeToStandAt(i, fl(a.y), j, sizeX, sizeY, sizeZ, a, d0, d1)) return false;
    sizeX -= 2; sizeZ -= 2;
    const double d4 = 1.0 / std::fabs(d0), d5 = 1.0 / std::fabs(d1);
    double d6 = double(i) - a.x, d7 = double(j) - a.z;
    if (d0 >= 0.0) ++d6;
    if (d1 >= 0.0) ++d7;
    d6 /= d0; d7 /= d1;
    const int k = d0 < 0.0 ? -1 : 1, l = d1 < 0.0 ? -1 : 1;
    const int i1 = fl(b.x), j1 = fl(b.z);
    int k1 = i1 - i, l1 = j1 - j;
    while (k1 * k > 0 || l1 * l > 0) {
        if (d6 < d7) { d6 += d4; i += k; k1 = i1 - i; }
        else { d7 += d5; j += l; l1 = j1 - j; }
        if (!isSafeToStandAt(i, fl(a.y), j, sizeX, sizeY, sizeZ, a, d0, d1)) return false;
    }
    return true;
}

bool GroundPathNavigator::isSafeToStandAt(int x, int y, int z, int sx, int sy, int sz, const Vec3d& v, double dx, double dz) const {
    const int i = x - sx / 2, j = z - sz / 2;
    if (!isPositionClear(i, y, j, sx, sy, sz, v, dx, dz)) return false;
    auto* walk = static_cast<WalkNodeProcessor*>(nodeProcessor_);
    for (int k = i; k < i + sx; ++k)
        for (int l = j; l < j + sz; ++l) {
            const double d0 = k + 0.5 - v.x, d1 = l + 0.5 - v.z;
            if (d0 * dx + d1 * dz < 0.0) continue;
            PathNodeType t = walk->nodeTypeFor(k, y - 1, l, sx, sy, sz, true, true);
            if (t == PathNodeType::Water || t == PathNodeType::Lava || t == PathNodeType::Open) return false;
            t = walk->nodeTypeFor(k, y, l, sx, sy, sz, true, true);
            const float f = entity_.getPathPriority(t);
            if (f < 0.0f || f >= 8.0f) return false;
            if (t == PathNodeType::DamageFire || t == PathNodeType::DangerFire || t == PathNodeType::DamageOther) return false;
        }
    return true;
}

bool GroundPathNavigator::isPositionClear(int x, int y, int z, int sx, int sy, int sz, const Vec3d& v, double dx, double dz) const {
    for (int bx = x; bx < x + sx; ++bx)
        for (int by = y; by < y + sy; ++by)
            for (int bz = z; bz < z + sz; ++bz) {
                const double d0 = bx + 0.5 - v.x, d1 = bz + 0.5 - v.z;
                if (!(d0 * dx + d1 * dz < 0.0) && blockInfo(world_.getBlock(bx, by, bz)).opaque) return false;  // !allowsMovement(LAND)
            }
    return true;
}

// ---------------------------------------------------------------- ClimberPathNavigator
std::unique_ptr<Path> ClimberPathNavigator::getPathToPos(const BlockPos& pos, int accuracy) {
    target_ = pos; hasTarget2_ = true;
    return GroundPathNavigator::getPathToPos(pos, accuracy);
}

std::unique_ptr<Path> ClimberPathNavigator::getPathToEntityLiving(entity::Entity& e, int accuracy) {
    target_ = {fl(e.posX), fl(e.posY), fl(e.posZ)}; hasTarget2_ = true;
    return GroundPathNavigator::getPathToEntityLiving(e, accuracy);
}

bool ClimberPathNavigator::tryMoveToEntityLiving(entity::Entity& e, double speed) {
    std::unique_ptr<Path> p = getPathToEntityLiving(e, 0);
    if (p) return setPath(std::move(p), speed);
    target_ = {fl(e.posX), fl(e.posY), fl(e.posZ)}; hasTarget2_ = true;
    speed_ = speed;
    return true;
}

void ClimberPathNavigator::tick() {
    if (!noPath()) { GroundPathNavigator::tick(); return; }
    if (!hasTarget2_) return;
    const Vec3d me(entity_.posX, entity_.posY, entity_.posZ);
    const double w = entity_.getWidth();
    const BlockPos level{target_.x, fl(entity_.posY), target_.z};
    if (!within(target_, me, w) && (!(entity_.posY > double(target_.y)) || !within(level, me, w)))
        entity_.getMoveHelper().setMoveTo(target_.x, target_.y, target_.z, speed_);
    else
        hasTarget2_ = false;
}

// ---------------------------------------------------------------- SwimmerPathNavigator
SwimmerPathNavigator::SwimmerPathNavigator(entity::MobEntity& mob, World& world, bool allowBreach) : PathNavigator(mob, world), allowBreach_(allowBreach) {
    setFinder(std::make_unique<SwimNodeProcessor>(allowBreach));
}

Vec3d SwimmerPathNavigator::getEntityPosition() const { return {entity_.posX, entity_.posY + double(entity_.getHeight()) * 0.5, entity_.posZ}; }

void SwimmerPathNavigator::tick() {
    ++totalTicks_;
    if (tryUpdatePath_) updatePath();
    if (noPath()) return;
    if (canNavigate()) {
        pathFollow();
    } else if (currentPath_ && currentPath_->getCurrentPathIndex() < currentPath_->getCurrentPathLength()) {
        const Vec3d v = currentPath_->getVectorFromIndex(entity_.getWidth(), currentPath_->getCurrentPathIndex());
        if (fl(entity_.posX) == fl(v.x) && fl(entity_.posY) == fl(v.y) && fl(entity_.posZ) == fl(v.z)) currentPath_->setCurrentPathIndex(currentPath_->getCurrentPathIndex() + 1);
    }
    if (!noPath()) {
        const Vec3d v = currentPath_->getPosition(entity_.getWidth());
        entity_.getMoveHelper().setMoveTo(v.x, v.y, v.z, speed_);
    }
}

void SwimmerPathNavigator::pathFollow() {
    if (!currentPath_) return;
    const Vec3d pos = getEntityPosition();
    const float w = entity_.getWidth();
    float f1 = w > 0.75f ? w / 2.0f : 0.75f - w / 2.0f;
    const Vec3d m = entity_.getMotion();
    if (std::fabs(m.x) > 0.2 || std::fabs(m.z) > 0.2) f1 = float(double(f1) * m.length() * 6.0);
    Vec3d v2 = currentPath_->getCurrentPos();
    if (std::fabs(entity_.posX - (v2.x + 0.5)) < double(f1) && std::fabs(entity_.posZ - (v2.z + 0.5)) < double(f1) && std::fabs(entity_.posY - v2.y) < double(f1 * 2.0f))
        currentPath_->incrementPathIndex();
    for (int j = std::min(currentPath_->getCurrentPathIndex() + 6, currentPath_->getCurrentPathLength() - 1); j > currentPath_->getCurrentPathIndex(); --j) {
        v2 = currentPath_->getVectorFromIndex(entity_.getWidth(), j);
        if (!(v2.squareDistanceTo(pos) > 36.0) && isDirectPathBetweenPoints(pos, v2, 0, 0, 0)) { currentPath_->setCurrentPathIndex(j); break; }
    }
    checkForStuck(pos);
}

void SwimmerPathNavigator::checkForStuck(const Vec3d& pos) {  // like the base, but with a 100 ms-per-tick budget and a 2x limit
    if (totalTicks_ - ticksAtLastPos_ > 100) {
        if (pos.squareDistanceTo(lastPosCheck_) < 2.25) clearPath();
        ticksAtLastPos_ = totalTicks_;
        lastPosCheck_ = pos;
    }
    if (currentPath_ && !currentPath_->isFinished()) {
        const Vec3d v = currentPath_->getCurrentPos();
        if (v == timeoutCachedNode_) {
            timeoutTimer_ += millis() - lastTimeoutCheck_;
        } else {
            timeoutCachedNode_ = v;
            timeoutLimit_ = entity_.getAIMoveSpeed() > 0.0f ? pos.distanceTo(timeoutCachedNode_) / double(entity_.getAIMoveSpeed()) * 100.0 : 0.0;
        }
        if (timeoutLimit_ > 0.0 && double(timeoutTimer_) > timeoutLimit_ * 2.0) {
            timeoutCachedNode_ = Vec3d::ZERO; timeoutTimer_ = 0; timeoutLimit_ = 0.0;
            clearPath();
        }
        lastTimeoutCheck_ = millis();
    }
}

bool SwimmerPathNavigator::isDirectPathBetweenPoints(const Vec3d& a, const Vec3d& b, int, int, int) const {
    return segmentClear(world_, a, {b.x, b.y + double(entity_.getHeight()) * 0.5, b.z});
}

bool SwimmerPathNavigator::canEntityStandOnPos(const BlockPos& pos) const { return !blockInfo(world_.getBlock(pos.x, pos.y, pos.z)).opaque; }

// ---------------------------------------------------------------- FlyingPathNavigator
FlyingPathNavigator::FlyingPathNavigator(entity::MobEntity& mob, World& world) : PathNavigator(mob, world) {
    auto proc = std::make_unique<FlyingNodeProcessor>();
    proc->setCanEnterDoors(true);
    setFinder(std::move(proc));
}

Vec3d FlyingPathNavigator::getEntityPosition() const { return {entity_.posX, entity_.posY, entity_.posZ}; }

std::unique_ptr<Path> FlyingPathNavigator::getPathToEntityLiving(entity::Entity& e, int accuracy) {
    return getPathToPos({fl(e.posX), fl(e.posY), fl(e.posZ)}, accuracy);
}

void FlyingPathNavigator::tick() {
    ++totalTicks_;
    if (tryUpdatePath_) updatePath();
    if (noPath()) return;
    if (canNavigate()) {
        pathFollow();
    } else if (currentPath_ && currentPath_->getCurrentPathIndex() < currentPath_->getCurrentPathLength()) {
        const Vec3d v = currentPath_->getVectorFromIndex(entity_.getWidth(), currentPath_->getCurrentPathIndex());
        if (fl(entity_.posX) == fl(v.x) && fl(entity_.posY) == fl(v.y) && fl(entity_.posZ) == fl(v.z)) currentPath_->setCurrentPathIndex(currentPath_->getCurrentPathIndex() + 1);
    }
    if (!noPath()) {
        const Vec3d v = currentPath_->getPosition(entity_.getWidth());
        entity_.getMoveHelper().setMoveTo(v.x, v.y, v.z, speed_);
    }
}

bool FlyingPathNavigator::isDirectPathBetweenPoints(const Vec3d& a, const Vec3d& b, int, int, int) const {
    int i = fl(a.x), j = fl(a.y), k = fl(a.z);
    double d0 = b.x - a.x, d1 = b.y - a.y, d2 = b.z - a.z;
    const double d3 = d0 * d0 + d1 * d1 + d2 * d2;
    if (d3 < 1.0E-8) return false;
    const double d4 = 1.0 / std::sqrt(d3);
    d0 *= d4; d1 *= d4; d2 *= d4;
    const double d5 = 1.0 / std::fabs(d0), d6 = 1.0 / std::fabs(d1), d7 = 1.0 / std::fabs(d2);
    double d8 = double(i) - a.x, d9 = double(j) - a.y, d10 = double(k) - a.z;
    if (d0 >= 0.0) ++d8;
    if (d1 >= 0.0) ++d9;
    if (d2 >= 0.0) ++d10;
    d8 /= d0; d9 /= d1; d10 /= d2;
    const int l = d0 < 0.0 ? -1 : 1, i1 = d1 < 0.0 ? -1 : 1, j1 = d2 < 0.0 ? -1 : 1;
    const int k1 = fl(b.x), l1 = fl(b.y), i2 = fl(b.z);
    int j2 = k1 - i, k2 = l1 - j, l2 = i2 - k;
    while (j2 * l > 0 || k2 * i1 > 0 || l2 * j1 > 0) {  // vanilla only walks the cells (the block test was removed in 1.14)
        if (d8 < d10 && d8 <= d9) { d8 += d5; i += l; j2 = k1 - i; }
        else if (d9 < d8 && d9 <= d10) { d9 += d6; j += i1; k2 = l1 - j; }
        else { d10 += d7; k += j1; l2 = i2 - k; }
    }
    return true;
}

bool FlyingPathNavigator::canEntityStandOnPos(const BlockPos& pos) const { return blockInfo(world_.getBlock(pos.x, pos.y, pos.z)).collidable; }

}  // namespace mc::pathfinding
