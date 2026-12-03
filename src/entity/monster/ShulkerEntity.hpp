#pragma once
#include "entity/monster/MonsterEntity.hpp"
#include "entity/projectile/ShulkerBulletEntity.hpp"

namespace mc::entity {
class ShulkerEntity final : public MonsterEntity {
  public:
    explicit ShulkerEntity(World* world) : MonsterEntity(type(), world) {
        setNoGravity(true);
        enablePersistence();
    }
    static const EntityType& type() {
        static const EntityType t{"shulker", EntityClassification::Monster, false, true, true, EntitySize::makeFixed(1, 1)};
        return t;
    }
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(30);
    }
    void livingTick() override {
        setMotion(0, 0, 0); // anchored to its marker even when knocked back
        Entity* player = WorldHooks::closestPlayer ? WorldHooks::closestPlayer(*this) : nullptr;
        const bool tracking = isAlive() && player && !player->isCreativePlayer() && !player->isSpectator() &&
                              getDistanceSq(*player) <= 256 && canEntityBeSeen(*player);
        peek = std::clamp(peek + (tracking ? 0.07f : -0.07f), 0.0f, 1.0f);
        if (!tracking) {
            reload_ = 20;
            return;
        }
        if (--reload_ <= 0 && WorldHooks::addEntity) {
            auto bullet = std::make_unique<ShulkerBulletEntity>(world);
            bullet->setLocationAndAngles(posX, posY + 0.8, posZ, 0, 0);
            WorldHooks::addEntity(std::move(bullet));
            reload_ = 60 + getRNG().nextInt(40);
        }
    }
    float peek = 0;

  private:
    int reload_ = 20;
};
} // namespace mc::entity
