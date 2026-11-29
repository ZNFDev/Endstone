// net.minecraft.entity.ai.goal.FollowSchoolLeaderGoal
#pragma once

#include "entity/passive/fish/AbstractGroupFishEntity.hpp"

namespace mc::entity::ai {

class FollowSchoolLeaderGoal : public Goal {
public:
    explicit FollowSchoolLeaderGoal(AbstractGroupFishEntity& o) : owner_(o) { cooldown_ = nextCooldown(); }
    bool shouldExecute() override {
        if (owner_.isGroupLeader()) return false;
        if (owner_.hasGroupLeader()) return true;
        if (cooldown_ > 0) { --cooldown_; return false; }
        cooldown_ = nextCooldown();
        std::vector<AbstractGroupFishEntity*> list = owner_.nearbyOfSameKind(8.0);
        AbstractGroupFishEntity* leader = &owner_;
        for (AbstractGroupFishEntity* f : list) if (f->canGroupGrow()) { leader = f; break; }
        std::vector<AbstractGroupFishEntity*> loners;
        for (AbstractGroupFishEntity* f : list) if (!f->hasGroupLeader()) loners.push_back(f);
        leader->addGroupMembers(loners);
        return owner_.hasGroupLeader();
    }
    bool shouldContinueExecuting() override { return owner_.hasGroupLeader() && owner_.inRangeOfGroupLeader(); }
    void startExecuting() override { navigateTimer_ = 0; }
    void resetTask() override { owner_.leaveGroup(); }
    void tick() override {
        if (--navigateTimer_ <= 0) { navigateTimer_ = 10; owner_.moveToGroupLeader(); }
    }

private:
    int nextCooldown() { return 200 + owner_.getRNG().nextInt(200) % 20; }
    AbstractGroupFishEntity& owner_;
    int navigateTimer_ = 0, cooldown_ = 0;
};

}  // namespace mc::entity::ai
