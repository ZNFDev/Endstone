// net.minecraft.entity.ai.goal.ZombieAttackGoal: melee, plus raising the arms a moment before the hit
#pragma once

#include "entity/ai/goal/MeleeAttackGoal.hpp"

namespace mc::entity::ai {

class ZombieAttackGoal : public MeleeAttackGoal {
public:
    ZombieAttackGoal(CreatureEntity& z, double speed, bool longMemory) : MeleeAttackGoal(z, speed, longMemory), zombie_(z) {}
    void startExecuting() override { MeleeAttackGoal::startExecuting(); raiseArmTicks_ = 0; }
    void resetTask() override { MeleeAttackGoal::resetTask(); zombie_.setAggroed(false); }
    void tick() override {
        MeleeAttackGoal::tick();
        ++raiseArmTicks_;
        zombie_.setAggroed(raiseArmTicks_ >= 5 && attackTick_ < 10);
    }

private:
    CreatureEntity& zombie_;
    int raiseArmTicks_ = 0;
};

}  // namespace mc::entity::ai
