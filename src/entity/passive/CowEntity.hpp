// net.minecraft.entity.passive.CowEntity (milking with a bucket)
#pragma once

#include "entity/ai/goal/BreedGoal.hpp"
#include "entity/ai/goal/FollowParentGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/PanicGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/ai/goal/TemptGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"

namespace mc::entity {

class CowEntity : public AnimalEntity {
public:
    CowEntity(const EntityType& t, World* w) : AnimalEntity(t, w) {}
    static const EntityType& cowType() {
        static EntityType t = [] { EntityType e; e.name = "cow"; e.classification = EntityClassification::Creature; e.size = EntitySize::flexible(0.9f, 1.4f); return e; }();
        return t;
    }
    explicit CowEntity(World* w) : CowEntity(cowType(), w) {}
    float getEyeHeight(Pose, const EntitySize& s) const override { return isChild() ? s.height : 1.3f; }
    std::unique_ptr<AgeableEntity> createChild(AgeableEntity&) override { return spawn<CowEntity>(world); }
    bool processInteract(InteractContext& c) override {
        if (c.held && !c.held->empty() && std::string(itemInfo(c.held->id).name) == "bucket" && !isChild()) {
            if (--c.held->count <= 0) *c.held = ItemStack{findItem("milk_bucket"), 1};
            else if (c.giveOrThrow) c.giveOrThrow(ItemStack{findItem("milk_bucket"), 1});
            return true;
        }
        return AnimalEntity::processInteract(c);
    }

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(1, std::make_unique<PanicGoal>(*this, 2.0));
        goalSelector.addGoal(2, std::make_unique<BreedGoal>(*this, 1.0));
        goalSelector.addGoal(3, std::make_unique<TemptGoal>(*this, 1.25, std::set<std::string>{"wheat"}, false));
        goalSelector.addGoal(4, std::make_unique<FollowParentGoal>(*this, 1.25));
        goalSelector.addGoal(5, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 6.0f));
        goalSelector.addGoal(7, std::make_unique<LookRandomlyGoal>(*this));
    }
    void registerAttributes() override {
        AnimalEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(10.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.2f));
    }
};

}  // namespace mc::entity
