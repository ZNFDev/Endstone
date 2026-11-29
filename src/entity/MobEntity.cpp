#include "entity/MobEntity.hpp"

#include <cmath>

#include "pathfinding/PathNavigator.hpp"
#include "world/World.hpp"

namespace mc::entity {

namespace {
float wrapDegrees(float v) {
    float f = std::fmod(v, 360.0f);
    if (f >= 180.0f) f -= 360.0f;
    if (f < -180.0f) f += 360.0f;
    return f;
}

// PathMob adapter: Entity has fields named posX etc., PathMob wants methods of that name, so MobEntity cannot implement it directly
class MobPathView : public pathfinding::PathMob {
public:
    explicit MobPathView(MobEntity& m) : m_(m) {}
    float width() const override { return m_.getWidth(); }
    float height() const override { return m_.getHeight(); }
    double posX() const override { return m_.posX; }
    double posY() const override { return m_.posY; }
    double posZ() const override { return m_.posZ; }
    double boxMinX() const override { return m_.getBoundingBox().minX; }
    double boxMaxX() const override { return m_.getBoundingBox().maxX; }
    double boxMinY() const override { return m_.getBoundingBox().minY; }
    double boxMinZ() const override { return m_.getBoundingBox().minZ; }
    double boxMaxZ() const override { return m_.getBoundingBox().maxZ; }
    bool onGround() const override { return m_.onGround; }
    bool isInWater() const override { return m_.isInWater(); }
    float stepHeight() const override { return m_.stepHeight; }
    int maxFallHeight() const override { return m_.getMaxFallHeight(); }
    float pathPriority(pathfinding::PathNodeType t) const override { return m_.getPathPriority(t); }
    void setPathPriority(pathfinding::PathNodeType t, float v) override { m_.setPathPriority(t, v); }

private:
    MobEntity& m_;
};
}  // namespace

MobEntity::MobEntity(const EntityType& type, World* w) : LivingEntity(type, w) {
    lookController_ = std::make_unique<ai::LookController>(*this);
    moveController_ = std::make_unique<ai::MovementController>(*this);
    jumpController_ = std::make_unique<ai::JumpController>(*this);
    bodyController_ = std::make_unique<ai::BodyController>(*this);
    pathView_ = std::make_unique<MobPathView>(*this);
}

MobEntity::~MobEntity() = default;

void MobEntity::init() {
    LivingEntity::init();
    navigator_ = createNavigator();
    registerGoals();
}

std::unique_ptr<pathfinding::PathNavigator> MobEntity::createNavigator() { return std::make_unique<pathfinding::GroundPathNavigator>(*this, *world); }

void MobEntity::registerAttributes() {
    LivingEntity::registerAttributes();
    attributes_.registerAttribute(attr::FOLLOW_RANGE).setBaseValue(16.0);
    attributes_.registerAttribute(attr::ATTACK_KNOCKBACK);
}

int MobEntity::getMaxFallHeight() const {
    if (!attackTarget_) return 3;
    int i = static_cast<int>(getHealth() - const_cast<MobEntity*>(this)->getMaxHealth() * 0.33f);
    i -= (3 - WorldHooks::difficultyId) * 4;
    if (i < 0) i = 0;
    return i + 3;
}

bool MobEntity::isWithinHomeDistanceFromPosition(const BlockPos& p) const {
    if (maxHomeDistance_ == -1.0f) return true;
    const double dx = home_.x - p.x, dy = home_.y - p.y, dz = home_.z - p.z;
    return dx * dx + dy * dy + dz * dz < double(maxHomeDistance_ * maxHomeDistance_);
}

void MobEntity::baseTick() {
    LivingEntity::baseTick();
    if (isAlive() && rand_.nextInt(1000) < livingSoundTime++) {  // applyEntityAI + the ambient sound
        livingSoundTime = -80;
    }
}

void MobEntity::tick() {
    LivingEntity::tick();
    if (ticksExisted % 5 == 0) {  // func_213385_F: riding a mob / boat disables some goals
        goalSelector.setFlag(ai::Goal::Flag::Move, true);
        goalSelector.setFlag(ai::Goal::Flag::Jump, true);
        goalSelector.setFlag(ai::Goal::Flag::Look, true);
    }
}

void MobEntity::livingTick() {
    LivingEntity::livingTick();  // (picking up loot arrives with ItemEntity)
}

float MobEntity::updateDistance(float bodyYaw, float distance) {
    (void)bodyYaw;
    bodyController_->updateRenderAngles();
    return distance;
}

void MobEntity::checkDespawn() {
    if (!isNoDespawnRequired() && !preventDespawn()) {
        Entity* player = WorldHooks::closestPlayer ? WorldHooks::closestPlayer(*this) : nullptr;
        if (player) {
            const double dx = player->posX - posX, dy = player->posY - posY, dz = player->posZ - posZ;
            const double d0 = dx * dx + dy * dy + dz * dz;
            if (d0 > 16384.0 && canDespawn(d0)) remove();
            if (idleTime > 600 && rand_.nextInt(800) == 0 && d0 > 1024.0 && canDespawn(d0)) remove();
            else if (d0 < 1024.0) idleTime = 0;
        }
    } else {
        idleTime = 0;
    }
}

void MobEntity::updateEntityActionState() {
    ++idleTime;
    checkDespawn();
    senses_.tick();
    targetSelector.tick();
    goalSelector.tick();
    if (getNavigator()) getNavigator()->tick();
    updateAITasks();
    moveController_->tick();
    lookController_->tick();
    jumpController_->tick();
}

void MobEntity::faceEntity(Entity& e, float maxYaw, float maxPitch) {
    const double d0 = e.posX - posX, d2 = e.posZ - posZ;
    double d1;
    if (e.isLivingEntity()) d1 = e.posY + double(e.getEyeHeight()) - (posY + double(getEyeHeight()));
    else d1 = (e.getBoundingBox().minY + e.getBoundingBox().maxY) / 2.0 - (posY + double(getEyeHeight()));
    const double d3 = std::sqrt(d0 * d0 + d2 * d2);
    const float f = float(std::atan2(d2, d0) * 57.29577951308232) - 90.0f;
    const float f1 = float(-(std::atan2(d1, d3) * 57.29577951308232));
    auto turn = [](float angle, float target, float maxInc) { return angle + std::clamp(wrapDegrees(target - angle), -maxInc, maxInc); };
    rotationPitch = turn(rotationPitch, f1, maxPitch);
    rotationYaw = turn(rotationYaw, f, maxYaw);
}

bool MobEntity::attackEntityAsMob(Entity* target) {
    float f = float(getAttribute(attr::ATTACK_DAMAGE) ? getAttribute(attr::ATTACK_DAMAGE)->value() : 0.0);
    float f1 = float(getAttribute(attr::ATTACK_KNOCKBACK)->value());
    // (held weapon enchantments: creature-type bonus, knockback, fire aspect are not ported yet)
    auto src = DamageSource::causeMobDamage(this);
    const bool hit = target->attackEntityFrom(*src, f);
    if (hit && f1 > 0.0f && target->isLivingEntity()) {
        static_cast<LivingEntity*>(target)->knockBack(this, f1 * 0.5f, double(std::sin(rotationYaw * 0.017453292f)), double(-std::cos(rotationYaw * 0.017453292f)));
        setMotion(getMotion().mul(0.6, 1.0, 0.6));
    }
    if (hit) lastAttackedEntity = target;
    return hit;
}

bool MobEntity::isInDaylight() {
    if (WorldHooks::isDaytime && WorldHooks::isDaytime()) {
        const int x = int(std::floor(posX)), y = int(std::floor(posY + 0.5)), z = int(std::floor(posZ));
        const float f = 1.0f;  // getBrightness: full for a column open to the sky (the light engine's value is not exposed here)
        if (y >= world->surfaceHeight(x, z) - 1 && f > 0.5f && rand_.nextFloat() * 30.0f < (f - 0.4f) * 2.0f) return true;
    }
    return false;
}

}  // namespace mc::entity
