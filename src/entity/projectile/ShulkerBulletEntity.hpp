#pragma once
#include "entity/LivingEntity.hpp"

namespace mc::entity {
class ShulkerBulletEntity final : public Entity {
  public:
    explicit ShulkerBulletEntity(World* w) : Entity(type(), w) { setNoGravity(true); }
    static const EntityType& type() {
        static const EntityType t{
            "shulker_bullet", EntityClassification::Misc, false, true, false, EntitySize::makeFixed(.3125f, .3125f)};
        return t;
    }
    bool canBeCollidedWith() const override { return !removed; }
    bool attackEntityFrom(const DamageSource&, float) override {
        remove();
        return true;
    }
    void tick() override {
        Entity::tick();
        auto* target = WorldHooks::closestPlayer ? WorldHooks::closestPlayer(*this) : nullptr;
        if (!target || !target->isAlive() || target->isCreativePlayer() || ticksExisted > 200) {
            remove();
            return;
        }
        const auto from = getPositionVec();
        const auto aim = target->getPositionVec().add(0, target->getHeight() * 0.5, 0).subtract(from).normalize();
        setMotion(getMotion().scale(0.82).add(aim.scale(0.055)));
        auto to = from.add(getMotion());
        auto wall = rayTraceBlocks(*world, from, to);
        if (wall) to = *wall;
        if (target->getBoundingBox().grow(.15).rayTrace(from, to) || target->getBoundingBox().contains(from)) {
            auto source = DamageSource::causeIndirectDamage(this, nullptr);
            if (target->attackEntityFrom(source->setProjectile(), 4) && target->isLivingEntity())
                static_cast<LivingEntity*>(target)->addPotionEffect({potion::Effects::LEVITATION, 200});
            remove();
        } else if (wall)
            remove();
        else
            setPosition(to.x, to.y, to.z);
    }
};
} // namespace mc::entity
