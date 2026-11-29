// net.minecraft.entity.monster.WitherSkeletonEntity: fire immune, 4 damage, stone sword, wades through lava. The wither effect (200 ticks) on hit. Not yet: skull drops.
#pragma once

#include "entity/monster/AbstractSkeletonEntity.hpp"

namespace mc::entity {

class WitherSkeletonEntity : public AbstractSkeletonEntity {
public:
    WitherSkeletonEntity(const EntityType& t, World* w) : AbstractSkeletonEntity(t, w) { setPathPriority(pathfinding::PathNodeType::Lava, 8.0f); }
    static const EntityType& witherSkeletonType() {
        static EntityType t = [] { EntityType e; e.name = "wither_skeleton"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.7f, 2.4f); e.immuneToFire = true; return e; }();
        return t;
    }
    explicit WitherSkeletonEntity(World* w) : WitherSkeletonEntity(witherSkeletonType(), w) {}
    float getEyeHeight(Pose, const EntitySize&) const override { return 2.1f; }
    void init() override {
        AbstractSkeletonEntity::init();
        equipment_[0] = ItemStack{findItem("stone_sword"), 1};  // setEquipmentBasedOnDifficulty
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(4.0);   // onInitialSpawn
        setCombatTask();
    }
    bool isInDaylight() override { return false; }  // fire immune, so it never burns
    bool attackEntityAsMob(Entity* t) override {
        if (!AbstractSkeletonEntity::attackEntityAsMob(t)) return false;
        if (t->isLivingEntity()) static_cast<LivingEntity*>(t)->addPotionEffect(potion::EffectInstance(potion::Effects::WITHER, 200));
        return true;
    }
};

}  // namespace mc::entity
