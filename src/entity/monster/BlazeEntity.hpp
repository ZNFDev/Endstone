// net.minecraft.entity.monster.BlazeEntity: floats (slow sink, no fall damage), rises toward targets above it,
// melees within 4 blocks, and past that fires a 3-shot burst of small fireballs (60-tick charge, 6-tick spacing,
// 100-tick rest). Drowns in water/rain, immune to fire, drops blaze rods on player kills.
// Not yet: the head/hover NBT sync, the charged smoke particles, sound.
#pragma once

#include "entity/ai/goal/Goal.hpp"
#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MoveTowardsRestrictionGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/monster/MonsterEntity.hpp"
#include "entity/projectile/FireballEntity.hpp"

namespace mc::entity {

class BlazeEntity : public MonsterEntity {
public:
    BlazeEntity(const EntityType& t, World* w) : MonsterEntity(t, w) { experienceValue = 10; }
    static const EntityType& blazeType() {
        static EntityType t = [] {
            EntityType e; e.name = "blaze"; e.classification = EntityClassification::Monster;
            e.size = EntitySize::flexible(0.6f, 1.8f); e.immuneToFire = true; return e;
        }();
        return t;
    }
    explicit BlazeEntity(World* w) : BlazeEntity(blazeType(), w) {}
    bool isBurning() const { return charged_; }
    float getBrightness() const { return 1.0f; }  // self-lit
    void livingTick() override {
        if (!onGround && getMotion().y < 0.0) setMotion(getMotion().x, getMotion().y * 0.6, getMotion().z);  // slow sink
        MonsterEntity::livingTick();
    }
    void fall(float, float) override {}

protected:
    void registerGoals() override {
        goalSelector.addGoal(4, std::make_unique<FireballAttackGoal>(*this));
        goalSelector.addGoal(5, std::make_unique<ai::MoveTowardsRestrictionGoal>(*this, 1.0));
        goalSelector.addGoal(7, std::make_unique<ai::WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        goalSelector.addGoal(8, std::make_unique<ai::LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
        goalSelector.addGoal(8, std::make_unique<ai::LookRandomlyGoal>(*this));
        auto hurt = std::make_unique<ai::HurtByTargetGoal>(*this);
        hurt->setCallsForHelp();
        targetSelector.addGoal(1, std::move(hurt));
        targetSelector.addGoal(2, std::make_unique<ai::NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 0, true));
    }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(6.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.23f));
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(48.0);
    }
    void updateAITasks() override {
        if (isInWater()) attackEntityFrom(DamageSource::DROWN, 1.0f);  // water, rain and bubble columns
        if (--heightOffsetUpdateTime_ <= 0) {
            heightOffsetUpdateTime_ = 100;
            heightOffset_ = 0.5f + float(rand_.nextGaussian()) * 3.0f;
        }
        LivingEntity* target = getAttackTarget();
        if (target && target->posY + double(target->getEyeHeight()) > posY + double(getEyeHeight()) + double(heightOffset_) && canAttack(*target)) {
            const Vec3d v = getMotion();
            setMotion(v.x, v.y + (0.3 - v.y) * 0.3, v.z);
        }
        MobEntity::updateAITasks();
    }

    // BlazeEntity.FireballAttackGoal: melee at <4 blocks, 3-shot burst inside follow range
    struct FireballAttackGoal : ai::Goal {
        explicit FireballAttackGoal(BlazeEntity& b) : blaze_(b) { setMutexFlags(flags({Flag::Move, Flag::Look})); }
        bool shouldExecute() override {
            LivingEntity* t = blaze_.getAttackTarget();
            return t && t->isAlive() && blaze_.canAttack(*t);
        }
        void startExecuting() override { attackStep_ = 0; }
        void resetTask() override { blaze_.charged_ = false; unseenTicks_ = 0; }
        void tick() override {
            --attackTime_;
            LivingEntity* t = blaze_.getAttackTarget();
            if (!t) return;
            const bool seen = blaze_.canEntityBeSeen(*t);
            seen ? unseenTicks_ = 0 : ++unseenTicks_;
            const double d0 = blaze_.getDistanceSq(*t);
            if (d0 < 4.0) {
                if (!seen) return;
                if (attackTime_ <= 0) { attackTime_ = 20; blaze_.attackEntityAsMob(t); }
                static_cast<ai::MovementController&>(*blaze_.moveController_).setMoveTo(t->posX, t->posY, t->posZ, 1.0);
            } else if (d0 < followDistanceSq() && seen) {
                const double dx = t->posX - blaze_.posX;
                const double dy = t->getBoundingBox().minY + double(t->getHeight()) * 0.5 - (blaze_.posY + double(blaze_.getHeight()) * 0.5);
                const double dz = t->posZ - blaze_.posZ;
                if (attackTime_ <= 0) {
                    ++attackStep_;
                    if (attackStep_ == 1) { attackTime_ = 60; blaze_.charged_ = true; }
                    else if (attackStep_ <= 4) { attackTime_ = 6; }
                    else { attackTime_ = 100; attackStep_ = 0; blaze_.charged_ = false; }
                    if (attackStep_ > 1 && WorldHooks::addEntity) {
                        // attackEntityWithRangedAttack: the fireball flies straight at the target; the
                        // distance factor only ever fed the (unused) inaccuracy
                        auto fb = std::make_unique<FireballEntity>(blaze_.world, blaze_, dx, dy, dz, true);
                        WorldHooks::addEntity(std::move(fb));
                    }
                }
                blaze_.getLookController().setLookPositionWithEntity(*t, 10.0f, 10.0f);
            }
        }
        double followDistanceSq() const { const double f = blaze_.getAttribute(attr::FOLLOW_RANGE)->value(); return f * f; }
        BlazeEntity& blaze_;
        int attackStep_ = 0, attackTime_ = 0, unseenTicks_ = 0;
    };

    int heightOffsetUpdateTime_ = 0;
    float heightOffset_ = 0.5f;
    bool charged_ = false;
};

}  // namespace mc::entity
