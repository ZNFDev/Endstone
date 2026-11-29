// net.minecraft.entity.monster.SpiderEntity: climbs walls (ClimberPathNavigator), leaps, only hunts in the dark (until provoked).
// Not yet: jockey skeleton riders, group potion effects, cobweb immunity, poison immunity, cave spiders.
#pragma once

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LeapAtTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MeleeAttackGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/monster/MonsterEntity.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity {

class SpiderEntity : public MonsterEntity {
public:
    SpiderEntity(const EntityType& type, World* w) : MonsterEntity(type, w) {}
    static const EntityType& spiderType() {
        static EntityType t = [] { EntityType e; e.name = "spider"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(1.4f, 0.9f); return e; }();
        return t;
    }
    explicit SpiderEntity(World* w) : SpiderEntity(spiderType(), w) {}
    CreatureAttribute getCreatureAttribute() const override { return CreatureAttribute::Arthropod; }
    float getEyeHeight(Pose, const EntitySize&) const override { return 0.65f; }
    bool isOnLadder() const override { return besideClimbable_; }
    bool isBesideClimbableBlock() const { return besideClimbable_; }
    void tick() override {
        MonsterEntity::tick();
        besideClimbable_ = collidedHorizontally;
    }

protected:
    std::unique_ptr<pathfinding::PathNavigator> createNavigator() override { return std::make_unique<pathfinding::ClimberPathNavigator>(*this, *world); }
    struct AttackGoal : ai::MeleeAttackGoal {
        explicit AttackGoal(SpiderEntity& s) : MeleeAttackGoal(s, 1.0, true) {}
        bool shouldExecute() override { return MeleeAttackGoal::shouldExecute() && !attacker_.isBeingRidden(); }
        bool shouldContinueExecuting() override {
            const float f = attacker_.getBrightness();
            if (f >= 0.5f && attacker_.getRNG().nextInt(100) == 0) {  // daylight calms it down
                attacker_.setAttackTarget(nullptr);
                return false;
            }
            return MeleeAttackGoal::shouldContinueExecuting();
        }
        double getAttackReachSqr(const LivingEntity& t) const override { return double(4.0f + t.getWidth()); }
    };
    struct TargetGoal : ai::NearestAttackableTargetGoal {
        TargetGoal(SpiderEntity& s, EntityFilter type, bool players) : NearestAttackableTargetGoal(s, std::move(type), players, 10, true), spider(s) {}
        bool shouldExecute() override { return spider.getBrightness() >= 0.5f ? false : NearestAttackableTargetGoal::shouldExecute(); }
        SpiderEntity& spider;
    };
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(1, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(3, std::make_unique<LeapAtTargetGoal>(*this, 0.4f));
        goalSelector.addGoal(4, std::make_unique<AttackGoal>(*this));
        goalSelector.addGoal(5, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 0.8));
        goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
        goalSelector.addGoal(6, std::make_unique<LookRandomlyGoal>(*this));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this));
        targetSelector.addGoal(2, std::make_unique<TargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true));
    }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(16.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.3f));
    }

private:
    bool besideClimbable_ = false;
};

}  // namespace mc::entity
