// net.minecraft.entity.MobEntity: a LivingEntity driven by goals, controllers and a navigator.
// Not yet ported: leashes, picking up / swapping equipment, equipment-by-difficulty, loot tables, NBT, riding, spawn eggs,
// ambient sounds. Equipment storage is LivingEntity's equipment_ array (0 main hand, 1 off hand, 2..5 feet..head).
#pragma once

#include <map>
#include <memory>

#include "entity/LivingEntity.hpp"
#include "entity/ai/controller/Controllers.hpp"
#include "entity/ai/EntitySenses.hpp"
#include "entity/ai/goal/Goal.hpp"
#include "pathfinding/PathMob.hpp"
#include "pathfinding/PathNavigator.hpp"

namespace mc::entity {

class MobEntity : public LivingEntity {
public:
    MobEntity(const EntityType& type, World* world);
    ~MobEntity() override;

    void init() override;  // LivingEntity::init() then registerGoals() (constructors cannot call virtuals)

    ai::GoalSelector goalSelector, targetSelector;
    ai::LookController& getLookController() { return *lookController_; }
    ai::MovementController& getMoveHelper() { return *moveController_; }
    ai::JumpController& getJumpController() { return *jumpController_; }
    pathfinding::PathNavigator* getNavigator() { return navOverride_ ? navOverride_ : navigator_.get(); }
    pathfinding::PathMob& pathMob() { return *pathView_; }

    LivingEntity* getAttackTarget() const { return attackTarget_; }
    virtual void setAttackTarget(LivingEntity* t) { attackTarget_ = t; }
    virtual bool canAttackType(const EntityType&) const { return true; }
    bool canAttack(const LivingEntity& target) const { return !(target.isPlayerEntity() && target.isCreativePlayer()); }
    bool attackEntityAsMob(Entity* target) override;

    float getPathPriority(pathfinding::PathNodeType t) const { auto it = pathPriority_.find(t); return it == pathPriority_.end() ? pathfinding::priority(t) : it->second; }
    void setPathPriority(pathfinding::PathNodeType t, float v) { pathPriority_[t] = v; }
    virtual int getMaxFallHeight() const;

    void setMoveForward(float v) { moveForward = v; }
    void setMoveVertical(float v) { moveVertical = v; }
    void setMoveStrafing(float v) { moveStrafing = v; }
    void setAIMoveSpeed(float s) override { LivingEntity::setAIMoveSpeed(s); setMoveForward(s); }
    virtual int getVerticalFaceSpeed() const { return 40; }
    virtual int getHorizontalFaceSpeed() const { return 75; }
    virtual int func_213396_dB() const { return 10; }
    void faceEntity(Entity& e, float maxYawIncrease, float maxPitchIncrease);

    // despawning and spawning
    virtual bool canDespawn(double) const { return true; }
    virtual bool preventDespawn() const { return false; }
    bool isNoDespawnRequired() const { return persistenceRequired_; }
    void enablePersistence() { persistenceRequired_ = true; }
    virtual int getMaxSpawnedInChunk() const { return 4; }
    virtual bool canSpawn() const { return true; }

    // flags
    void setNoAI(bool v) { noAI_ = v; }
    bool isAIDisabled() const { return noAI_; }
    void setAggroed(bool v) { aggressive = v; }
    bool isAggressive() const { return aggressive; }
    bool isServerWorld() const { return !noAI_; }
    bool aggressive = false;
    int livingSoundTime = 0;

    // home position (WanderGoal / restriction goals use it)
    bool isWithinHomeDistanceCurrentPosition() const { return isWithinHomeDistanceFromPosition({int(std::floor(posX)), int(std::floor(posY)), int(std::floor(posZ))}); }
    bool isWithinHomeDistanceFromPosition(const BlockPos& p) const;
    void setHomePosAndDistance(const BlockPos& p, int dist) { home_ = p; maxHomeDistance_ = float(dist); }
    const BlockPos& getHomePosition() const { return home_; }
    float getMaximumHomeDistance() const { return maxHomeDistance_; }
    bool detachHome() const { return maxHomeDistance_ != -1.0f; }  // vanilla's (misleading) name: true when a home is set
    bool hasHome() const { return detachHome(); }
    void clearHome() { maxHomeDistance_ = -1.0f; }
    ai::EntitySenses& getEntitySenses() { return senses_; }

    void livingTick() override;
    void baseTick() override;
    void tick() override;

protected:
    virtual void registerGoals() {}
    void registerAttributes() override;
    virtual std::unique_ptr<pathfinding::PathNavigator> createNavigator();  // GroundPathNavigator by default
    virtual void checkDespawn();
    virtual void updateAITasks() {}
    virtual bool isInDaylight();
    void updateEntityActionState() override;
    float updateDistance(float bodyYaw, float distance) override;
    bool isMovementBlocked() const override { return LivingEntity::isMovementBlocked() || noAI_; }

    std::unique_ptr<ai::LookController> lookController_;
    std::unique_ptr<ai::MovementController> moveController_;
    std::unique_ptr<ai::JumpController> jumpController_;
    std::unique_ptr<ai::BodyController> bodyController_;
    std::unique_ptr<pathfinding::PathNavigator> navigator_;
    pathfinding::PathNavigator* navOverride_ = nullptr;  // a mob with two navigators (drowned) points this at the active one
    std::unique_ptr<pathfinding::PathMob> pathView_;
    ai::EntitySenses senses_{*this};
    LivingEntity* attackTarget_ = nullptr;
    std::map<pathfinding::PathNodeType, float> pathPriority_;
    bool persistenceRequired_ = false, noAI_ = false;
    BlockPos home_{};
    float maxHomeDistance_ = -1.0f;
};

}  // namespace mc::entity
