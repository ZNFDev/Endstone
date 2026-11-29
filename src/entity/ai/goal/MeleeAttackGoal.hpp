// net.minecraft.entity.ai.goal.MeleeAttackGoal
#pragma once

#include "entity/CreatureEntity.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity::ai {

class MeleeAttackGoal : public Goal {
public:
    MeleeAttackGoal(CreatureEntity& c, double speed, bool longMemory) : attacker_(c), speed_(speed), longMemory_(longMemory) { setMutexFlags(flags({Flag::Move, Flag::Look})); }
    bool shouldExecute() override {
        const long long i = attacker_.ticksExisted;  // game time (the world clock is not shared with entities yet)
        if (i - lastCheck_ < 20) return false;
        lastCheck_ = i;
        LivingEntity* t = attacker_.getAttackTarget();
        if (!t || !t->isAlive()) return false;
        path_ = attacker_.getNavigator()->getPathToEntityLiving(*t, 0);
        if (path_) return true;
        return getAttackReachSqr(*t) >= attacker_.getDistanceSq(t->posX, t->getBoundingBox().minY, t->posZ);
    }
    bool shouldContinueExecuting() override {
        LivingEntity* t = attacker_.getAttackTarget();
        if (!t || !t->isAlive()) return false;
        if (!longMemory_) return !attacker_.getNavigator()->noPath();
        if (!attacker_.isWithinHomeDistanceFromPosition({int(std::floor(t->posX)), int(std::floor(t->posY)), int(std::floor(t->posZ))})) return false;
        return !t->isPlayerEntity() || (!t->isSpectator() && !t->isCreativePlayer());
    }
    void startExecuting() override {
        attacker_.getNavigator()->setPath(std::move(path_), speed_);
        attacker_.setAggroed(true);
        delayCounter_ = 0;
    }
    void resetTask() override {
        LivingEntity* t = attacker_.getAttackTarget();
        if (!t || !t->isAlive() || t->isSpectator() || (t->isPlayerEntity() && t->isCreativePlayer())) attacker_.setAttackTarget(nullptr);  // EntityPredicates.CAN_AI_TARGET
        attacker_.setAggroed(false);
        attacker_.getNavigator()->clearPath();
    }
    void tick() override {
        LivingEntity* t = attacker_.getAttackTarget();
        attacker_.getLookController().setLookPositionWithEntity(*t, 30.0f, 30.0f);
        const double d0 = attacker_.getDistanceSq(t->posX, t->getBoundingBox().minY, t->posZ);
        --delayCounter_;
        if ((longMemory_ || attacker_.getEntitySenses().canSee(*t)) && delayCounter_ <= 0 &&
            ((targetX_ == 0.0 && targetY_ == 0.0 && targetZ_ == 0.0) || t->getDistanceSq(targetX_, targetY_, targetZ_) >= 1.0 || attacker_.getRNG().nextFloat() < 0.05f)) {
            targetX_ = t->posX; targetY_ = t->getBoundingBox().minY; targetZ_ = t->posZ;
            delayCounter_ = 4 + attacker_.getRNG().nextInt(7);
            if (d0 > 1024.0) delayCounter_ += 10; else if (d0 > 256.0) delayCounter_ += 5;
            if (!attacker_.getNavigator()->tryMoveToEntityLiving(*t, speed_)) delayCounter_ += 15;
        }
        attackTick_ = std::max(attackTick_ - 1, 0);
        checkAndPerformAttack(*t, d0);
    }

protected:
    virtual void checkAndPerformAttack(LivingEntity& enemy, double distSq) {
        if (distSq <= getAttackReachSqr(enemy) && attackTick_ <= 0) {
            attackTick_ = 20;
            attacker_.swingArm();
            attacker_.attackEntityAsMob(&enemy);
        }
    }
    virtual double getAttackReachSqr(const LivingEntity& t) const { return double(attacker_.getWidth() * 2.0f * attacker_.getWidth() * 2.0f + t.getWidth()); }
    CreatureEntity& attacker_;
    int attackTick_ = 0;

private:
    double speed_;
    bool longMemory_;
    std::unique_ptr<pathfinding::Path> path_;
    int delayCounter_ = 0;
    double targetX_ = 0, targetY_ = 0, targetZ_ = 0;
    long long lastCheck_ = -100;
};

}  // namespace mc::entity::ai
