// net.minecraft.entity.passive.fish.AbstractGroupFishEntity: fish that school behind a leader (cod, salmon, tropical fish)
#pragma once

#include <typeinfo>

#include "entity/passive/fish/AbstractFishEntity.hpp"

namespace mc::entity {

class AbstractGroupFishEntity : public AbstractFishEntity {
public:
    using AbstractFishEntity::AbstractFishEntity;
    int getMaxSpawnedInChunk() const override { return getMaxGroupSize(); }
    virtual int getMaxGroupSize() const { return 8; }
    bool hasGroupLeader() const { return groupLeader_ && groupLeader_->isAlive(); }
    AbstractGroupFishEntity* joinGroup(AbstractGroupFishEntity* leader) { groupLeader_ = leader; ++leader->groupSize_; return leader; }
    void leaveGroup() { if (groupLeader_) --groupLeader_->groupSize_; groupLeader_ = nullptr; }
    bool canGroupGrow() const { return isGroupLeader() && groupSize_ < getMaxGroupSize(); }
    bool isGroupLeader() const { return groupSize_ > 1; }
    bool inRangeOfGroupLeader() const { return getDistanceSq(*groupLeader_) <= 121.0; }
    void moveToGroupLeader() { if (hasGroupLeader()) getNavigator()->tryMoveToEntityLiving(*groupLeader_, 1.0); }
    void addGroupMembers(const std::vector<AbstractGroupFishEntity*>& fish) {
        int room = getMaxGroupSize() - groupSize_;
        for (AbstractGroupFishEntity* f : fish) {
            if (room-- <= 0) break;
            if (f != this) f->joinGroup(this);
        }
    }
    std::vector<AbstractGroupFishEntity*> nearbyOfSameKind(double r) {
        std::vector<AbstractGroupFishEntity*> out;
        const std::type_info& kind = typeid(*this);
        for (Entity* e : Entity::entitiesWithinBox(getBoundingBox().grow(r))) if (typeid(*e) == kind) out.push_back(static_cast<AbstractGroupFishEntity*>(e));
        return out;
    }
    void tick() override {
        AbstractFishEntity::tick();
        if (isGroupLeader() && rand_.nextInt(200) == 1 && nearbyOfSameKind(8.0).size() <= 1) groupSize_ = 1;
    }
    int groupSize() const { return groupSize_; }

protected:
    void registerGoals() override;
    AbstractGroupFishEntity* groupLeader_ = nullptr;
    int groupSize_ = 1;
};

}  // namespace mc::entity

#include "entity/ai/goal/FollowSchoolLeaderGoal.hpp"

namespace mc::entity {
inline void AbstractGroupFishEntity::registerGoals() {
    AbstractFishEntity::registerGoals();
    goalSelector.addGoal(5, std::make_unique<ai::FollowSchoolLeaderGoal>(*this));
}
}  // namespace mc::entity
