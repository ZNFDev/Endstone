// net.minecraft.entity.monster.AbstractSkeletonEntity + SkeletonEntity. Ported: goals (sun avoidance, wandering, looking, targeting), the
// bow-or-melee combat task, arrows with spread by difficulty, burning in daylight, undead type, 1.74 eye height, 0.25 speed.
// Not yet: wolf avoidance (no wolves), turtle / iron golem targets, equipment on spawn, skull drops, tipped arrows.
#pragma once

#include "entity/ai/goal/FleeSunGoal.hpp"
#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MeleeAttackGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/RangedBowAttackGoal.hpp"
#include "entity/ai/goal/RestrictSunGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/monster/MonsterEntity.hpp"
#include "entity/projectile/AbstractArrowEntity.hpp"

namespace mc::entity {

class AbstractSkeletonEntity : public MonsterEntity, public IRangedAttackMob {
public:
    AbstractSkeletonEntity(const EntityType& type, World* w) : MonsterEntity(type, w) {}
    CreatureAttribute getCreatureAttribute() const override { return CreatureAttribute::Undead; }
    float getEyeHeight(Pose, const EntitySize&) const override { return 1.74f; }

    void init() override {
        MonsterEntity::init();
        aiArrowAttack_ = new ai::RangedBowAttackGoal(*this, *this, 1.0, 20, 15.0f);
        aiAttackOnCollide_ = new SkeletonMelee(*this);
        arrowGoalOwned_.reset(aiArrowAttack_);
        meleeGoalOwned_.reset(aiAttackOnCollide_);
        setCombatTask();
    }
    // chooses the bow goal when a bow is held, the melee goal otherwise (also called whenever the main hand changes)
    void setCombatTask() {
        if (!world) return;
        removeCombatGoal(aiAttackOnCollide_);
        removeCombatGoal(aiArrowAttack_);
        if (isHolding("bow")) {
            aiArrowAttack_->setAttackCooldown(WorldHooks::difficultyId != 3 ? 40 : 20);
            addCombatGoal(aiArrowAttack_);
        } else {
            addCombatGoal(aiAttackOnCollide_);
        }
    }
    void setHeldItem(const ItemStack& s) { equipment_[0] = s; setCombatTask(); }
    void livingTick() override {
        bool burn = isInDaylight();
        if (burn) {
            if (!getItemInSlot(5).empty()) burn = false;
            if (burn) setFire(8);
        }
        MonsterEntity::livingTick();
    }
    void attackEntityWithRangedAttack(LivingEntity& target, float distanceFactor) override {
        auto arrow = std::make_unique<AbstractArrowEntity>(AbstractArrowEntity::arrowType(), *this, world);
        arrow->setEnchantmentEffectsFromEntity(*this, distanceFactor);
        modifyArrow(*arrow);
        const double d0 = target.posX - posX;
        const double d1 = target.getBoundingBox().minY + double(target.getHeight() / 3.0f) - arrow->posY;
        const double d2 = target.posZ - posZ;
        const double d3 = std::sqrt(d0 * d0 + d2 * d2);
        arrow->shoot(d0, d1 + d3 * double(0.2f), d2, 1.6f, float(14 - WorldHooks::difficultyId * 4));
        if (spawnProjectile) spawnProjectile(std::move(arrow));
    }
    // the game takes ownership of spawned projectiles (set by whoever manages the entity list)
    std::function<void(std::unique_ptr<Entity>)> spawnProjectile;

protected:
    virtual void modifyArrow(AbstractArrowEntity&) {}  // AbstractSkeletonEntity.getArrow: strays tip their arrows
    struct SkeletonMelee : ai::MeleeAttackGoal {
        explicit SkeletonMelee(AbstractSkeletonEntity& s) : MeleeAttackGoal(s, 1.2, false), sk(s) {}
        void resetTask() override { MeleeAttackGoal::resetTask(); sk.setAggroed(false); }
        void startExecuting() override { MeleeAttackGoal::startExecuting(); sk.setAggroed(true); }
        AbstractSkeletonEntity& sk;
    };
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(2, std::make_unique<RestrictSunGoal>(*this));
        goalSelector.addGoal(3, std::make_unique<FleeSunGoal>(*this, 1.0));
        goalSelector.addGoal(5, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
        goalSelector.addGoal(6, std::make_unique<LookRandomlyGoal>(*this));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this));
        targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
    }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.25);
    }

private:
    // the two combat goals are owned here (vanilla keeps them as fields and re-adds them), the selector holds them non-owning
    void addCombatGoal(ai::Goal* g) { goalSelector.addGoalRef(4, g); }
    void removeCombatGoal(ai::Goal* g) { goalSelector.removeGoal(g); }
    ai::RangedBowAttackGoal* aiArrowAttack_ = nullptr;
    ai::MeleeAttackGoal* aiAttackOnCollide_ = nullptr;
    std::unique_ptr<ai::Goal> arrowGoalOwned_, meleeGoalOwned_;
};

class SkeletonEntity : public AbstractSkeletonEntity {
public:
    SkeletonEntity(const EntityType& type, World* w) : AbstractSkeletonEntity(type, w) {}
    static const EntityType& skeletonType() {
        static EntityType t = [] { EntityType e; e.name = "skeleton"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.99f); return e; }();
        return t;
    }
    explicit SkeletonEntity(World* w) : AbstractSkeletonEntity(skeletonType(), w) {}
};

}  // namespace mc::entity
