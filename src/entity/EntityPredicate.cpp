#include "entity/EntityPredicate.hpp"

#include "entity/MobEntity.hpp"

namespace mc::entity {

bool EntityPredicate::canTarget(LivingEntity* attacker, LivingEntity& target) const {
    if (attacker == &target || target.isSpectator() || !target.isAlive()) return false;
    if (!allowInvulnerable_ && target.isInvulnerable()) return false;
    if (custom_ && !custom_(target)) return false;
    if (attacker) {
        if (!skipAttackChecks_) {
            MobEntity* mob = attacker->isLivingEntity() ? dynamic_cast<MobEntity*>(attacker) : nullptr;
            if (mob && (!mob->canAttack(target) || !mob->canAttackType(target.getType()))) return false;
        }
        if (!friendlyFire_ && attacker->isOnSameTeam(target)) return false;
        if (distance_ > 0.0) {
            const double d0 = useVisibilityModifier_ ? target.getVisibilityMultiplier(*attacker) : 1.0;
            const double d1 = distance_ * d0;
            if (attacker->getDistanceSq(target.posX, target.posY, target.posZ) > d1 * d1) return false;
        }
        if (requireLineOfSight_) {
            if (MobEntity* mob = dynamic_cast<MobEntity*>(attacker))
                if (!mob->getEntitySenses().canSee(target)) return false;
        }
    }
    return true;
}

}  // namespace mc::entity
