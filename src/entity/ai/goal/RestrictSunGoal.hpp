// net.minecraft.entity.ai.goal.RestrictSunGoal
#pragma once

#include "entity/CreatureEntity.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity::ai {

class RestrictSunGoal : public Goal {
public:
    explicit RestrictSunGoal(CreatureEntity& c) : entity_(c) {}
    bool shouldExecute() override {
        return WorldHooks::isDaytime && WorldHooks::isDaytime() && entity_.getItemInSlot(5).empty() && dynamic_cast<pathfinding::GroundPathNavigator*>(entity_.getNavigator());
    }
    void startExecuting() override { static_cast<pathfinding::GroundPathNavigator*>(entity_.getNavigator())->setAvoidSun(true); }
    void resetTask() override { static_cast<pathfinding::GroundPathNavigator*>(entity_.getNavigator())->setAvoidSun(false); }

private:
    CreatureEntity& entity_;
};

}  // namespace mc::entity::ai
