// net.minecraft.entity.passive.fish.AbstractFishEntity + CodEntity + SalmonEntity: swim randomly, flee players and anything that hurt
// them, flop on land. Not yet: water bucket pickup.
#pragma once

#include "entity/ai/goal/AvoidEntityGoal.hpp"
#include "entity/ai/goal/PanicGoal.hpp"
#include "entity/ai/goal/RandomSwimmingGoal.hpp"
#include "entity/passive/WaterMobEntity.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity {

class AbstractFishEntity : public WaterMobEntity {
public:
    AbstractFishEntity(const EntityType& t, World* w) : WaterMobEntity(t, w) {
        struct FishMove : ai::MovementController {
            explicit FishMove(AbstractFishEntity& f) : MovementController(f), fish(f) {}
            void tick() override {
                if (fish.areEyesInFluid(FluidType::Water)) fish.setMotion(fish.getMotion().add(0.0, 0.005, 0.0));
                if (action_ == Action::MoveTo && fish.getNavigator() && !fish.getNavigator()->noPath()) {
                    const double d0 = posX_ - fish.posX, d1 = posY_ - fish.posY, d2 = posZ_ - fish.posZ;
                    const double d3 = std::sqrt(d0 * d0 + d1 * d1 + d2 * d2);
                    const double dy = d1 / d3;
                    const float f = float(std::atan2(d2, d0) * (180.0 / 3.14159265358979)) - 90.0f;
                    fish.rotationYaw = limitAngle(fish.rotationYaw, f, 90.0f);
                    fish.renderYawOffset = fish.rotationYaw;
                    const float f1 = float(speed_ * fish.getAttribute(attr::MOVEMENT_SPEED)->value());
                    fish.setAIMoveSpeed(fish.getAIMoveSpeed() + (f1 - fish.getAIMoveSpeed()) * 0.125f);  // MathHelper.lerp(0.125, ...)
                    fish.setMotion(fish.getMotion().add(0.0, double(fish.getAIMoveSpeed()) * dy * 0.1, 0.0));
                } else {
                    fish.setAIMoveSpeed(0.0f);
                }
            }
            AbstractFishEntity& fish;
        };
        moveController_ = std::make_unique<FishMove>(*this);
    }
    float getEyeHeight(Pose, const EntitySize& s) const override { return s.height * 0.65f; }
    bool preventDespawn() const override { return false; }
    bool canDespawn(double) const override { return !persistenceRequired_; }
    int getMaxSpawnedInChunk() const override { return 8; }
    void travel(const Vec3d& in) override {
        if (isServerWorld() && isInWater()) {
            moveRelative(0.01f, in);
            move(MoverType::Self, getMotion());
            setMotion(getMotion().scale(0.9));
            if (!getAttackTarget()) setMotion(getMotion().add(0.0, -0.005, 0.0));
        } else {
            WaterMobEntity::travel(in);
        }
    }
    void livingTick() override {
        if (!isInWater() && onGround && collidedVertically) {  // flop around on land
            setMotion(getMotion().add(double((rand_.nextFloat() * 2.0f - 1.0f) * 0.05f), double(0.4f), double((rand_.nextFloat() * 2.0f - 1.0f) * 0.05f)));
            onGround = false;
        }
        WaterMobEntity::livingTick();
    }

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<PanicGoal>(*this, 1.25));
        goalSelector.addGoal(2, std::make_unique<AvoidEntityGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, 8.0f, 1.6, 1.4));
        struct FishSwim : RandomSwimmingGoal {
            explicit FishSwim(AbstractFishEntity& f) : RandomSwimmingGoal(f, 1.0, 40), fish(f) {}
            bool shouldExecute() override { return RandomSwimmingGoal::shouldExecute(); }
            AbstractFishEntity& fish;
        };
        goalSelector.addGoal(4, std::make_unique<FishSwim>(*this));
    }
    std::unique_ptr<pathfinding::PathNavigator> createNavigator() override { return std::make_unique<pathfinding::SwimmerPathNavigator>(*this, *world, false); }
    void registerAttributes() override {
        WaterMobEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(3.0);
    }
};

}  // namespace mc::entity
