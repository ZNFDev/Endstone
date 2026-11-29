// net.minecraft.entity.ai.goal.RandomSwimmingGoal: like random walking, but the target must be water
#pragma once

#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "world/World.hpp"

namespace mc::entity::ai {

class RandomSwimmingGoal : public RandomWalkingGoal {
public:
    RandomSwimmingGoal(CreatureEntity& c, double speed, int chance) : RandomWalkingGoal(c, speed, chance) {}

protected:
    std::optional<util::Vec3d> getPosition() override {
        std::optional<util::Vec3d> v = RandomPositionGenerator::findRandomTarget(creature_, 10, 7);
        for (int i = 0; v && fluidState(creature_.world->getBlock(int(std::floor(v->x)), int(std::floor(v->y)), int(std::floor(v->z)))).type != FluidType::Water && i++ < 10;)
            v = RandomPositionGenerator::findRandomTarget(creature_, 10, 7);  // allowsMovement(WATER): the cell must hold water
        return v;
    }
};

}  // namespace mc::entity::ai
