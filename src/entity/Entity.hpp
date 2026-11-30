// net.minecraft.entity.Entity (part 1: identity, position, bounding box, ticking, fire, rotation).
// Deviations from vanilla: no EntityDataManager (flags, air, pose and name are plain fields since nothing is networked),
// no profiler sections, and portals / riding / piston handling arrive with the parts of Entity that need them.
#pragma once

#include <atomic>
#include <cmath>
#include <functional>
#include <optional>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include "core/JavaRandom.hpp"
#include "world/Block.hpp"
#include "world/Fluids.hpp"
#include "world/Survival.hpp"
#include "entity/EntityEnums.hpp"
#include "entity/EntityType.hpp"
#include "util/DamageSource.hpp"
#include "util/math/AxisAlignedBB.hpp"

namespace mc { class World; }

namespace mc::entity {

class Entity;

using util::AxisAlignedBB;
using util::DamageSource;
using util::Vec3d;

// What entities need from the surrounding game that the World class does not hold
struct WorldHooks {
    static std::function<Entity*(const Entity&)> closestPlayer;  // nearest player to an entity, or nullptr
    static std::function<std::vector<Entity*>()> allEntities;  // every entity incl. players, for target / look goals
    static std::function<bool()> isDaytime;
    static std::function<void(std::unique_ptr<Entity>)> addEntity;                       // World.addEntity
    static std::function<void(const ItemStack&, double, double, double)> dropItem;       // Entity.entityDropItem
    static std::function<void(Entity* source, double x, double y, double z, float power)> explode;  // World.createExplosion
    static int difficultyId;                                      // 0 peaceful .. 3 hard
};

// What a right click needs from the player side (held stack, creative flag, ways to hand items over)
struct InteractContext {
    ItemStack* held = nullptr;
    bool creative = false;
    std::function<void(const ItemStack&)> giveOrThrow;
};

class Entity {
public:
    Entity(const EntityType& type, World* world);
    virtual ~Entity() = default;

    // identity
    const EntityType& getType() const { return *type_; }
    int getEntityId() const { return entityId_; }
    void setEntityId(int id) { entityId_ = id; }
    const std::set<std::string>& getTags() const { return tags_; }
    bool addTag(const std::string& t) { return tags_.size() >= 1024 ? false : tags_.insert(t).second; }
    bool removeTag(const std::string& t) { return tags_.erase(t) != 0; }
    bool operator==(const Entity& o) const { return entityId_ == o.entityId_; }
    double getDistanceSq(const Entity& e) const { const double a = posX - e.posX, b = posY - e.posY, c = posZ - e.posZ; return a * a + b * b + c * c; }
    double getDistanceSq(double x, double y, double z) const { const double a = posX - x, b = posY - y, c = posZ - z; return a * a + b * b + c * c; }
    float getDistance(const Entity& e) const { return std::sqrt(float(getDistanceSq(e))); }
    virtual bool isOnSameTeam(const Entity&) const { return false; }  // scoreboard teams are not ported
    virtual double getVisibilityMultiplier(const Entity&) const { return 1.0; }  // invisibility / mob heads shrink detection range
    bool canEntityBeSeen(const Entity& e) const;  // line of sight between the two entities' eyes (collider blocks only)
    bool isBeingRidden() const { return false; }
    float getBrightness() const;  // World.getBrightness at the entity's eyes: sky light by daylight + nearby emitters (no light propagation exists yet, so caves read dark)
    static float brightnessAt(const World& w, int x, int y, int z);
    JavaRandom& getRNG() { return rand_; }
    virtual bool isAlive() const { return !removed; }
    virtual bool canBeCollidedWith() const { return false; }  // boats and shulkers; living entities override
    bool isBurning() const { return fire_ > 0; }
    void addVelocity(double x, double y, double z) { motion_ = motion_.add(x, y, z); }
    void setLocationAndAngles(double x, double y, double z, float yaw, float pitch) { posX = prevPosX = x; posY = prevPosY = y; posZ = prevPosZ = z; rotationYaw = yaw; rotationPitch = pitch; setPosition(x, y, z); }
    // World.rayTraceBlocks (COLLIDER, no fluids): the first point where the segment enters a collidable block
    static std::optional<Vec3d> rayTraceBlocks(const World& w, const Vec3d& from, const Vec3d& to);
    static std::vector<Entity*> entitiesWithinBox(const AxisAlignedBB& box) {
        std::vector<Entity*> out;
        if (WorldHooks::allEntities) for (Entity* e : WorldHooks::allEntities()) if (!e->removed && e->getBoundingBox().intersects(box)) out.push_back(e);
        return out;
    }
    virtual void addExhaustion(float) {}                   // PlayerEntity.addExhaustion (the hunger effect)
    virtual void addFoodStats(int, float) {}              // FoodStats.addStats (saturation effect)
    Vec3d getLook() const {  // Entity.getLook(1.0F)
        const float f = std::cos(-rotationYaw * 0.017453292f - 3.14159265f), f1 = std::sin(-rotationYaw * 0.017453292f - 3.14159265f);
        const float f2 = -std::cos(-rotationPitch * 0.017453292f), f3 = std::sin(-rotationPitch * 0.017453292f);
        return {double(f1 * f2), double(f3), double(f * f2)};
    }
    // LivingEntity.attemptTeleport: drops to the ground below the target and only commits when the box is free and dry
    bool attemptTeleport(double x, double y, double z);
    virtual void onCollideWithPlayer(Entity&) {}           // overlapping the player's box (slimes bite, items are picked up)
    virtual std::string getLootTableName() const { return "entities/" + type_->name; }  // empty: drops nothing
    virtual EntitySize getSizeFor(Pose) const { return type_->getSize(); }
    void recalculateSize() { size_ = getSizeFor(pose_); eyeHeight_ = getEyeHeight(pose_, size_); setPosition(posX, posY, posZ); }
    virtual bool processInteract(InteractContext&) { return false; }  // Entity.processInteract
    virtual bool isLivingEntity() const { return false; }
    virtual bool isPlayerEntity() const { return false; }
    virtual bool isCreativePlayer() const { return false; }
    virtual bool isSpectator() const { return false; }

    // lifecycle
    virtual void tick();
    virtual void baseTick();
    virtual void remove() { removed = true; }
    virtual void onKillCommand() { remove(); }

    // position / rotation / box
    virtual void setPosition(double x, double y, double z);
    void setRotation(float yaw, float pitch) { rotationYaw = std::fmod(yaw, 360.0f); rotationPitch = std::fmod(pitch, 360.0f); }
    void rotateTowards(double yaw, double pitch);
    const AxisAlignedBB& getBoundingBox() const { return boundingBox_; }
    void setBoundingBox(const AxisAlignedBB& bb) { boundingBox_ = bb; }
    void resetPositionToBB() {  // func_174829_m
        posX = (boundingBox_.minX + boundingBox_.maxX) / 2.0;
        posY = boundingBox_.minY;
        posZ = (boundingBox_.minZ + boundingBox_.maxZ) / 2.0;
    }
    Vec3d getMotion() const { return motion_; }
    void setMotion(const Vec3d& m) { motion_ = m; }
    void setMotion(double x, double y, double z) { motion_ = {x, y, z}; }
    Vec3d getPositionVec() const { return {posX, posY, posZ}; }
    float getWidth() const { return size_.width; }
    float getHeight() const { return size_.height; }
    const EntitySize& getSize() const { return size_; }
    float getEyeHeight() const { return eyeHeight_; }
    virtual float getEyeHeight(Pose, const EntitySize& size) const { return size.height * 0.85f; }
    Pose getPose() const { return pose_; }
    void setPose(Pose p) { pose_ = p; }

    // fire
    virtual int getFireImmuneTicks() const { return 1; }
    virtual bool isImmuneToFire() const { return type_->isImmuneToFire(); }
    virtual void setFire(int seconds);
    void setFireTicks(int t) { fire_ = t; }
    int getFireTicks() const { return fire_; }
    void extinguish() { fire_ = 0; }
    virtual bool isInLava() const { return inLava; }
    virtual bool isInWater() const { return inWater; }
    virtual int getMaxAir() const { return 300; }
    int getAir() const { return air_; }
    void setAir(int a) { air_ = a; }
    bool isInvulnerable() const { return invulnerable_; }
    void setInvulnerable(bool v) { invulnerable_ = v; }
    bool hasNoGravity() const { return noGravity_; }
    void setNoGravity(bool v) { noGravity_ = v; }
    bool isSilent() const { return silent_; }
    void setSilent(bool v) { silent_ = v; }
    bool isGlowing() const { return glowing; }

    // movement (Entity.move and friends). Collision shapes are full cubes: any BlockInfo.collidable block is a unit box.
    virtual void move(MoverType type, Vec3d pos);
    static double allowedOffset(int axis, AxisAlignedBB box, const std::vector<AxisAlignedBB>& shapes, double d);  // VoxelShapes.getAllowedOffset
    static Vec3d collideResolve(Vec3d vec, AxisAlignedBB box, const std::vector<AxisAlignedBB>& shapes);          // func_223310_a: y, then the shorter horizontal axis first
    static double horizontalLengthSq(const Vec3d& v) { return v.x * v.x + v.z * v.z; }                              // func_213296_b
    std::vector<AxisAlignedBB> collisionBoxesIn(const AxisAlignedBB& area) const;                                   // World.getCollisionShapes
    bool isCollisionBoxesEmpty(const AxisAlignedBB& box) const { return collisionBoxesIn(box).empty(); }
    virtual bool isSneaking() const { return sneaking; }
    virtual bool isSwimming() const { return swimming; }
    virtual bool isSprinting() const { return sprinting; }
    virtual bool canTriggerWalking() const { return true; }
    virtual bool isPushedByWater() const { return true; }
    virtual void fall(float distance, float damageMultiplier) { (void)distance; (void)damageMultiplier; }
    virtual void onLanded(BlockId block);  // Block.onLanded (slime blocks bounce)
    bool handleWaterMovement();
    bool handleFluidAcceleration(FluidType fluid);
    bool areEyesInFluid(FluidType fluid, bool checkChunkLoaded = false) const;
    double getSubmergedHeight() const { return submergedHeight_; }
    bool isInRain() const { return false; }  // weather is not simulated yet
    bool isWet() const { return isInWater() || isInRain(); }
    bool canSwim() const { return eyesInWater && isInWater(); }
    bool isFlammableWithin(const AxisAlignedBB& box) const;
    void dealFireDamage(int amount) { if (!isImmuneToFire()) attackEntityFrom(DamageSource::IN_FIRE, float(amount)); }
    virtual void updateSwimming();
    virtual bool isInvulnerableTo(const DamageSource& s) const { return invulnerable_ && &s != &DamageSource::OUT_OF_WORLD && !s.isCreativePlayer(); }
    void moveRelative(float friction, const Vec3d& relative);  // Entity.moveRelative: input vector rotated by yaw, scaled by friction
    bool isOffsetPositionInLiquid(double x, double y, double z) const;
    bool isEntityInsideOpaqueBlock() const;

    // damage: returns whether the entity was hurt
    virtual bool attackEntityFrom(const DamageSource& source, float amount) { (void)source; (void)amount; return false; }

    // public state mirrored from vanilla's public fields
    World* world;
    double prevPosX = 0, prevPosY = 0, prevPosZ = 0, posX = 0, posY = 0, posZ = 0;
    double lastTickPosX = 0, lastTickPosY = 0, lastTickPosZ = 0;
    float rotationYaw = 0, rotationPitch = 0, prevRotationYaw = 0, prevRotationPitch = 0;
    bool onGround = false, collidedHorizontally = false, collidedVertically = false, collided = false, velocityChanged = false;
    bool removed = false, noClip = false, preventEntitySpawning = false, forceSpawn = false, glowing = false;
    bool killedByPlayer = false;  // killed_by_player loot condition
    float fallDistance = 0, prevDistanceWalkedModified = 0, distanceWalkedModified = 0, distanceWalkedOnStepModified = 0;
    float stepHeight = 0, entityCollisionReduction = 0;
    bool sneaking = false, swimming = false, sprinting = false;
    int ticksExisted = 0, hurtResistantTime = 0, rideCooldown = 0, timeUntilPortal = 0;

protected:
    virtual void outOfWorld() { remove(); }
    virtual void setOnFireFromLava();
    virtual void updatePortal() {}
    virtual void spawnRunningParticles() {}
    virtual void updateAquatics();
    virtual Vec3d handleSneakMovement(Vec3d pos, MoverType type);
    Vec3d getAllowedMovement(const Vec3d& vec);
    virtual void updateFallState(double y, bool onGroundIn, BlockId state);
    virtual float determineNextStepDistance() { return float(int(distanceWalkedOnStepModified) + 1); }
    void setSize(const EntitySize& s) { size_ = s; }

    const EntityType* type_;
    int entityId_;
    JavaRandom rand_;
    AxisAlignedBB boundingBox_;
    Vec3d motion_;
    Vec3d motionMultiplier_;
    EntitySize size_;
    float eyeHeight_ = 0;
    Pose pose_ = Pose::Standing;
    int fire_ = 0, air_ = 300;
    double submergedHeight_ = 0;
    float nextStepDistance_ = 1.0f;
    bool inWater = false, eyesInWater = false, inLava = false, firstUpdate_ = true, invulnerable_ = false, noGravity_ = false, silent_ = false;
    std::set<std::string> tags_;
};

}  // namespace mc::entity
