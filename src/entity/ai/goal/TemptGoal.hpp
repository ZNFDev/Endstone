// net.minecraft.entity.ai.goal.TemptGoal: follow a player holding one of the tempting items
#pragma once

#include <set>

#include "entity/EntityQuery.hpp"
#include "entity/CreatureEntity.hpp"

namespace mc::entity::ai {

class TemptGoal : public Goal {
public:
    TemptGoal(CreatureEntity& c, double speed, std::set<std::string> items, bool scaredByMovement)
        : creature_(c), speed_(speed), items_(std::move(items)), scared_(scaredByMovement) {
        setMutexFlags(flags({Flag::Move, Flag::Look}));
        pred_.setDistance(10.0).allowInvulnerable().allowFriendlyFire().setSkipAttackChecks().setLineOfSiteRequired();
    }
    bool shouldExecute() override {
        if (delay_ > 0) { --delay_; return false; }
        player_ = closestPlayer(pred_, &creature_, creature_.posX, creature_.posY + double(creature_.getEyeHeight()), creature_.posZ);
        if (!player_) return false;
        return isTempting(player_->getItemInSlot(0)) || isTempting(player_->getItemInSlot(1));
    }
    bool shouldContinueExecuting() override {
        if (scared_) {
            if (creature_.getDistanceSq(*player_) < 36.0) {
                if (player_->getDistanceSq(tx_, ty_, tz_) > 0.010000000000000002) return false;
                if (std::fabs(double(player_->rotationPitch) - pitch_) > 5.0 || std::fabs(double(player_->rotationYaw) - yaw_) > 5.0) return false;
            } else {
                tx_ = player_->posX; ty_ = player_->posY; tz_ = player_->posZ;
            }
            pitch_ = double(player_->rotationPitch);
            yaw_ = double(player_->rotationYaw);
        }
        return shouldExecute();
    }
    void startExecuting() override { tx_ = player_->posX; ty_ = player_->posY; tz_ = player_->posZ; running_ = true; }
    void resetTask() override { player_ = nullptr; creature_.getNavigator()->clearPath(); delay_ = 100; running_ = false; }
    void tick() override {
        creature_.getLookController().setLookPositionWithEntity(*player_, float(creature_.getHorizontalFaceSpeed() + 20), float(creature_.getVerticalFaceSpeed()));
        if (creature_.getDistanceSq(*player_) < 6.25) creature_.getNavigator()->clearPath();
        else creature_.getNavigator()->tryMoveToEntityLiving(*player_, speed_);
    }
    bool isRunning() const { return running_; }

protected:
    bool isTempting(const ItemStack& s) const { return !s.empty() && items_.count(itemInfo(s.id).name) != 0; }
    CreatureEntity& creature_;
    double speed_, tx_ = 0, ty_ = 0, tz_ = 0, pitch_ = 0, yaw_ = 0;
    LivingEntity* player_ = nullptr;
    int delay_ = 0;
    bool running_ = false;
    std::set<std::string> items_;
    bool scared_;
    EntityPredicate pred_;
};

}  // namespace mc::entity::ai
