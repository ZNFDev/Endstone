// net.minecraft.entity.monster.DrownedEntity: an undead zombie that swims (two navigators, water movement controller), hunts by night or from the
// water, throws tridents (10% of them carry one), wades back to the sea by day. Not yet: nautilus shells, turtle and golem targets, conversion from zombies.
#pragma once

#include "entity/ai/goal/MoveToBlockGoal.hpp"
#include "entity/ai/goal/RangedAttackGoal.hpp"
#include "entity/monster/ZombieEntity.hpp"
#include "entity/projectile/TridentEntity.hpp"

namespace mc::entity {

class DrownedEntity : public ZombieEntity, public IRangedAttackMob {
public:
    DrownedEntity(const EntityType& t, World* w) : ZombieEntity(t, w) {
        stepHeight = 1.0f;
        moveController_ = std::make_unique<DrownedMove>(*this);
        setPathPriority(pathfinding::PathNodeType::Water, 0.0f);
    }
    static const EntityType& drownedType() {
        static EntityType t = [] { EntityType e; e.name = "drowned"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.95f); return e; }();
        return t;
    }
    explicit DrownedEntity(World* w) : DrownedEntity(drownedType(), w) {}
    void init() override {
        ZombieEntity::init();
        groundNav_ = nullptr;
        waterNav_ = std::make_unique<pathfinding::SwimmerPathNavigator>(*this, *world, false);
        // starting equipment (setEquipmentBasedOnDifficulty)
        if (double(rand_.nextFloat()) > 0.9) {
            const int i = rand_.nextInt(16);
            equipment_[0] = ItemStack{findItem(i < 10 ? "trident" : "fishing_rod"), 1};
        }
    }
    bool shouldBurnInDay() const override { return false; }
    bool shouldAttack(const LivingEntity* t) const { return t ? (!(WorldHooks::isDaytime && WorldHooks::isDaytime()) || t->isInWater()) : false; }
    bool isPushedByWater() const override { return !isSwimming(); }
    void setSwimmingUp(bool v) { swimmingUp_ = v; }
    bool isSwimmingUp() const { return swimmingUp_; }
    bool wantsToSwim() const {  // func_204715_dF
        if (swimmingUp_) return true;
        const LivingEntity* t = getAttackTarget();
        return t && t->isInWater();
    }
    void travel(const Vec3d& in) override {
        if (isServerWorld() && isInWater() && wantsToSwim()) {
            moveRelative(0.01f, in);
            move(MoverType::Self, getMotion());
            setMotion(getMotion().scale(0.9));
        } else {
            ZombieEntity::travel(in);
        }
    }
    void updateSwimming() override {
        if (isServerWorld() && isInWater() && wantsToSwim()) { navOverride_ = waterNav_.get(); swimming = true; }
        else { navOverride_ = nullptr; swimming = false; }
    }
    void attackEntityWithRangedAttack(LivingEntity& target, float) override {
        auto trident = std::make_unique<TridentEntity>(world, *this);
        const double d0 = target.posX - posX, d1 = target.getBoundingBox().minY + double(target.getHeight() / 3.0f) - trident->posY, d2 = target.posZ - posZ;
        const double d3 = std::sqrt(d0 * d0 + d2 * d2);
        trident->shoot(d0, d1 + d3 * double(0.2f), d2, 1.6f, float(14 - WorldHooks::difficultyId * 4));
        if (WorldHooks::addEntity) WorldHooks::addEntity(std::move(trident));
    }
    bool isCloseToPathTarget() {
        const pathfinding::Path* path = getNavigator()->getPath();
        if (!path) return false;
        const double d0 = getDistanceSq(path->targetX(), path->targetY(), path->targetZ());
        return d0 < 4.0;
    }

protected:
    struct DrownedMove : ai::MovementController {
        explicit DrownedMove(DrownedEntity& d) : MovementController(d), drowned(d) {}
        void tick() override {
            LivingEntity* t = drowned.getAttackTarget();
            if (drowned.wantsToSwim() && drowned.isInWater()) {
                if ((t && t->posY > drowned.posY) || drowned.swimmingUp_) drowned.setMotion(drowned.getMotion().add(0.0, 0.002, 0.0));
                if (action_ != Action::MoveTo || drowned.getNavigator()->noPath()) { drowned.setAIMoveSpeed(0.0f); return; }
                const double d0 = posX_ - drowned.posX, d1 = posY_ - drowned.posY, d2 = posZ_ - drowned.posZ;
                const double d3 = std::sqrt(d0 * d0 + d1 * d1 + d2 * d2);
                const double dy = d1 / d3;
                const float f = float(std::atan2(d2, d0) * double(180.0f / 3.14159265f)) - 90.0f;
                drowned.rotationYaw = limitAngle(drowned.rotationYaw, f, 90.0f);
                drowned.renderYawOffset = drowned.rotationYaw;
                const float f1 = float(speed_ * drowned.getAttribute(attr::MOVEMENT_SPEED)->value());
                const float f2 = drowned.getAIMoveSpeed() + (f1 - drowned.getAIMoveSpeed()) * 0.125f;
                drowned.setAIMoveSpeed(f2);
                drowned.setMotion(drowned.getMotion().add(double(f2) * d0 * 0.005, double(f2) * dy * 0.1, double(f2) * d2 * 0.005));
            } else {
                if (!drowned.onGround) drowned.setMotion(drowned.getMotion().add(0.0, -0.008, 0.0));
                MovementController::tick();
            }
        }
        DrownedEntity& drowned;
    };
    struct AttackGoal : ai::ZombieAttackGoal {
        AttackGoal(DrownedEntity& d, double s, bool lm) : ZombieAttackGoal(d, s, lm), drowned(d) {}
        bool shouldExecute() override { return ZombieAttackGoal::shouldExecute() && drowned.shouldAttack(drowned.getAttackTarget()); }
        bool shouldContinueExecuting() override { return ZombieAttackGoal::shouldContinueExecuting() && drowned.shouldAttack(drowned.getAttackTarget()); }
        DrownedEntity& drowned;
    };
    struct TridentAttackGoal : ai::RangedAttackGoal {
        TridentAttackGoal(DrownedEntity& d, double speed, int interval, float radius) : RangedAttackGoal(d, d, speed, interval, radius), drowned(d) {}
        bool shouldExecute() override { return RangedAttackGoal::shouldExecute() && drowned.isHolding("trident"); }
        void startExecuting() override { RangedAttackGoal::startExecuting(); drowned.setAggroed(true); drowned.setActiveHand(); }
        void resetTask() override { RangedAttackGoal::resetTask(); drowned.resetActiveHand(); drowned.setAggroed(false); }
        DrownedEntity& drowned;
    };
    struct GoToWaterGoal : ai::Goal {
        GoToWaterGoal(DrownedEntity& c, double s) : creature(c), speed(s) { setMutexFlags(flags({Flag::Move})); }
        bool shouldExecute() override {
            if (!(WorldHooks::isDaytime && WorldHooks::isDaytime())) return false;
            if (creature.isInWater()) return false;
            JavaRandom& r = creature.getRNG();
            const BlockPos p{int(std::floor(creature.posX)), int(std::floor(creature.getBoundingBox().minY)), int(std::floor(creature.posZ))};
            for (int i = 0; i < 10; ++i) {
                const BlockPos q{p.x + r.nextInt(20) - 10, p.y + 2 - r.nextInt(8), p.z + r.nextInt(20) - 10};
                if (creature.world->getBlock(q.x, q.y, q.z) == BlockId::Water) { x = q.x; y = q.y; z = q.z; return true; }
            }
            return false;
        }
        bool shouldContinueExecuting() override { return !creature.getNavigator()->noPath(); }
        void startExecuting() override { creature.getNavigator()->tryMoveToXYZ(x, y, z, speed); }
        DrownedEntity& creature;
        double x = 0, y = 0, z = 0, speed;
    };
    struct GoToBeachGoal : ai::MoveToBlockGoal {
        GoToBeachGoal(DrownedEntity& d, double s) : MoveToBlockGoal(d, s, 8, 2), drowned(d) {}
        bool shouldExecute() override {
            return MoveToBlockGoal::shouldExecute() && !(WorldHooks::isDaytime && WorldHooks::isDaytime()) && drowned.isInWater() && drowned.posY >= double(kSeaLevel - 3);
        }
        bool shouldMoveTo(const BlockPos& p) override {
            const World& w = *drowned.world;
            return isAir(w.getBlock(p.x, p.y + 1, p.z)) && isAir(w.getBlock(p.x, p.y + 2, p.z)) && blockInfo(w.getBlock(p.x, p.y, p.z)).opaque;
        }
        DrownedEntity& drowned;
    };
    struct SwimUpGoal : ai::Goal {
        SwimUpGoal(DrownedEntity& d, double s, int ty) : drowned(d), speed(s), targetY(ty) {}
        bool shouldExecute() override { return !(WorldHooks::isDaytime && WorldHooks::isDaytime()) && drowned.isInWater() && drowned.posY < double(targetY - 2); }
        bool shouldContinueExecuting() override { return shouldExecute() && !obstructed; }
        void tick() override {
            if (drowned.posY < double(targetY - 1) && (drowned.getNavigator()->noPath() || drowned.isCloseToPathTarget())) {
                auto v = ai::RandomPositionGenerator::findRandomTargetBlockTowards(drowned, 4, 8, util::Vec3d(drowned.posX, double(targetY - 1), drowned.posZ));
                if (!v) { obstructed = true; return; }
                drowned.getNavigator()->tryMoveToXYZ(v->x, v->y, v->z, speed);
            }
        }
        void startExecuting() override { drowned.setSwimmingUp(true); obstructed = false; }
        void resetTask() override { drowned.setSwimmingUp(false); }
        DrownedEntity& drowned;
        double speed;
        int targetY;
        bool obstructed = false;
    };
    static constexpr int kSeaLevel = 63;
    void applyEntityAI() override {
        using namespace ai;
        goalSelector.addGoal(1, std::make_unique<GoToWaterGoal>(*this, 1.0));
        goalSelector.addGoal(2, std::make_unique<TridentAttackGoal>(*this, 1.0, 40, 10.0f));
        goalSelector.addGoal(2, std::make_unique<AttackGoal>(*this, 1.0, false));
        goalSelector.addGoal(5, std::make_unique<GoToBeachGoal>(*this, 1.0));
        goalSelector.addGoal(6, std::make_unique<SwimUpGoal>(*this, 1.0, kSeaLevel));
        goalSelector.addGoal(7, std::make_unique<RandomWalkingGoal>(*this, 1.0));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this));
        targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true, false,
                                                                                [this](const LivingEntity& t) { return shouldAttack(&t); }));
    }
    std::unique_ptr<pathfinding::SwimmerPathNavigator> waterNav_;
    pathfinding::PathNavigator* groundNav_ = nullptr;
    bool swimmingUp_ = false;
};

}  // namespace mc::entity
