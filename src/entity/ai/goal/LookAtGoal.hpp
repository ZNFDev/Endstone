// net.minecraft.entity.ai.goal.LookAtGoal
#pragma once

#include "entity/EntityQuery.hpp"
#include "entity/MobEntity.hpp"

namespace mc::entity::ai {

class LookAtGoal : public Goal {
public:
    // watched: which entities to look at (the Class<? extends LivingEntity> of vanilla); watchesPlayers selects the player search
    LookAtGoal(MobEntity& e, EntityFilter watched, bool watchesPlayers, float maxDistance, float chance = 0.02f)
        : entity_(e), watched_(std::move(watched)), watchesPlayers_(watchesPlayers), maxDistance_(maxDistance), chance_(chance) {
        setMutexFlags(flags({Flag::Look}));
        predicate_.setDistance(double(maxDistance)).allowFriendlyFire().allowInvulnerable().setSkipAttackChecks();
        if (watchesPlayers) predicate_.setCustomPredicate([](const LivingEntity& p) { return !p.isBeingRidden(); });  // EntityPredicates.notRiding
    }
    bool shouldExecute() override {
        if (entity_.getRNG().nextFloat() >= chance_) return false;
        if (entity_.getAttackTarget()) closest_ = entity_.getAttackTarget();
        const double y = entity_.posY + double(entity_.getEyeHeight());
        if (watchesPlayers_) closest_ = closestPlayer(predicate_, &entity_, entity_.posX, y, entity_.posZ);
        else {
            const AxisAlignedBB box = entity_.getBoundingBox().grow(double(maxDistance_), 3.0, double(maxDistance_));
            closest_ = closestEntity(watched_, predicate_, &entity_, entity_.posX, y, entity_.posZ, &box);
        }
        return closest_ != nullptr;
    }
    bool shouldContinueExecuting() override {
        if (!closest_->isAlive()) return false;
        if (entity_.getDistanceSq(*closest_) > double(maxDistance_ * maxDistance_)) return false;
        return lookTime_ > 0;
    }
    void startExecuting() override { lookTime_ = 40 + entity_.getRNG().nextInt(40); }
    void resetTask() override { closest_ = nullptr; }
    void tick() override {
        entity_.getLookController().setLookPosition(closest_->posX, closest_->posY + double(closest_->getEyeHeight()), closest_->posZ);
        --lookTime_;
    }

protected:
    MobEntity& entity_;
    LivingEntity* closest_ = nullptr;
    EntityFilter watched_;
    bool watchesPlayers_;
    float maxDistance_;
    int lookTime_ = 0;
    float chance_;
    EntityPredicate predicate_;
};

}  // namespace mc::entity::ai
