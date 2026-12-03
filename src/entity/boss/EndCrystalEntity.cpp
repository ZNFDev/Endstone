#include "entity/boss/EndCrystalEntity.hpp"

namespace mc::entity {
namespace {
const EntityType crystalType{"end_crystal", EntityClassification::Misc, false, true, true, EntitySize::flexible(2, 2)};
}
EndCrystalEntity::EndCrystalEntity(World *world, int spike)
    : Entity(crystalType, world), spike(spike), innerRotation(spike * 27) {
    noClip = true;
    setNoGravity(true);
}

bool EndCrystalEntity::attackEntityFrom(const DamageSource &source, float amount) {
    if (removed || amount <= 0 || isInvulnerableTo(source)) return false;
    remove();
    if (!source.isExplosion() && WorldHooks::explode) WorldHooks::explode(this, posX, posY, posZ, 6);
    return true;
}
} // namespace mc::entity
