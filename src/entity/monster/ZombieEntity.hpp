// net.minecraft.entity.monster.ZombieEntity (core). Ported: goals, attributes, baby speed boost, burning in daylight (a helmet
// protects), setting targets on fire on hard hits, undead type. Not yet: reinforcements, door breaking, village / turtle-egg goals,
// drowning conversion, villager infection, equipment on spawn, baby sizing.
#pragma once

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/ai/goal/ZombieAttackGoal.hpp"
#include "entity/monster/MonsterEntity.hpp"

namespace mc::entity {

class ZombieEntity : public MonsterEntity {
public:
    ZombieEntity(const EntityType& type, World* w) : MonsterEntity(type, w) {}
    static const EntityType& zombieType() {
        static EntityType t = [] { EntityType e; e.name = "zombie"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.95f); return e; }();
        return t;
    }
    explicit ZombieEntity(World* w) : ZombieEntity(zombieType(), w) {}

    CreatureAttribute getCreatureAttribute() const override { return CreatureAttribute::Undead; }
    bool isChild() const override { return child_; }
    void setChild(bool c) {
        child_ = c;
        static const UUID kBaby{0xB9766B5995664402ULL, 0xBC1F2EE2A276D836ULL};
        AttributeInstance* speed = getAttribute(attr::MOVEMENT_SPEED);
        speed->removeModifier(kBaby);
        if (c) speed->applyModifier(std::make_shared<AttributeModifier>(kBaby, "Baby speed boost", 0.5, AttributeModifier::Operation::MultiplyBase));
    }
    float getEyeHeight(Pose, const EntitySize&) const override { return child_ ? 0.93f : 1.74f; }
    virtual bool shouldBurnInDay() const { return true; }
    void livingTick() override {
        if (isAlive()) {
            bool burn = shouldBurnInDay() && isInDaylight();
            if (burn) {
                ItemStack& helmet = getItemInSlot(5);
                if (!helmet.empty()) {  // a helmet shields the head (and wears down in vanilla)
                    burn = false;
                }
                if (burn) setFire(8);
            }
        }
        MonsterEntity::livingTick();
    }
    bool attackEntityAsMob(Entity* target) override {
        const bool hit = MonsterEntity::attackEntityAsMob(target);
        if (hit) {
            const float f = float(WorldHooks::difficultyId) * 0.5f + 0.25f;  // getAdditionalDifficulty on a fresh chunk: scales with difficulty
            if (getItemInSlot(0).empty() && fire_ > 0 && rand_.nextFloat() < f * 0.3f) target->setFire(2 * int(f));
        }
        return hit;
    }

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(8, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
        goalSelector.addGoal(8, std::make_unique<LookRandomlyGoal>(*this));
        applyEntityAI();
    }
    virtual void applyEntityAI() {
        using namespace ai;
        goalSelector.addGoal(2, std::make_unique<ZombieAttackGoal>(*this, 1.0, false));
        goalSelector.addGoal(7, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        auto hurt = std::make_unique<HurtByTargetGoal>(*this);
        targetSelector.addGoal(1, std::move(hurt));
        targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
    }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(35.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.23f));
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(3.0);
        getAttribute(attr::ARMOR)->setBaseValue(2.0);
    }
    bool child_ = false;
};

}  // namespace mc::entity
