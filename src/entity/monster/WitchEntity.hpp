// net.minecraft.entity.monster.WitchEntity: throws harming / slowness / poison / weakness potions at its target, drinks healing, swiftness,
// fire resistance or water breathing when it needs them (taking 32 ticks and a speed penalty), takes 15% magic damage and none from itself.
// Not yet: the raid logic (it is not an AbstractRaiderEntity here), the held potion item showing in its hand, particles.
#pragma once

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/RangedAttackGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/monster/MonsterEntity.hpp"
#include "entity/projectile/PotionEntity.hpp"

namespace mc::entity {

class WitchEntity : public MonsterEntity, public IRangedAttackMob {
public:
    WitchEntity(const EntityType& t, World* w) : MonsterEntity(t, w) {}
    static const EntityType& witchType() {
        static EntityType t = [] { EntityType e; e.name = "witch"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.95f); return e; }();
        return t;
    }
    explicit WitchEntity(World* w) : WitchEntity(witchType(), w) {}
    float getEyeHeight(Pose, const EntitySize&) const override { return 1.62f; }
    bool isDrinkingPotion() const { return drinking_; }
    std::function<void(std::unique_ptr<Entity>)> spawnProjectile;  // set by whoever owns the entity list (defaults to WorldHooks::addEntity)

    void livingTick() override {
        static const UUID kId{0x5CD17E52A79A43D3ULL, 0xA52990FD90FDE04BULL};
        if (isAlive()) {
            if (drinking_) {
                if (potionUseTimer_-- <= 0) {
                    drinking_ = false;
                    if (heldPotion_) for (const potion::EffectInstance& e : heldPotion_->effects) addPotionEffect(e);
                    heldPotion_ = nullptr;
                    equipment_[0] = ItemStack{};
                    getAttribute(attr::MOVEMENT_SPEED)->removeModifier(kId);
                }
            } else {
                const potion::Potion* p = nullptr;
                if (rand_.nextFloat() < 0.15f && areEyesInFluid(FluidType::Water) && !isPotionActive(potion::Effects::WATER_BREATHING)) p = &potion::Potions::WATER_BREATHING();
                else if (rand_.nextFloat() < 0.15f && (isBurning() || (lastDamageSource && lastDamageSource->isFireDamage())) && !isPotionActive(potion::Effects::FIRE_RESISTANCE)) p = &potion::Potions::FIRE_RESISTANCE();
                else if (rand_.nextFloat() < 0.05f && getHealth() < getMaxHealth()) p = &potion::Potions::HEALING();
                else if (rand_.nextFloat() < 0.5f && getAttackTarget() && !isPotionActive(potion::Effects::SPEED) && getAttackTarget()->getDistanceSq(*this) > 121.0) p = &potion::Potions::SWIFTNESS();
                if (p) {
                    heldPotion_ = p;
                    equipment_[0] = ItemStack{findItem("potion"), 1};
                    potionUseTimer_ = 32;  // ItemStack.getUseDuration of a potion
                    drinking_ = true;
                    AttributeInstance* speed = getAttribute(attr::MOVEMENT_SPEED);
                    speed->removeModifier(kId);
                    speed->applyModifier(std::make_shared<AttributeModifier>(kId, "Drinking speed penalty", -0.25, AttributeModifier::Operation::Addition));
                }
            }
        }
        MonsterEntity::livingTick();
    }
    void attackEntityWithRangedAttack(LivingEntity& target, float) override {
        if (drinking_) return;
        const Vec3d v = target.getMotion();
        const double d0 = target.posX + v.x - posX, d1 = target.posY + double(target.getEyeHeight()) - double(1.1f) - posY, d2 = target.posZ + v.z - posZ;
        const float f = std::sqrt(float(d0 * d0 + d2 * d2));
        const potion::Potion* p = &potion::Potions::HARMING();
        if (f >= 8.0f && !target.isPotionActive(potion::Effects::SLOWNESS)) p = &potion::Potions::SLOWNESS();
        else if (target.getHealth() >= 8.0f && !target.isPotionActive(potion::Effects::POISON)) p = &potion::Potions::POISON();
        else if (f <= 3.0f && !target.isPotionActive(potion::Effects::WEAKNESS) && rand_.nextFloat() < 0.25f) p = &potion::Potions::WEAKNESS();
        auto pe = std::make_unique<PotionEntity>(world, *this);
        pe->setPotion(*p);
        pe->rotationPitch -= -20.0f;
        pe->shoot(d0, d1 + double(f * 0.2f), d2, 0.75f, 8.0f);
        if (spawnProjectile) spawnProjectile(std::move(pe));
        else if (WorldHooks::addEntity) WorldHooks::addEntity(std::move(pe));
    }

protected:
    float applyPotionDamageCalculations(const DamageSource& s, float d) override {
        d = MonsterEntity::applyPotionDamageCalculations(s, d);
        if (s.getTrueSource() == this) d = 0.0f;
        if (s.isMagicDamage()) d = float(double(d) * 0.15);
        return d;
    }
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(1, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(2, std::make_unique<RangedAttackGoal>(*this, *this, 1.0, 60, 10.0f));
        goalSelector.addGoal(2, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        goalSelector.addGoal(3, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
        goalSelector.addGoal(3, std::make_unique<LookRandomlyGoal>(*this));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
    }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(26.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.25);
    }

private:
    bool drinking_ = false;
    int potionUseTimer_ = 0;
    const potion::Potion* heldPotion_ = nullptr;
};

}  // namespace mc::entity
