// net.minecraft.entity.passive.PigEntity. Not yet: saddles and riding, carrot on a stick, lightning conversion.
#pragma once

#include "entity/passive/CowEntity.hpp"

namespace mc::entity {

class PigEntity : public AnimalEntity {
public:
    PigEntity(const EntityType& t, World* w) : AnimalEntity(t, w) {}
    static const EntityType& pigType() {
        static EntityType t = [] { EntityType e; e.name = "pig"; e.classification = EntityClassification::Creature; e.size = EntitySize::flexible(0.9f, 0.9f); return e; }();
        return t;
    }
    explicit PigEntity(World* w) : PigEntity(pigType(), w) {}
    float getEyeHeight(Pose, const EntitySize& s) const override { return 0.95f * s.height; }
    bool isBreedingItem(const ItemStack& s) const override {
        if (s.empty()) return false;
        const std::string n = itemInfo(s.id).name;
        return n == "carrot" || n == "potato" || n == "beetroot";
    }
    std::unique_ptr<AgeableEntity> createChild(AgeableEntity&) override { return spawn<PigEntity>(world); }

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(1, std::make_unique<PanicGoal>(*this, 1.25));
        goalSelector.addGoal(3, std::make_unique<BreedGoal>(*this, 1.0));
        goalSelector.addGoal(4, std::make_unique<TemptGoal>(*this, 1.2, std::set<std::string>{"carrot_on_a_stick"}, false));
        goalSelector.addGoal(4, std::make_unique<TemptGoal>(*this, 1.2, std::set<std::string>{"carrot", "potato", "beetroot"}, false));
        goalSelector.addGoal(5, std::make_unique<FollowParentGoal>(*this, 1.1));
        goalSelector.addGoal(6, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        goalSelector.addGoal(7, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 6.0f));
        goalSelector.addGoal(8, std::make_unique<LookRandomlyGoal>(*this));
    }
    void registerAttributes() override {
        AnimalEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(10.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.25);
    }
};

}  // namespace mc::entity
