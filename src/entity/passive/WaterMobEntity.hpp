// net.minecraft.entity.passive.WaterMobEntity: breathes underwater, suffocates out of it, is not pushed by currents
#pragma once

#include "entity/CreatureEntity.hpp"

namespace mc::entity {

class WaterMobEntity : public CreatureEntity {
public:
    using CreatureEntity::CreatureEntity;
    bool canBreatheUnderwater() const override { return true; }
    CreatureAttribute getCreatureAttribute() const override { return CreatureAttribute::Water; }
    bool isPushedByWater() const override { return false; }
    void baseTick() override {
        const int i = getAir();
        CreatureEntity::baseTick();
        if (isAlive() && !isInWater()) {  // updateAir
            setAir(i - 1);
            if (getAir() == -20) { setAir(0); attackEntityFrom(DamageSource::DROWN, 2.0f); }
        } else {
            setAir(300);
        }
    }
};

}  // namespace mc::entity
