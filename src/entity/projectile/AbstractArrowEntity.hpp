// net.minecraft.entity.projectile.AbstractArrowEntity + ArrowEntity (plain arrows). Ported: shoot, flight with gravity and drag,
// entity and block hits, sticking in blocks, falling out when the block is removed, despawn after 1200 ticks on the ground, damage
// ceil(speed * damage), crits, knockback, burning arrows. Not yet: piercing, tipped / spectral arrows, pickup, particles, sounds.
#pragma once

#include "entity/LivingEntity.hpp"

namespace mc::entity {

class AbstractArrowEntity : public Entity {
public:
    enum class PickupStatus { Disallowed, Allowed, CreativeOnly };
    AbstractArrowEntity(const EntityType& type, World* w) : Entity(type, w) {}
    AbstractArrowEntity(const EntityType& type, LivingEntity& shooter, World* w);  // starts at the shooter's eyes

    static const EntityType& arrowType() {
        static EntityType t = [] { EntityType e; e.name = "arrow"; e.classification = EntityClassification::Misc; e.size = EntitySize::flexible(0.5f, 0.5f); return e; }();
        return t;
    }
    void setShooter(Entity* e) { shooter_ = e; }
    Entity* getShooter() const { return shooter_; }
    void shoot(double x, double y, double z, float velocity, float inaccuracy);
    void shoot(Entity& shooter, float pitch, float yaw, float unused, float velocity, float inaccuracy);
    void setEnchantmentEffectsFromEntity(LivingEntity& shooter, float distanceFactor);  // damage = factor * 2 + gaussian * 0.25 + difficulty * 0.11
    void setDamage(double d) { damage_ = d; }
    double getDamage() const { return damage_; }
    void setKnockbackStrength(int k) { knockback_ = k; }
    void addEffect(const potion::EffectInstance& e) { effects_.push_back(e); }  // tipped arrows (ArrowEntity.setPotionEffect)
    void setIsCritical(bool c) { critical_ = c; }
    bool getIsCritical() const { return critical_; }
    bool isInGround() const { return inGround; }
    void tick() override;
    PickupStatus pickupStatus = PickupStatus::Disallowed;
    int arrowShake = 0;

protected:
    virtual void onEntityHit(Entity& e);
    virtual void arrowHit(LivingEntity& target) {
        for (const potion::EffectInstance& e : effects_)  // ArrowEntity.arrowHit: one eighth of the duration
            target.addPotionEffect(potion::EffectInstance(e.getPotion(), std::max(e.getDuration() / 8, 1), e.getAmplifier(), e.isAmbient()));
    }
    virtual float getWaterDrag() const { return 0.6f; }
    Entity* findEntityHit(const Vec3d& from, const Vec3d& to);
    bool inGround = false;
    BlockId inBlock_ = BlockId::Air;
    int ticksInGround_ = 0, ticksInAir_ = 0, timeInGround_ = 0;
    double damage_ = 2.0;
    int knockback_ = 0;
    bool critical_ = false;
    Entity* shooter_ = nullptr;
    std::vector<potion::EffectInstance> effects_;
};

using ArrowEntity = AbstractArrowEntity;

}  // namespace mc::entity
