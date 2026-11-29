// net.minecraft.entity.monster.VindicatorEntity: an axe wielding illager (24 health, speed 0.35, 5 damage, follow range 12). Not yet: johnny mode, raid waves, door breaking.
#pragma once

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/MeleeAttackGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/monster/AbstractIllagerEntity.hpp"

namespace mc::entity {

class VindicatorEntity : public AbstractIllagerEntity {
public:
    VindicatorEntity(const EntityType& t, World* w) : AbstractIllagerEntity(t, w) {}
    static const EntityType& vindicatorType() {
        static EntityType t = [] { EntityType e; e.name = "vindicator"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.95f); return e; }();
        return t;
    }
    explicit VindicatorEntity(World* w) : VindicatorEntity(vindicatorType(), w) {}
    void init() override { AbstractIllagerEntity::init(); equipment_[0] = ItemStack{findItem("iron_axe"), 1}; }
    ArmPose getArmPose() const override { return isAggressive() ? ArmPose::Attacking : ArmPose::Crossed; }

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(4, std::make_unique<MeleeAttackGoal>(*this, 1.0, false));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this, std::vector<EntityFilter>{[](const Entity& e) { return dynamic_cast<const AbstractIllagerEntity*>(&e) != nullptr; }}));
        targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.getType().name == "villager" || e.getType().name == "wandering_trader"; }, false, 10, true));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.getType().name == "iron_golem"; }, false, 10, true));
        goalSelector.addGoal(8, std::make_unique<RandomWalkingGoal>(*this, 0.6));
        goalSelector.addGoal(9, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 3.0f, 1.0f));
        goalSelector.addGoal(10, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return dynamic_cast<const MobEntity*>(&e) != nullptr; }, false, 8.0f));
    }
    void registerAttributes() override {
        AbstractIllagerEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.35f));
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(12.0);
        getAttribute(attr::MAX_HEALTH)->setBaseValue(24.0);
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(5.0);
    }
};

}  // namespace mc::entity
