// net.minecraft.entity.AgeableEntity: growing age counts up from a negative value for babies; 0 means adult.
#pragma once

#include "entity/CreatureEntity.hpp"

namespace mc::entity {

class AgeableEntity : public CreatureEntity {
public:
    using CreatureEntity::CreatureEntity;
    virtual std::unique_ptr<AgeableEntity> createChild(AgeableEntity& other) = 0;
    int getGrowingAge() const { return growingAge_; }
    void setGrowingAge(int age) {
        const int i = growingAge_;
        growingAge_ = age;
        if ((i < 0 && age >= 0) || (i >= 0 && age < 0)) onGrowingAdult();
    }
    void ageUp(int growthSeconds, bool updateForcedAge) {
        int i = getGrowingAge();
        const int j = i;
        i += growthSeconds * 20;
        if (i > 0) i = 0;
        const int k = i - j;
        setGrowingAge(i);
        if (updateForcedAge) {
            forcedAge_ += k;
            if (forcedAgeTimer_ == 0) forcedAgeTimer_ = 40;
        }
        if (getGrowingAge() == 0) setGrowingAge(forcedAge_);
    }
    void addGrowth(int growth) { ageUp(growth, false); }
    bool isChild() const override { return getGrowingAge() < 0; }
    void livingTick() override {
        CreatureEntity::livingTick();
        if (isAlive()) {
            int i = getGrowingAge();
            if (i < 0) setGrowingAge(++i);
            else if (i > 0) setGrowingAge(--i);
        }
    }

protected:
    virtual void onGrowingAdult() {}
    int growingAge_ = 0, forcedAge_ = 0, forcedAgeTimer_ = 0;
};

}  // namespace mc::entity
