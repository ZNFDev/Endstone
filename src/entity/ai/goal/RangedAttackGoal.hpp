// net.minecraft.entity.ai.goal.RangedAttackGoal (witches, snow golems, pillager-style throwers)
#pragma once

#include "entity/ai/goal/RangedBowAttackGoal.hpp"

namespace mc::entity::ai {

class RangedAttackGoal : public Goal {
public:
    RangedAttackGoal(MobEntity& mob, IRangedAttackMob& host, double speed, int minInterval, int maxInterval, float radius)
        : mob_(mob), host_(host), speed_(speed), attackIntervalMin_(minInterval), maxRangedAttackTime_(maxInterval), attackRadius_(radius), maxAttackDistance_(radius * radius) {
        setMutexFlags(flags({Flag::Move, Flag::Look}));
    }
    RangedAttackGoal(MobEntity& mob, IRangedAttackMob& host, double speed, int interval, float radius) : RangedAttackGoal(mob, host, speed, interval, interval, radius) {}
    bool shouldExecute() override {
        LivingEntity* t = mob_.getAttackTarget();
        if (t && t->isAlive()) { target_ = t; return true; }
        return false;
    }
    bool shouldContinueExecuting() override { return shouldExecute() || !mob_.getNavigator()->noPath(); }
    void resetTask() override { target_ = nullptr; seeTime_ = 0; rangedAttackTime_ = -1; }
    void tick() override {
        const double d0 = mob_.getDistanceSq(target_->posX, target_->getBoundingBox().minY, target_->posZ);
        const bool seen = mob_.getEntitySenses().canSee(*target_);
        seeTime_ = seen ? seeTime_ + 1 : 0;
        if (!(d0 > double(maxAttackDistance_)) && seeTime_ >= 5) mob_.getNavigator()->clearPath();
        else mob_.getNavigator()->tryMoveToEntityLiving(*target_, speed_);
        mob_.getLookController().setLookPositionWithEntity(*target_, 30.0f, 30.0f);
        if (--rangedAttackTime_ == 0) {
            if (!seen) return;
            const float f = std::sqrt(float(d0)) / attackRadius_;
            host_.attackEntityWithRangedAttack(*target_, std::clamp(f, 0.1f, 1.0f));
            rangedAttackTime_ = int(std::floor(f * float(maxRangedAttackTime_ - attackIntervalMin_) + float(attackIntervalMin_)));
        } else if (rangedAttackTime_ < 0) {
            const float f2 = std::sqrt(float(d0)) / attackRadius_;
            rangedAttackTime_ = int(std::floor(f2 * float(maxRangedAttackTime_ - attackIntervalMin_) + float(attackIntervalMin_)));
        }
    }

private:
    MobEntity& mob_;
    IRangedAttackMob& host_;
    LivingEntity* target_ = nullptr;
    int rangedAttackTime_ = -1;
    double speed_;
    int seeTime_ = 0, attackIntervalMin_, maxRangedAttackTime_;
    float attackRadius_, maxAttackDistance_;
};

}  // namespace mc::entity::ai
