// net.minecraft.entity.monster.CaveSpiderEntity: the small poisoned spider of mineshafts and their spawners.
// 12 health; a hit adds poison (7 s on normal, 15 s on hard). Same goals as the spider.
#pragma once

#include "entity/monster/SpiderEntity.hpp"
#include "potion/Potions.hpp"

namespace mc::entity {

class CaveSpiderEntity : public SpiderEntity {
public:
    CaveSpiderEntity(const EntityType& t, World* w) : SpiderEntity(t, w) {}
    static const EntityType& caveSpiderType() {
        static EntityType t = [] {
            EntityType e; e.name = "cave_spider"; e.classification = EntityClassification::Monster;
            e.size = EntitySize::flexible(0.7f, 0.5f); return e;
        }();
        return t;
    }
    explicit CaveSpiderEntity(World* w) : CaveSpiderEntity(caveSpiderType(), w) {}
    bool attackEntityAsMob(Entity* target) override {
        if (!SpiderEntity::attackEntityAsMob(target)) return false;
        if (target->isLivingEntity() && WorldHooks::difficultyId >= 2) {
            const int seconds = WorldHooks::difficultyId == 3 ? 15 : 7;
            static_cast<LivingEntity*>(target)->addPotionEffect(potion::EffectInstance(potion::Effects::POISON, seconds * 20, 0));
        }
        return true;
    }

protected:
    void registerAttributes() override {
        SpiderEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(12.0);
    }
};

}  // namespace mc::entity
