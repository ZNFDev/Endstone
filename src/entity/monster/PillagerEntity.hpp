// net.minecraft.entity.monster.PillagerEntity: a crossbow illager (24 health, speed 0.35, 5 damage, follow range 32). Charges 25 ticks, then fires an arrow at speed 1.6.
// Not yet: raids, banners, multishot / piercing enchants, picking up banners and items.
#pragma once

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "entity/ai/goal/RangedCrossbowAttackGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/monster/AbstractIllagerEntity.hpp"
#include "entity/projectile/AbstractArrowEntity.hpp"

namespace mc::entity {

class PillagerEntity : public AbstractIllagerEntity, public IRangedAttackMob {
public:
    PillagerEntity(const EntityType& t, World* w) : AbstractIllagerEntity(t, w) {}
    static const EntityType& pillagerType() {
        static EntityType t = [] { EntityType e; e.name = "pillager"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.95f); return e; }();
        return t;
    }
    explicit PillagerEntity(World* w) : PillagerEntity(pillagerType(), w) {}
    void init() override { AbstractIllagerEntity::init(); equipment_[0] = ItemStack{findItem("crossbow"), 1}; }
    ArmPose getArmPose() const override {
        if (crossbowCharging) return ArmPose::CrossbowCharge;
        if (isHolding("crossbow")) return isAggressive() ? ArmPose::CrossbowHold : ArmPose::Crossed;
        return isAggressive() ? ArmPose::Attacking : ArmPose::Crossed;
    }
    void attackEntityWithRangedAttack(LivingEntity& target, float) override {
        auto arrow = std::make_unique<AbstractArrowEntity>(AbstractArrowEntity::arrowType(), *this, world);
        arrow->setEnchantmentEffectsFromEntity(*this, 1.0f);
        const double d0 = target.posX - posX, d1 = target.getBoundingBox().minY + double(target.getHeight() / 3.0f) - arrow->posY, d2 = target.posZ - posZ;
        const double d3 = std::sqrt(d0 * d0 + d2 * d2);
        arrow->shoot(d0, d1 + d3 * double(0.2f), d2, 1.6f, float(14 - WorldHooks::difficultyId * 4));
        if (spawnProjectile) spawnProjectile(std::move(arrow));
        else if (WorldHooks::addEntity) WorldHooks::addEntity(std::move(arrow));
    }
    std::function<void(std::unique_ptr<Entity>)> spawnProjectile;

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(3, std::make_unique<RangedCrossbowAttackGoal>(*this, *this, 1.0, 8.0f));
        goalSelector.addGoal(8, std::make_unique<RandomWalkingGoal>(*this, 0.6));
        goalSelector.addGoal(9, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 15.0f, 1.0f));
        goalSelector.addGoal(10, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return dynamic_cast<const MobEntity*>(&e) != nullptr; }, false, 15.0f));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this, std::vector<EntityFilter>{[](const Entity& e) { return dynamic_cast<const AbstractIllagerEntity*>(&e) != nullptr; }}));
        targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.getType().name == "villager" || e.getType().name == "wandering_trader"; }, false, 10, true));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.getType().name == "iron_golem"; }, false, 10, true));
    }
    void registerAttributes() override {
        AbstractIllagerEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.35f));
        getAttribute(attr::MAX_HEALTH)->setBaseValue(24.0);
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(5.0);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(32.0);
    }
};

}  // namespace mc::entity
