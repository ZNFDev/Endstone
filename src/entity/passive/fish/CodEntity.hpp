// net.minecraft.entity.passive.fish.CodEntity
#pragma once

#include "entity/passive/fish/AbstractGroupFishEntity.hpp"

namespace mc::entity {

class CodEntity : public AbstractGroupFishEntity {
public:
    CodEntity(const EntityType& t, World* w) : AbstractGroupFishEntity(t, w) {}
    static const EntityType& codType() {
        static EntityType t = [] { EntityType e; e.name = "cod"; e.classification = EntityClassification::WaterCreature; e.size = EntitySize::flexible(0.5f, 0.3f); return e; }();
        return t;
    }
    explicit CodEntity(World* w) : CodEntity(codType(), w) {}
};

}  // namespace mc::entity
