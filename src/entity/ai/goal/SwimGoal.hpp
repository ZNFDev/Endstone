// net.minecraft.entity.ai.goal.SwimGoal
#pragma once

#include "entity/MobEntity.hpp"

namespace mc::entity::ai {

class SwimGoal : public Goal {
public:
    explicit SwimGoal(MobEntity& e) : e_(e) {
        setMutexFlags(flags({Flag::Jump}));
        if (e.getNavigator()) e.getNavigator()->setCanSwim(true);
    }
    bool shouldExecute() override {
        const double d0 = double(e_.getEyeHeight()) < 0.4 ? 0.2 : 0.4;
        return (e_.isInWater() && e_.getSubmergedHeight() > d0) || e_.isInLava();
    }
    void tick() override { if (e_.getRNG().nextFloat() < 0.8f) e_.getJumpController().setJumping(); }

private:
    MobEntity& e_;
};

}  // namespace mc::entity::ai
