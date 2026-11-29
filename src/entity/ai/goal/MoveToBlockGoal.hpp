// net.minecraft.entity.ai.goal.MoveToBlockGoal: search the surroundings for a block that satisfies shouldMoveTo, walk there and stay a while
#pragma once

#include "entity/CreatureEntity.hpp"

namespace mc::entity::ai {

class MoveToBlockGoal : public Goal {
public:
    MoveToBlockGoal(CreatureEntity& c, double speed, int length, int p5 = 1) : movementSpeed(speed), creature_(c), searchLength_(length), field203113_(p5) {
        setMutexFlags(flags({Flag::Move, Flag::Jump}));
    }
    bool shouldExecute() override {
        if (runDelay_ > 0) { --runDelay_; return false; }
        runDelay_ = getRunDelay();
        return searchForDestination();
    }
    bool shouldContinueExecuting() override { return timeoutCounter_ >= -maxStayTicks_ && timeoutCounter_ <= 1200 && shouldMoveTo(destination_); }
    void startExecuting() override {
        moveToDestination();
        timeoutCounter_ = 0;
        maxStayTicks_ = creature_.getRNG().nextInt(creature_.getRNG().nextInt(1200) + 1200) + 1200;
    }
    void tick() override {
        const double a = destination_.x + 0.5 - creature_.posX, b = destination_.y + 1.5 - creature_.posY, c = destination_.z + 0.5 - creature_.posZ;
        if (!(a * a + b * b + c * c < getTargetDistanceSq() * getTargetDistanceSq())) {
            isAboveDestination_ = false;
            ++timeoutCounter_;
            if (shouldMove()) moveToDestination();
        } else {
            isAboveDestination_ = true;
            --timeoutCounter_;
        }
    }
    virtual double getTargetDistanceSq() const { return 1.0; }
    virtual bool shouldMove() const { return timeoutCounter_ % 40 == 0; }
    const double movementSpeed;

protected:
    virtual int getRunDelay() { return 200 + creature_.getRNG().nextInt(200); }
    virtual void moveToDestination() { creature_.getNavigator()->tryMoveToXYZ(double(float(destination_.x)) + 0.5, double(destination_.y + 1), double(float(destination_.z)) + 0.5, movementSpeed); }
    bool getIsAboveDestination() const { return isAboveDestination_; }
    virtual bool shouldMoveTo(const BlockPos& pos) = 0;
    bool searchForDestination() {
        const int i = searchLength_, j = field203113_;
        const BlockPos here{int(std::floor(creature_.posX)), int(std::floor(creature_.posY)), int(std::floor(creature_.posZ))};
        for (int k = field203112_; k <= j; k = k > 0 ? -k : 1 - k)
            for (int l = 0; l < i; ++l)
                for (int i1 = 0; i1 <= l; i1 = i1 > 0 ? -i1 : 1 - i1)
                    for (int j1 = (i1 < l && i1 > -l) ? l : 0; j1 <= l; j1 = j1 > 0 ? -j1 : 1 - j1) {
                        const BlockPos p{here.x + i1, here.y + k - 1, here.z + j1};
                        if (creature_.isWithinHomeDistanceFromPosition(p) && shouldMoveTo(p)) { destination_ = p; return true; }
                    }
        return false;
    }
    CreatureEntity& creature_;
    int runDelay_ = 0, timeoutCounter_ = 0, maxStayTicks_ = 0, field203112_ = 0;
    BlockPos destination_{};

private:
    bool isAboveDestination_ = false;
    int searchLength_, field203113_;
};

}  // namespace mc::entity::ai
