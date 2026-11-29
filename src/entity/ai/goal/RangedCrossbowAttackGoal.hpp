// net.minecraft.entity.ai.goal.RangedCrossbowAttackGoal (pillagers): charge for 25 ticks, wait 1-2 seconds, then shoot
#pragma once

#include "entity/ai/goal/RangedBowAttackGoal.hpp"

namespace mc::entity::ai {

class RangedCrossbowAttackGoal : public Goal {
public:
    RangedCrossbowAttackGoal(MonsterEntity& e, IRangedAttackMob& host, double speed, float maxDist) : mob_(e), host_(host), speed_(speed), maxDistSq_(maxDist * maxDist) {
        setMutexFlags(flags({Flag::Move, Flag::Look}));
    }
    bool shouldExecute() override { return hasTarget() && mob_.isHolding("crossbow"); }
    bool shouldContinueExecuting() override { return hasTarget() && (shouldExecute() || !mob_.getNavigator()->noPath()) && mob_.isHolding("crossbow"); }
    void resetTask() override {
        mob_.setAggroed(false);
        mob_.setAttackTarget(nullptr);
        seeTime_ = 0;
        if (mob_.isHandActive()) mob_.resetActiveHand();
        state_ = State::Uncharged;
    }
    void tick() override {
        LivingEntity* t = mob_.getAttackTarget();
        if (!t) return;
        const bool seen = mob_.getEntitySenses().canSee(*t);
        if (seen != (seeTime_ > 0)) seeTime_ = 0;
        seeTime_ = seen ? seeTime_ + 1 : seeTime_ - 1;
        const double d0 = mob_.getDistanceSq(*t);
        const bool move = (d0 > double(maxDistSq_) || seeTime_ < 5) && attackDelay_ == 0;
        if (move) mob_.getNavigator()->tryMoveToEntityLiving(*t, state_ == State::Uncharged ? speed_ : speed_ * 0.5);
        else mob_.getNavigator()->clearPath();
        mob_.getLookController().setLookPositionWithEntity(*t, 30.0f, 30.0f);
        if (state_ == State::Uncharged) {
            if (!move) { mob_.setActiveHand(); state_ = State::Charging; mob_.crossbowCharging = true; }
        } else if (state_ == State::Charging) {
            if (!mob_.isHandActive()) state_ = State::Uncharged;
            if (mob_.getItemInUseMaxCount() >= 25) {  // CrossbowItem.getChargeTime without quick charge
                mob_.resetActiveHand();
                state_ = State::Charged;
                attackDelay_ = 20 + mob_.getRNG().nextInt(20);
                mob_.crossbowCharging = false;
            }
        } else if (state_ == State::Charged) {
            if (--attackDelay_ == 0) state_ = State::Ready;
        } else if (state_ == State::Ready && seen) {
            host_.attackEntityWithRangedAttack(*t, 1.0f);
            state_ = State::Uncharged;
        }
    }

private:
    enum class State { Uncharged, Charging, Charged, Ready };
    bool hasTarget() const { LivingEntity* t = mob_.getAttackTarget(); return t && t->isAlive(); }
    MonsterEntity& mob_;
    IRangedAttackMob& host_;
    State state_ = State::Uncharged;
    double speed_;
    float maxDistSq_;
    int seeTime_ = 0, attackDelay_ = 0;
};

}  // namespace mc::entity::ai
