#include "entity/Entity.hpp"

#include <algorithm>
#include <cmath>
#include <random>

#include "world/World.hpp"

namespace mc::entity {

namespace { std::atomic<int> g_nextEntityId{0}; }

std::function<Entity*(const Entity&)> WorldHooks::closestPlayer;
std::function<bool()> WorldHooks::isDaytime;
std::function<void(std::unique_ptr<Entity>)> WorldHooks::addEntity;
std::function<void(const ItemStack&, double, double, double)> WorldHooks::dropItem;
std::function<void(Entity*, double, double, double, float)> WorldHooks::explode;
std::function<std::vector<Entity*>()> WorldHooks::allEntities;
int WorldHooks::difficultyId = 2;

Entity::Entity(const EntityType& type, World* w)
    : world(w), type_(&type), entityId_(++g_nextEntityId), rand_(std::random_device{}()), size_(type.getSize()) {
    fire_ = -getFireImmuneTicks();
    setPosition(0.0, 0.0, 0.0);
    air_ = getMaxAir();
    eyeHeight_ = getEyeHeight(Pose::Standing, size_);
}

void Entity::setPosition(double x, double y, double z) {
    posX = x; posY = y; posZ = z;
    const float f = size_.width / 2.0f, f1 = size_.height;
    setBoundingBox({x - f, y, z - f, x + f, y + f1, z + f});
}

void Entity::rotateTowards(double yaw, double pitch) {
    const double d0 = pitch * 0.15, d1 = yaw * 0.15;
    rotationPitch = std::clamp(static_cast<float>(rotationPitch + d0), -90.0f, 90.0f);
    rotationYaw = static_cast<float>(rotationYaw + d1);
    prevRotationPitch = std::clamp(static_cast<float>(prevRotationPitch + d0), -90.0f, 90.0f);
    prevRotationYaw = static_cast<float>(prevRotationYaw + d1);
}

void Entity::tick() {
    ++ticksExisted;  // World.updateEntity does this before calling tick() in vanilla
    baseTick();
}

void Entity::baseTick() {
    if (rideCooldown > 0) --rideCooldown;
    prevDistanceWalkedModified = distanceWalkedModified;
    prevPosX = posX; prevPosY = posY; prevPosZ = posZ;
    prevRotationPitch = rotationPitch;
    prevRotationYaw = rotationYaw;
    updatePortal();
    spawnRunningParticles();
    updateAquatics();
    if (fire_ > 0) {
        if (isImmuneToFire()) {
            fire_ -= 4;
            if (fire_ < 0) extinguish();
        } else {
            if (fire_ % 20 == 0) attackEntityFrom(DamageSource::ON_FIRE, 1.0f);
            --fire_;
        }
    }
    if (isInLava()) {
        setOnFireFromLava();
        fallDistance *= 0.5f;
    }
    if (posY < -64.0) outOfWorld();
    firstUpdate_ = false;
}

void Entity::setFire(int seconds) {
    const int i = seconds * 20;  // LivingEntity applies the fire protection enchantment on top of this
    if (fire_ < i) fire_ = i;
}

void Entity::setOnFireFromLava() {
    if (!isImmuneToFire()) {
        setFire(15);
        attackEntityFrom(DamageSource::LAVA, 4.0f);
    }
}


namespace {
inline int fl(double v) { return static_cast<int>(std::floor(v)); }
inline int ce(double v) { return static_cast<int>(std::ceil(v)); }
}  // namespace

std::vector<AxisAlignedBB> Entity::collisionBoxesIn(const AxisAlignedBB& a) const {
    std::vector<AxisAlignedBB> out;
    if (!world) return out;
    for (int x = fl(a.minX); x < ce(a.maxX); ++x)
        for (int y = fl(a.minY); y < ce(a.maxY); ++y)
            for (int z = fl(a.minZ); z < ce(a.maxZ); ++z)
                if (blockInfo(world->getBlock(x, y, z)).collidable) out.emplace_back(x, y, z, x + 1, y + 1, z + 1);
    return out;
}

// VoxelShapes.getAllowedOffset: how far `box` may move along `axis` before touching one of the shapes
double Entity::allowedOffset(int axis, AxisAlignedBB box, const std::vector<AxisAlignedBB>& shapes, double d) {
    if (std::fabs(d) < 1.0E-7) return 0.0;
    const int a1 = (axis + 1) % 3, a2 = (axis + 2) % 3;
    for (const AxisAlignedBB& s : shapes) {
        if (!(box.getMax(a1) > s.getMin(a1) && box.getMin(a1) < s.getMax(a1) && box.getMax(a2) > s.getMin(a2) && box.getMin(a2) < s.getMax(a2))) continue;
        if (d > 0.0 && s.getMin(axis) >= box.getMax(axis)) d = std::min(d, s.getMin(axis) - box.getMax(axis));
        else if (d < 0.0 && s.getMax(axis) <= box.getMin(axis)) d = std::max(d, s.getMax(axis) - box.getMin(axis));
        if (std::fabs(d) < 1.0E-7) return 0.0;
    }
    return d;
}

Vec3d Entity::collideResolve(Vec3d vec, AxisAlignedBB box, const std::vector<AxisAlignedBB>& shapes) {
    double d0 = vec.x, d1 = vec.y, d2 = vec.z;
    if (d1 != 0.0) {
        d1 = allowedOffset(1, box, shapes, d1);
        if (d1 != 0.0) box = box.offset(0.0, d1, 0.0);
    }
    const bool zFirst = std::fabs(d0) < std::fabs(d2);
    if (zFirst && d2 != 0.0) {
        d2 = allowedOffset(2, box, shapes, d2);
        if (d2 != 0.0) box = box.offset(0.0, 0.0, d2);
    }
    if (d0 != 0.0) {
        d0 = allowedOffset(0, box, shapes, d0);
        if (!zFirst && d0 != 0.0) box = box.offset(d0, 0.0, 0.0);
    }
    if (!zFirst && d2 != 0.0) d2 = allowedOffset(2, box, shapes, d2);
    return {d0, d1, d2};
}

// func_223307_a: gather the shapes around the swept box once, then resolve
static Vec3d resolveWith(const Entity& e, const Vec3d& vec, const AxisAlignedBB& box) {
    return Entity::collideResolve(vec, box, e.collisionBoxesIn(box.expand(vec)));
}

Vec3d Entity::getAllowedMovement(const Vec3d& vec) {
    const AxisAlignedBB box = getBoundingBox();
    const Vec3d v = vec.lengthSquared() == 0.0 ? vec : resolveWith(*this, vec, box);
    const bool hx = vec.x != v.x, hy = vec.y != v.y, hz = vec.z != v.z;
    const bool grounded = onGround || (hy && vec.y < 0.0);
    if (stepHeight > 0.0f && grounded && (hx || hz)) {
        Vec3d up = resolveWith(*this, {vec.x, double(stepHeight), vec.z}, box);
        const Vec3d lift = resolveWith(*this, {0.0, double(stepHeight), 0.0}, box.expand(vec.x, 0.0, vec.z));
        if (lift.y < double(stepHeight)) {
            const Vec3d over = resolveWith(*this, {vec.x, 0.0, vec.z}, box.offset(lift)).add(lift);
            if (horizontalLengthSq(over) > horizontalLengthSq(up)) up = over;
        }
        if (horizontalLengthSq(up) > horizontalLengthSq(v)) return up.add(resolveWith(*this, {0.0, -up.y + vec.y, 0.0}, box.offset(up)));
    }
    return v;
}

Vec3d Entity::handleSneakMovement(Vec3d pos, MoverType type) {  // players do not walk off edges while sneaking
    if (isPlayerEntity() && (type == MoverType::Self || type == MoverType::Player) && onGround && isSneaking()) {
        double d0 = pos.x, d1 = pos.z;
        const double d2 = 0.05;
        while (d0 != 0.0 && isCollisionBoxesEmpty(getBoundingBox().offset(d0, -double(stepHeight), 0.0))) {
            if (d0 < d2 && d0 >= -d2) d0 = 0.0; else if (d0 > 0.0) d0 -= d2; else d0 += d2;
        }
        while (d1 != 0.0 && isCollisionBoxesEmpty(getBoundingBox().offset(0.0, -double(stepHeight), d1))) {
            if (d1 < d2 && d1 >= -d2) d1 = 0.0; else if (d1 > 0.0) d1 -= d2; else d1 += d2;
        }
        while (d0 != 0.0 && d1 != 0.0 && isCollisionBoxesEmpty(getBoundingBox().offset(d0, -double(stepHeight), d1))) {
            if (d0 < d2 && d0 >= -d2) d0 = 0.0; else if (d0 > 0.0) d0 -= d2; else d0 += d2;
            if (d1 < d2 && d1 >= -d2) d1 = 0.0; else if (d1 > 0.0) d1 -= d2; else d1 += d2;
        }
        return {d0, pos.y, d1};
    }
    return pos;
}

void Entity::onLanded(BlockId) {}

void Entity::updateFallState(double y, bool onGroundIn, BlockId state) {
    if (onGroundIn) {
        if (fallDistance > 0.0f) {  // Block.onFallenUpon: hay bales absorb 80%, beds 50%, slime all of it
            const std::string& n = stateDesc(state).name;
            const float mult = n == "hay_block" ? 0.2f : (n.size() > 4 && n.compare(n.size() - 4, 4, "_bed") == 0 ? 0.5f : (n == "slime_block" ? 0.0f : 1.0f));
            fall(fallDistance, mult);
        }
        fallDistance = 0.0f;
    } else if (y < 0.0) {
        fallDistance = static_cast<float>(fallDistance - y);
    }
}

void Entity::move(MoverType type, Vec3d pos) {
    if (noClip) {
        setBoundingBox(getBoundingBox().offset(pos));
        resetPositionToBB();
        return;
    }
    if (type == MoverType::Piston) return;  // pistons arrive with the redstone port
    if (motionMultiplier_.lengthSquared() > 1.0E-7) {
        pos = pos.mul(motionMultiplier_);
        motionMultiplier_ = Vec3d::ZERO;
        setMotion(Vec3d::ZERO);
    }
    pos = handleSneakMovement(pos, type);
    const Vec3d v = getAllowedMovement(pos);
    if (v.lengthSquared() > 1.0E-7) {
        setBoundingBox(getBoundingBox().offset(v));
        resetPositionToBB();
    }
    const auto eq = [](double a, double b) { return std::fabs(b - a) < 1.0E-5; };  // MathHelper.epsilonEquals
    collidedHorizontally = !eq(pos.x, v.x) || !eq(pos.z, v.z);
    collidedVertically = pos.y != v.y;
    onGround = collidedVertically && pos.y < 0.0;
    collided = collidedHorizontally || collidedVertically;
    int bx = fl(posX), by = fl(posY - 0.2), bz = fl(posZ);
    BlockId state = world->getBlock(bx, by, bz);
    if (isAir(state)) {  // standing on a fence, wall or gate counts as standing on that block
        const BlockId below = world->getBlock(bx, by - 1, bz);
        const BlockInfo& bi = blockInfo(below);
        if (isA(bi, "FenceBlock") || isA(bi, "WallBlock") || isA(bi, "FenceGateBlock")) { state = below; --by; }
    }
    updateFallState(v.y, onGround, state);
    const Vec3d m = getMotion();
    if (pos.x != v.x) setMotion(0.0, m.y, m.z);
    if (pos.z != v.z) setMotion(getMotion().x, getMotion().y, 0.0);
    if (pos.y != v.y) onLanded(state);
    if (canTriggerWalking() && (!onGround || !isSneaking() || !isPlayerEntity())) {
        double d2 = v.x, d0 = v.y, d1 = v.z;
        const std::string& bn = stateDesc(state).name;
        if (bn != "ladder" && bn != "scaffolding") d0 = 0.0;
        distanceWalkedModified = static_cast<float>(distanceWalkedModified + std::sqrt(horizontalLengthSq(v)) * 0.6);
        distanceWalkedOnStepModified = static_cast<float>(distanceWalkedOnStepModified + std::sqrt(d2 * d2 + d0 * d0 + d1 * d1) * 0.6);
        if (distanceWalkedOnStepModified > nextStepDistance_ && !isAir(state)) nextStepDistance_ = determineNextStepDistance();  // step / swim sounds hook in here
    }
    const bool wet = isInWater() || isInRain();
    if (isFlammableWithin(getBoundingBox().shrink(0.001))) {
        if (!wet) {
            ++fire_;
            if (fire_ == 0) setFire(8);
        }
        dealFireDamage(1);
    } else if (fire_ <= 0) {
        fire_ = -getFireImmuneTicks();
    }
    if (wet && fire_ > 0) fire_ = -getFireImmuneTicks();  // doused (the extinguish sound hooks in here)
}

bool Entity::isFlammableWithin(const AxisAlignedBB& a) const {
    for (int x = fl(a.minX); x < ce(a.maxX); ++x)
        for (int y = fl(a.minY); y < ce(a.maxY); ++y)
            for (int z = fl(a.minZ); z < ce(a.maxZ); ++z) {
                const BlockId id = world->getBlock(x, y, z);
                if (fluidState(id).type == FluidType::Lava || stateDesc(id).name == "fire") return true;
            }
    return false;
}

void Entity::updateAquatics() {
    if (!world) return;
    handleWaterMovement();
    eyesInWater = areEyesInFluid(FluidType::Water, true);
    updateSwimming();
}

void Entity::updateSwimming() {
    if (isSwimming()) swimming = sprinting && isInWater();
    else swimming = sprinting && canSwim();
}

bool Entity::handleWaterMovement() {
    if (handleFluidAcceleration(FluidType::Water)) {
        fallDistance = 0.0f;  // (the splash sound hooks in when the water is first entered)
        inWater = true;
        extinguish();
    } else {
        inWater = false;
    }
    return inWater;
}

bool Entity::areEyesInFluid(FluidType fluid, bool checkChunkLoaded) const {
    const double d0 = posY + double(getEyeHeight());
    const int bx = fl(posX), by = fl(d0), bz = fl(posZ);
    if (checkChunkLoaded && !world->getChunk(bx >> 4, bz >> 4)) return false;
    const FluidState fs = fluidState(world->getBlock(bx, by, bz));
    return fs.type == fluid && d0 < double(float(by) + fs.height() + 0.11111111f);
}

bool Entity::handleFluidAcceleration(FluidType fluid) {
    const AxisAlignedBB a = getBoundingBox().shrink(0.001);
    const int i = fl(a.minX), j = ce(a.maxX), k = fl(a.minY), l = ce(a.maxY), i1 = fl(a.minZ), j1 = ce(a.maxZ);
    for (int cx = i >> 4; cx <= (j - 1) >> 4; ++cx)
        for (int cz = i1 >> 4; cz <= (j1 - 1) >> 4; ++cz)
            if (!world->getChunk(cx, cz)) return false;  // isAreaLoaded
    double d0 = 0.0;
    const bool pushed = isPushedByWater();
    bool inFluid = false;
    Vec3d flow;
    int count = 0;
    for (int x = i; x < j; ++x)
        for (int y = k; y < l; ++y)
            for (int z = i1; z < j1; ++z) {
                const FluidState fs = fluidState(world->getBlock(x, y, z));
                if (fs.type != fluid) continue;
                const double d1 = double(float(y) + fs.height());
                if (d1 < a.minY) continue;
                inFluid = true;
                d0 = std::max(d1 - a.minY, d0);
                if (pushed) {
                    float fx = 0, fz = 0;
                    fluidFlow([&](int px, int py, int pz) { return world->getBlock(px, py, pz); }, x, y, z, fx, fz);
                    Vec3d f1{double(fx), 0.0, double(fz)};  // the downward pull of falling water is not modelled by fluidFlow
                    if (d0 < 0.4) f1 = f1.scale(d0);
                    flow = flow.add(f1);
                    ++count;
                }
            }
    if (flow.length() > 0.0) {
        if (count > 0) flow = flow.scale(1.0 / double(count));
        if (!isPlayerEntity()) flow = flow.normalize();
        setMotion(getMotion().add(flow.scale(0.014)));
    }
    submergedHeight_ = d0;
    return inFluid;
}


void Entity::moveRelative(float friction, const Vec3d& relative) {
    const double d0 = relative.lengthSquared();
    if (d0 < 1.0E-7) return;
    const Vec3d v = (d0 > 1.0 ? relative.normalize() : relative).scale(double(friction));
    const float f = std::sin(rotationYaw * 0.017453292f), f1 = std::cos(rotationYaw * 0.017453292f);
    setMotion(getMotion().add(v.x * double(f1) - v.z * double(f), v.y, v.z * double(f1) + v.x * double(f)));
}

bool Entity::isOffsetPositionInLiquid(double x, double y, double z) const {
    const AxisAlignedBB bb = getBoundingBox().offset(x, y, z);
    if (!isCollisionBoxesEmpty(bb)) return false;
    for (int bx = fl(bb.minX); bx < ce(bb.maxX); ++bx)
        for (int by = fl(bb.minY); by < ce(bb.maxY); ++by)
            for (int bz = fl(bb.minZ); bz < ce(bb.maxZ); ++bz)
                if (fluidState(world->getBlock(bx, by, bz)).type != FluidType::Empty) return false;
    return true;
}

bool Entity::isEntityInsideOpaqueBlock() const {
    if (noClip) return false;
    int px = 0, py = 0, pz = 0;
    for (int i = 0; i < 8; ++i) {
        const int x = fl(posX + double(((i >> 0) % 2 - 0.5f) * size_.width * 0.8f));
        const int y = fl(posY + double(((i >> 1) % 2 - 0.5f) * 0.1f) + double(getEyeHeight()));
        const int z = fl(posZ + double(((i >> 2) % 2 - 0.5f) * size_.width * 0.8f));
        if (i > 0 && x == px && y == py && z == pz) continue;
        px = x; py = y; pz = z;
        const BlockInfo& bi = blockInfo(world->getBlock(x, y, z));
        if (bi.opaque && bi.collidable) return true;  // BlockState.causesSuffocation
    }
    return false;
}


bool Entity::canEntityBeSeen(const Entity& e) const {
    const Vec3d a(posX, posY + double(getEyeHeight()), posZ), b(e.posX, e.posY + double(e.getEyeHeight()), e.posZ);
    int x = fl(a.x), y = fl(a.y), z = fl(a.z);
    const int ex = fl(b.x), ey = fl(b.y), ez = fl(b.z);
    const double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1, sz = dz < 0 ? -1 : 1;
    const double tdx = dx != 0 ? std::fabs(1.0 / dx) : 1e30, tdy = dy != 0 ? std::fabs(1.0 / dy) : 1e30, tdz = dz != 0 ? std::fabs(1.0 / dz) : 1e30;
    double tx = dx != 0 ? ((dx > 0 ? x + 1 - a.x : a.x - x) * tdx) : 1e30;
    double ty = dy != 0 ? ((dy > 0 ? y + 1 - a.y : a.y - y) * tdy) : 1e30;
    double tz = dz != 0 ? ((dz > 0 ? z + 1 - a.z : a.z - z) * tdz) : 1e30;
    for (int guard = 0; guard < 512; ++guard) {
        if (blockInfo(world->getBlock(x, y, z)).collidable) return false;
        if (x == ex && y == ey && z == ez) return true;
        if (tx < ty && tx < tz) { tx += tdx; x += sx; }
        else if (ty < tz) { ty += tdy; y += sy; }
        else { tz += tdz; z += sz; }
    }
    return true;
}


float Entity::brightnessAt(const World& w, int x, int y, int z) {
    int level = 0;
    if (y >= w.surfaceHeight(x, z) - 1) level = std::max(0, 15 - w.skyDarken());  // open to the sky
    for (int dx = -3; dx <= 3; ++dx)
        for (int dy = -3; dy <= 3; ++dy)
            for (int dz = -3; dz <= 3; ++dz) {
                const int e = blockInfo(w.getBlock(x + dx, y + dy, z + dz)).lightEmission;
                if (e > 0) level = std::max(level, e - (std::abs(dx) + std::abs(dy) + std::abs(dz)));
            }
    const float f = 1.0f - float(level) / 15.0f;  // Dimension.lightBrightnessTable (no ambient light in the overworld)
    return (1.0f - f) / (f * 3.0f + 1.0f);
}

float Entity::getBrightness() const { return brightnessAt(*world, fl(posX), fl(posY + double(getEyeHeight())), fl(posZ)); }


std::optional<Vec3d> Entity::rayTraceBlocks(const World& w, const Vec3d& a, const Vec3d& b) {
    int x = fl(a.x), y = fl(a.y), z = fl(a.z);
    const int ex = fl(b.x), ey = fl(b.y), ez = fl(b.z);
    const double dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1, sz = dz < 0 ? -1 : 1;
    const double tdx = dx != 0 ? std::fabs(1.0 / dx) : 1e30, tdy = dy != 0 ? std::fabs(1.0 / dy) : 1e30, tdz = dz != 0 ? std::fabs(1.0 / dz) : 1e30;
    double tx = dx != 0 ? ((dx > 0 ? x + 1 - a.x : a.x - x) * tdx) : 1e30;
    double ty = dy != 0 ? ((dy > 0 ? y + 1 - a.y : a.y - y) * tdy) : 1e30;
    double tz = dz != 0 ? ((dz > 0 ? z + 1 - a.z : a.z - z) * tdz) : 1e30;
    for (int guard = 0; guard < 1024; ++guard) {
        if (blockInfo(w.getBlock(x, y, z)).collidable) {
            const AxisAlignedBB cell(x, y, z, x + 1, y + 1, z + 1);
            if (cell.contains(a)) return a;
            if (auto hit = cell.rayTrace(a, b)) return hit;
        }
        if (x == ex && y == ey && z == ez) return std::nullopt;
        if (tx < ty && tx < tz) { tx += tdx; x += sx; }
        else if (ty < tz) { ty += tdy; y += sy; }
        else { tz += tdz; z += sz; }
    }
    return std::nullopt;
}


bool Entity::attemptTeleport(double x, double y, double z) {
    const double ox = posX, oy = posY, oz = posZ;
    posX = x; posY = y; posZ = z;
    bool ok = false;
    int bx = fl(posX), by = fl(posY), bz = fl(posZ);
    if (world->getChunk(bx >> 4, bz >> 4)) {
        bool grounded = false;
        while (!grounded && by > 0) {
            if (blockInfo(world->getBlock(bx, by - 1, bz)).collidable) grounded = true;
            else { --posY; --by; }
        }
        if (grounded) {
            setPosition(posX, posY, posZ);
            bool liquid = false;
            const AxisAlignedBB bb = getBoundingBox();
            for (int xx = fl(bb.minX); xx < ce(bb.maxX) && !liquid; ++xx)
                for (int yy = fl(bb.minY); yy < ce(bb.maxY) && !liquid; ++yy)
                    for (int zz = fl(bb.minZ); zz < ce(bb.maxZ) && !liquid; ++zz) liquid = fluidState(world->getBlock(xx, yy, zz)).type != FluidType::Empty;
            ok = isCollisionBoxesEmpty(getBoundingBox()) && !liquid;
        }
    }
    if (!ok) { setPosition(ox, oy, oz); return false; }
    return true;
}

}  // namespace mc::entity
