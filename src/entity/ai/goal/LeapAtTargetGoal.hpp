// net.minecraft.entity.ai.goal.LeapAtTargetGoal (spiders)
#pragma once

#include "entity/MobEntity.hpp"

namespace mc::entity::ai {

class LeapAtTargetGoal : public Goal {
public:
    LeapAtTargetGoal(MobEntity& e, float leapMotionY) : leaper_(e), leapMotionY_(leapMotionY) { setMutexFlags(flags({Flag::Jump, Flag::Move})); }
    bool shouldExecute() override {
        if (leaper_.isBeingRidden()) return false;
        target_ = leaper_.getAttackTarget();
        if (!target_) return false;
        const double d0 = leaper_.getDistanceSq(*target_);
        if (d0 < 4.0 || d0 > 16.0) return false;
        if (!leaper_.onGround) return false;
        return leaper_.getRNG().nextInt(5) == 0;
    }
    bool shouldContinueExecuting() override { return !leaper_.onGround; }
    void startExecuting() override {
        const util::Vec3d m = leaper_.getMotion();
        util::Vec3d v(target_->posX - leaper_.posX, 0.0, target_->posZ - leaper_.posZ);
        if (v.lengthSquared() > 1.0E-7) v = v.normalize().scale(0.4).add(m.scale(0.2));
        leaper_.setMotion(v.x, double(leapMotionY_), v.z);
    }

private:
    MobEntity& leaper_;
    LivingEntity* target_ = nullptr;
    float leapMotionY_;
};

}  // namespace mc::entity::ai
