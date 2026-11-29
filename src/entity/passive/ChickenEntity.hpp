// net.minecraft.entity.passive.ChickenEntity: lays an egg every 5 to 10 minutes, flaps its wings in the air, takes no fall damage.
// Not yet: chicken jockeys.
#pragma once

#include "entity/passive/CowEntity.hpp"

namespace mc::entity {

class ChickenEntity : public AnimalEntity {
public:
    ChickenEntity(const EntityType& t, World* w) : AnimalEntity(t, w) { timeUntilNextEgg = rand_.nextInt(6000) + 6000; }
    static const EntityType& chickenType() {
        static EntityType t = [] { EntityType e; e.name = "chicken"; e.classification = EntityClassification::Creature; e.size = EntitySize::flexible(0.4f, 0.7f); return e; }();
        return t;
    }
    explicit ChickenEntity(World* w) : ChickenEntity(chickenType(), w) {}
    float getEyeHeight(Pose, const EntitySize& s) const override { return isChild() ? s.height * 0.85f : s.height * 0.92f; }
    bool isBreedingItem(const ItemStack& s) const override {
        if (s.empty()) return false;
        const std::string n = itemInfo(s.id).name;
        return n == "wheat_seeds" || n == "melon_seeds" || n == "pumpkin_seeds" || n == "beetroot_seeds";
    }
    void fall(float, float) override {}
    std::unique_ptr<AgeableEntity> createChild(AgeableEntity&) override { return spawn<ChickenEntity>(world); }
    void livingTick() override {
        AnimalEntity::livingTick();
        oFlap = wingRotation;
        oFlapSpeed = destPos;
        destPos = float(double(destPos) + double(onGround ? -1 : 4) * 0.3);
        destPos = std::clamp(destPos, 0.0f, 1.0f);
        if (!onGround && wingRotDelta < 1.0f) wingRotDelta = 1.0f;
        wingRotDelta = float(double(wingRotDelta) * 0.9);
        const Vec3d v = getMotion();
        if (!onGround && v.y < 0.0) setMotion(v.mul(1.0, 0.6, 1.0));
        wingRotation += wingRotDelta * 2.0f;
        if (isAlive() && !isChild() && --timeUntilNextEgg <= 0) {
            if (WorldHooks::dropItem) WorldHooks::dropItem(ItemStack{findItem("egg"), 1}, posX, posY + 0.5, posZ);
            timeUntilNextEgg = rand_.nextInt(6000) + 6000;
        }
    }
    float wingRotation = 0, destPos = 0, oFlap = 0, oFlapSpeed = 0, wingRotDelta = 1.0f;
    int timeUntilNextEgg = 6000;

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(1, std::make_unique<PanicGoal>(*this, 1.4));
        goalSelector.addGoal(2, std::make_unique<BreedGoal>(*this, 1.0));
        goalSelector.addGoal(3, std::make_unique<TemptGoal>(*this, 1.0, std::set<std::string>{"wheat_seeds", "melon_seeds", "pumpkin_seeds", "beetroot_seeds"}, false));
        goalSelector.addGoal(4, std::make_unique<FollowParentGoal>(*this, 1.1));
        goalSelector.addGoal(5, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 6.0f));
        goalSelector.addGoal(7, std::make_unique<LookRandomlyGoal>(*this));
    }
    void registerAttributes() override {
        AnimalEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(4.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.25);
    }
};

}  // namespace mc::entity
