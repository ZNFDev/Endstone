// net.minecraft.entity.CreatureEntity: a MobEntity that walks. getBlockPathWeight scores spawn / wander positions.
#pragma once

#include "entity/MobEntity.hpp"

namespace mc::entity {

class CreatureEntity : public MobEntity {
public:
    using MobEntity::MobEntity;
    virtual float getBlockPathWeight(const BlockPos&) const { return 0.0f; }
    bool canSpawn() const override { return getBlockPathWeight({int(std::floor(posX)), int(std::floor(getBoundingBox().minY)), int(std::floor(posZ))}) >= 0.0f; }
    bool hasPath() { return getNavigator() && !getNavigator()->noPath(); }
};

}  // namespace mc::entity
