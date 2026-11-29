// net.minecraft.entity.passive.SquidEntity: drifts in random directions, jets away from whatever hurt it, sinks on land.
// Not yet: ink particles and the ink sac loot hook (loot comes from the data pack table), glow squid.
#pragma once

#include "entity/ai/goal/Goal.hpp"
#include "entity/passive/WaterMobEntity.hpp"
#include "world/World.hpp"

namespace mc::entity {

class SquidEntity : public WaterMobEntity {
public:
    SquidEntity(const EntityType& t, World* w) : WaterMobEntity(t, w) {
        rand_.setSeed(static_cast<int64_t>(getEntityId()));
        rotationVelocity_ = 1.0f / (rand_.nextFloat() + 1.0f) * 0.2f;
    }
    static const EntityType& squidType() {
        static EntityType t = [] { EntityType e; e.name = "squid"; e.classification = EntityClassification::WaterCreature; e.size = EntitySize::flexible(0.8f, 0.8f); return e; }();
        return t;
    }
    explicit SquidEntity(World* w) : SquidEntity(squidType(), w) {}
    float getEyeHeight(Pose, const EntitySize& s) const override { return s.height * 0.5f; }
    bool canTriggerWalking() const override { return false; }
    void setMovementVector(float x, float y, float z) { vx_ = x; vy_ = y; vz_ = z; }
    bool hasMovementVector() const { return vx_ != 0.0f || vy_ != 0.0f || vz_ != 0.0f; }
    float tentacleAngle = 0, lastTentacleAngle = 0, squidPitch = 0, prevSquidPitch = 0, squidYaw = 0, squidRotation = 0, prevSquidRotation = 0;

    void livingTick() override {
        WaterMobEntity::livingTick();
        prevSquidPitch = squidPitch;
        prevSquidRotation = squidRotation;
        lastTentacleAngle = tentacleAngle;
        squidRotation += rotationVelocity_;
        if (double(squidRotation) > 6.283185307179586) {
            squidRotation = float(double(squidRotation) - 6.283185307179586);
            if (rand_.nextInt(10) == 0) rotationVelocity_ = 1.0f / (rand_.nextFloat() + 1.0f) * 0.2f;
        }
        if (isInWater()) {
            if (squidRotation < 3.14159265f) {
                const float f = squidRotation / 3.14159265f;
                tentacleAngle = std::sin(f * f * 3.14159265f) * 3.14159265f * 0.25f;
                if (double(f) > 0.75) { randomMotionSpeed_ = 1.0f; rotateSpeed_ = 1.0f; }
                else rotateSpeed_ *= 0.8f;
            } else {
                tentacleAngle = 0.0f;
                randomMotionSpeed_ *= 0.9f;
                rotateSpeed_ *= 0.99f;
            }
            setMotion(double(vx_ * randomMotionSpeed_), double(vy_ * randomMotionSpeed_), double(vz_ * randomMotionSpeed_));
            const Vec3d v = getMotion();
            const float f1 = std::sqrt(float(horizontalLengthSq(v)));
            renderYawOffset += (-float(std::atan2(v.x, v.z)) * (180.0f / 3.14159265f) - renderYawOffset) * 0.1f;
            rotationYaw = renderYawOffset;
            squidYaw = float(double(squidYaw) + 3.14159265358979 * double(rotateSpeed_) * 1.5);
            squidPitch += (-float(std::atan2(double(f1), v.y)) * (180.0f / 3.14159265f) - squidPitch) * 0.1f;
        } else {
            tentacleAngle = std::fabs(std::sin(squidRotation)) * 3.14159265f * 0.25f;
            double d0 = getMotion().y;
            if (!hasNoGravity()) d0 -= 0.08;
            setMotion(0.0, d0 * double(0.98f), 0.0);
            squidPitch = float(double(squidPitch) + double(-90.0f - squidPitch) * 0.02);
        }
    }
    bool attackEntityFrom(const DamageSource& s, float a) override { return WaterMobEntity::attackEntityFrom(s, a) && getRevengeTarget() != nullptr; }
    void travel(const Vec3d&) override { move(MoverType::Self, getMotion()); }

protected:
    void registerGoals() override;
    void registerAttributes() override {
        WaterMobEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(10.0);
    }

private:
    float randomMotionSpeed_ = 0, rotationVelocity_ = 0, rotateSpeed_ = 0, vx_ = 0, vy_ = 0, vz_ = 0;
};

namespace ai {
class SquidMoveRandomGoal : public Goal {
public:
    explicit SquidMoveRandomGoal(SquidEntity& s) : squid_(s) {}
    bool shouldExecute() override { return true; }
    void tick() override {
        const int i = squid_.idleTime;
        if (i > 100) {
            squid_.setMovementVector(0.0f, 0.0f, 0.0f);
        } else if (squid_.getRNG().nextInt(50) == 0 || !squid_.isInWater() || !squid_.hasMovementVector()) {
            const float f = squid_.getRNG().nextFloat() * 6.2831855f;
            const float f1 = std::cos(f) * 0.2f, f2 = -0.1f + squid_.getRNG().nextFloat() * 0.2f, f3 = std::sin(f) * 0.2f;
            squid_.setMovementVector(f1, f2, f3);
        }
    }

private:
    SquidEntity& squid_;
};

class SquidFleeGoal : public Goal {
public:
    explicit SquidFleeGoal(SquidEntity& s) : squid_(s) {}
    bool shouldExecute() override {
        LivingEntity* l = squid_.getRevengeTarget();
        return squid_.isInWater() && l && squid_.getDistanceSq(*l) < 100.0;
    }
    void startExecuting() override { tick_ = 0; }
    void tick() override {
        ++tick_;
        LivingEntity* l = squid_.getRevengeTarget();
        if (!l) return;
        util::Vec3d v(squid_.posX - l->posX, squid_.posY - l->posY, squid_.posZ - l->posZ);
        const BlockId b = squid_.world->getBlock(int(std::floor(squid_.posX + v.x)), int(std::floor(squid_.posY + v.y)), int(std::floor(squid_.posZ + v.z)));
        if (fluidState(b).type == FluidType::Water || isAir(b)) {
            const double d0 = v.length();
            if (d0 > 0.0) {
                v = v.normalize();
                float f = 3.0f;
                if (d0 > 5.0) f = float(double(f) - (d0 - 5.0) / 5.0);
                if (f > 0.0f) v = v.scale(double(f));
            }
            if (isAir(b)) v = v.subtract(0.0, v.y, 0.0);
            squid_.setMovementVector(float(v.x) / 20.0f, float(v.y) / 20.0f, float(v.z) / 20.0f);
        }
    }

private:
    SquidEntity& squid_;
    int tick_ = 0;
};
}  // namespace ai

inline void SquidEntity::registerGoals() {
    goalSelector.addGoal(0, std::make_unique<ai::SquidMoveRandomGoal>(*this));
    goalSelector.addGoal(1, std::make_unique<ai::SquidFleeGoal>(*this));
}

}  // namespace mc::entity
