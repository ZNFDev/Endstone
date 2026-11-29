// net.minecraft.entity.ai.goal.RandomWalkingGoal
#pragma once

#include <optional>

#include "entity/CreatureEntity.hpp"
#include "entity/ai/RandomPositionGenerator.hpp"

namespace mc::entity::ai {

class RandomWalkingGoal : public Goal {
public:
    RandomWalkingGoal(CreatureEntity& c, double speed, int chance = 120) : creature_(c), speed_(speed), executionChance_(chance) { setMutexFlags(flags({Flag::Move})); }
    bool shouldExecute() override {
        if (creature_.isBeingRidden()) return false;
        if (!mustUpdate_) {
            if (creature_.idleTime >= 100) return false;
            if (creature_.getRNG().nextInt(executionChance_) != 0) return false;
        }
        std::optional<util::Vec3d> v = getPosition();
        if (!v) return false;
        x_ = v->x; y_ = v->y; z_ = v->z;
        mustUpdate_ = false;
        return true;
    }
    bool shouldContinueExecuting() override { return !creature_.getNavigator()->noPath(); }
    void startExecuting() override { creature_.getNavigator()->tryMoveToXYZ(x_, y_, z_, speed_); }
    void makeUpdate() { mustUpdate_ = true; }
    void setExecutionChance(int c) { executionChance_ = c; }

protected:
    virtual std::optional<util::Vec3d> getPosition() { return RandomPositionGenerator::findRandomTarget(creature_, 10, 7); }
    CreatureEntity& creature_;
    double x_ = 0, y_ = 0, z_ = 0, speed_;
    int executionChance_;
    bool mustUpdate_ = false;
};

}  // namespace mc::entity::ai
