// net.minecraft.entity.ai.goal.CreeperSwellGoal
#pragma once

#include "entity/monster/CreeperEntity.hpp"

namespace mc::entity::ai {

class CreeperSwellGoal : public Goal {
public:
    explicit CreeperSwellGoal(CreeperEntity& c) : creeper_(c) { setMutexFlags(flags({Flag::Move})); }
    bool shouldExecute() override {
        LivingEntity* t = creeper_.getAttackTarget();
        return creeper_.getCreeperState() > 0 || (t && creeper_.getDistanceSq(*t) < 9.0);
    }
    void startExecuting() override {
        creeper_.getNavigator()->clearPath();
        target_ = creeper_.getAttackTarget();
    }
    void resetTask() override { target_ = nullptr; }
    void tick() override {
        if (!target_) creeper_.setCreeperState(-1);
        else if (creeper_.getDistanceSq(*target_) > 49.0) creeper_.setCreeperState(-1);
        else if (!creeper_.getEntitySenses().canSee(*target_)) creeper_.setCreeperState(-1);
        else creeper_.setCreeperState(1);
    }

private:
    CreeperEntity& creeper_;
    LivingEntity* target_ = nullptr;
};

}  // namespace mc::entity::ai
