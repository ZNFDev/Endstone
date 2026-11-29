#include "entity/projectile/AbstractArrowEntity.hpp"

#include <cmath>

#include "world/World.hpp"

namespace mc::entity {

namespace {
constexpr double kRadDeg = 180.0 / 3.14159265358979;
inline int fl(double v) { return static_cast<int>(std::floor(v)); }
}  // namespace

AbstractArrowEntity::AbstractArrowEntity(const EntityType& type, LivingEntity& shooter, World* w) : Entity(type, w) {
    setPosition(shooter.posX, shooter.posY + double(shooter.getEyeHeight()) - double(0.1f), shooter.posZ);
    shooter_ = &shooter;
    if (shooter.isPlayerEntity()) pickupStatus = PickupStatus::Allowed;
}

void AbstractArrowEntity::shoot(double x, double y, double z, float velocity, float inaccuracy) {
    Vec3d v = Vec3d(x, y, z).normalize().add(rand_.nextGaussian() * double(0.0075f) * double(inaccuracy), rand_.nextGaussian() * double(0.0075f) * double(inaccuracy),
                                              rand_.nextGaussian() * double(0.0075f) * double(inaccuracy)).scale(double(velocity));
    setMotion(v);
    const float f = std::sqrt(float(horizontalLengthSq(v)));
    rotationYaw = float(std::atan2(v.x, v.z) * kRadDeg);
    rotationPitch = float(std::atan2(v.y, double(f)) * kRadDeg);
    prevRotationYaw = rotationYaw;
    prevRotationPitch = rotationPitch;
    ticksInGround_ = 0;
}

void AbstractArrowEntity::shoot(Entity& shooter, float pitch, float yaw, float, float velocity, float inaccuracy) {
    const float f = -std::sin(yaw * 0.017453292f) * std::cos(pitch * 0.017453292f);
    const float f1 = -std::sin(pitch * 0.017453292f);
    const float f2 = std::cos(yaw * 0.017453292f) * std::cos(pitch * 0.017453292f);
    shoot(double(f), double(f1), double(f2), velocity, inaccuracy);
    const Vec3d m = shooter.getMotion();
    setMotion(getMotion().add(m.x, shooter.onGround ? 0.0 : m.y, m.z));
}

void AbstractArrowEntity::setEnchantmentEffectsFromEntity(LivingEntity&, float distanceFactor) {
    setDamage(double(distanceFactor * 2.0f) + rand_.nextGaussian() * 0.25 + double(float(WorldHooks::difficultyId) * 0.11f));  // (power / punch / flame enchants not ported)
}

Entity* AbstractArrowEntity::findEntityHit(const Vec3d& from, const Vec3d& to) {  // ProjectileHelper.func_221271_a
    const AxisAlignedBB area = getBoundingBox().expand(getMotion()).grow(1.0);
    Entity* best = nullptr;
    double d0 = 0.0;
    for (Entity* e : Entity::entitiesWithinBox(area)) {
        if (e == this || e->isSpectator() || !e->isAlive() || !e->canBeCollidedWith()) continue;
        if (e == shooter_ && ticksInAir_ < 5) continue;
        const AxisAlignedBB bb = e->getBoundingBox().grow(double(0.3f));
        if (auto hit = bb.rayTrace(from, to)) {
            const double d1 = from.squareDistanceTo(*hit);
            if (d1 < d0 || d0 == 0.0) { best = e; d0 = d1; }
        }
    }
    return best;
}

void AbstractArrowEntity::onEntityHit(Entity& entity) {
    const float f = float(getMotion().length());
    int i = int(std::ceil(std::max(double(f) * damage_, 0.0)));
    if (critical_) i += rand_.nextInt(i / 2 + 2);
    std::unique_ptr<DamageSource> src = DamageSource::causeArrowDamage(this, shooter_ ? shooter_ : this);
    if (shooter_ && shooter_->isLivingEntity()) static_cast<LivingEntity*>(shooter_)->lastAttackedEntity = &entity;
    if (isBurning() && entity.getType().name != "enderman") entity.setFire(5);
    if (entity.attackEntityFrom(*src, float(i))) {
        if (entity.isLivingEntity()) {
            LivingEntity& living = static_cast<LivingEntity&>(entity);
            if (knockback_ > 0) {
                const Vec3d k = getMotion().mul(1.0, 0.0, 1.0).normalize().scale(double(knockback_) * 0.6);
                if (k.lengthSquared() > 0.0) living.addVelocity(k.x, 0.1, k.z);
            }
            arrowHit(living);
        }
        remove();
    } else {  // bounced off (invulnerable): fall away
        setMotion(getMotion().scale(-0.1));
        rotationYaw += 180.0f;
        prevRotationYaw += 180.0f;
        ticksInAir_ = 0;
        if (getMotion().lengthSquared() < 1.0E-7) remove();
    }
}

void AbstractArrowEntity::tick() {
    Entity::tick();
    Vec3d motion = getMotion();
    if (prevRotationPitch == 0.0f && prevRotationYaw == 0.0f) {
        const float f = std::sqrt(float(horizontalLengthSq(motion)));
        rotationYaw = float(std::atan2(motion.x, motion.z) * kRadDeg);
        rotationPitch = float(std::atan2(motion.y, double(f)) * kRadDeg);
        prevRotationYaw = rotationYaw;
        prevRotationPitch = rotationPitch;
    }
    const BlockId block = world->getBlock(fl(posX), fl(posY), fl(posZ));
    if (!isAir(block) && blockInfo(block).collidable) {  // the arrow's point is inside a solid block
        const int bx = fl(posX), by = fl(posY), bz = fl(posZ);
        if (AxisAlignedBB(bx, by, bz, bx + 1, by + 1, bz + 1).contains(posX, posY, posZ)) inGround = true;
    }
    if (arrowShake > 0) --arrowShake;
    if (isWet()) extinguish();
    if (inGround) {
        if (inBlock_ != block && isCollisionBoxesEmpty(getBoundingBox().grow(0.06))) {  // the block was mined away: the arrow drops again
            inGround = false;
            setMotion(motion.mul(double(rand_.nextFloat() * 0.2f), double(rand_.nextFloat() * 0.2f), double(rand_.nextFloat() * 0.2f)));
            ticksInGround_ = 0;
            ticksInAir_ = 0;
        } else if (++ticksInGround_ >= 1200) {
            remove();
        }
        ++timeInGround_;
        return;
    }
    timeInGround_ = 0;
    ++ticksInAir_;
    const Vec3d from(posX, posY, posZ);
    Vec3d to = from.add(motion);
    std::optional<Vec3d> blockHit = rayTraceBlocks(*world, from, to);
    if (blockHit) to = *blockHit;
    Entity* hit = findEntityHit(from, to);
    if (hit) {
        onEntityHit(*hit);
    } else if (blockHit) {  // onHit(BLOCK): stop at the surface and stick
        inBlock_ = world->getBlock(fl(blockHit->x + (to.x - from.x) * 1e-4), fl(blockHit->y + (to.y - from.y) * 1e-4), fl(blockHit->z + (to.z - from.z) * 1e-4));
        const Vec3d v = blockHit->subtract(Vec3d(posX, posY, posZ));
        setMotion(v);
        const Vec3d step = v.normalize().scale(double(0.05f));
        posX -= step.x; posY -= step.y; posZ -= step.z;
        inGround = true;
        arrowShake = 7;
        critical_ = false;
    }
    if (removed) return;
    motion = getMotion();
    posX += motion.x; posY += motion.y; posZ += motion.z;
    const float f4 = std::sqrt(float(horizontalLengthSq(motion)));
    rotationYaw = float(std::atan2(motion.x, motion.z) * kRadDeg);
    rotationPitch = float(std::atan2(motion.y, double(f4)) * kRadDeg);
    while (rotationPitch - prevRotationPitch < -180.0f) prevRotationPitch -= 360.0f;
    while (rotationPitch - prevRotationPitch >= 180.0f) prevRotationPitch += 360.0f;
    while (rotationYaw - prevRotationYaw < -180.0f) prevRotationYaw -= 360.0f;
    while (rotationYaw - prevRotationYaw >= 180.0f) prevRotationYaw += 360.0f;
    rotationPitch = prevRotationPitch + 0.2f * (rotationPitch - prevRotationPitch);  // MathHelper.lerp(0.2, prev, current)
    rotationYaw = prevRotationYaw + 0.2f * (rotationYaw - prevRotationYaw);
    float drag = 0.99f;
    if (isInWater()) drag = getWaterDrag();
    setMotion(motion.scale(double(drag)));
    if (!hasNoGravity()) setMotion(getMotion().x, getMotion().y - double(0.05f), getMotion().z);
    setPosition(posX, posY, posZ);
}

}  // namespace mc::entity
