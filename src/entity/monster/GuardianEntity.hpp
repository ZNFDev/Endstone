// net.minecraft.entity.monster.GuardianEntity + ElderGuardianEntity: swims, locks a laser onto a target for 80 ticks (needs line of sight, target more than 3 blocks
// away), then deals 1 (3 on hard) magic damage plus its attack damage; spiked skin hurts melee attackers by 2 while it is not moving.
// Logic only: the model, the beam rendering and the animation values are client side and not ported. The elder also gives nearby players mining fatigue III.
#pragma once

#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MoveTowardsRestrictionGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "entity/monster/MonsterEntity.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity {

class GuardianEntity : public MonsterEntity {
public:
    GuardianEntity(const EntityType& t, World* w) : MonsterEntity(t, w) {
        experienceValue = 10;
        moveController_ = std::make_unique<GuardianMove>(*this);
    }
    static const EntityType& guardianType() {
        static EntityType t = [] { EntityType e; e.name = "guardian"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.85f, 0.85f); return e; }();
        return t;
    }
    explicit GuardianEntity(World* w) : GuardianEntity(guardianType(), w) {}
    using Entity::getEyeHeight;
    float getEyeHeight(Pose, const EntitySize& s) const override { return s.height * 0.5f; }
    bool canBreatheUnderwater() const override { return true; }
    CreatureAttribute getCreatureAttribute() const override { return CreatureAttribute::Water; }
    bool isMoving() const { return moving_; }
    int getAttackDuration() const { return 80; }
    bool hasTargetedEntity() const { return targeted_ != nullptr; }
    LivingEntity* getTargetedEntity() const { return targeted_; }
    bool canTriggerWalking() const override { return false; }
    int getVerticalFaceSpeed() const override { return 180; }
    float getBlockPathWeight(const BlockPos& p) const override {
        return fluidState(world->getBlock(p.x, p.y, p.z)).type == FluidType::Water ? 10.0f + brightnessAt(*world, p.x, p.y, p.z) - 0.5f : MonsterEntity::getBlockPathWeight(p);
    }
    bool attackEntityFrom(const DamageSource& s, float a) override {
        if (!isMoving() && !s.isMagicDamage() && s.getImmediateSource() && s.getImmediateSource()->isLivingEntity() && !s.isExplosion())
            s.getImmediateSource()->attackEntityFrom(*DamageSource::causeThornsDamage(this), 2.0f);
        if (wander_) wander_->makeUpdate();
        return MonsterEntity::attackEntityFrom(s, a);
    }
    void travel(const Vec3d& in) override {
        if (isServerWorld() && isInWater()) {
            moveRelative(0.1f, in);
            move(MoverType::Self, getMotion());
            setMotion(getMotion().scale(0.9));
            if (!isMoving() && getAttackTarget() == nullptr) setMotion(getMotion().add(0.0, -0.005, 0.0));
        } else {
            MonsterEntity::travel(in);
        }
    }
    void livingTick() override {
        if (isAlive()) {
            if (isInWater()) setAir(300);
            else if (onGround) {  // flops about on land
                setMotion(getMotion().add(double((rand_.nextFloat() * 2.0f - 1.0f) * 0.4f), 0.5, double((rand_.nextFloat() * 2.0f - 1.0f) * 0.4f)));
                rotationYaw = rand_.nextFloat() * 360.0f;
                onGround = false;
            }
            if (hasTargetedEntity()) rotationYaw = rotationYawHead;
        }
        MonsterEntity::livingTick();
    }
    void setTargetedEntity(LivingEntity* t) { targeted_ = t; }
    void setMoving(bool m) { moving_ = m; }

protected:
    struct GuardianMove : ai::MovementController {
        explicit GuardianMove(GuardianEntity& g) : MovementController(g), guardian(g) {}
        void tick() override {
            if (action_ == Action::MoveTo && guardian.getNavigator() && !guardian.getNavigator()->noPath()) {
                const Vec3d v(posX_ - guardian.posX, posY_ - guardian.posY, posZ_ - guardian.posZ);
                const double d0 = v.length(), d1 = v.x / d0, d2 = v.y / d0, d3 = v.z / d0;
                const float f = float(std::atan2(v.z, v.x) * double(180.0f / 3.14159265f)) - 90.0f;
                guardian.rotationYaw = limitAngle(guardian.rotationYaw, f, 90.0f);
                guardian.renderYawOffset = guardian.rotationYaw;
                const float f1 = float(speed_ * guardian.getAttribute(attr::MOVEMENT_SPEED)->value());
                const float f2 = guardian.getAIMoveSpeed() + (f1 - guardian.getAIMoveSpeed()) * 0.125f;
                guardian.setAIMoveSpeed(f2);
                const double t = double(guardian.ticksExisted + guardian.getEntityId());
                const double d4 = std::sin(t * 0.5) * 0.05, d5 = std::cos(double(guardian.rotationYaw * 0.017453292f)), d6 = std::sin(double(guardian.rotationYaw * 0.017453292f));
                const double d7 = std::sin(t * 0.75) * 0.05;
                guardian.setMotion(guardian.getMotion().add(d4 * d5, d7 * (d6 + d5) * 0.25 + double(f2) * d2 * 0.1, d4 * d6));
                ai::LookController& look = guardian.getLookController();
                const double d8 = guardian.posX + d1 * 2.0, d9 = double(guardian.getEyeHeight()) + guardian.posY + d2 / d0, d10 = guardian.posZ + d3 * 2.0;
                double d11 = look.getLookPosX(), d12 = look.getLookPosY(), d13 = look.getLookPosZ();
                if (!look.getIsLooking()) { d11 = d8; d12 = d9; d13 = d10; }
                look.setLookPosition(d11 + (d8 - d11) * 0.125, d12 + (d9 - d12) * 0.125, d13 + (d10 - d13) * 0.125, 10.0f, 40.0f);
                guardian.setMoving(true);
            } else {
                guardian.setAIMoveSpeed(0.0f);
                guardian.setMoving(false);
            }
        }
        GuardianEntity& guardian;
    };
    struct AttackGoal : ai::Goal {
        explicit AttackGoal(GuardianEntity& g, bool elder) : guardian(g), isElder(elder) { setMutexFlags(flags({Flag::Move, Flag::Look})); }
        bool shouldExecute() override { LivingEntity* t = guardian.getAttackTarget(); return t && t->isAlive(); }
        bool shouldContinueExecuting() override { return shouldExecute() && (isElder || guardian.getDistanceSq(*guardian.getAttackTarget()) > 9.0); }
        void startExecuting() override {
            tickCounter = -10;
            guardian.getNavigator()->clearPath();
            guardian.getLookController().setLookPositionWithEntity(*guardian.getAttackTarget(), 90.0f, 90.0f);
        }
        void resetTask() override { guardian.setTargetedEntity(nullptr); guardian.setAttackTarget(nullptr); if (guardian.wander_) guardian.wander_->makeUpdate(); }
        void tick() override {
            LivingEntity* t = guardian.getAttackTarget();
            guardian.getNavigator()->clearPath();
            guardian.getLookController().setLookPositionWithEntity(*t, 90.0f, 90.0f);
            if (!guardian.canEntityBeSeen(*t)) { guardian.setAttackTarget(nullptr); return; }
            ++tickCounter;
            if (tickCounter == 0) {
                guardian.setTargetedEntity(t);
            } else if (tickCounter >= guardian.getAttackDuration()) {
                float f = 1.0f;
                if (WorldHooks::difficultyId == 3) f += 2.0f;
                if (isElder) f += 2.0f;
                t->attackEntityFrom(*DamageSource::causeIndirectMagicDamage(&guardian, &guardian), f);
                t->attackEntityFrom(*DamageSource::causeMobDamage(&guardian), float(guardian.getAttribute(attr::ATTACK_DAMAGE)->value()));
                guardian.setAttackTarget(nullptr);
            }
        }
        GuardianEntity& guardian;
        bool isElder;
        int tickCounter = 0;
    };
    void registerGoals() override {
        using namespace ai;
        auto restrict = std::make_unique<MoveTowardsRestrictionGoal>(*this, 1.0);
        auto wander = std::make_unique<RandomWalkingGoal>(*this, 1.0, 80);
        wander_ = wander.get();
        goalSelector.addGoal(4, std::make_unique<AttackGoal>(*this, isElder()));
        restrict->setMutexFlags(Goal::flags({Goal::Flag::Move, Goal::Flag::Look}));
        goalSelector.addGoal(5, std::move(restrict));
        wander->setMutexFlags(Goal::flags({Goal::Flag::Move, Goal::Flag::Look}));
        goalSelector.addGoal(7, std::move(wander));
        goalSelector.addGoal(8, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
        goalSelector.addGoal(9, std::make_unique<LookRandomlyGoal>(*this));
        targetSelector.addGoal(1, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isLivingEntity(); }, false, 10, true, false,
                                                                                [this](const LivingEntity& t) { return (t.isPlayerEntity() || t.getType().name == "squid") && t.getDistanceSq(*this) > 9.0; }));
    }
    virtual bool isElder() const { return false; }
    std::unique_ptr<pathfinding::PathNavigator> createNavigator() override { return std::make_unique<pathfinding::SwimmerPathNavigator>(*this, *world, false); }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(6.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.5);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(16.0);
        getAttribute(attr::MAX_HEALTH)->setBaseValue(30.0);
    }
    ai::RandomWalkingGoal* wander_ = nullptr;
    LivingEntity* targeted_ = nullptr;
    bool moving_ = false;
};

class ElderGuardianEntity : public GuardianEntity {
public:
    ElderGuardianEntity(const EntityType& t, World* w) : GuardianEntity(t, w) { enablePersistence(); }
    static const EntityType& elderType() {
        static EntityType t = [] { EntityType e; e.name = "elder_guardian"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.85f * 2.35f, 0.85f * 2.35f); return e; }();
        return t;
    }
    explicit ElderGuardianEntity(World* w) : ElderGuardianEntity(elderType(), w) {}
    void init() override { GuardianEntity::init(); if (wander_) wander_->setExecutionChance(400); }
    bool isElder() const override { return true; }
    int getAttackDuration() const { return 60; }
    void tick() override {
        GuardianEntity::tick();
        if ((ticksExisted + getEntityId()) % 1200 == 0 && WorldHooks::allEntities)  // curses nearby players with mining fatigue III for 5 minutes
            for (Entity* e : WorldHooks::allEntities())
                if (e->isPlayerEntity() && e->isAlive() && getDistanceSq(*e) < 2500.0) {
                    LivingEntity* p = static_cast<LivingEntity*>(e);
                    const potion::EffectInstance* cur = p->getActivePotionEffect(potion::Effects::MINING_FATIGUE);
                    if (!cur || cur->getAmplifier() < 2 || cur->getDuration() < 1200) p->addPotionEffect(potion::EffectInstance(potion::Effects::MINING_FATIGUE, 6000, 2));
                }
    }

protected:
    void registerAttributes() override {
        GuardianEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.3);
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(8.0);
        getAttribute(attr::MAX_HEALTH)->setBaseValue(80.0);
    }
};

}  // namespace mc::entity
