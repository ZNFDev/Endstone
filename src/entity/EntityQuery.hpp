// World.getClosestPlayer / getClosestEntity / getEntitiesWithinAABB, over WorldHooks::allEntities
#pragma once

#include <functional>
#include <limits>
#include <vector>

#include "entity/EntityPredicate.hpp"

namespace mc::entity {

using EntityFilter = std::function<bool(const Entity&)>;

inline std::vector<Entity*> entitiesWithin(const AxisAlignedBB& box, const EntityFilter& isType, const Entity* except = nullptr) {
    std::vector<Entity*> out;
    if (!WorldHooks::allEntities) return out;
    for (Entity* e : WorldHooks::allEntities())
        if (e != except && !e->removed && isType(*e) && e->getBoundingBox().intersects(box)) out.push_back(e);
    return out;
}

// the nearest entity of a type that the predicate lets `attacker` target, searching `box` (or everywhere when box is null)
inline LivingEntity* closestEntity(const EntityFilter& isType, const EntityPredicate& pred, LivingEntity* attacker, double x, double y, double z, const AxisAlignedBB* box = nullptr) {
    if (!WorldHooks::allEntities) return nullptr;
    double best = std::numeric_limits<double>::max();
    LivingEntity* result = nullptr;
    for (Entity* e : WorldHooks::allEntities()) {
        if (e->removed || !e->isLivingEntity() || !isType(*e)) continue;
        if (box && !e->getBoundingBox().intersects(*box)) continue;
        LivingEntity* le = static_cast<LivingEntity*>(e);
        if (!pred.canTarget(attacker, *le)) continue;
        const double d = le->getDistanceSq(x, y, z);
        if (d < best) { best = d; result = le; }
    }
    return result;
}

inline LivingEntity* closestPlayer(const EntityPredicate& pred, LivingEntity* attacker, double x, double y, double z) {
    return closestEntity([](const Entity& e) { return e.isPlayerEntity(); }, pred, attacker, x, y, z);
}

}  // namespace mc::entity
