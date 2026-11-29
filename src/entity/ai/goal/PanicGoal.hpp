// net.minecraft.entity.ai.goal.PanicGoal: run when hurt or burning (towards water if any is near)
#pragma once

#include "entity/CreatureEntity.hpp"
#include "entity/ai/RandomPositionGenerator.hpp"
#include "world/World.hpp"

namespace mc::entity::ai {

class PanicGoal : public Goal {
public:
    PanicGoal(CreatureEntity& c, double speed) : creature_(c), speed_(speed) { setMutexFlags(flags({Flag::Move})); }
    bool shouldExecute() override {
        if (!creature_.getRevengeTarget() && !creature_.isBurning()) return false;
        if (creature_.isBurning()) {
            if (auto p = nearestWater(5, 4)) { x_ = p->x; y_ = p->y; z_ = p->z; return true; }
        }
        return findRandomPosition();
    }
    bool shouldContinueExecuting() override { return !creature_.getNavigator()->noPath(); }
    void startExecuting() override { creature_.getNavigator()->tryMoveToXYZ(x_, y_, z_, speed_); }

protected:
    bool findRandomPosition() {
        auto v = RandomPositionGenerator::findRandomTarget(creature_, 5, 4);
        if (!v) return false;
        x_ = v->x; y_ = v->y; z_ = v->z;
        return true;
    }
    std::optional<BlockPos> nearestWater(int h, int v) {
        const int i = int(std::floor(creature_.posX)), j = int(std::floor(creature_.posY)), k = int(std::floor(creature_.posZ));
        float f = float(h * h * v * 2);
        std::optional<BlockPos> best;
        for (int l = i - h; l <= i + h; ++l)
            for (int i1 = j - v; i1 <= j + v; ++i1)
                for (int j1 = k - h; j1 <= k + h; ++j1)
                    if (fluidState(creature_.world->getBlock(l, i1, j1)).type == FluidType::Water) {
                        const float f1 = float((l - i) * (l - i) + (i1 - j) * (i1 - j) + (j1 - k) * (j1 - k));
                        if (f1 < f) { f = f1; best = BlockPos{l, i1, j1}; }
                    }
        return best;
    }
    CreatureEntity& creature_;
    double x_ = 0, y_ = 0, z_ = 0, speed_;
};

}  // namespace mc::entity::ai
