// net.minecraft.entity.EntityType: the static description of an entity kind (the registry of all types comes with the mob ports)
#pragma once

#include <string>

#include "entity/EntityEnums.hpp"

namespace mc::entity {

struct EntityType {
    std::string name;  // "zombie" (registry path under minecraft:)
    EntityClassification classification = EntityClassification::Misc;
    bool serializable = true, summonable = true, immuneToFire = false;
    EntitySize size = EntitySize::flexible(0.6f, 1.8f);
    const EntitySize& getSize() const { return size; }
    bool isImmuneToFire() const { return immuneToFire; }
};

}  // namespace mc::entity
