// net.minecraft.entity.ai.goal.TargetGoal: base of the goals that pick an attack target
#pragma once

#include "entity/MobEntity.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity::ai {

class TargetGoal : public Goal {
public:
    TargetGoal(MobEntity& mob, bool checkSight, bool nearbyOnly = false) : owner_(mob), shouldCheckSight_(checkSight), nearbyOnly_(nearbyOnly) {}
    bool shouldContinueExecuting() override {
        LivingEntity* t = owner_.getAttackTarget();
        if (!t) t = target_;
        if (!t || !t->isAlive()) return false;
        if (owner_.isOnSameTeam(*t)) return false;
        const double d0 = getTargetDistance();
        if (owner_.getDistanceSq(*t) > d0 * d0) return false;
        if (shouldCheckSight_) {
            if (owner_.getEntitySenses().canSee(*t)) targetUnseenTicks_ = 0;
            else if (++targetUnseenTicks_ > unseenMemoryTicks_) return false;
        }
        if (t->isPlayerEntity() && t->isCreativePlayer()) return false;  // abilities.disableDamage
        owner_.setAttackTarget(t);
        return true;
    }
    void startExecuting() override { targetSearchStatus_ = 0; targetSearchDelay_ = 0; targetUnseenTicks_ = 0; }
    void resetTask() override { owner_.setAttackTarget(nullptr); target_ = nullptr; }
    TargetGoal& setUnseenMemoryTicks(int t) { unseenMemoryTicks_ = t; return *this; }

protected:
    double getTargetDistance() {
        AttributeInstance* a = owner_.getAttribute(attr::FOLLOW_RANGE);
        return a ? a->value() : 16.0;
    }
    bool isSuitableTarget(LivingEntity* t, const EntityPredicate& pred) {
        if (!t || !pred.canTarget(&owner_, *t)) return false;
        if (!owner_.isWithinHomeDistanceFromPosition({int(std::floor(t->posX)), int(std::floor(t->posY)), int(std::floor(t->posZ))})) return false;
        if (nearbyOnly_) {
            if (--targetSearchDelay_ <= 0) targetSearchStatus_ = 0;
            if (targetSearchStatus_ == 0) targetSearchStatus_ = canEasilyReach(*t) ? 1 : 2;
            if (targetSearchStatus_ == 2) return false;
        }
        return true;
    }
    MobEntity& owner_;
    bool shouldCheckSight_;
    LivingEntity* target_ = nullptr;
    int unseenMemoryTicks_ = 60;

private:
    bool canEasilyReach(LivingEntity& t) {
        targetSearchDelay_ = 10 + owner_.getRNG().nextInt(5);
        std::unique_ptr<pathfinding::Path> path = owner_.getNavigator()->getPathToEntityLiving(t, 0);
        if (!path) return false;
        const pathfinding::PathPoint* p = path->getFinalPathPoint();
        if (!p) return false;
        const int i = p->x - int(std::floor(t.posX)), j = p->z - int(std::floor(t.posZ));
        return double(i * i + j * j) <= 2.25;
    }
    bool nearbyOnly_;
    int targetSearchStatus_ = 0, targetSearchDelay_ = 0, targetUnseenTicks_ = 0;
};

}  // namespace mc::entity::ai
