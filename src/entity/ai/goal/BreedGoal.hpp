// net.minecraft.entity.ai.goal.BreedGoal: two animals in love walk to each other and make a baby after 3 seconds
#pragma once

#include <typeinfo>

#include "entity/EntityQuery.hpp"
#include "entity/passive/AnimalEntity.hpp"

namespace mc::entity::ai {

class BreedGoal : public Goal {
public:
    BreedGoal(AnimalEntity& a, double speed) : animal_(a), speed_(speed) {
        setMutexFlags(flags({Flag::Move, Flag::Look}));
        pred_.setDistance(8.0).allowInvulnerable().allowFriendlyFire().setLineOfSiteRequired();
    }
    bool shouldExecute() override {
        if (!animal_.isInLove()) return false;
        mate_ = nearbyMate();
        return mate_ != nullptr;
    }
    bool shouldContinueExecuting() override { return mate_->isAlive() && mate_->isInLove() && spawnBabyDelay_ < 60; }
    void resetTask() override { mate_ = nullptr; spawnBabyDelay_ = 0; }
    void tick() override {
        animal_.getLookController().setLookPositionWithEntity(*mate_, 10.0f, float(animal_.getVerticalFaceSpeed()));
        animal_.getNavigator()->tryMoveToEntityLiving(*mate_, speed_);
        ++spawnBabyDelay_;
        if (spawnBabyDelay_ >= 60 && animal_.getDistanceSq(*mate_) < 9.0) spawnBaby();
    }

protected:
    AnimalEntity* nearbyMate() {
        const std::type_info& kind = typeid(animal_);
        double d0 = std::numeric_limits<double>::max();
        AnimalEntity* best = nullptr;
        for (Entity* e : Entity::entitiesWithinBox(animal_.getBoundingBox().grow(8.0))) {
            if (typeid(*e) != kind || !pred_.canTarget(&animal_, *static_cast<LivingEntity*>(e))) continue;
            AnimalEntity* o = static_cast<AnimalEntity*>(e);
            if (animal_.canMateWith(*o) && animal_.getDistanceSq(*o) < d0) { best = o; d0 = animal_.getDistanceSq(*o); }
        }
        return best;
    }
    void spawnBaby() {
        std::unique_ptr<AgeableEntity> child = animal_.createChild(*mate_);
        if (!child) return;
        animal_.setGrowingAge(6000);
        mate_->setGrowingAge(6000);
        animal_.resetInLove();
        mate_->resetInLove();
        child->setGrowingAge(-24000);
        child->setLocationAndAngles(animal_.posX, animal_.posY, animal_.posZ, 0.0f, 0.0f);
        if (WorldHooks::addEntity) WorldHooks::addEntity(std::move(child));
    }
    AnimalEntity& animal_;
    AnimalEntity* mate_ = nullptr;
    int spawnBabyDelay_ = 0;
    double speed_;
    EntityPredicate pred_;
};

}  // namespace mc::entity::ai
