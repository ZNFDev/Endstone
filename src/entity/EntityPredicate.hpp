// net.minecraft.entity.EntityPredicate: the shared "may this attacker target / look at that entity" test
#pragma once

#include <functional>

#include "entity/LivingEntity.hpp"

namespace mc::entity {

class EntityPredicate {
public:
    EntityPredicate& setDistance(double d) { distance_ = d; return *this; }
    EntityPredicate& allowInvulnerable() { allowInvulnerable_ = true; return *this; }
    EntityPredicate& allowFriendlyFire() { friendlyFire_ = true; return *this; }
    EntityPredicate& setLineOfSiteRequired() { requireLineOfSight_ = true; return *this; }
    EntityPredicate& setSkipAttackChecks() { skipAttackChecks_ = true; return *this; }
    EntityPredicate& setUseInvisibilityCheck() { useVisibilityModifier_ = false; return *this; }
    EntityPredicate& setCustomPredicate(std::function<bool(const LivingEntity&)> p) { custom_ = std::move(p); return *this; }
    bool canTarget(LivingEntity* attacker, LivingEntity& target) const;

private:
    double distance_ = -1.0;
    bool allowInvulnerable_ = false, friendlyFire_ = false, requireLineOfSight_ = false, skipAttackChecks_ = false, useVisibilityModifier_ = true;
    std::function<bool(const LivingEntity&)> custom_;
};

}  // namespace mc::entity
