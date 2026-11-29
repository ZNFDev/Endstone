// net.minecraft.entity.monster.SlimeEntity + MagmaCubeEntity. Sizes 1, 2, 4 (up to 16 by command): health size^2, speed 0.2 + 0.1 size, a hop every
// 0.5 to 1.5 seconds (a third of that when chasing), bite by touching the player (small slimes are harmless), split into 2 to 4 halves on death.
// Not yet: natural spawning (swamp and slime chunks), iron golem targeting, magma cube rendering model, squish particles.
#pragma once

#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/MobEntity.hpp"

namespace mc::entity {

class SlimeEntity : public MobEntity {
public:
    SlimeEntity(const EntityType& t, World* w) : MobEntity(t, w) { moveController_ = std::make_unique<SlimeMove>(*this); }
    static const EntityType& slimeType() {
        static EntityType t = [] { EntityType e; e.name = "slime"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(2.04f, 2.04f); return e; }();
        return t;
    }
    explicit SlimeEntity(World* w) : SlimeEntity(slimeType(), w) {}
    int getSlimeSize() const { return slimeSize_; }
    virtual void setSlimeSize(int size, bool resetHealth) {
        slimeSize_ = size;
        recalculateSize();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(double(size * size));
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.2f + 0.1f * float(size)));
        if (resetHealth) setHealth(getMaxHealth());
    }
    void init() override { MobEntity::init(); setSlimeSize(1, true); }
    bool isSmallSlime() const { return getSlimeSize() <= 1; }
    EntitySize getSizeFor(Pose) const override { return getType().getSize().scale(0.255f * float(slimeSize_)); }
    float getEyeHeight(Pose, const EntitySize& s) const override { return 0.625f * s.height; }
    int getVerticalFaceSpeed() const override { return 0; }
    int getHorizontalFaceSpeed() const override { return 0; }
    void tick() override {
        if (WorldHooks::difficultyId == 0 && slimeSize_ > 0) removed = true;
        squishFactor += (squishAmount - squishFactor) * 0.5f;
        prevSquishFactor = squishFactor;
        MobEntity::tick();
        if (onGround && !wasOnGround_) squishAmount = -0.5f;
        else if (!onGround && wasOnGround_) squishAmount = 1.0f;
        wasOnGround_ = onGround;
        alterSquishAmount();
    }
    void jump() override {
        const Vec3d v = getMotion();
        setMotion(v.x, double(0.42f), v.z);
    }
    void remove() override {
        const int i = getSlimeSize();
        if (i > 1 && getHealth() <= 0.0f && !removed && WorldHooks::addEntity) {
            const int j = 2 + rand_.nextInt(3);
            for (int k = 0; k < j; ++k) {
                const float f = (float(k % 2) - 0.5f) * float(i) / 4.0f, f1 = (float(k / 2) - 0.5f) * float(i) / 4.0f;
                auto child = makeChild();
                if (isNoDespawnRequired()) child->enablePersistence();
                child->setSlimeSize(i / 2, true);
                child->setLocationAndAngles(posX + double(f), posY + 0.5, posZ + double(f1), rand_.nextFloat() * 360.0f, 0.0f);
                WorldHooks::addEntity(std::move(child));
            }
        }
        MobEntity::remove();
    }
    void onCollideWithPlayer(Entity& p) override { if (canDamagePlayer() && p.isLivingEntity()) dealDamage(static_cast<LivingEntity&>(p)); }
    std::string getLootTableName() const override { return getSlimeSize() == 1 ? "entities/" + getType().name : ""; }
    float squishAmount = 0, squishFactor = 0, prevSquishFactor = 0;

protected:
    virtual std::unique_ptr<SlimeEntity> makeChild() { return spawn<SlimeEntity>(world); }
    virtual void alterSquishAmount() { squishAmount *= 0.6f; }
    virtual int getJumpDelay() { return rand_.nextInt(20) + 10; }
    virtual bool canDamagePlayer() const { return !isSmallSlime() && isServerWorld(); }
    virtual int getAttackStrength() const { return getSlimeSize(); }
    void dealDamage(LivingEntity& e) {
        if (!isAlive()) return;
        const int i = getSlimeSize();
        if (getDistanceSq(e) < 0.6 * double(i) * 0.6 * double(i) && canEntityBeSeen(e)) {
            auto src = DamageSource::causeMobDamage(this);
            e.attackEntityFrom(*src, float(getAttackStrength()));
        }
    }
    struct SlimeMove : ai::MovementController {
        explicit SlimeMove(SlimeEntity& s) : MovementController(s), slime(s), yRot(s.rotationYaw) {}
        void setDirection(float y, bool aggressive) { yRot = y; aggressive_ = aggressive; }
        void setSpeed(double sp) { speed_ = sp; action_ = Action::MoveTo; }
        void tick() override {
            slime.rotationYaw = limitAngle(slime.rotationYaw, yRot, 90.0f);
            slime.rotationYawHead = slime.rotationYaw;
            slime.renderYawOffset = slime.rotationYaw;
            if (action_ != Action::MoveTo) { slime.setMoveForward(0.0f); return; }
            action_ = Action::Wait;
            if (slime.onGround) {
                slime.setAIMoveSpeed(float(speed_ * slime.getAttribute(attr::MOVEMENT_SPEED)->value()));
                if (jumpDelay_-- <= 0) {
                    jumpDelay_ = slime.getJumpDelay();
                    if (aggressive_) jumpDelay_ /= 3;
                    slime.getJumpController().setJumping();
                } else {
                    slime.moveStrafing = 0.0f; slime.moveForward = 0.0f;
                    slime.setAIMoveSpeed(0.0f);
                }
            } else {
                slime.setAIMoveSpeed(float(speed_ * slime.getAttribute(attr::MOVEMENT_SPEED)->value()));
            }
        }
        SlimeEntity& slime;
        float yRot;
        int jumpDelay_ = 0;
        bool aggressive_ = false;
    };
    SlimeMove& move_() { return static_cast<SlimeMove&>(*moveController_); }
    void registerGoals() override;
    bool wasOnGround_ = false;
    int slimeSize_ = 1;
    friend struct SlimeGoals;
};

class MagmaCubeEntity : public SlimeEntity {
public:
    MagmaCubeEntity(const EntityType& t, World* w) : SlimeEntity(t, w) {}
    static const EntityType& magmaCubeType() {
        static EntityType t = [] { EntityType e; e.name = "magma_cube"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(2.04f, 2.04f); e.immuneToFire = true; return e; }();
        return t;
    }
    explicit MagmaCubeEntity(World* w) : MagmaCubeEntity(magmaCubeType(), w) {}
    void setSlimeSize(int size, bool reset) override {
        SlimeEntity::setSlimeSize(size, reset);
        getAttribute(attr::ARMOR)->setBaseValue(double(size * 3));
    }
    float getBrightness() const { return 1.0f; }
    bool isBurning() const { return false; }
    void fall(float, float) override {}
    void jump() override {
        const Vec3d v = getMotion();
        setMotion(v.x, double(0.42f + float(getSlimeSize()) * 0.1f), v.z);
    }
    std::string getLootTableName() const override { return isSmallSlime() ? "" : "entities/magma_cube"; }

protected:
    std::unique_ptr<SlimeEntity> makeChild() override { return spawn<MagmaCubeEntity>(world); }
    void alterSquishAmount() override { squishAmount *= 0.9f; }
    int getJumpDelay() override { return SlimeEntity::getJumpDelay() * 4; }
    bool canDamagePlayer() const override { return isServerWorld(); }
    int getAttackStrength() const override { return SlimeEntity::getAttackStrength() + 2; }
    void registerAttributes() override {
        SlimeEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.2f));
    }
};

// goals (private nested classes in vanilla)
struct SlimeGoals {
    struct Attack : ai::Goal {
        explicit Attack(SlimeEntity& s) : slime(s) { setMutexFlags(flags({Flag::Look})); }
        bool shouldExecute() override {
            LivingEntity* t = slime.getAttackTarget();
            if (!t || !t->isAlive()) return false;
            return !(t->isPlayerEntity() && t->isCreativePlayer());
        }
        void startExecuting() override { grow_ = 300; }
        bool shouldContinueExecuting() override {
            LivingEntity* t = slime.getAttackTarget();
            if (!t || !t->isAlive() || (t->isPlayerEntity() && t->isCreativePlayer())) return false;
            return --grow_ > 0;
        }
        void tick() override {
            slime.faceEntity(*slime.getAttackTarget(), 10.0f, 10.0f);
            slime.move_().setDirection(slime.rotationYaw, slime.canDamagePlayer());
        }
        SlimeEntity& slime;
        int grow_ = 0;
    };
    struct FaceRandom : ai::Goal {
        explicit FaceRandom(SlimeEntity& s) : slime(s) { setMutexFlags(flags({Flag::Look})); }
        bool shouldExecute() override {
            return slime.getAttackTarget() == nullptr && (slime.onGround || slime.isInWater() || slime.isInLava() || slime.isPotionActive(potion::Effects::LEVITATION));
        }
        void tick() override {
            if (--next_ <= 0) { next_ = 40 + slime.getRNG().nextInt(60); degrees_ = float(slime.getRNG().nextInt(360)); }
            slime.move_().setDirection(degrees_, false);
        }
        SlimeEntity& slime;
        float degrees_ = 0;
        int next_ = 0;
    };
    struct Float : ai::Goal {
        explicit Float(SlimeEntity& s) : slime(s) { setMutexFlags(flags({Flag::Jump, Flag::Move})); if (s.getNavigator()) s.getNavigator()->setCanSwim(true); }
        bool shouldExecute() override { return slime.isInWater() || slime.isInLava(); }
        void tick() override {
            if (slime.getRNG().nextFloat() < 0.8f) slime.getJumpController().setJumping();
            slime.move_().setSpeed(1.2);
        }
        SlimeEntity& slime;
    };
    struct Hop : ai::Goal {
        explicit Hop(SlimeEntity& s) : slime(s) { setMutexFlags(flags({Flag::Jump, Flag::Move})); }
        bool shouldExecute() override { return true; }
        void tick() override { slime.move_().setSpeed(1.0); }
        SlimeEntity& slime;
    };
};

inline void SlimeEntity::registerGoals() {
    goalSelector.addGoal(1, std::make_unique<SlimeGoals::Float>(*this));
    goalSelector.addGoal(2, std::make_unique<SlimeGoals::Attack>(*this));
    goalSelector.addGoal(3, std::make_unique<SlimeGoals::FaceRandom>(*this));
    goalSelector.addGoal(5, std::make_unique<SlimeGoals::Hop>(*this));
    targetSelector.addGoal(1, std::make_unique<ai::NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true, false,
                                                                                 [this](const LivingEntity& t) { return std::fabs(t.posY - posY) <= 4.0; }));
}

}  // namespace mc::entity
