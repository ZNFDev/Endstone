#include "entity/LivingEntity.hpp"

#include <algorithm>
#include <cmath>

#include "world/World.hpp"

namespace mc::entity {

namespace {
inline int fl(double v) { return static_cast<int>(std::floor(v)); }
constexpr float kRad = 0.017453292f;
}  // namespace

LivingEntity::LivingEntity(const EntityType& type, World* w) : Entity(type, w) {
    preventEntitySpawning = true;
    setPosition(posX, posY, posZ);
    rotationYaw = static_cast<float>(std::fmod(std::abs(double(rand_.nextInt(1000000))) / 1000000.0, 1.0) * 6.2831855);
    rotationYawHead = rotationYaw;
    stepHeight = 0.6f;
}

void LivingEntity::registerAttributes() {
    attributes_.registerAttribute(attr::MAX_HEALTH);
    attributes_.registerAttribute(attr::KNOCKBACK_RESISTANCE);
    attributes_.registerAttribute(attr::MOVEMENT_SPEED);
    attributes_.registerAttribute(attr::ARMOR);
    attributes_.registerAttribute(attr::ARMOR_TOUGHNESS);
}

void LivingEntity::setSprinting(bool s) {
    static const UUID kId{0x662A6B8DDA3E4C1CULL, 0x881396EA6097278DULL};
    sprinting = s;
    AttributeInstance* inst = getAttribute(attr::MOVEMENT_SPEED);
    if (inst->modifier(kId)) inst->removeModifier(kId);
    if (s) inst->applyModifier(std::make_shared<AttributeModifier>(kId, "Sprinting speed boost", 0.30000001192092896, AttributeModifier::Operation::MultiplyTotal));
}

float LivingEntity::damageAfterAbsorb(float damage, float armor, float toughness) {
    const float f = 2.0f + toughness / 4.0f;
    const float f1 = std::clamp(armor - damage / f, armor * 0.2f, 20.0f);
    return damage * (1.0f - f1 / 25.0f);
}

float LivingEntity::damageAfterMagicAbsorb(float damage, float enchantModifiers) {
    return damage * (1.0f - std::clamp(enchantModifiers, 0.0f, 20.0f) / 25.0f);
}

float LivingEntity::applyArmorCalculations(const DamageSource& src, float damage) {
    if (!src.isUnblockable())
        damage = damageAfterAbsorb(damage, float(getTotalArmorValue()), float(getAttribute(attr::ARMOR_TOUGHNESS)->value()));
    return damage;
}

float LivingEntity::applyPotionDamageCalculations(const DamageSource& src, float amount) {
    if (isPotionActive(potion::Effects::RESISTANCE) && &src != &DamageSource::OUT_OF_WORLD) {
        const int i = (getActivePotionEffect(potion::Effects::RESISTANCE)->getAmplifier() + 1) * 5;
        amount = std::max(amount * float(25 - i) / 25.0f, 0.0f);
    }
    return amount;
}

void LivingEntity::damageEntity(const DamageSource& src, float amount) {
    if (isInvulnerableTo(src)) return;
    amount = applyArmorCalculations(src, amount);
    amount = applyPotionDamageCalculations(src, amount);
    if (amount <= 0.0f) return;
    const float f = amount;
    amount = std::max(amount - getAbsorptionAmount(), 0.0f);
    setAbsorptionAmount(getAbsorptionAmount() - (f - amount));
    if (amount != 0.0f) {
        setHealth(getHealth() - amount);
        setAbsorptionAmount(getAbsorptionAmount() - amount);
    }
}

bool LivingEntity::attackEntityFrom(const DamageSource& source, float amount) {
    if (isInvulnerableTo(source)) return false;
    if (getHealth() <= 0.0f) return false;
    if (source.isFireDamage() && isPotionActive(potion::Effects::FIRE_RESISTANCE)) return false;
    // (sleeping, helmet damage from anvils, shields: not ported yet)
    idleTime = 0;
    limbSwingAmount = 1.5f;
    bool fresh = true;
    if (float(hurtResistantTime) > 10.0f) {  // already hurt: only the excess over the last hit applies
        if (amount <= lastDamage) return false;
        damageEntity(source, amount - lastDamage);
        lastDamage = amount;
        fresh = false;
    } else {
        lastDamage = amount;
        hurtResistantTime = 20;
        damageEntity(source, amount);
        maxHurtTime = 10;
        hurtTime = maxHurtTime;
    }
    attackedAtYaw = 0.0f;
    Entity* src = source.getTrueSource();
    if (src) {
        if (src->isLivingEntity()) setRevengeTarget(static_cast<LivingEntity*>(src));
        if (src->isPlayerEntity()) {
            recentlyHit = 100;
            attackingPlayer = static_cast<LivingEntity*>(src);
        }
    }
    if (fresh) {
        if (&source != &DamageSource::DROWN) velocityChanged = true;  // markVelocityChanged
        if (src) {
            double d1 = src->posX - posX, d0 = src->posZ - posZ;
            while (d1 * d1 + d0 * d0 < 1.0E-4) {
                d1 = (rand_.nextDouble() - rand_.nextDouble()) * 0.01;
                d0 = (rand_.nextDouble() - rand_.nextDouble()) * 0.01;
            }
            attackedAtYaw = static_cast<float>(std::atan2(d0, d1) * (180.0 / 3.14159265358979) - double(rotationYaw));
            knockBack(src, 0.4f, d1, d0);
        } else {
            attackedAtYaw = float(int(rand_.nextDouble() * 2.0) * 180);
        }
    }
    if (getHealth() <= 0.0f) onDeath(source);  // (totem of undying, death and hurt sounds not ported yet)
    lastDamageSource = &source;
    return true;
}

void LivingEntity::knockBack(Entity*, float strength, double xRatio, double zRatio) {
    if (rand_.nextDouble() < getAttribute(attr::KNOCKBACK_RESISTANCE)->value()) return;
    const Vec3d m = getMotion();
    const Vec3d k = Vec3d(xRatio, 0.0, zRatio).normalize().scale(double(strength));
    setMotion(m.x / 2.0 - k.x, onGround ? std::min(0.4, m.y / 2.0 + double(strength)) : m.y, m.z / 2.0 - k.z);
}

void LivingEntity::setRevengeTarget(LivingEntity* t) {
    revengeTarget = t;
    revengeTimer = ticksExisted;
}

void LivingEntity::onDeath(const DamageSource& cause) {
    if (dead) return;
    dead = true;
    spawnDrops(cause);
    setPose(Pose::Dying);
}

void LivingEntity::onDeathUpdate() {
    ++deathTime;
    if (deathTime == 20) remove();  // (experience orbs and the poof particles hook in here)
}

void LivingEntity::fall(float distance, float damageMultiplier) {
    Entity::fall(distance, damageMultiplier);
    const potion::EffectInstance* jb = getActivePotionEffect(potion::Effects::JUMP_BOOST);
    const float boost = jb ? float(jb->getAmplifier() + 1) : 0.0f;
    const int i = static_cast<int>(std::ceil((distance - 3.0f - boost) * damageMultiplier));
    if (i > 0) attackEntityFrom(DamageSource::FALL, float(i));
}

bool LivingEntity::isPotionApplicable(const potion::EffectInstance& e) const {
    if (getCreatureAttribute() == CreatureAttribute::Undead) {
        const potion::Effect& f = e.getPotion();
        if (&f == &potion::Effects::REGENERATION || &f == &potion::Effects::POISON) return false;
    }
    return true;
}

bool LivingEntity::addPotionEffect(const potion::EffectInstance& e) {
    if (!isPotionApplicable(e)) return false;
    auto it = effects_.find(&e.getPotion());
    if (it == effects_.end()) {
        auto ins = effects_.emplace(&e.getPotion(), e);
        onNewPotionEffect(ins.first->second);
        return true;
    }
    if (it->second.combine(e)) { onChangedPotionEffect(it->second, true); return true; }
    return false;
}

bool LivingEntity::removePotionEffect(const potion::Effect& f) {
    auto it = effects_.find(&f);
    if (it == effects_.end()) return false;
    const potion::EffectInstance old = it->second;
    effects_.erase(it);
    onFinishedPotionEffect(old);
    return true;
}

bool LivingEntity::clearActivePotions() {
    if (effects_.empty()) return false;
    std::map<const potion::Effect*, potion::EffectInstance> old;
    old.swap(effects_);
    for (auto& kv : old) onFinishedPotionEffect(kv.second);
    return true;
}

void LivingEntity::updatePotionEffects() {
    for (auto it = effects_.begin(); it != effects_.end();) {
        potion::EffectInstance& inst = it->second;
        if (!inst.tick(*this)) {
            const potion::EffectInstance done = inst;
            it = effects_.erase(it);
            onFinishedPotionEffect(done);
        } else {
            if (inst.getDuration() % 600 == 0) onChangedPotionEffect(inst, false);
            ++it;
        }
    }
}

void LivingEntity::updateFallState(double y, bool onGroundIn, BlockId state) {
    if (!isInWater()) handleWaterMovement();
    Entity::updateFallState(y, onGroundIn, state);
}

namespace {
float wrapDegrees(float v) {  // MathHelper.wrapDegrees
    float f = std::fmod(v, 360.0f);
    if (f >= 180.0f) f -= 360.0f;
    if (f < -180.0f) f += 360.0f;
    return f;
}
}  // namespace

void LivingEntity::tick() {
    Entity::tick();
    // equipment change tracking (attribute modifiers of armour), the combat tracker and the sleeping checks are not ported yet
    livingTick();
    const double d0 = posX - prevPosX, d1 = posZ - prevPosZ;
    const float f3 = float(d0 * d0 + d1 * d1);
    float f4 = renderYawOffset, f5 = 0.0f, f = 0.0f;
    prevOnGroundSpeedFactor = onGroundSpeedFactor;
    if (f3 > 0.0025000002f) {
        f = 1.0f;
        f5 = std::sqrt(f3) * 3.0f;
        const float f1 = float(std::atan2(d1, d0)) * (180.0f / 3.14159265f) - 90.0f;
        const float f2 = std::fabs(wrapDegrees(rotationYaw) - f1);
        f4 = (95.0f < f2 && f2 < 265.0f) ? f1 - 180.0f : f1;
    }
    if (swingProgress > 0.0f) f4 = rotationYaw;
    if (!onGround) f = 0.0f;
    onGroundSpeedFactor += (f - onGroundSpeedFactor) * 0.3f;
    f5 = updateDistance(f4, f5);
    while (rotationYaw - prevRotationYaw < -180.0f) prevRotationYaw -= 360.0f;
    while (rotationYaw - prevRotationYaw >= 180.0f) prevRotationYaw += 360.0f;
    while (renderYawOffset - prevRenderYawOffset < -180.0f) prevRenderYawOffset -= 360.0f;
    while (renderYawOffset - prevRenderYawOffset >= 180.0f) prevRenderYawOffset += 360.0f;
    while (rotationPitch - prevRotationPitch < -180.0f) prevRotationPitch -= 360.0f;
    while (rotationPitch - prevRotationPitch >= 180.0f) prevRotationPitch += 360.0f;
    while (rotationYawHead - prevRotationYawHead < -180.0f) prevRotationYawHead -= 360.0f;
    while (rotationYawHead - prevRotationYawHead >= 180.0f) prevRotationYawHead += 360.0f;
    movedDistance += f5;
}

float LivingEntity::updateDistance(float bodyYaw, float distance) {
    renderYawOffset += wrapDegrees(bodyYaw - renderYawOffset) * 0.3f;
    float f1 = wrapDegrees(rotationYaw - renderYawOffset);
    const bool back = f1 < -90.0f || f1 >= 90.0f;
    if (f1 < -75.0f) f1 = -75.0f;
    if (f1 >= 75.0f) f1 = 75.0f;
    renderYawOffset = rotationYaw - f1;
    if (f1 * f1 > 2500.0f) renderYawOffset += f1 * 0.2f;
    return back ? distance * -1.0f : distance;
}

void LivingEntity::baseTick() {
    prevSwingProgress = swingProgress;
    Entity::baseTick();
    if (isAlive()) {
        if (isEntityInsideOpaqueBlock()) attackEntityFrom(DamageSource::IN_WALL, 1.0f);
    }
    if (isImmuneToFire()) extinguish();
    if (isAlive()) {
        const int bx = fl(posX), by = fl(posY + double(getEyeHeight())), bz = fl(posZ);
        if (areEyesInFluid(FluidType::Water) && stateDesc(world->getBlock(bx, by, bz)).name != "bubble_column") {
            if (!canBreatheUnderwater()) {
                setAir(decreaseAirSupply(getAir()));
                if (getAir() == -20) {
                    setAir(0);
                    attackEntityFrom(DamageSource::DROWN, 2.0f);
                }
            }
        } else if (getAir() < getMaxAir()) {
            setAir(determineNextAir(getAir()));
        }
    }
    if (isAlive() && isWet()) extinguish();
    if (hurtTime > 0) --hurtTime;
    if (hurtResistantTime > 0) --hurtResistantTime;
    if (getHealth() <= 0.0f) onDeathUpdate();
    if (recentlyHit > 0) --recentlyHit; else attackingPlayer = nullptr;
    if (lastAttackedEntity && lastAttackedEntity->removed) lastAttackedEntity = nullptr;
    if (revengeTarget) {
        if (!revengeTarget->isAlive() || ticksExisted - revengeTimer > 100) revengeTarget = nullptr;
    }
    updatePotionEffects();
    prevMovedDistance = movedDistance;
    prevRenderYawOffset = renderYawOffset;
    prevRotationYawHead = rotationYawHead;
    prevRotationYaw = rotationYaw;
    prevRotationPitch = rotationPitch;
}

bool LivingEntity::isOnLadder() const {
    if (isSpectator()) return false;
    const std::string& n = stateDesc(world->getBlock(fl(posX), fl(posY), fl(posZ))).name;
    return n == "ladder" || n == "vine" || n == "scaffolding";  // (trapdoors above ladders are not handled yet)
}

void LivingEntity::jump() {
    float f = getJumpUpwardsMotion();
    if (const potion::EffectInstance* jb = getActivePotionEffect(potion::Effects::JUMP_BOOST)) f += 0.1f * float(jb->getAmplifier() + 1);
    const Vec3d m = getMotion();
    setMotion(m.x, double(f), m.z);
    if (isSprinting()) {
        const float f1 = rotationYaw * kRad;
        setMotion(getMotion().add(double(-std::sin(f1) * 0.2f), 0.0, double(std::cos(f1) * 0.2f)));
    }
}

void LivingEntity::livingTick() {
    if (jumpTicks > 0) --jumpTicks;
    if (handActive_) ++itemInUseTicks_;
    Vec3d v = getMotion();
    double d1 = v.x, d3 = v.y, d5 = v.z;
    if (std::fabs(v.x) < 0.003) d1 = 0.0;
    if (std::fabs(v.y) < 0.003) d3 = 0.0;
    if (std::fabs(v.z) < 0.003) d5 = 0.0;
    setMotion(d1, d3, d5);
    if (isMovementBlocked()) {
        isJumping = false;
        moveStrafing = 0.0f;
        moveForward = 0.0f;
        randomYawVelocity = 0.0f;
    } else {
        updateEntityActionState();
    }
    if (isJumping) {
        if (!(submergedHeight_ > 0.0) || (onGround && !(submergedHeight_ > 0.4))) {
            if (isInLava()) {
                setMotion(getMotion().add(0.0, 0.04, 0.0));  // handleFluidJump
            } else if ((onGround || (submergedHeight_ > 0.0 && submergedHeight_ <= 0.4)) && jumpTicks == 0) {
                jump();
                jumpTicks = 10;
            }
        } else {
            setMotion(getMotion().add(0.0, 0.04, 0.0));
        }
    } else {
        jumpTicks = 0;
    }
    moveStrafing *= 0.98f;
    moveForward *= 0.98f;
    randomYawVelocity *= 0.9f;
    travel({double(moveStrafing), double(moveVertical), double(moveForward)});
    // collideWithNearbyEntities needs the entity list of the world
}

void LivingEntity::travel(const Vec3d& input) {
    double d0 = 0.08;
    const bool falling = getMotion().y <= 0.0;
    if (falling && isPotionActive(potion::Effects::SLOW_FALLING)) { d0 = 0.01; fallDistance = 0.0f; }
    if (!isInWater()) {
        if (!isInLava()) {
            const float slip = blockInfo(world->getBlock(fl(posX), fl(getBoundingBox().minY - 1.0), fl(posZ))).slipperiness;
            const float f7 = onGround ? slip * 0.91f : 0.91f;
            moveRelative(onGround ? getAIMoveSpeed() * (0.21600002f / (slip * slip * slip)) : jumpMovementFactor, input);
            Vec3d m = getMotion();
            if (isOnLadder()) {  // func_213362_f: climbing speed limits
                fallDistance = 0.0f;
                double y = std::max(m.y, -0.15);
                if (y < 0.0 && isSneaking() && isPlayerEntity()) y = 0.0;
                m = {std::clamp(m.x, -0.15, 0.15), y, std::clamp(m.z, -0.15, 0.15)};
                setMotion(m);
            }
            move(MoverType::Self, getMotion());
            Vec3d v = getMotion();
            if ((collidedHorizontally || isJumping) && isOnLadder()) v = {v.x, 0.2, v.z};
            double d10 = v.y;
            if (!hasNoGravity()) d10 -= d0;
            setMotion(v.x * double(f7), d10 * double(0.98f), v.z * double(f7));
        } else {  // lava
            const double d7 = posY;
            moveRelative(0.02f, input);
            move(MoverType::Self, getMotion());
            setMotion(getMotion().scale(0.5));
            if (!hasNoGravity()) setMotion(getMotion().add(0.0, -d0 / 4.0, 0.0));
            const Vec3d v = getMotion();
            if (collidedHorizontally && isOffsetPositionInLiquid(v.x, v.y + double(0.6f) - posY + d7, v.z)) setMotion(v.x, double(0.3f), v.z);
        }
    } else {  // water
        const double d1 = posY;
        float f = isSprinting() ? 0.9f : getWaterSlowDown();
        const float f1 = 0.02f;  // (depth strider and dolphin's grace modify f / f1)
        moveRelative(f1, input);
        move(MoverType::Self, getMotion());
        Vec3d v1 = getMotion();
        if (collidedHorizontally && isOnLadder()) v1 = {v1.x, 0.2, v1.z};
        setMotion(v1.mul(double(f), double(0.8f), double(f)));
        if (!hasNoGravity() && !isSprinting()) {
            const Vec3d v2 = getMotion();
            double d2;
            if (falling && std::fabs(v2.y - 0.005) >= 0.003 && std::fabs(v2.y - d0 / 16.0) < 0.003) d2 = -0.003;
            else d2 = v2.y - d0 / 16.0;
            setMotion(v2.x, d2, v2.z);
        }
        const Vec3d v6 = getMotion();
        if (collidedHorizontally && isOffsetPositionInLiquid(v6.x, v6.y + double(0.6f) - posY + d1, v6.z)) setMotion(v6.x, double(0.3f), v6.z);
    }
    prevLimbSwingAmount = limbSwingAmount;
    const double d5 = posX - prevPosX, d6 = posZ - prevPosZ;
    float f8 = std::sqrt(float(d5 * d5 + d6 * d6)) * 4.0f;
    if (f8 > 1.0f) f8 = 1.0f;
    limbSwingAmount += (f8 - limbSwingAmount) * 0.4f;
    limbSwing += limbSwingAmount;
}

}  // namespace mc::entity
