// net.minecraft.entity.projectile.EvokerFangsEntity: bites after its warmup delay and again in the next 8 ticks, 6 magic damage to anything but the caster
// and its team, gone after 22 ticks. The client-side animation values are not ported.
#pragma once

#include "entity/LivingEntity.hpp"

namespace mc::entity {

class EvokerFangsEntity : public Entity {
public:
    EvokerFangsEntity(const EntityType& t, World* w) : Entity(t, w) {}
    EvokerFangsEntity(World* w, double x, double y, double z, float yawRadians, int warmup, LivingEntity* caster) : Entity(fangsType(), w) {
        warmupDelayTicks_ = warmup;
        caster_ = caster;
        rotationYaw = yawRadians * (180.0f / 3.14159265f);
        setPosition(x, y, z);
    }
    static const EntityType& fangsType() {
        static EntityType t = [] { EntityType e; e.name = "evoker_fangs"; e.classification = EntityClassification::Misc; e.size = EntitySize::flexible(0.5f, 0.8f); return e; }();
        return t;
    }
    void tick() override {
        Entity::tick();
        if (--warmupDelayTicks_ < 0) {
            if (warmupDelayTicks_ == -8)
                for (Entity* e : entitiesWithinBox(getBoundingBox().grow(0.2, 0.0, 0.2)))
                    if (e->isLivingEntity()) damage(static_cast<LivingEntity&>(*e));
            if (--lifeTicks_ < 0) remove();
        }
    }
    LivingEntity* getCaster() const { return caster_; }
    // EvokerFangsEntity.getAnimationProgress: 0 during the warmup, then 0..1 over the 20-tick bite
    float getAnimationProgress(float partialTicks) const {
        if (warmupDelayTicks_ >= 0) return 0.0f;
        const int i = lifeTicks_ - 2;
        return i <= 0 ? 1.0f : 1.0f - (static_cast<float>(i) - partialTicks) / 20.0f;
    }

private:
    void damage(LivingEntity& e) {
        if (e.isAlive() && !e.isInvulnerable() && &e != caster_) {
            if (!caster_) e.attackEntityFrom(DamageSource::MAGIC, 6.0f);
            else {
                if (caster_->isOnSameTeam(e)) return;
                e.attackEntityFrom(*DamageSource::causeIndirectMagicDamage(this, caster_), 6.0f);
            }
        }
    }
    int warmupDelayTicks_ = 0, lifeTicks_ = 22;
    LivingEntity* caster_ = nullptr;
};

}  // namespace mc::entity
