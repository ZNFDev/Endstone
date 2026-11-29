#include "potion/Effects.hpp"

#include <algorithm>
#include <cstdlib>

#include "entity/LivingEntity.hpp"

namespace mc::potion {

using entity::AttributeModifier;
using entity::LivingEntity;
namespace A = entity::attr;
using Op = AttributeModifier::Operation;

static entity::UUID parseUuid(const char* s) {  // "91AEAA56-376B-4498-935B-2F7F68070635"
    std::string h;
    for (const char* p = s; *p; ++p) if (*p != '-') h += *p;
    entity::UUID u;
    u.hi = std::strtoull(h.substr(0, 16).c_str(), nullptr, 16);
    u.lo = std::strtoull(h.substr(16, 16).c_str(), nullptr, 16);
    return u;
}

Effect& Effect::addModifier(const entity::Attribute& a, const char* uuid, double amount, Op op) {
    modifiers_.push_back({&a, parseUuid(uuid), amount, op});
    return *this;
}

bool Effect::isReady(int duration, int amplifier) const {
    auto every = [&](int base) { const int k = base >> amplifier; return k > 0 ? duration % k == 0 : true; };
    if (this == &Effects::REGENERATION) return every(50);
    if (this == &Effects::POISON) return every(25);
    if (this == &Effects::WITHER) return every(40);
    if (this == &Effects::BAD_OMEN) return true;
    return this == &Effects::HUNGER;
}

void Effect::performEffect(LivingEntity& e, int amplifier) const {
    using entity::DamageSource;
    if (this == &Effects::REGENERATION) {
        if (e.getHealth() < e.getMaxHealth()) e.heal(1.0f);
    } else if (this == &Effects::POISON) {
        if (e.getHealth() > 1.0f) e.attackEntityFrom(DamageSource::MAGIC, 1.0f);
    } else if (this == &Effects::WITHER) {
        e.attackEntityFrom(DamageSource::WITHER, 1.0f);
    } else if (this == &Effects::HUNGER && e.isPlayerEntity()) {
        e.addExhaustion(0.005f * float(amplifier + 1));
    } else if (this == &Effects::SATURATION && e.isPlayerEntity()) {
        e.addFoodStats(amplifier + 1, 1.0f);
    } else if (this == &Effects::INSTANT_HEALTH && !e.isEntityUndead()) {
        e.heal(float(std::max(4 << amplifier, 0)));
    } else if (this == &Effects::INSTANT_HEALTH && e.isEntityUndead()) {
        e.attackEntityFrom(DamageSource::MAGIC, float(6 << amplifier));
    } else if (this == &Effects::INSTANT_DAMAGE && e.isEntityUndead()) {
        e.heal(float(std::max(4 << amplifier, 0)));
    } else if (this == &Effects::INSTANT_DAMAGE) {
        e.attackEntityFrom(DamageSource::MAGIC, float(6 << amplifier));
    }
}

void Effect::affectEntity(entity::Entity* source, entity::Entity* indirect, LivingEntity& e, int amplifier, double health) const {
    using entity::DamageSource;
    const bool healsUndeadHarm = (this == &Effects::INSTANT_HEALTH && e.isEntityUndead()) || (this == &Effects::INSTANT_DAMAGE && !e.isEntityUndead());
    if (this == &Effects::INSTANT_HEALTH || this == &Effects::INSTANT_DAMAGE) {
        if (healsUndeadHarm) {
            const int j = int(health * double(6 << amplifier) + 0.5);
            if (!source) e.attackEntityFrom(DamageSource::MAGIC, float(j));
            else e.attackEntityFrom(*DamageSource::causeIndirectMagicDamage(source, indirect), float(j));
        } else {
            e.heal(float(int(health * double(4 << amplifier) + 0.5)));
        }
    } else {
        performEffect(e, amplifier);
    }
}

void Effect::applyAttributesModifiersToEntity(LivingEntity& e, int amplifier) const {
    if (this == &Effects::ABSORPTION) e.setAbsorptionAmount(e.getAbsorptionAmount() + float(4 * (amplifier + 1)));
    for (const ModifierDef& m : modifiers_) {
        entity::AttributeInstance* inst = e.getAttribute(*m.attribute);
        if (!inst) continue;
        inst->removeModifier(m.id);
        inst->applyModifier(std::make_shared<AttributeModifier>(m.id, "effect." + name_ + " " + std::to_string(amplifier), getAttributeModifierAmount(amplifier, m.amount), m.op));
    }
}

void Effect::removeAttributesModifiersFromEntity(LivingEntity& e, int amplifier) const {
    if (this == &Effects::ABSORPTION) e.setAbsorptionAmount(e.getAbsorptionAmount() - float(4 * (amplifier + 1)));
    for (const ModifierDef& m : modifiers_)
        if (entity::AttributeInstance* inst = e.getAttribute(*m.attribute)) inst->removeModifier(m.id);
    if (this == &Effects::HEALTH_BOOST && e.getHealth() > e.getMaxHealth()) e.setHealth(e.getMaxHealth());
}

bool EffectInstance::combine(const EffectInstance& o) {
    bool changed = false;
    if (o.amplifier_ > amplifier_) { amplifier_ = o.amplifier_; duration_ = o.duration_; changed = true; }
    else if (o.amplifier_ == amplifier_ && duration_ < o.duration_) { duration_ = o.duration_; changed = true; }
    if ((!o.ambient_ && ambient_) || changed) { ambient_ = o.ambient_; changed = true; }
    if (o.showParticles_ != showParticles_) { showParticles_ = o.showParticles_; changed = true; }
    if (o.showIcon_ != showIcon_) { showIcon_ = o.showIcon_; changed = true; }
    return changed;
}

bool EffectInstance::tick(LivingEntity& e) {
    if (duration_ > 0) {
        if (potion_->isReady(duration_, amplifier_)) performEffect(e);
        --duration_;
    }
    return duration_ > 0;
}

namespace Effects {
namespace {
std::vector<std::unique_ptr<Effect>>& store() { static std::vector<std::unique_ptr<Effect>> s; return s; }
Effect& reg(int id, const char* name, EffectType t, int color) {
    store().push_back(std::make_unique<Effect>(id, name, t, color));
    return *store().back();
}
}  // namespace
const std::vector<const Effect*>& all() {
    static std::vector<const Effect*> v = [] { std::vector<const Effect*> o; for (auto& e : store()) o.push_back(e.get()); return o; }();
    return v;
}
const Effect* byId(int id) { for (const Effect* e : all()) if (e->id() == id) return e; return nullptr; }
const Effect* byName(const std::string& n) { for (const Effect* e : all()) if (e->name() == n) return e; return nullptr; }

const Effect& SPEED = reg(1, "speed", EffectType::Beneficial, 8171462).addModifier(A::MOVEMENT_SPEED, "91AEAA56-376B-4498-935B-2F7F68070635", 0.20000000298023224, Op::MultiplyTotal);
const Effect& SLOWNESS = reg(2, "slowness", EffectType::Harmful, 5926017).addModifier(A::MOVEMENT_SPEED, "7107DE5E-7CE8-4030-940E-514C1F160890", -0.15000000596046448, Op::MultiplyTotal);
const Effect& HASTE = reg(3, "haste", EffectType::Beneficial, 14270531).addModifier(A::ATTACK_SPEED, "AF8B6E3F-3328-4C0A-AA36-5BA2BB9DBEF3", 0.10000000149011612, Op::MultiplyTotal);
const Effect& MINING_FATIGUE = reg(4, "mining_fatigue", EffectType::Harmful, 4866583).addModifier(A::ATTACK_SPEED, "55FCED67-E92A-486E-9800-B47F202C4386", -0.10000000149011612, Op::MultiplyTotal);
const Effect& STRENGTH = reg(5, "strength", EffectType::Beneficial, 9643043).addModifier(A::ATTACK_DAMAGE, "648D7064-6A60-4F59-8ABE-C2C23A6DD7A9", 0.0, Op::Addition).setBonusPerLevel(3.0);
const Effect& INSTANT_HEALTH = reg(6, "instant_health", EffectType::Beneficial, 16262179).setInstant();
const Effect& INSTANT_DAMAGE = reg(7, "instant_damage", EffectType::Harmful, 4393481).setInstant();
const Effect& JUMP_BOOST = reg(8, "jump_boost", EffectType::Beneficial, 2293580);
const Effect& NAUSEA = reg(9, "nausea", EffectType::Harmful, 5578058);
const Effect& REGENERATION = reg(10, "regeneration", EffectType::Beneficial, 13458603);
const Effect& RESISTANCE = reg(11, "resistance", EffectType::Beneficial, 10044730);
const Effect& FIRE_RESISTANCE = reg(12, "fire_resistance", EffectType::Beneficial, 14981690);
const Effect& WATER_BREATHING = reg(13, "water_breathing", EffectType::Beneficial, 3035801);
const Effect& INVISIBILITY = reg(14, "invisibility", EffectType::Beneficial, 8356754);
const Effect& BLINDNESS = reg(15, "blindness", EffectType::Harmful, 2039587);
const Effect& NIGHT_VISION = reg(16, "night_vision", EffectType::Beneficial, 2039713);
const Effect& HUNGER = reg(17, "hunger", EffectType::Harmful, 5797459);
const Effect& WEAKNESS = reg(18, "weakness", EffectType::Harmful, 4738376).addModifier(A::ATTACK_DAMAGE, "22653B89-116E-49DC-9B6B-9971489B5BE5", 0.0, Op::Addition).setBonusPerLevel(-4.0);
const Effect& POISON = reg(19, "poison", EffectType::Harmful, 5149489);
const Effect& WITHER = reg(20, "wither", EffectType::Harmful, 3484199);
const Effect& HEALTH_BOOST = reg(21, "health_boost", EffectType::Beneficial, 16284963).addModifier(A::MAX_HEALTH, "5D6F0BA2-1186-46AC-B896-C61C5CEE99CC", 4.0, Op::Addition);
const Effect& ABSORPTION = reg(22, "absorption", EffectType::Beneficial, 2445989);
const Effect& SATURATION = reg(23, "saturation", EffectType::Beneficial, 16262179).setInstant();
const Effect& GLOWING = reg(24, "glowing", EffectType::Neutral, 9740385);
const Effect& LEVITATION = reg(25, "levitation", EffectType::Harmful, 13565951);
const Effect& LUCK = reg(26, "luck", EffectType::Beneficial, 3381504).addModifier(A::LUCK, "03C3C89D-7037-4B42-869F-B146BCB64D2E", 1.0, Op::Addition);
const Effect& UNLUCK = reg(27, "unluck", EffectType::Harmful, 12624973).addModifier(A::LUCK, "CC5AF142-2BD2-4215-B636-2605AED11727", -1.0, Op::Addition);
const Effect& SLOW_FALLING = reg(28, "slow_falling", EffectType::Beneficial, 16773073);
const Effect& CONDUIT_POWER = reg(29, "conduit_power", EffectType::Beneficial, 1950417);
const Effect& DOLPHINS_GRACE = reg(30, "dolphins_grace", EffectType::Beneficial, 8954814);
const Effect& BAD_OMEN = reg(31, "bad_omen", EffectType::Neutral, 745784);
const Effect& HERO_OF_THE_VILLAGE = reg(32, "hero_of_the_village", EffectType::Beneficial, 4521796);
}  // namespace Effects

}  // namespace mc::potion
