// net.minecraft.entity.ai.goal.EatGrassGoal (sheep): lowers the head for 40 ticks, then turns grass into dirt and regrows the fleece
#pragma once

#include "entity/passive/AnimalEntity.hpp"

namespace mc::entity::ai {

class EatGrassGoal : public Goal {
public:
    explicit EatGrassGoal(AnimalEntity& e) : eater_(e) { setMutexFlags(flags({Flag::Move, Flag::Look, Flag::Jump})); }
    bool shouldExecute() override {
        if (eater_.getRNG().nextInt(eater_.isChild() ? 50 : 1000) != 0) return false;
        const BlockPos p{int(std::floor(eater_.posX)), int(std::floor(eater_.posY)), int(std::floor(eater_.posZ))};
        if (stateDesc(eater_.world->getBlock(p.x, p.y, p.z)).name == "grass") return true;
        return eater_.world->getBlock(p.x, p.y - 1, p.z) == findBlock("grass_block");
    }
    void startExecuting() override { timer_ = 40; eater_.getNavigator()->clearPath(); }
    void resetTask() override { timer_ = 0; }
    bool shouldContinueExecuting() override { return timer_ > 0; }
    int getEatingGrassTimer() const { return timer_; }
    void tick() override {
        timer_ = std::max(0, timer_ - 1);
        if (timer_ == 4) {
            const BlockPos p{int(std::floor(eater_.posX)), int(std::floor(eater_.posY)), int(std::floor(eater_.posZ))};
            if (stateDesc(eater_.world->getBlock(p.x, p.y, p.z)).name == "grass") {
                eater_.world->setBlock(p.x, p.y, p.z, BlockId::Air);
                eater_.eatGrassBonus();
            } else if (eater_.world->getBlock(p.x, p.y - 1, p.z) == findBlock("grass_block")) {
                eater_.world->setBlock(p.x, p.y - 1, p.z, findBlock("dirt"));
                eater_.eatGrassBonus();
            }
        }
    }

private:
    AnimalEntity& eater_;
    int timer_ = 0;
};

}  // namespace mc::entity::ai
