// net.minecraft.entity.ai.goal.MoveTowardsRestrictionGoal
#pragma once

#include "entity/CreatureEntity.hpp"
#include "entity/ai/RandomPositionGenerator.hpp"

namespace mc::entity::ai {

class MoveTowardsRestrictionGoal : public Goal {
public:
    MoveTowardsRestrictionGoal(CreatureEntity& c, double speed) : creature_(c), speed_(speed) { setMutexFlags(flags({Flag::Move})); }
    bool shouldExecute() override {
        if (creature_.isWithinHomeDistanceCurrentPosition()) return false;
        const BlockPos& h = creature_.getHomePosition();
        auto v = RandomPositionGenerator::findRandomTargetBlockTowards(creature_, 16, 7, util::Vec3d(h.x, h.y, h.z));
        if (!v) return false;
        x_ = v->x; y_ = v->y; z_ = v->z;
        return true;
    }
    bool shouldContinueExecuting() override { return !creature_.getNavigator()->noPath(); }
    void startExecuting() override { creature_.getNavigator()->tryMoveToXYZ(x_, y_, z_, speed_); }

private:
    CreatureEntity& creature_;
    double x_ = 0, y_ = 0, z_ = 0, speed_;
};

}  // namespace mc::entity::ai
