#include "entity/boss/EnderDragonEntity.hpp"
#include "entity/boss/EndCrystalEntity.hpp"
#include "world/World.hpp"

namespace mc::entity {
namespace {
const EntityType dragonType{"ender_dragon", EntityClassification::Monster, false, true, true, EntitySize::flexible(16, 8)};
}
EnderDragonEntity::EnderDragonEntity(World *world) : LivingEntity(dragonType, world) {
    noClip = true;
    setNoGravity(true);
}

void EnderDragonEntity::registerAttributes() {
    LivingEntity::registerAttributes();
    getAttribute(attr::MAX_HEALTH)->setBaseValue(200);
}

bool EnderDragonEntity::attackEntityFrom(const DamageSource &source, float amount) {
    if (source.isFireDamage() || &source == &DamageSource::FALL) return false;
    return LivingEntity::attackEntityFrom(source, amount);
}

void EnderDragonEntity::tick() {
    prevPosX = posX;
    prevPosY = posY;
    prevPosZ = posZ;
    prevRotationYaw = rotationYaw;
    ++ticksExisted;
    if (hurtResistantTime > 0) --hurtResistantTime;
    if (hurtTime > 0) --hurtTime;
    if (getHealth() <= 0) {
        phase = Phase::Dying;
        healingSpike = -1;
        setPosition(posX, posY + 0.1, posZ);
        rotationYaw += 20;
        if (++deathTime >= 200) remove();
        return;
    }
    if (ticksExisted % 10 == 0 && WorldHooks::allEntities) {
        double nearest = 32 * 32;
        healingSpike = -1;
        for (auto *e : WorldHooks::allEntities()) {
            auto *c = dynamic_cast<EndCrystalEntity *>(e);
            if (!c || c->removed || getDistanceSq(*c) > nearest) continue;
            nearest = getDistanceSq(*c);
            healingSpike = c->spike;
        }
        if (healingSpike >= 0) heal(1);
    }

    const double angle = ticksExisted * 0.018;
    double x = 42 * std::cos(angle), y = 96 + 8 * std::sin(angle), z = 42 * std::sin(angle);
    Entity *player = WorldHooks::closestPlayer ? WorldHooks::closestPlayer(*this) : nullptr;
    int duration = 240;
    Phase next = Phase::Strafe;
    if (phase == Phase::Strafe) {
        if (player && std::hypot(player->posX, player->posZ) < 128) {
            x = player->posX;
            y = player->posY + 0.5;
            z = player->posZ;
            if (!player->isCreativePlayer() && getBoundingBox().intersects(player->getBoundingBox()) &&
                phaseTicks_ % 20 == 0)
                player->attackEntityFrom(*DamageSource::causeMobDamage(this), 8);
        }
        duration = 110;
        next = Phase::Landing;
    } else if (phase == Phase::Landing) {
        x = z = 0.5;
        y = world->terrainHeight(0, 0) + 4;
        duration = 140;
        next = Phase::Takeoff;
    } else if (phase == Phase::Takeoff) {
        y = 128;
        duration = 70;
        next = Phase::Holding;
    }
    const double dx = x - posX, dy = y - posY, dz = z - posZ;
    const double step = std::min(1.0, 1.15 / std::max(0.001, std::sqrt(dx * dx + dy * dy + dz * dz)));
    if (std::hypot(dx, dz) > 0.01) rotationYaw = std::atan2(dx, dz) * 57.29578;
    setPosition(posX + dx * step, posY + dy * step, posZ + dz * step);
    if (++phaseTicks_ >= duration) {
        phase = next;
        phaseTicks_ = 0;
    }
}
} // namespace mc::entity
