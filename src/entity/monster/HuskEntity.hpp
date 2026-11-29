// net.minecraft.entity.monster.HuskEntity: a zombie that does not burn in daylight (desert spawn). Its hits add hunger.
#pragma once

#include "entity/monster/ZombieEntity.hpp"

namespace mc::entity {

class HuskEntity : public ZombieEntity {
public:
    HuskEntity(const EntityType& t, World* w) : ZombieEntity(t, w) {}
    static const EntityType& huskType() {
        static EntityType t = [] { EntityType e; e.name = "husk"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.95f); return e; }();
        return t;
    }
    explicit HuskEntity(World* w) : HuskEntity(huskType(), w) {}
    bool shouldBurnInDay() const override { return false; }
    bool attackEntityAsMob(Entity* t) override {
        if (!ZombieEntity::attackEntityAsMob(t)) return false;
        if (t->isLivingEntity()) {  // 140 ticks per point of regional difficulty
            const float f = float(WorldHooks::difficultyId) * 0.5f + 0.25f;
            static_cast<LivingEntity*>(t)->addPotionEffect(potion::EffectInstance(potion::Effects::HUNGER, 140 * int(f)));
        }
        return true;
    }
};

}  // namespace mc::entity
