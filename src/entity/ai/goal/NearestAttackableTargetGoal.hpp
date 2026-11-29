// net.minecraft.entity.ai.goal.NearestAttackableTargetGoal
#pragma once

#include "entity/EntityQuery.hpp"
#include "entity/ai/goal/TargetGoal.hpp"

namespace mc::entity::ai {

class NearestAttackableTargetGoal : public TargetGoal {
public:
    // targetType replaces vanilla's Class<T>; targetsPlayers picks World.getClosestPlayer over the class search
    NearestAttackableTargetGoal(MobEntity& mob, EntityFilter targetType, bool targetsPlayers, int chance = 10, bool checkSight = true, bool nearbyOnly = false,
                                std::function<bool(const LivingEntity&)> custom = nullptr)
        : TargetGoal(mob, checkSight, nearbyOnly), targetType_(std::move(targetType)), targetsPlayers_(targetsPlayers), chance_(chance) {
        setMutexFlags(flags({Flag::Target}));
        predicate_.setDistance(getTargetDistance()).setCustomPredicate(std::move(custom));
    }
    bool shouldExecute() override {
        if (chance_ > 0 && owner_.getRNG().nextInt(chance_) != 0) return false;
        findNearestTarget();
        return nearest_ != nullptr;
    }
    void startExecuting() override { owner_.setAttackTarget(nearest_); TargetGoal::startExecuting(); }

protected:
    AxisAlignedBB getTargetableArea(double d) const { return owner_.getBoundingBox().grow(d, 4.0, d); }
    void findNearestTarget() {
        const double y = owner_.posY + double(owner_.getEyeHeight());
        if (targetsPlayers_) nearest_ = closestPlayer(predicate_, &owner_, owner_.posX, y, owner_.posZ);
        else {
            const AxisAlignedBB box = getTargetableArea(getTargetDistance());
            nearest_ = closestEntity(targetType_, predicate_, &owner_, owner_.posX, y, owner_.posZ, &box);
        }
    }
    EntityFilter targetType_;
    bool targetsPlayers_;
    int chance_;
    LivingEntity* nearest_ = nullptr;
    EntityPredicate predicate_;
};

}  // namespace mc::entity::ai
