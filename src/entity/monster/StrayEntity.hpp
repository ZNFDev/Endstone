// net.minecraft.entity.monster.StrayEntity: the snowy-biome skeleton; its arrows carry slowness (600 ticks, one eighth on hit).
#pragma once

#include "entity/monster/AbstractSkeletonEntity.hpp"

namespace mc::entity {

class StrayEntity : public AbstractSkeletonEntity {
public:
    StrayEntity(const EntityType& t, World* w) : AbstractSkeletonEntity(t, w) {}
    static const EntityType& strayType() {
        static EntityType t = [] { EntityType e; e.name = "stray"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.99f); return e; }();
        return t;
    }
    explicit StrayEntity(World* w) : StrayEntity(strayType(), w) {}

protected:
    void modifyArrow(AbstractArrowEntity& a) override { a.addEffect(potion::EffectInstance(potion::Effects::SLOWNESS, 600)); }
};

}  // namespace mc::entity
