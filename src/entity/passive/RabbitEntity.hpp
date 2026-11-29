// net.minecraft.entity.passive.RabbitEntity: hops (a jump every 10 ticks on land, with its own move / jump controllers), flees players, wolves
// and monsters, breeds on carrots and dandelions. Not yet: killer bunny behaviour (type 99), raiding carrot farms, wolf avoidance.
#pragma once

#include "entity/ai/goal/AvoidEntityGoal.hpp"
#include "entity/ai/goal/BreedGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/PanicGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/ai/goal/TemptGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/passive/AnimalEntity.hpp"
#include "entity/monster/MonsterEntity.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity {

class RabbitEntity : public AnimalEntity {
public:
    RabbitEntity(const EntityType& t, World* w) : AnimalEntity(t, w) {
        jumpCtl_ = new HopJump(*this);
        jumpController_.reset(jumpCtl_);
        moveController_ = std::make_unique<HopMove>(*this);
    }
    static const EntityType& rabbitType() {
        static EntityType t = [] { EntityType e; e.name = "rabbit"; e.classification = EntityClassification::Creature; e.size = EntitySize::flexible(0.4f, 0.5f); return e; }();
        return t;
    }
    explicit RabbitEntity(World* w) : RabbitEntity(rabbitType(), w) {}
    void init() override { AnimalEntity::init(); setMovementSpeed(0.0); variant = rollType(); }
    static const char* variantName(int t) {
        switch (t) { case 1: return "white"; case 2: return "black"; case 3: return "white_splotched"; case 4: return "gold"; case 5: return "salt"; case 99: return "caerbannog"; default: return "brown"; }
    }
    static int variantFromName(const std::string& n) {
        for (int t : {0, 1, 2, 3, 4, 5, 99}) if (n == variantName(t)) return t;
        return 0;
    }
    float getJumpUpwardsMotion() const override {
        if (!collidedHorizontally && (!moveController_->isUpdating() || !(moveController_->getY() > posY + 0.5))) {
            const pathfinding::Path* path = navigator_ ? navigator_->getPath() : nullptr;
            if (path && path->getCurrentPathIndex() < path->getCurrentPathLength()) {
                const Vec3d v = path->getPosition(getWidth());
                if (v.y > posY + 0.5) return 0.5f;
            }
            return moveController_->getSpeed() <= 0.6 ? 0.2f : 0.3f;
        }
        return 0.5f;
    }
    void jump() override {
        AnimalEntity::jump();
        const double d0 = moveController_->getSpeed();
        if (d0 > 0.0 && horizontalLengthSq(getMotion()) < 0.01) moveRelative(0.1f, Vec3d(0.0, 0.0, 1.0));
    }
    float getJumpCompletion(float partial) const { return jumpDuration_ == 0 ? 0.0f : (float(jumpTicks_) + partial) / float(jumpDuration_); }
    void setMovementSpeed(double s) {
        if (navigator_) navigator_->setSpeed(s);
        moveController_->setMoveTo(moveController_->getX(), moveController_->getY(), moveController_->getZ(), s);
    }
    void startJumping() { isJumping = true; jumpDuration_ = 10; jumpTicks_ = 0; }
    void livingTick() override {
        AnimalEntity::livingTick();
        if (jumpTicks_ != jumpDuration_) ++jumpTicks_;
        else if (jumpDuration_ != 0) { jumpTicks_ = 0; jumpDuration_ = 0; isJumping = false; }
    }
    bool isBreedingItem(const ItemStack& s) const override {
        if (s.empty()) return false;
        const std::string n = itemInfo(s.id).name;
        return n == "carrot" || n == "golden_carrot" || n == "dandelion";
    }
    std::unique_ptr<AgeableEntity> createChild(AgeableEntity& other) override {
        auto r = spawn<RabbitEntity>(world);
        int i = rollType();
        if (rand_.nextInt(20) != 0) i = (rand_.nextBoolean()) ? static_cast<RabbitEntity&>(other).variant : variant;
        r->variant = i;
        return r;
    }
    bool attackEntityAsMob(Entity* t) override {
        auto src = DamageSource::causeMobDamage(this);
        return t->attackEntityFrom(*src, variant == 99 ? 8.0f : 3.0f);
    }
    int variant = 0;

protected:
    int rollType() { const int i = rand_.nextInt(100); return i < 50 ? 0 : (i < 90 ? 5 : 2); }  // temperate biome table (snow / desert tables need biome access)
    struct HopJump : ai::JumpController {
        explicit HopJump(RabbitEntity& r) : JumpController(r), rabbit(r) {}
        bool getIsJumping() const { return isJumping_; }
        bool canJump() const { return canJump_; }
        void setCanJump(bool v) { canJump_ = v; }
        void tick() override { if (isJumping_) { rabbit.startJumping(); isJumping_ = false; } }
        RabbitEntity& rabbit;
        bool canJump_ = false;
    };
    struct HopMove : ai::MovementController {
        explicit HopMove(RabbitEntity& r) : MovementController(r), rabbit(r) {}
        void tick() override {
            if (rabbit.onGround && !rabbit.isJumping && !rabbit.jumpCtl_->getIsJumping()) rabbit.setMovementSpeed(0.0);
            else if (isUpdating()) rabbit.setMovementSpeed(nextJumpSpeed_);
            MovementController::tick();
        }
        void setMoveTo(double x, double y, double z, double speed) override {
            if (rabbit.isInWater()) speed = 1.5;
            MovementController::setMoveTo(x, y, z, speed);
            if (speed > 0.0) nextJumpSpeed_ = speed;
        }
        RabbitEntity& rabbit;
        double nextJumpSpeed_ = 0;
    };
    struct RabbitPanic : ai::PanicGoal {
        RabbitPanic(RabbitEntity& r, double s) : PanicGoal(r, s), rabbit(r) {}
        void tick() override { PanicGoal::tick(); rabbit.setMovementSpeed(speed_); }
        RabbitEntity& rabbit;
    };
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(1, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(1, std::make_unique<RabbitPanic>(*this, 2.2));
        goalSelector.addGoal(2, std::make_unique<BreedGoal>(*this, 0.8));
        goalSelector.addGoal(3, std::make_unique<TemptGoal>(*this, 1.0, std::set<std::string>{"carrot", "golden_carrot", "dandelion"}, false));
        goalSelector.addGoal(4, std::make_unique<AvoidEntityGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, 8.0f, 2.2, 2.2));
        goalSelector.addGoal(4, std::make_unique<AvoidEntityGoal>(*this, [](const Entity& e) { return dynamic_cast<const MonsterEntity*>(&e) != nullptr; }, 4.0f, 2.2, 2.2));
        goalSelector.addGoal(6, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 0.6));
        goalSelector.addGoal(11, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10.0f));
    }
    void updateAITasks() override {
        if (currentMoveTypeDuration_ > 0) --currentMoveTypeDuration_;
        if (onGround) {
            if (!wasOnGround_) {  // landed: wait before the next hop, and lock the jump controller
                currentMoveTypeDuration_ = moveController_->getSpeed() < 2.2 ? 10 : 1;
                jumpCtl_->setCanJump(false);
            }
            if (!jumpCtl_->getIsJumping()) {
                if (moveController_->isUpdating() && currentMoveTypeDuration_ == 0) {
                    Vec3d v(moveController_->getX(), moveController_->getY(), moveController_->getZ());
                    const pathfinding::Path* path = navigator_ ? navigator_->getPath() : nullptr;
                    if (path && path->getCurrentPathIndex() < path->getCurrentPathLength()) v = path->getPosition(getWidth());
                    rotationYaw = float(std::atan2(v.z - posZ, v.x - posX) * double(180.0f / 3.14159265f)) - 90.0f;
                    startJumping();
                }
            } else if (!jumpCtl_->canJump()) {
                jumpCtl_->setCanJump(true);
            }
        }
        wasOnGround_ = onGround;
    }
    void registerAttributes() override {
        AnimalEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(3.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.3f));
    }
    HopJump* jumpCtl_ = nullptr;
    int jumpTicks_ = 0, jumpDuration_ = 0, currentMoveTypeDuration_ = 0;
    bool wasOnGround_ = false;
};

}  // namespace mc::entity
