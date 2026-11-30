// Generic ported entity for the mobs that share vanilla's standard CreatureEntity AI: wander, panic, look at the
// player, and (for monsters) melee attack with player targeting. Loot comes from entities/<registry name>.json.
#pragma once

#include <array>
#include <string>

#include "entity/CreatureEntity.hpp"
#include "entity/Mob.hpp"
#include "entity/ai/attributes/Attributes.hpp"
#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MeleeAttackGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/PanicGoal.hpp"
#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"

namespace mc::entity {

class GenericMobEntity : public CreatureEntity {
public:
    GenericMobEntity(const EntityType& t, World* w, MobType mt) : CreatureEntity(t, w), mobType_(mt) {}

    static const EntityType& typeFor(MobType mt) {
        static const std::array<EntityType, static_cast<size_t>(MobType::MobTypeCount)> types = [] {
            std::array<EntityType, static_cast<size_t>(MobType::MobTypeCount)> a{};
            for (int i = 0; i < static_cast<int>(MobType::MobTypeCount); ++i) {
                a[i].name = mobInfo(static_cast<MobType>(i)).name;
                a[i].classification = isMonster(static_cast<MobType>(i)) ? EntityClassification::Monster : EntityClassification::Creature;
                a[i].size = EntitySize::flexible(mobInfo(static_cast<MobType>(i)).width, mobInfo(static_cast<MobType>(i)).height);
            }
            return a;
        }();
        return types[static_cast<size_t>(mt)];
    }

    MobType mobType() const { return mobType_; }
    std::string getLootTableName() const override { return "entities/" + std::string(getType().name); }

protected:
    void registerGoals() override {
        using namespace ai;
        const MobInfo& info = mobInfo(mobType_);
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        if (isMonster(mobType_)) {
            goalSelector.addGoal(2, std::make_unique<MeleeAttackGoal>(*this, 1.0, false));
            goalSelector.addGoal(5, std::make_unique<RandomWalkingGoal>(*this, 1.0));
            goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
            targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this));
            targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
        } else {
            goalSelector.addGoal(1, std::make_unique<PanicGoal>(*this, 1.2));
            goalSelector.addGoal(5, std::make_unique<RandomWalkingGoal>(*this, 1.0));
            goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
            goalSelector.addGoal(7, std::make_unique<LookRandomlyGoal>(*this));
        }
        (void)info;
    }

    void registerAttributes() override {
        CreatureEntity::registerAttributes();
        const MobInfo& info = mobInfo(mobType_);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(info.panicSpeed);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(info.speed);
        getAttribute(attr::MAX_HEALTH)->setBaseValue(info.maxHealth);
        attributes_.registerAttribute(attr::ATTACK_DAMAGE).setBaseValue(isMonster(mobType_) ? 3.0 : 1.0);
    }

private:
    MobType mobType_;
};

}  // namespace mc::entity
