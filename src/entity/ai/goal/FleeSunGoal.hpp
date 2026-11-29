// net.minecraft.entity.ai.goal.FleeSunGoal
#pragma once

#include <optional>

#include "entity/CreatureEntity.hpp"
#include "world/World.hpp"

namespace mc::entity::ai {

class FleeSunGoal : public Goal {
public:
    FleeSunGoal(CreatureEntity& c, double speed) : creature_(c), speed_(speed) { setMutexFlags(flags({Flag::Move})); }
    bool shouldExecute() override {
        if (creature_.getAttackTarget()) return false;
        if (!(WorldHooks::isDaytime && WorldHooks::isDaytime())) return false;
        if (!creature_.isBurning()) return false;
        if (!skyLightMax(int(std::floor(creature_.posX)), int(std::floor(creature_.getBoundingBox().minY)), int(std::floor(creature_.posZ)))) return false;
        return !creature_.getItemInSlot(5).empty() ? false : findShelter();
    }
    bool shouldContinueExecuting() override { return !creature_.getNavigator()->noPath(); }
    void startExecuting() override { creature_.getNavigator()->tryMoveToXYZ(x_, y_, z_, speed_); }

protected:
    bool skyLightMax(int x, int y, int z) const { return y >= creature_.world->surfaceHeight(x, z) - 1; }
    bool findShelter() {
        JavaRandom& r = creature_.getRNG();
        const BlockPos p{int(std::floor(creature_.posX)), int(std::floor(creature_.getBoundingBox().minY)), int(std::floor(creature_.posZ))};
        for (int i = 0; i < 10; ++i) {
            const BlockPos q{p.x + r.nextInt(20) - 10, p.y + r.nextInt(6) - 3, p.z + r.nextInt(20) - 10};
            if (!skyLightMax(q.x, q.y, q.z) && creature_.getBlockPathWeight(q) < 0.0f) { x_ = q.x; y_ = q.y; z_ = q.z; return true; }
        }
        return false;
    }
    CreatureEntity& creature_;
    double x_ = 0, y_ = 0, z_ = 0, speed_;
};

}  // namespace mc::entity::ai
