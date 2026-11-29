// net.minecraft.entity.ai.goal.WaterAvoidingRandomWalkingGoal
#pragma once

#include "entity/ai/goal/RandomWalkingGoal.hpp"

namespace mc::entity::ai {

class WaterAvoidingRandomWalkingGoal : public RandomWalkingGoal {
public:
    WaterAvoidingRandomWalkingGoal(CreatureEntity& c, double speed, float probability = 0.001f) : RandomWalkingGoal(c, speed), probability_(probability) {}

protected:
    std::optional<util::Vec3d> getPosition() override {
        if (creature_.isInWater()) {
            auto v = RandomPositionGenerator::getLandPos(creature_, 15, 7);
            return v ? v : RandomWalkingGoal::getPosition();
        }
        return creature_.getRNG().nextFloat() >= probability_ ? RandomPositionGenerator::getLandPos(creature_, 10, 7) : RandomWalkingGoal::getPosition();
    }
    float probability_;
};

}  // namespace mc::entity::ai
