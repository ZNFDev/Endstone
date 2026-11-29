// net.minecraft.entity.monster.CreeperEntity: swells when a target is within 3 blocks (fuse 30 ticks), explodes with power 3 (6 when
// charged). Not yet: ocelot / cat avoidance, lightning charging, flint and steel, skull drops, lingering potion clouds.
#pragma once

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MeleeAttackGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/monster/MonsterEntity.hpp"

namespace mc::entity {

class CreeperEntity : public MonsterEntity {
public:
    CreeperEntity(const EntityType& type, World* w) : MonsterEntity(type, w) {}
    static const EntityType& creeperType() {
        static EntityType t = [] { EntityType e; e.name = "creeper"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.7f); return e; }();
        return t;
    }
    explicit CreeperEntity(World* w) : CreeperEntity(creeperType(), w) {}

    int getMaxFallHeight() const override { return getAttackTarget() == nullptr ? 3 : 3 + int(getHealth() - 1.0f); }
    void fall(float distance, float damageMultiplier) override {
        MonsterEntity::fall(distance, damageMultiplier);
        timeSinceIgnited_ = int(float(timeSinceIgnited_) + distance * 1.5f);
        if (timeSinceIgnited_ > fuseTime_ - 5) timeSinceIgnited_ = fuseTime_ - 5;
    }
    void tick() override {
        if (isAlive()) {
            lastActiveTime_ = timeSinceIgnited_;
            if (ignited_) setCreeperState(1);
            const int i = getCreeperState();
            timeSinceIgnited_ += i;
            if (timeSinceIgnited_ < 0) timeSinceIgnited_ = 0;
            if (timeSinceIgnited_ >= fuseTime_) {
                timeSinceIgnited_ = fuseTime_;
                explode();
            }
        }
        MonsterEntity::tick();
    }
    bool attackEntityAsMob(Entity*) override { return true; }  // the explosion is the attack
    bool getPowered() const { return powered_; }
    void setPowered(bool p) { powered_ = p; }
    float getCreeperFlashIntensity(float partialTicks) const {
        return (float(lastActiveTime_) + (float(timeSinceIgnited_) - float(lastActiveTime_)) * partialTicks) / float(fuseTime_ - 2);
    }
    int getCreeperState() const { return creeperState_; }
    void setCreeperState(int s) { creeperState_ = s; }
    bool hasIgnited() const { return ignited_; }
    void ignite() { ignited_ = true; }
    int getFuseTime() const { return fuseTime_; }
    int getTimeSinceIgnited() const { return timeSinceIgnited_; }

protected:
    void registerGoals() override;
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.25);
    }
    void explode() {
        const float f = powered_ ? 2.0f : 1.0f;
        dead = true;
        if (WorldHooks::explode) WorldHooks::explode(this, posX, posY, posZ, float(explosionRadius_) * f);
        remove();
    }

private:
    int lastActiveTime_ = 0, timeSinceIgnited_ = 0, fuseTime_ = 30, explosionRadius_ = 3, creeperState_ = -1;
    bool ignited_ = false, powered_ = false;
};

}  // namespace mc::entity

#include "entity/ai/goal/CreeperSwellGoal.hpp"

namespace mc::entity {
inline void CreeperEntity::registerGoals() {
    using namespace ai;
    goalSelector.addGoal(1, std::make_unique<SwimGoal>(*this));
    goalSelector.addGoal(2, std::make_unique<CreeperSwellGoal>(*this));
    goalSelector.addGoal(4, std::make_unique<MeleeAttackGoal>(*this, 1.0, false));
    goalSelector.addGoal(5, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 0.8));
    goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
    goalSelector.addGoal(6, std::make_unique<LookRandomlyGoal>(*this));
    targetSelector.addGoal(1, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
    targetSelector.addGoal(2, std::make_unique<HurtByTargetGoal>(*this));
}
}  // namespace mc::entity
