// net.minecraft.entity.ai.goal.RangedBowAttackGoal
#pragma once

#include "entity/monster/MonsterEntity.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity {
// IRangedAttackMob
class IRangedAttackMob {
public:
    virtual ~IRangedAttackMob() = default;
    virtual void attackEntityWithRangedAttack(LivingEntity& target, float distanceFactor) = 0;
};
}  // namespace mc::entity

namespace mc::entity::ai {

class RangedBowAttackGoal : public Goal {
public:
    RangedBowAttackGoal(MonsterEntity& mob, IRangedAttackMob& ranged, double speed, int cooldown, float maxDistance)
        : entity_(mob), ranged_(ranged), moveSpeedAmp_(speed), attackCooldown_(cooldown), maxAttackDistance_(maxDistance * maxDistance) {
        setMutexFlags(flags({Flag::Move, Flag::Look}));
    }
    void setAttackCooldown(int c) { attackCooldown_ = c; }
    bool shouldExecute() override { return entity_.getAttackTarget() == nullptr ? false : isBowInMainhand(); }
    bool shouldContinueExecuting() override { return (shouldExecute() || !entity_.getNavigator()->noPath()) && isBowInMainhand(); }
    void startExecuting() override { entity_.setAggroed(true); }
    void resetTask() override {
        entity_.setAggroed(false);
        seeTime_ = 0;
        attackTime_ = -1;
        entity_.resetActiveHand();
    }
    void tick() override {
        LivingEntity* t = entity_.getAttackTarget();
        if (!t) return;
        const double d0 = entity_.getDistanceSq(t->posX, t->getBoundingBox().minY, t->posZ);
        const bool flag = entity_.getEntitySenses().canSee(*t);
        const bool flag1 = seeTime_ > 0;
        if (flag != flag1) seeTime_ = 0;
        if (flag) ++seeTime_; else --seeTime_;
        if (!(d0 > double(maxAttackDistance_)) && seeTime_ >= 20) {
            entity_.getNavigator()->clearPath();
            ++strafingTime_;
        } else {
            entity_.getNavigator()->tryMoveToEntityLiving(*t, moveSpeedAmp_);
            strafingTime_ = -1;
        }
        if (strafingTime_ >= 20) {
            if (double(entity_.getRNG().nextFloat()) < 0.3) strafingClockwise_ = !strafingClockwise_;
            if (double(entity_.getRNG().nextFloat()) < 0.3) strafingBackwards_ = !strafingBackwards_;
            strafingTime_ = 0;
        }
        if (strafingTime_ > -1) {
            if (d0 > double(maxAttackDistance_ * 0.75f)) strafingBackwards_ = false;
            else if (d0 < double(maxAttackDistance_ * 0.25f)) strafingBackwards_ = true;
            entity_.getMoveHelper().strafe(strafingBackwards_ ? -0.5f : 0.5f, strafingClockwise_ ? 0.5f : -0.5f);
            entity_.faceEntity(*t, 30.0f, 30.0f);
        } else {
            entity_.getLookController().setLookPositionWithEntity(*t, 30.0f, 30.0f);
        }
        if (entity_.isHandActive()) {
            if (!flag && seeTime_ < -60) {
                entity_.resetActiveHand();
            } else if (flag) {
                const int i = entity_.getItemInUseMaxCount();
                if (i >= 20) {
                    entity_.resetActiveHand();
                    float f = float(i) / 20.0f;  // BowItem.getArrowVelocity
                    f = (f * f + f * 2.0f) / 3.0f;
                    if (f > 1.0f) f = 1.0f;
                    ranged_.attackEntityWithRangedAttack(*t, f);
                    attackTime_ = attackCooldown_;
                }
            }
        } else if (--attackTime_ <= 0 && seeTime_ >= -60) {
            entity_.setActiveHand();
        }
    }

protected:
    bool isBowInMainhand() const { return entity_.isHolding("bow"); }
    MonsterEntity& entity_;
    IRangedAttackMob& ranged_;
    double moveSpeedAmp_;
    int attackCooldown_;
    float maxAttackDistance_;
    int attackTime_ = -1, seeTime_ = 0, strafingTime_ = -1;
    bool strafingClockwise_ = false, strafingBackwards_ = false;
};

}  // namespace mc::entity::ai
