// net.minecraft.entity.monster.VexEntity: a small flying ghost (14 health, 4 damage) that ignores walls, charges at its target and starves away after a limited
// life. Summoned by evokers; it copies its owner's target.
#pragma once

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/monster/AbstractIllagerEntity.hpp"

namespace mc::entity {

class VexEntity : public MonsterEntity {
public:
    VexEntity(const EntityType& t, World* w) : MonsterEntity(t, w) {
        moveController_ = std::make_unique<VexMove>(*this);
        experienceValue = 3;
    }
    static const EntityType& vexType() {
        static EntityType t = [] { EntityType e; e.name = "vex"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.4f, 0.8f); e.immuneToFire = true; return e; }();
        return t;
    }
    explicit VexEntity(World* w) : VexEntity(vexType(), w) {}
    void init() override { MonsterEntity::init(); equipment_[0] = ItemStack{findItem("iron_sword"), 1}; }
    void tick() override {
        noClip = true;
        MonsterEntity::tick();
        noClip = false;
        setNoGravity(true);
        if (limitedLifespan_ && --limitedLifeTicks_ <= 0) {
            limitedLifeTicks_ = 20;
            attackEntityFrom(DamageSource::STARVE, 1.0f);
        }
    }
    bool isOnSameTeam(const Entity& e) const override {
        if (MonsterEntity::isOnSameTeam(e)) return true;
        if (owner_ && &e == owner_) return true;
        const VexEntity* v = dynamic_cast<const VexEntity*>(&e);
        return v && v->owner_ && v->owner_ == owner_;
    }
    float getBrightness() const { return 1.0f; }
    MobEntity* getOwner() const { return owner_; }
    void setOwner(MobEntity* o) { owner_ = o; }
    const BlockPos* getBoundOrigin() const { return hasOrigin_ ? &origin_ : nullptr; }
    void setBoundOrigin(const BlockPos& p) { origin_ = p; hasOrigin_ = true; }
    void setLimitedLife(int ticks) { limitedLifespan_ = true; limitedLifeTicks_ = ticks; }
    bool isCharging() const { return charging_; }
    void setCharging(bool c) { charging_ = c; }
    void fall(float, float) override {}
    void updateFallState(double, bool, BlockId) override {}
    bool canTriggerWalking() const override { return false; }

protected:
    struct VexMove : ai::MovementController {
        explicit VexMove(VexEntity& v) : MovementController(v), vex(v) {}
        void tick() override {
            if (action_ != Action::MoveTo) return;
            const Vec3d d(posX_ - vex.posX, posY_ - vex.posY, posZ_ - vex.posZ);
            const double len = d.length();
            if (len < vex.getBoundingBox().getAverageEdgeLength()) {
                action_ = Action::Wait;
                vex.setMotion(vex.getMotion().scale(0.5));
            } else {
                vex.setMotion(vex.getMotion().add(d.scale(speed_ * 0.05 / len)));
                if (!vex.getAttackTarget()) {
                    const Vec3d m = vex.getMotion();
                    vex.rotationYaw = -float(std::atan2(m.x, m.z)) * (180.0f / 3.14159265f);
                } else {
                    const double d2 = vex.getAttackTarget()->posX - vex.posX, d1 = vex.getAttackTarget()->posZ - vex.posZ;
                    vex.rotationYaw = -float(std::atan2(d2, d1)) * (180.0f / 3.14159265f);
                }
                vex.renderYawOffset = vex.rotationYaw;
            }
        }
        VexEntity& vex;
    };
    struct ChargeAttack : ai::Goal {
        explicit ChargeAttack(VexEntity& v) : vex(v) { setMutexFlags(flags({Flag::Move})); }
        bool shouldExecute() override {
            return vex.getAttackTarget() && !vex.getMoveHelper().isUpdating() && vex.getRNG().nextInt(7) == 0 && vex.getDistanceSq(*vex.getAttackTarget()) > 4.0;
        }
        bool shouldContinueExecuting() override { return vex.getMoveHelper().isUpdating() && vex.isCharging() && vex.getAttackTarget() && vex.getAttackTarget()->isAlive(); }
        void startExecuting() override {
            LivingEntity* t = vex.getAttackTarget();
            vex.getMoveHelper().setMoveTo(t->posX, t->posY + double(t->getEyeHeight()), t->posZ, 1.0);
            vex.setCharging(true);
        }
        void resetTask() override { vex.setCharging(false); }
        void tick() override {
            LivingEntity* t = vex.getAttackTarget();
            if (vex.getBoundingBox().intersects(t->getBoundingBox())) {
                vex.attackEntityAsMob(t);
                vex.setCharging(false);
            } else if (vex.getDistanceSq(*t) < 9.0) {
                vex.getMoveHelper().setMoveTo(t->posX, t->posY + double(t->getEyeHeight()), t->posZ, 1.0);
            }
        }
        VexEntity& vex;
    };
    struct MoveRandom : ai::Goal {
        explicit MoveRandom(VexEntity& v) : vex(v) { setMutexFlags(flags({Flag::Move})); }
        bool shouldExecute() override { return !vex.getMoveHelper().isUpdating() && vex.getRNG().nextInt(7) == 0; }
        bool shouldContinueExecuting() override { return false; }
        void tick() override {
            BlockPos origin = vex.getBoundOrigin() ? *vex.getBoundOrigin() : BlockPos{int(std::floor(vex.posX)), int(std::floor(vex.posY)), int(std::floor(vex.posZ))};
            JavaRandom& r = vex.getRNG();
            for (int i = 0; i < 3; ++i) {
                const BlockPos p{origin.x + r.nextInt(15) - 7, origin.y + r.nextInt(11) - 5, origin.z + r.nextInt(15) - 7};
                if (isAir(vex.world->getBlock(p.x, p.y, p.z))) {
                    vex.getMoveHelper().setMoveTo(p.x + 0.5, p.y + 0.5, p.z + 0.5, 0.25);
                    if (!vex.getAttackTarget()) vex.getLookController().setLookPosition(p.x + 0.5, p.y + 0.5, p.z + 0.5, 180.0f, 20.0f);
                    break;
                }
            }
        }
        VexEntity& vex;
    };
    struct CopyOwnerTarget : ai::TargetGoal {
        explicit CopyOwnerTarget(VexEntity& v) : TargetGoal(v, false), vex(v) { pred_.setLineOfSiteRequired().setUseInvisibilityCheck(); }
        bool shouldExecute() override { return vex.owner_ && vex.owner_->getAttackTarget() && isSuitableTarget(vex.owner_->getAttackTarget(), pred_); }
        void startExecuting() override { vex.setAttackTarget(vex.owner_->getAttackTarget()); TargetGoal::startExecuting(); }
        VexEntity& vex;
        EntityPredicate pred_;
    };
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(4, std::make_unique<ChargeAttack>(*this));
        goalSelector.addGoal(8, std::make_unique<MoveRandom>(*this));
        goalSelector.addGoal(9, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 3.0f, 1.0f));
        goalSelector.addGoal(10, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return dynamic_cast<const MobEntity*>(&e) != nullptr; }, false, 8.0f));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this, std::vector<EntityFilter>{[](const Entity& e) { return dynamic_cast<const AbstractIllagerEntity*>(&e) != nullptr; }}));
        targetSelector.addGoal(2, std::make_unique<CopyOwnerTarget>(*this));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
    }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(14.0);
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(4.0);
    }

private:
    MobEntity* owner_ = nullptr;
    BlockPos origin_{};
    bool hasOrigin_ = false, limitedLifespan_ = false, charging_ = false;
    int limitedLifeTicks_ = 0;
};

}  // namespace mc::entity
