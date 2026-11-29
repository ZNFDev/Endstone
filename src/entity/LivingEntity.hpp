// net.minecraft.entity.LivingEntity (part 1): attributes, health, the hurt / knockback / death flow, armour maths, fall damage,
// breathing, jumping and travel (ground, water, lava, ladders). Not yet ported: potion effects, enchantment modifiers, elytra,
// shields, totems, sleeping, equipment slots beyond storage, the combat tracker, sounds and particles.
#pragma once

#include <array>
#include <map>

#include "entity/Entity.hpp"
#include "entity/ai/attributes/Attributes.hpp"
#include "potion/Effects.hpp"
#include "world/Survival.hpp"

namespace mc::entity {

class LivingEntity : public Entity {
public:
    LivingEntity(const EntityType& type, World* world);
    bool isLivingEntity() const override { return true; }
    // C++ constructors cannot dispatch to subclass overrides, so every concrete entity is finished with init() (see spawn<T>() below):
    // registerAttributes() chain, then full health. MobEntity::init() additionally registers goals.
    virtual void init() { registerAttributes(); setHealth(getMaxHealth()); }

    // attributes + health
    AttributeInstance* getAttribute(const Attribute& a) { return attributes_.instance(a); }
    AttributeMap& getAttributes() { return attributes_; }
    float getMaxHealth() { return static_cast<float>(getAttribute(attr::MAX_HEALTH)->value()); }
    float getHealth() const { return health_; }
    void setHealth(float h) { health_ = std::clamp(h, 0.0f, const_cast<LivingEntity*>(this)->getMaxHealth()); }
    void heal(float amount) { const float f = getHealth(); if (f > 0.0f) setHealth(f + amount); }
    float getAbsorptionAmount() const { return absorption_; }
    void setAbsorptionAmount(float a) { absorption_ = std::max(a, 0.0f); }
    bool isAlive() const override { return !removed && getHealth() > 0.0f; }
    bool canBeCollidedWith() const override { return !removed; }
    // item use (drawing a bow): the hand is active from setActiveHand until resetActiveHand
    void setActiveHand() { if (!handActive_) { handActive_ = true; itemInUseTicks_ = 0; } }
    void resetActiveHand() { handActive_ = false; itemInUseTicks_ = 0; }
    bool isHandActive() const { return handActive_; }
    int getItemInUseMaxCount() const { return itemInUseTicks_; }
    bool isHolding(const std::string& itemName) const { const ItemStack& s = equipment_[0]; return !s.empty() && itemInfo(s.id).name == itemName; }
    int getTotalArmorValue() { return int(std::floor(getAttribute(attr::ARMOR)->value())); }
    virtual CreatureAttribute getCreatureAttribute() const { return CreatureAttribute::Undefined; }
    virtual bool canBreatheUnderwater() const { return getCreatureAttribute() == CreatureAttribute::Undead; }
    virtual bool isChild() const { return false; }

    // combat
    bool attackEntityFrom(const DamageSource& source, float amount) override;
    virtual void knockBack(Entity* attacker, float strength, double xRatio, double zRatio);
    virtual void onDeath(const DamageSource& cause);
    virtual bool attackEntityAsMob(Entity* target) { lastAttackedEntity = target; return false; }
    void setRevengeTarget(LivingEntity* t);
    LivingEntity* getRevengeTarget() const { return revengeTarget; }
    void fall(float distance, float damageMultiplier) override;
    static float damageAfterAbsorb(float damage, float armor, float toughness);   // CombatRules.getDamageAfterAbsorb
    static float damageAfterMagicAbsorb(float damage, float enchantModifiers);    // CombatRules.getDamageAfterMagicAbsorb

    // potion effects
    bool addPotionEffect(const potion::EffectInstance& e);
    bool removePotionEffect(const potion::Effect& e);
    bool clearActivePotions();
    bool isPotionActive(const potion::Effect& e) const { return effects_.count(&e) != 0; }
    bool isInvisible() const { return isPotionActive(potion::Effects::INVISIBILITY); }
    const potion::EffectInstance* getActivePotionEffect(const potion::Effect& e) const { auto it = effects_.find(&e); return it == effects_.end() ? nullptr : &it->second; }
    const std::map<const potion::Effect*, potion::EffectInstance>& getActivePotionMap() const { return effects_; }
    virtual bool isPotionApplicable(const potion::EffectInstance& e) const;
    bool isEntityUndead() const { return getCreatureAttribute() == CreatureAttribute::Undead; }

    // arm swing animation (MonsterEntity and players update it every tick)
    virtual int getArmSwingAnimationEnd() const { return 6; }
    void swingArm() { if (!isSwingInProgress || swingProgressInt >= getArmSwingAnimationEnd() / 2 || swingProgressInt < 0) { swingProgressInt = -1; isSwingInProgress = true; } }
    bool isSwingInProgress = false;
    int swingProgressInt = 0;

    // ticking and movement
    void tick() override;
    void baseTick() override;
    virtual void livingTick();
    virtual void travel(const Vec3d& input);
    virtual void jump();
    virtual bool isOnLadder() const;
    virtual float getJumpUpwardsMotion() const { return 0.42f; }
    virtual float getWaterSlowDown() const { return 0.8f; }
    virtual bool isMovementBlocked() const { return getHealth() <= 0.0f; }
    virtual void updateEntityActionState() {}  // the AI / player input fills moveForward etc. here
    float getAIMoveSpeed() const { return landMovementFactor; }
    virtual void setAIMoveSpeed(float s) { landMovementFactor = s; }
    void setSprinting(bool s);  // adds / removes the +30% movement speed modifier
    ItemStack& getItemInSlot(int slot) { return equipment_[static_cast<size_t>(slot)]; }  // 0 mainhand, 1 offhand, 2..5 feet..head

    // public state mirrored from vanilla
    int hurtTime = 0, maxHurtTime = 0, deathTime = 0, recentlyHit = 0, jumpTicks = 0, idleTime = 0, revengeTimer = 0;
    bool dead = false, isJumping = false;
    float lastDamage = 0, attackedAtYaw = 0, swingProgress = 0, prevSwingProgress = 0;
    float limbSwing = 0, limbSwingAmount = 0, prevLimbSwingAmount = 0, moveStrafing = 0, moveVertical = 0, moveForward = 0, randomYawVelocity = 0;
    float movedDistance = 0, prevMovedDistance = 0, onGroundSpeedFactor = 0, prevOnGroundSpeedFactor = 0;
    float landMovementFactor = 0, jumpMovementFactor = 0.02f;
    float rotationYawHead = 0, prevRotationYawHead = 0, renderYawOffset = 0, prevRenderYawOffset = 0;
    LivingEntity* revengeTarget = nullptr;
    LivingEntity* attackingPlayer = nullptr;
    Entity* lastAttackedEntity = nullptr;
    const DamageSource* lastDamageSource = nullptr;

protected:
    void updateArmSwingProgress() {
        const int i = getArmSwingAnimationEnd();
        if (isSwingInProgress) {
            if (++swingProgressInt >= i) { swingProgressInt = 0; isSwingInProgress = false; }
        } else {
            swingProgressInt = 0;
        }
        swingProgress = float(swingProgressInt) / float(i);
    }
    void outOfWorld() override { attackEntityFrom(DamageSource::OUT_OF_WORLD, 4.0f); }
    virtual void registerAttributes();
    virtual void damageEntity(const DamageSource& src, float amount);
    virtual float applyArmorCalculations(const DamageSource& src, float damage);
    virtual float applyPotionDamageCalculations(const DamageSource& src, float damage);  // resistance effect
    virtual void onDeathUpdate();
    virtual void spawnDrops(const DamageSource&) {}  // loot tables + equipment drops come with the loot port
    virtual int decreaseAirSupply(int air) { return air - 1; }
    virtual int determineNextAir(int air) { return std::min(air + 4, getMaxAir()); }
    void updateFallState(double y, bool onGroundIn, BlockId state) override;
    virtual float updateDistance(float bodyYaw, float distance);

    AttributeMap attributes_;
    float health_ = 1.0f, absorption_ = 0.0f;
    std::array<ItemStack, 6> equipment_{};
    std::map<const potion::Effect*, potion::EffectInstance> effects_;
    void updatePotionEffects();
    virtual void onNewPotionEffect(const potion::EffectInstance& e) { e.getPotion().applyAttributesModifiersToEntity(*this, e.getAmplifier()); }
    virtual void onChangedPotionEffect(const potion::EffectInstance& e, bool reapply) {
        if (reapply) { e.getPotion().removeAttributesModifiersFromEntity(*this, e.getAmplifier()); e.getPotion().applyAttributesModifiersToEntity(*this, e.getAmplifier()); }
    }
    virtual void onFinishedPotionEffect(const potion::EffectInstance& e) { e.getPotion().removeAttributesModifiersFromEntity(*this, e.getAmplifier()); }
    bool handActive_ = false;
    int itemInUseTicks_ = 0;
};

// Creates and finishes an entity: the constructor chain first, then the virtual init() chain.
template <class T, class... Args>
std::unique_ptr<T> spawn(Args&&... args) {
    auto e = std::make_unique<T>(std::forward<Args>(args)...);
    e->init();
    return e;
}

}  // namespace mc::entity
