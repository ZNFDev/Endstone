// The game's player as an Entity, so mobs can target, look at and hurt it through the ported goal framework. The Player struct stays
// the source of truth for position and health; incoming damage is forwarded to the game through onHurt.
#pragma once

#include <functional>

#include "entity/LivingEntity.hpp"

namespace mc::entity {

class PlayerProxy : public LivingEntity {
public:
    static const EntityType& playerType() {
        static EntityType t = [] { EntityType e; e.name = "player"; e.classification = EntityClassification::Misc; e.size = EntitySize::flexible(0.6f, 1.8f); return e; }();
        return t;
    }
    explicit PlayerProxy(World* w) : LivingEntity(playerType(), w) {}
    void init() override { LivingEntity::init(); getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.1); }
    void addExhaustion(float e) override { if (onExhaust) onExhaust(e); }
    void addFoodStats(int food, float sat) override { if (onFood) onFood(food, sat); }
    bool isPlayerEntity() const override { return true; }
    bool isCreativePlayer() const override { return creative; }
    float getEyeHeight(Pose, const EntitySize&) const override { return 1.62f; }
    bool attackEntityFrom(const DamageSource& source, float amount) override {
        if (hurtResistantTime > 10 && amount <= lastHit_) return false;  // the same 10 tick window as any living entity
        if (creative && !source.canHarmInCreative()) return false;
        if (isInvulnerableTo(source)) return false;
        if (hurtResistantTime <= 10) { hurtResistantTime = 20; lastHit_ = amount; if (onHurt) onHurt(source, amount); return true; }
        const float extra = amount - lastHit_;
        lastHit_ = amount;
        if (onHurt) onHurt(source, extra);
        return true;
    }
    void syncFrom(double x, double y, double z, bool ground, float yaw, float pitch) {
        prevPosX = posX; prevPosY = posY; prevPosZ = posZ;
        setPosition(x, y, z);
        onGround = ground;
        rotationYaw = yaw; rotationPitch = pitch;
        setMotion(0, 0, 0);
    }
    void tickWindow() { if (hurtResistantTime > 0) --hurtResistantTime; ++ticksExisted; updatePotionEffects(); }
    bool creative = false;
    std::function<void(const DamageSource&, float)> onHurt;
    std::function<void(float)> onExhaust;
    std::function<void(int, float)> onFood;

private:
    float lastHit_ = 0;
};

}  // namespace mc::entity
