#include "util/DamageSource.hpp"

#include "entity/Entity.hpp"

namespace mc::util {

namespace {
DamageSource make(const char* n) { return DamageSource(n); }
}  // namespace

const DamageSource DamageSource::IN_FIRE = [] { DamageSource d("inFire"); d.setFireDamage(); return d; }();
const DamageSource DamageSource::LIGHTNING_BOLT = make("lightningBolt");
const DamageSource DamageSource::ON_FIRE = [] { DamageSource d("onFire"); d.setDamageBypassesArmor().setFireDamage(); return d; }();
const DamageSource DamageSource::LAVA = [] { DamageSource d("lava"); d.setFireDamage(); return d; }();
const DamageSource DamageSource::HOT_FLOOR = [] { DamageSource d("hotFloor"); d.setFireDamage(); return d; }();
const DamageSource DamageSource::IN_WALL = [] { DamageSource d("inWall"); d.setDamageBypassesArmor(); return d; }();
const DamageSource DamageSource::CRAMMING = [] { DamageSource d("cramming"); d.setDamageBypassesArmor(); return d; }();
const DamageSource DamageSource::DROWN = [] { DamageSource d("drown"); d.setDamageBypassesArmor(); return d; }();
const DamageSource DamageSource::STARVE = [] { DamageSource d("starve"); d.setDamageBypassesArmor().setDamageIsAbsolute(); return d; }();
const DamageSource DamageSource::CACTUS = make("cactus");
const DamageSource DamageSource::FALL = [] { DamageSource d("fall"); d.setDamageBypassesArmor(); return d; }();
const DamageSource DamageSource::FLY_INTO_WALL = [] { DamageSource d("flyIntoWall"); d.setDamageBypassesArmor(); return d; }();
const DamageSource DamageSource::OUT_OF_WORLD = [] { DamageSource d("outOfWorld"); d.setDamageBypassesArmor().setDamageAllowedInCreativeMode(); return d; }();
const DamageSource DamageSource::GENERIC = [] { DamageSource d("generic"); d.setDamageBypassesArmor(); return d; }();
const DamageSource DamageSource::MAGIC = [] { DamageSource d("magic"); d.setDamageBypassesArmor().setMagicDamage(); return d; }();
const DamageSource DamageSource::WITHER = [] { DamageSource d("wither"); d.setDamageBypassesArmor(); return d; }();
const DamageSource DamageSource::ANVIL = make("anvil");
const DamageSource DamageSource::FALLING_BLOCK = make("fallingBlock");
const DamageSource DamageSource::DRAGON_BREATH = [] { DamageSource d("dragonBreath"); d.setDamageBypassesArmor(); return d; }();
const DamageSource DamageSource::FIREWORKS = [] { DamageSource d("fireworks"); d.setExplosion(); return d; }();
const DamageSource DamageSource::DRYOUT = make("dryout");
const DamageSource DamageSource::SWEET_BERRY_BUSH = make("sweetBerryBush");

bool DamageSource::isCreativePlayer() const {
    const entity::Entity* e = getTrueSource();
    return e && e->isPlayerEntity() && e->isCreativePlayer();
}

bool EntityDamageSource::isDifficultyScaled() const { return source_ && source_->isLivingEntity() && !source_->isPlayerEntity(); }
Vec3d EntityDamageSource::getDamageLocation() const { return {source_->posX, source_->posY, source_->posZ}; }

std::unique_ptr<DamageSource> DamageSource::causeMobDamage(entity::Entity* m) { return std::make_unique<EntityDamageSource>("mob", m); }
std::unique_ptr<DamageSource> DamageSource::causePlayerDamage(entity::Entity* p) { return std::make_unique<EntityDamageSource>("player", p); }
std::unique_ptr<DamageSource> DamageSource::causeIndirectDamage(entity::Entity* s, entity::Entity* i) { return std::make_unique<IndirectEntityDamageSource>("mob", s, i); }
std::unique_ptr<DamageSource> DamageSource::causeArrowDamage(entity::Entity* a, entity::Entity* s) {
    auto d = std::make_unique<IndirectEntityDamageSource>("arrow", a, s);
    d->setProjectile();
    return d;
}
std::unique_ptr<DamageSource> DamageSource::causeThrownDamage(entity::Entity* s, entity::Entity* i) {
    auto d = std::make_unique<IndirectEntityDamageSource>("thrown", s, i);
    d->setProjectile();
    return d;
}
std::unique_ptr<DamageSource> DamageSource::causeTridentDamage(entity::Entity* t, entity::Entity* s) {
    auto d = std::make_unique<IndirectEntityDamageSource>("trident", t, s);
    d->setProjectile();
    return d;
}
std::unique_ptr<DamageSource> DamageSource::causeFireballDamage(entity::Entity* f, entity::Entity* s) {
    auto d = s ? std::make_unique<IndirectEntityDamageSource>("fireball", f, s) : std::make_unique<IndirectEntityDamageSource>("onFire", f, f);
    d->setFireDamage();
    d->setProjectile();
    return d;
}
std::unique_ptr<DamageSource> DamageSource::causeIndirectMagicDamage(entity::Entity* s, entity::Entity* i) {
    auto d = std::make_unique<IndirectEntityDamageSource>("indirectMagic", s, i);
    d->setDamageBypassesArmor();
    d->setMagicDamage();
    return d;
}
std::unique_ptr<DamageSource> DamageSource::causeThornsDamage(entity::Entity* s) {
    auto d = std::make_unique<EntityDamageSource>("thorns", s);
    d->setIsThornsDamage();
    d->setMagicDamage();
    return d;
}
std::unique_ptr<DamageSource> DamageSource::causeExplosionDamage(entity::Entity* by) {
    std::unique_ptr<DamageSource> d = by ? std::make_unique<EntityDamageSource>("explosion.player", by) : std::make_unique<DamageSource>("explosion");
    d->setDifficultyScaledFlag();
    d->setExplosion();
    return d;
}

}  // namespace mc::util
