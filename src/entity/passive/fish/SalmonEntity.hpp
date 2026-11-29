// net.minecraft.entity.passive.fish.SalmonEntity
#pragma once

#include "entity/passive/fish/AbstractGroupFishEntity.hpp"

namespace mc::entity {

class SalmonEntity : public AbstractGroupFishEntity {
public:
    SalmonEntity(const EntityType& t, World* w) : AbstractGroupFishEntity(t, w) {}
    static const EntityType& salmonType() {
        static EntityType t = [] { EntityType e; e.name = "salmon"; e.classification = EntityClassification::WaterCreature; e.size = EntitySize::flexible(0.7f, 0.4f); return e; }();
        return t;
    }
    explicit SalmonEntity(World* w) : SalmonEntity(salmonType(), w) {}
    int getMaxGroupSize() const override { return 5; }
};

}  // namespace mc::entity
