// net.minecraft.entity.monster.GhastEntity: a 4x4 floater that drifts within 16 blocks of its spawn point, hunts
// players within 100 blocks (only when the height difference is at most 4), charges 20 ticks and fires an explosive
// fireball; a player-shot fireball kills it instantly; drops gunpowder and ghast tears.
// Not yet: the scream/ambient sounds, shooting texture, fireball particles.
#pragma once

#include "entity/ai/goal/Goal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/controller/Controllers.hpp"
#include "entity/monster/MonsterEntity.hpp"
#include "entity/projectile/FireballEntity.hpp"
#include "util/math/AxisAlignedBB.hpp"

namespace mc::entity {

class GhastEntity : public MonsterEntity {
public:
    GhastEntity(const EntityType& t, World* w) : MonsterEntity(t, w) {
        moveController_ = std::make_unique<MoveHelper>(*this);
        experienceValue = 5;
    }
    static const EntityType& ghastType() {
        static EntityType t = [] {
            EntityType e; e.name = "ghast"; e.classification = EntityClassification::Monster;
            e.size = EntitySize::flexible(4.0f, 4.0f); e.immuneToFire = true; return e;
        }();
        return t;
    }
    explicit GhastEntity(World* w) : GhastEntity(ghastType(), w) {}
    void init() override {
        MonsterEntity::init();
        spawnX_ = posX; spawnY_ = posY; spawnZ_ = posZ;
    }
    bool isAttacking() const { return attacking_; }
    int getFireballStrength() const { return explosionStrength_; }
    // a player's own fireball reflection one-shots the ghast (GhastEntity.attackEntityFrom)
    bool attackEntityFrom(const DamageSource& source, float amount) override {
        if (isInvulnerableTo(source)) return false;
        Entity* direct = source.getImmediateSource();
        Entity* trueSrc = source.getTrueSource();
        if (direct && direct->getType().name == "fireball" && trueSrc && trueSrc->isPlayerEntity()) {
            LivingEntity::attackEntityFrom(source, 1000.0f);
            return true;
        }
        return MonsterEntity::attackEntityFrom(source, amount);
    }
    void tick() override {
        setNoGravity(true);  // FlyingEntity
        MonsterEntity::tick();
        if (WorldHooks::difficultyId == 0) remove();  // peaceful: ghasts vanish
    }
    float getEyeHeight(Pose, const EntitySize&) const override { return 2.6f; }

protected:
    void registerGoals() override {
        goalSelector.addGoal(5, std::make_unique<RandomFlyGoal>(*this));
        goalSelector.addGoal(7, std::make_unique<LookAroundGoal>(*this));
        goalSelector.addGoal(7, std::make_unique<FireballAttackGoal>(*this));
        targetSelector.addGoal(1, std::make_unique<ai::NearestAttackableTargetGoal>(
            *this, [this](const Entity& e) { return e.isPlayerEntity() && std::abs(e.posY - posY) <= 4.0; }, true, 10, true));
    }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(10.0);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(100.0);
    }

    // GhastEntity.MoveHelperController: no gravity, pushes motion toward the target at 0.1 per course change,
    // and refuses courses that would fly into blocks
    struct MoveHelper : ai::MovementController {
        explicit MoveHelper(GhastEntity& g) : ai::MovementController(g), ghast_(g) {}
        void tick() override {
            if (getAction() != Action::MoveTo) return;
            if (--courseCooldown_ <= 0) {
                courseCooldown_ = ghast_.rand_.nextInt(5) + 2;
                Vec3d dir(posX_ - ghast_.posX, posY_ - ghast_.posY, posZ_ - ghast_.posZ);
                const double d0 = dir.length();
                dir = dir.normalize();
                if (courseClear(dir, int(std::ceil(d0)))) ghast_.setMotion(ghast_.getMotion().add(dir.scale(0.1)));
                else {
                    action_ = Action::Wait;
                }
            }
        }
        bool courseClear(const Vec3d& dir, int steps) {
            AxisAlignedBB box = ghast_.getBoundingBox();
            for (int i = 1; i < steps; ++i) {
                box = box.offset(dir);
                if (!ghast_.isCollisionBoxesEmpty(box)) return false;
            }
            return true;
        }
        GhastEntity& ghast_;
        int courseCooldown_ = 0;
    };

    // GhastEntity.RandomFlyGoal: a new course every time the old one finishes or strays too far
    struct RandomFlyGoal : ai::Goal {
        explicit RandomFlyGoal(GhastEntity& g) : ghast_(g) { setMutexFlags(flags({Flag::Move})); }
        bool shouldExecute() override {
            ai::MovementController& h = static_cast<ai::MovementController&>(*ghast_.moveController_);
            if (!h.isUpdating()) return true;
            const double d = (h.getX() - ghast_.posX) * (h.getX() - ghast_.posX) + (h.getY() - ghast_.posY) * (h.getY() - ghast_.posY) + (h.getZ() - ghast_.posZ) * (h.getZ() - ghast_.posZ);
            return d < 1.0 || d > 3600.0;
        }
        bool shouldContinueExecuting() override { return false; }
        void startExecuting() override {
            ai::MovementController& h = static_cast<ai::MovementController&>(*ghast_.moveController_);
            h.setMoveTo(ghast_.spawnX_ + (ghast_.rand_.nextDouble() - ghast_.rand_.nextDouble()) * 16.0,
                         ghast_.spawnY_ + (ghast_.rand_.nextDouble() - ghast_.rand_.nextDouble()) * 16.0,
                         ghast_.spawnZ_ + (ghast_.rand_.nextDouble() - ghast_.rand_.nextDouble()) * 16.0, 10.0);
        }
        GhastEntity& ghast_;
    };

    // GhastEntity.LookAroundGoal: face the motion direction, or the player within 64 blocks
    struct LookAroundGoal : ai::Goal {
        explicit LookAroundGoal(GhastEntity& g) : ghast_(g) { setMutexFlags(flags({Flag::Look})); }
        bool shouldExecute() override { return true; }
        void tick() override {
            LivingEntity* target = ghast_.getAttackTarget();
            if (!target) {
                const Vec3d m = ghast_.getMotion();
                ghast_.rotationYaw = -float(std::atan2(m.x, m.z)) * (180.0f / 3.1415927f);
                ghast_.renderYawOffset = ghast_.rotationYaw;
            } else if (target->getDistanceSq(ghast_) < 4096.0) {
                ghast_.rotationYaw = -float(std::atan2(target->posX - ghast_.posX, target->posZ - ghast_.posZ)) * (180.0f / 3.1415927f);
                ghast_.renderYawOffset = ghast_.rotationYaw;
            }
        }
        GhastEntity& ghast_;
    };

    // GhastEntity.FireballAttackGoal: 10-tick charge flash, fire at 20, then a 40-tick pause
    struct FireballAttackGoal : ai::Goal {
        explicit FireballAttackGoal(GhastEntity& g) : ghast_(g) { setMutexFlags(flags({Flag::Look})); }
        bool shouldExecute() override { return ghast_.getAttackTarget() != nullptr; }
        void startExecuting() override { attackTimer_ = 0; }
        void resetTask() override { ghast_.attacking_ = false; }
        void tick() override {
            LivingEntity* target = ghast_.getAttackTarget();
            if (!target) return;
            if (target->getDistanceSq(ghast_) < 4096.0 && ghast_.canEntityBeSeen(*target)) {
                ++attackTimer_;
                if (attackTimer_ == 20) {
                    const Vec3d look = ghast_.getLook();
                    const double d2 = target->posX - (ghast_.posX + look.x * 4.0);
                    const double d3 = target->getBoundingBox().minY + double(target->getHeight()) * 0.5 - (0.5 + ghast_.posY + double(ghast_.getHeight()) * 0.5);
                    const double d4 = target->posZ - (ghast_.posZ + look.z * 4.0);
                    if (WorldHooks::addEntity) {
                        auto fb = std::make_unique<FireballEntity>(ghast_.world, ghast_, d2, d3, d4, false);
                        fb->explosionPower = ghast_.getFireballStrength();
                        fb->setPosition(ghast_.posX + look.x * 4.0, ghast_.posY + double(ghast_.getHeight()) * 0.5 + 0.5, ghast_.posZ + look.z * 4.0);
                        WorldHooks::addEntity(std::move(fb));
                    }
                    attackTimer_ = -40;
                }
            } else if (attackTimer_ > 0) {
                --attackTimer_;
            }
            ghast_.attacking_ = attackTimer_ > 10;
        }
        GhastEntity& ghast_;
        int attackTimer_ = 0;
    };

    friend struct MoveHelper;
    friend struct RandomFlyGoal;
    friend struct LookAroundGoal;
    friend struct FireballAttackGoal;
    double spawnX_ = 0, spawnY_ = 0, spawnZ_ = 0;
    int explosionStrength_ = 1;
    bool attacking_ = false;
};

}  // namespace mc::entity
