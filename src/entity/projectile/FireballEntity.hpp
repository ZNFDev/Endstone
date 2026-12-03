// net.minecraft.entity.projectile.DamagingProjectileEntity + FireballEntity (ghast) + SmallFireballEntity (blaze).
// Accel is normalized and scaled to 0.1; every tick motion += accel, then *0.95; no gravity; 600-tick air limit.
// Ghast fireballs explode (power = explosionPower, block destruction) and hit for 6; blaze fireballs set the target
// on fire for 100 ticks and hit for 5. Not yet: reflecting blaze fireballs back (player hit is the game's job),
// the fire charge item variant.
#pragma once

#include "entity/LivingEntity.hpp"
#include "util/DamageSource.hpp"

namespace mc::entity {

class FireballEntity : public Entity {
public:
    FireballEntity(const EntityType& t, World* w) : Entity(t, w) {}
    // DamagingProjectileEntity constructor: normalize the aim vector, scale to 0.1 per tick
    FireballEntity(World* w, LivingEntity& shooter, double accelX, double accelY, double accelZ, bool small)
        : Entity(small ? smallType() : type(), w), small_(small) {
        const Vec3d look = shooter.getLook();
        setPosition(shooter.posX + look.x, shooter.posY + double(shooter.getEyeHeight()) + look.y, shooter.posZ + look.z);
        setShooter(&shooter);
        setMotion(accelX, accelY, accelZ);
        setNoGravity(true);
        const double d0 = getMotion().length();
        accelX_ = getMotion().x / d0 * 0.1;
        accelY_ = getMotion().y / d0 * 0.1;
        accelZ_ = getMotion().z / d0 * 0.1;
        setMotion(accelX_, accelY_, accelZ_);
    }
    static const EntityType& type() {
        static EntityType t = [] { EntityType e; e.name = "fireball"; e.classification = EntityClassification::Misc; e.size = EntitySize::makeFixed(1.0f, 1.0f); return e; }();
        return t;
    }
    static const EntityType& smallType() {
        static EntityType t = [] { EntityType e; e.name = "small_fireball"; e.classification = EntityClassification::Misc; e.size = EntitySize::makeFixed(0.31f, 0.31f); return e; }();
        return t;
    }
    void setShooter(Entity* e) { shooter_ = e; }
    Entity* getShooter() const { return shooter_; }
    int explosionPower = 1;  // FireballEntity.explosionPower (ghast strength 1; the charge is 1 too)

    void tick() override {
        lastTickPosX = posX; lastTickPosY = posY; lastTickPosZ = posZ;
        Entity::tick();
        if (++ticksInAir_ >= 600) { remove(); return; }
        const AxisAlignedBB area = getBoundingBox().expand(getMotion()).grow(1.0);
        const Vec3d from(posX, posY, posZ);
        Vec3d to = from.add(getMotion());
        std::optional<Vec3d> blockHit = rayTraceBlocks(*world, from, to);
        if (blockHit) to = *blockHit;
        Entity* hit = nullptr;
        double d0 = 0.0;
        for (Entity* e : entitiesWithinBox(area)) {
            if (e == this || e == shooter_ || e->isSpectator() || !e->canBeCollidedWith()) continue;
            if (auto h = e->getBoundingBox().grow(1.0).rayTrace(from, to)) {
                const double d1 = from.squareDistanceTo(*h);
                if (d1 < d0 || d0 == 0.0) { hit = e; d0 = d1; }
            }
        }
        if (hit || blockHit) { onImpact(hit); if (removed) return; }
        setMotion(getMotion().add(accelX_, accelY_, accelZ_).scale(0.95));
        const Vec3d v = getMotion();
        setPosition(posX + v.x, posY + v.y, posZ + v.z);
    }

protected:
    void onImpact(Entity* hitEntity) {
        if (small_) {  // SmallFireballEntity.onImpact: 5 damage, 100 ticks of fire, no explosion
            if (hitEntity) {
                auto src = DamageSource::causeFireballDamage(this, shooter_);
                hitEntity->attackEntityFrom(*src, 5.0f);
                hitEntity->setFire(100);
            }
        } else {  // FireballEntity.onImpact: 6 damage, then the explosion (mobGriefing is always on here)
            if (hitEntity) {
                auto src = DamageSource::causeFireballDamage(this, shooter_);
                hitEntity->attackEntityFrom(*src, 6.0f);
            }
            if (WorldHooks::explode) WorldHooks::explode(nullptr, posX, posY, posZ, float(explosionPower));
        }
        remove();
    }
    Entity* shooter_ = nullptr;
    double accelX_ = 0, accelY_ = 0, accelZ_ = 0;
    int ticksInAir_ = 0;
    bool small_ = false;
};

}  // namespace mc::entity
