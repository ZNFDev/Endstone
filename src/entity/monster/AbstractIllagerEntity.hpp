// net.minecraft.entity.monster.AbstractIllagerEntity (+ the raider base it extends, without raids): illager creature type and arm pose.
// Raids, banners, patrol leaders and door breaking are not ported; illagers treat each other as allies.
#pragma once

#include "entity/monster/MonsterEntity.hpp"

namespace mc::entity {

class AbstractIllagerEntity : public MonsterEntity {
public:
    enum class ArmPose { Crossed, Attacking, Spellcasting, BowAndArrow, CrossbowHold, CrossbowCharge, Celebrating };
    using MonsterEntity::MonsterEntity;
    CreatureAttribute getCreatureAttribute() const override { return CreatureAttribute::Illager; }
    virtual ArmPose getArmPose() const { return ArmPose::Crossed; }
    bool isOnSameTeam(const Entity& e) const override {
        if (MonsterEntity::isOnSameTeam(e)) return true;
        return e.isLivingEntity() && static_cast<const LivingEntity&>(e).getCreatureAttribute() == CreatureAttribute::Illager;
    }
    bool canDespawn(double) const override { return true; }
};

}  // namespace mc::entity
