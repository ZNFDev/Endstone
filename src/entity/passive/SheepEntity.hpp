// net.minecraft.entity.passive.SheepEntity: fleece colour (weighted random), shearing, eating grass regrows the fleece.
// Not yet: dyeing, colour mixing of the two parents (a lamb takes one parent's colour), sheep jumping animation.
#pragma once

#include "entity/ai/goal/EatGrassGoal.hpp"
#include "entity/passive/CowEntity.hpp"

namespace mc::entity {

class SheepEntity : public AnimalEntity {
public:
    SheepEntity(const EntityType& t, World* w) : AnimalEntity(t, w) {}
    static const EntityType& sheepType() {
        static EntityType t = [] { EntityType e; e.name = "sheep"; e.classification = EntityClassification::Creature; e.size = EntitySize::flexible(0.9f, 1.3f); return e; }();
        return t;
    }
    explicit SheepEntity(World* w) : SheepEntity(sheepType(), w) {}
    static std::string getRandomSheepColor(JavaRandom& r) {
        const int i = r.nextInt(100);
        if (i < 5) return "black";
        if (i < 10) return "gray";
        if (i < 15) return "light_gray";
        if (i < 18) return "brown";
        return r.nextInt(500) == 0 ? "pink" : "white";
    }
    void init() override { AnimalEntity::init(); color = getRandomSheepColor(rand_); }
    float getEyeHeight(Pose, const EntitySize& s) const override { return 0.95f * s.height; }
    std::unique_ptr<AgeableEntity> createChild(AgeableEntity& other) override {
        auto child = spawn<SheepEntity>(world);
        child->color = rand_.nextBoolean() ? color : static_cast<SheepEntity&>(other).color;
        return child;
    }
    void eatGrassBonus() override {
        sheared = false;
        if (isChild()) addGrowth(60);
    }
    bool processInteract(InteractContext& c) override {
        if (c.held && !c.held->empty() && std::string(itemInfo(c.held->id).name) == "shears" && !sheared && !isChild()) {
            sheared = true;
            const int n = 1 + rand_.nextInt(3);
            for (int i = 0; i < n; ++i)
                if (WorldHooks::dropItem) WorldHooks::dropItem(ItemStack{findItem(color + "_wool"), 1}, posX, posY + double(getHeight()) * 1.0, posZ);
            return true;
        }
        return AnimalEntity::processInteract(c);
    }
    std::string getLootTableName() const override { return sheared ? "entities/sheep" : "entities/sheep/" + color; }
    std::string color = "white";
    bool sheared = false;

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(1, std::make_unique<PanicGoal>(*this, 1.25));
        goalSelector.addGoal(2, std::make_unique<BreedGoal>(*this, 1.0));
        goalSelector.addGoal(3, std::make_unique<TemptGoal>(*this, 1.1, std::set<std::string>{"wheat"}, false));
        goalSelector.addGoal(4, std::make_unique<FollowParentGoal>(*this, 1.1));
        goalSelector.addGoal(5, std::make_unique<EatGrassGoal>(*this));
        goalSelector.addGoal(6, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        goalSelector.addGoal(7, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 6.0f));
        goalSelector.addGoal(8, std::make_unique<LookRandomlyGoal>(*this));
    }
    void registerAttributes() override {
        AnimalEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(8.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.23f));
    }
};

}  // namespace mc::entity
