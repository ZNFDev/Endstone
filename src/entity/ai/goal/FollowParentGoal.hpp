// net.minecraft.entity.ai.goal.FollowParentGoal: babies follow the nearest adult of their kind
#pragma once

#include <typeinfo>

#include "entity/passive/AnimalEntity.hpp"

namespace mc::entity::ai {

class FollowParentGoal : public Goal {
public:
    FollowParentGoal(AnimalEntity& a, double speed) : animal_(a), speed_(speed) {}
    bool shouldExecute() override {
        if (animal_.getGrowingAge() >= 0) return false;
        const std::type_info& kind = typeid(animal_);
        AnimalEntity* best = nullptr;
        double d0 = std::numeric_limits<double>::max();
        for (Entity* e : Entity::entitiesWithinBox(animal_.getBoundingBox().grow(8.0, 4.0, 8.0))) {
            if (typeid(*e) != kind) continue;
            AnimalEntity* o = static_cast<AnimalEntity*>(e);
            if (o->getGrowingAge() >= 0) {
                const double d1 = animal_.getDistanceSq(*o);
                if (!(d1 > d0)) { d0 = d1; best = o; }
            }
        }
        if (!best || d0 < 9.0) return false;
        parent_ = best;
        return true;
    }
    bool shouldContinueExecuting() override {
        if (animal_.getGrowingAge() >= 0 || !parent_->isAlive()) return false;
        const double d0 = animal_.getDistanceSq(*parent_);
        return !(d0 < 9.0) && !(d0 > 256.0);
    }
    void startExecuting() override { delay_ = 0; }
    void resetTask() override { parent_ = nullptr; }
    void tick() override {
        if (--delay_ <= 0) {
            delay_ = 10;
            animal_.getNavigator()->tryMoveToEntityLiving(*parent_, speed_);
        }
    }

private:
    AnimalEntity& animal_;
    AnimalEntity* parent_ = nullptr;
    double speed_;
    int delay_ = 0;
};

}  // namespace mc::entity::ai
