#include "entity/projectile/PotionEntity.hpp"

#include <cmath>

#include "world/World.hpp"

namespace mc::entity {

namespace { inline int fl(double v) { return static_cast<int>(std::floor(v)); } }

void PotionEntity::tick() {
    lastTickPosX = posX; lastTickPosY = posY; lastTickPosZ = posZ;
    Entity::tick();
    const AxisAlignedBB area = getBoundingBox().expand(getMotion()).grow(1.0);
    for (Entity* e : entitiesWithinBox(area)) {  // the thrower is ignored for the first ticks
        if (e == this || e->isSpectator() || !e->canBeCollidedWith()) continue;
        if (e == ignore_) { ++ignoreTime_; break; }
        if (owner_ && ticksExisted < 2 && !ignore_) { ignore_ = e; ignoreTime_ = 3; break; }
    }
    const Vec3d from(posX, posY, posZ);
    Vec3d to = from.add(getMotion());
    std::optional<Vec3d> blockHit = rayTraceBlocks(*world, from, to);
    if (blockHit) to = *blockHit;
    Entity* hit = nullptr;
    double d0 = 0.0;
    for (Entity* e : entitiesWithinBox(area)) {
        if (e == this || e->isSpectator() || !e->canBeCollidedWith() || e == ignore_) continue;
        if (auto h = e->getBoundingBox().grow(double(0.3f)).rayTrace(from, to)) {
            const double d1 = from.squareDistanceTo(*h);
            if (d1 < d0 || d0 == 0.0) { hit = e; d0 = d1; }
        }
    }
    if (ignore_ && ignoreTime_-- <= 0) ignore_ = nullptr;
    if (hit || blockHit) { onImpact(hit); if (removed) return; }
    const Vec3d v = getMotion();
    posX += v.x; posY += v.y; posZ += v.z;
    float drag = 0.99f;
    if (isInWater()) drag = 0.8f;
    setMotion(v.scale(double(drag)));
    if (!hasNoGravity()) setMotion(getMotion().x, getMotion().y - double(0.05f), getMotion().z);
    setPosition(posX, posY, posZ);
}

void PotionEntity::onImpact(Entity* hitEntity) {
    if (potion_ && !potion_->effects.empty()) splash(potion_->effects, hitEntity);
    remove();
}

void PotionEntity::splash(const std::vector<potion::EffectInstance>& list, Entity* directHit) {
    const AxisAlignedBB box = getBoundingBox().grow(4.0, 2.0, 4.0);
    for (Entity* e : entitiesWithinBox(box)) {
        if (!e->isLivingEntity()) continue;
        LivingEntity& le = *static_cast<LivingEntity*>(e);
        const double d0 = getDistanceSq(le);
        if (d0 >= 16.0) continue;
        double d1 = 1.0 - std::sqrt(d0) / 4.0;
        if (&le == directHit) d1 = 1.0;
        for (const potion::EffectInstance& inst : list) {
            const potion::Effect& eff = inst.getPotion();
            if (eff.isInstant()) {
                eff.affectEntity(this, owner_, le, inst.getAmplifier(), d1);
            } else {
                const int i = int(d1 * double(inst.getDuration()) + 0.5);
                if (i > 20) le.addPotionEffect(potion::EffectInstance(eff, i, inst.getAmplifier(), inst.isAmbient()));
            }
        }
    }
}

}  // namespace mc::entity
