// net.minecraft.entity.projectile.ThrowableEntity + PotionEntity (splash potions). Gravity 0.05, drag 0.99 (0.8 in water); on impact every living
// entity within 4 blocks (2 vertically) gets the effects scaled by distance (instant effects use the factor, timed ones scale the duration and
// need more than 20 ticks). Not yet: lingering potions and area clouds, extinguishing fires with water bottles, the potion item and particles.
#pragma once

#include "entity/LivingEntity.hpp"
#include "potion/Potions.hpp"

namespace mc::entity {

class PotionEntity : public Entity {
public:
    PotionEntity(const EntityType& t, World* w) : Entity(t, w) {}
    PotionEntity(World* w, LivingEntity& thrower) : Entity(potionType(), w) {
        setPosition(thrower.posX, thrower.posY + double(thrower.getEyeHeight()) - double(0.1f), thrower.posZ);
        owner_ = &thrower;
    }
    static const EntityType& potionType() {
        static EntityType t = [] { EntityType e; e.name = "potion"; e.classification = EntityClassification::Misc; e.size = EntitySize::flexible(0.25f, 0.25f); return e; }();
        return t;
    }
    void setPotion(const potion::Potion& p) { potion_ = &p; }
    const potion::Potion* getPotion() const { return potion_; }
    LivingEntity* getThrower() const { return owner_; }
    void shoot(double x, double y, double z, float velocity, float inaccuracy) {
        const Vec3d v = Vec3d(x, y, z).normalize().add(rand_.nextGaussian() * double(0.0075f) * double(inaccuracy), rand_.nextGaussian() * double(0.0075f) * double(inaccuracy),
                                                        rand_.nextGaussian() * double(0.0075f) * double(inaccuracy)).scale(double(velocity));
        setMotion(v);
        const float f = std::sqrt(float(horizontalLengthSq(v)));
        rotationYaw = float(std::atan2(v.x, v.z) * double(180.0f / 3.14159265f));
        rotationPitch = float(std::atan2(v.y, double(f)) * double(180.0f / 3.14159265f));
        prevRotationYaw = rotationYaw;
        prevRotationPitch = rotationPitch;
    }
    void tick() override;

protected:
    void onImpact(Entity* hitEntity);
    void splash(const std::vector<potion::EffectInstance>& list, Entity* directHit);
    const potion::Potion* potion_ = nullptr;
    LivingEntity* owner_ = nullptr;
    Entity* ignore_ = nullptr;
    int ignoreTime_ = 0;
};

}  // namespace mc::entity
