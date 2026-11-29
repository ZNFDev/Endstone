// net.minecraft.entity.ai.goal.HurtByTargetGoal
#pragma once

#include <typeinfo>

#include "entity/CreatureEntity.hpp"
#include "entity/EntityQuery.hpp"
#include "entity/ai/goal/TargetGoal.hpp"

namespace mc::entity::ai {

class HurtByTargetGoal : public TargetGoal {
public:
    // excluded: attackers that never trigger a reaction (vanilla's Class<?>... varargs)
    explicit HurtByTargetGoal(CreatureEntity& c, std::vector<EntityFilter> excluded = {}) : TargetGoal(c, true), excluded_(std::move(excluded)) {
        setMutexFlags(flags({Flag::Target}));
        predicate_.setLineOfSiteRequired().setUseInvisibilityCheck();
    }
    bool shouldExecute() override {
        const int i = owner_.revengeTimer;
        LivingEntity* l = owner_.getRevengeTarget();
        if (i != revengeTimerOld_ && l) {
            for (const EntityFilter& f : excluded_) if (f(*l)) return false;
            return isSuitableTarget(l, predicate_);
        }
        return false;
    }
    // calls for help from other mobs of the same kind (the optional filter limits which kinds answer)
    HurtByTargetGoal& setCallsForHelp(std::vector<const std::type_info*> onlyTypes = {}) { callsForHelp_ = true; helpTypes_ = std::move(onlyTypes); return *this; }
    void startExecuting() override {
        owner_.setAttackTarget(owner_.getRevengeTarget());
        target_ = owner_.getAttackTarget();
        revengeTimerOld_ = owner_.revengeTimer;
        unseenMemoryTicks_ = 300;
        if (callsForHelp_) alertOthers();
        TargetGoal::startExecuting();
    }

protected:
    void alertOthers() {
        const double d0 = getTargetDistance();
        AxisAlignedBB box(owner_.posX, owner_.posY, owner_.posZ, owner_.posX + 1.0, owner_.posY + 1.0, owner_.posZ + 1.0);
        box = box.grow(d0, 10.0, d0);
        const std::type_info& kind = typeid(owner_);
        for (Entity* e : entitiesWithin(box, [&](const Entity& x) { return typeid(x) == kind; })) {
            MobEntity* m = static_cast<MobEntity*>(e);
            if (m == &owner_ || m->getAttackTarget() || (owner_.getRevengeTarget() && m->isOnSameTeam(*owner_.getRevengeTarget()))) continue;
            if (!helpTypes_.empty()) {
                bool ok = false;
                for (const std::type_info* t : helpTypes_) ok |= (typeid(*m) == *t);
                if (!ok) continue;
            }
            m->setAttackTarget(owner_.getRevengeTarget());
        }
    }
    bool callsForHelp_ = false;
    int revengeTimerOld_ = 0;
    std::vector<EntityFilter> excluded_;
    std::vector<const std::type_info*> helpTypes_;
    EntityPredicate predicate_;
};

}  // namespace mc::entity::ai
