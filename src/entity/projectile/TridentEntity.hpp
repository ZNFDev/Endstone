// net.minecraft.entity.projectile.TridentEntity: an arrow that deals 8 damage and falls away after hitting. Not yet: loyalty / channeling / riptide,
// the item to pick up, enchantment modifiers.
#pragma once

#include "entity/projectile/AbstractArrowEntity.hpp"

namespace mc::entity {

class TridentEntity : public AbstractArrowEntity {
public:
    TridentEntity(const EntityType& t, World* w) : AbstractArrowEntity(t, w) {}
    TridentEntity(World* w, LivingEntity& shooter) : AbstractArrowEntity(tridentType(), shooter, w) {}
    static const EntityType& tridentType() {
        static EntityType t = [] { EntityType e; e.name = "trident"; e.classification = EntityClassification::Misc; e.size = EntitySize::flexible(0.5f, 0.5f); return e; }();
        return t;
    }
    void tick() override {
        if (timeInGround_ > 4) dealtDamage_ = true;
        AbstractArrowEntity::tick();
    }

protected:
    float getWaterDrag() const override { return 0.99f; }
    void onEntityHit(Entity& e) override {
        if (dealtDamage_) return;
        const float f = 8.0f;
        auto src = DamageSource::causeTridentDamage(this, shooter_ ? shooter_ : this);
        dealtDamage_ = true;
        if (e.attackEntityFrom(*src, f) && e.isLivingEntity()) arrowHit(static_cast<LivingEntity&>(e));
        setMotion(getMotion().mul(-0.01, -0.1, -0.01));  // it drops beside the target
    }
    bool dealtDamage_ = false;
};

}  // namespace mc::entity
