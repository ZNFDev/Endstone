// net.minecraft.entity.ai.goal.LookRandomlyGoal
#pragma once

#include <cmath>

#include "entity/MobEntity.hpp"

namespace mc::entity::ai {

class LookRandomlyGoal : public Goal {
public:
    explicit LookRandomlyGoal(MobEntity& e) : e_(e) { setMutexFlags(flags({Flag::Move, Flag::Look})); }
    bool shouldExecute() override { return e_.getRNG().nextFloat() < 0.02f; }
    bool shouldContinueExecuting() override { return idleTime_ >= 0; }
    void startExecuting() override {
        const double d0 = 6.283185307179586 * e_.getRNG().nextDouble();
        lookX_ = std::cos(d0);
        lookZ_ = std::sin(d0);
        idleTime_ = 20 + e_.getRNG().nextInt(20);
    }
    void tick() override {
        --idleTime_;
        e_.getLookController().setLookPosition(e_.posX + lookX_, e_.posY + double(e_.getEyeHeight()), e_.posZ + lookZ_);
    }

private:
    MobEntity& e_;
    double lookX_ = 0, lookZ_ = 0;
    int idleTime_ = 0;
};

}  // namespace mc::entity::ai
