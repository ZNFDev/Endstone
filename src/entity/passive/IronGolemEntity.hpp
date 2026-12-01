// net.minecraft.entity.passive.IronGolemEntity: village protector that attacks nearby monsters.
#pragma once

#include "entity/CreatureEntity.hpp"
#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MeleeAttackGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/Mob.hpp"

namespace mc::entity {

class IronGolemEntity : public CreatureEntity {
public:
    IronGolemEntity(const EntityType& t, World* w) : CreatureEntity(t, w) {}
    static const EntityType& ironGolemType() {
        static EntityType t = [] {
            EntityType e;
            e.name = "iron_golem";
            e.classification = EntityClassification::Creature;
            e.size = EntitySize::flexible(1.4f, 2.7f);
            return e;
        }();
        return t;
    }
    explicit IronGolemEntity(World* w) : IronGolemEntity(ironGolemType(), w) {}
    std::string getLootTableName() const override { return "entities/iron_golem"; }

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(2, std::make_unique<MeleeAttackGoal>(*this, 1.0, false));
        goalSelector.addGoal(5, std::make_unique<RandomWalkingGoal>(*this, 0.5));
        goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 6.0f));
        goalSelector.addGoal(7, std::make_unique<LookRandomlyGoal>(*this));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this));
        targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(
            *this, [](const Entity& e) { return e.getType().classification == EntityClassification::Monster; }, true, 16, true));
    }
    void registerAttributes() override {
        CreatureEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(100.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.25);
        attributes_.registerAttribute(attr::ATTACK_DAMAGE).setBaseValue(7.0);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(16.0);
        getAttribute(attr::KNOCKBACK_RESISTANCE)->setBaseValue(1.0);
    }
};

}  // namespace mc::entity
