// net.minecraft.entity.ai.goal.AvoidEntityGoal: run from a kind of entity that comes within avoidDistance
#pragma once

#include "entity/EntityQuery.hpp"
#include "entity/ai/RandomPositionGenerator.hpp"

namespace mc::entity::ai {

class AvoidEntityGoal : public Goal {
public:
    // farSpeed is used while the threat is 7+ blocks away, nearSpeed when it is close
    AvoidEntityGoal(CreatureEntity& e, EntityFilter toAvoid, float distance, double farSpeed, double nearSpeed, std::function<bool(const LivingEntity&)> extra = nullptr)
        : entity_(e), toAvoid_(std::move(toAvoid)), avoidDistance_(distance), farSpeed_(farSpeed), nearSpeed_(nearSpeed) {
        setMutexFlags(flags({Flag::Move}));
        pred_.setDistance(double(distance)).setCustomPredicate([extra](const LivingEntity& l) { return !l.isSpectator() && (!extra || extra(l)); });
    }
    bool shouldExecute() override {
        const AxisAlignedBB box = entity_.getBoundingBox().grow(double(avoidDistance_), 3.0, double(avoidDistance_));
        threat_ = closestEntity(toAvoid_, pred_, &entity_, entity_.posX, entity_.posY, entity_.posZ, &box);
        if (!threat_) return false;
        auto v = RandomPositionGenerator::findRandomTargetBlockAwayFrom(entity_, 16, 7, util::Vec3d(threat_->posX, threat_->posY, threat_->posZ));
        if (!v) return false;
        if (threat_->getDistanceSq(v->x, v->y, v->z) < threat_->getDistanceSq(entity_)) return false;
        path_ = entity_.getNavigator()->getPathToXYZ(v->x, v->y, v->z, 0);
        return path_ != nullptr;
    }
    bool shouldContinueExecuting() override { return !entity_.getNavigator()->noPath(); }
    void startExecuting() override { entity_.getNavigator()->setPath(std::move(path_), farSpeed_); }
    void resetTask() override { threat_ = nullptr; }
    void tick() override { entity_.getNavigator()->setSpeed(entity_.getDistanceSq(*threat_) < 49.0 ? nearSpeed_ : farSpeed_); }

private:
    CreatureEntity& entity_;
    EntityFilter toAvoid_;
    float avoidDistance_;
    double farSpeed_, nearSpeed_;
    LivingEntity* threat_ = nullptr;
    std::unique_ptr<pathfinding::Path> path_;
    EntityPredicate pred_;
};

}  // namespace mc::entity::ai
