// net.minecraft.potion: Effect, EffectInstance, Effects (ids 1..31 of 1.14), EffectType. The behaviour of each effect is selected by its id
// (vanilla uses subclasses and identity checks for the same purpose).
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

#include "entity/ai/attributes/Attributes.hpp"

namespace mc::entity { class LivingEntity; class Entity; }

namespace mc::potion {

enum class EffectType { Beneficial, Harmful, Neutral };

class Effect {
public:
    struct ModifierDef { const entity::Attribute* attribute; entity::UUID id; double amount; entity::AttributeModifier::Operation op; };
    Effect(int id, std::string name, EffectType type, int color) : id_(id), name_(std::move(name)), type_(type), color_(color) {}
    int id() const { return id_; }
    const std::string& name() const { return name_; }  // "speed"
    EffectType type() const { return type_; }
    int liquidColor() const { return color_; }
    bool isBeneficial() const { return type_ == EffectType::Beneficial; }
    Effect& addModifier(const entity::Attribute& a, const char* uuid, double amount, entity::AttributeModifier::Operation op);
    Effect& setBonusPerLevel(double b) { bonusPerLevel_ = b; hasBonus_ = true; return *this; }
    Effect& setInstant() { instant_ = true; return *this; }
    bool isInstant() const { return instant_; }
    const std::vector<ModifierDef>& modifiers() const { return modifiers_; }

    bool isReady(int duration, int amplifier) const;                      // Effect.isReady: when the effect acts during its duration
    void performEffect(entity::LivingEntity& e, int amplifier) const;
    void affectEntity(entity::Entity* source, entity::Entity* indirect, entity::LivingEntity& e, int amplifier, double health) const;  // instant effects (splash potions)
    void applyAttributesModifiersToEntity(entity::LivingEntity& e, int amplifier) const;
    void removeAttributesModifiersFromEntity(entity::LivingEntity& e, int amplifier) const;
    double getAttributeModifierAmount(int amplifier, double base) const { return hasBonus_ ? bonusPerLevel_ * double(amplifier + 1) : base * double(amplifier + 1); }

private:
    int id_;
    std::string name_;
    EffectType type_;
    int color_;
    std::vector<ModifierDef> modifiers_;
    double bonusPerLevel_ = 0;
    bool hasBonus_ = false, instant_ = false;
};

class EffectInstance {
public:
    EffectInstance(const Effect& e, int duration = 0, int amplifier = 0, bool ambient = false, bool showParticles = true, bool showIcon = true)
        : potion_(&e), duration_(duration), amplifier_(amplifier), ambient_(ambient), showParticles_(showParticles), showIcon_(showIcon) {}
    bool combine(const EffectInstance& other);  // keeps the stronger / longer one, returns whether anything changed
    const Effect& getPotion() const { return *potion_; }
    int getDuration() const { return duration_; }
    int getAmplifier() const { return amplifier_; }
    bool isAmbient() const { return ambient_; }
    bool tick(entity::LivingEntity& e);  // acts when ready, counts down, returns whether it still has time left
    void performEffect(entity::LivingEntity& e) const { if (duration_ > 0) potion_->performEffect(e, amplifier_); }

private:
    const Effect* potion_;
    int duration_, amplifier_;
    bool ambient_, showParticles_, showIcon_;
};

namespace Effects {
const std::vector<const Effect*>& all();
const Effect* byId(int id);
const Effect* byName(const std::string& name);
extern const Effect &SPEED, &SLOWNESS, &HASTE, &MINING_FATIGUE, &STRENGTH, &INSTANT_HEALTH, &INSTANT_DAMAGE, &JUMP_BOOST, &NAUSEA, &REGENERATION, &RESISTANCE,
    &FIRE_RESISTANCE, &WATER_BREATHING, &INVISIBILITY, &BLINDNESS, &NIGHT_VISION, &HUNGER, &WEAKNESS, &POISON, &WITHER, &HEALTH_BOOST, &ABSORPTION, &SATURATION,
    &GLOWING, &LEVITATION, &LUCK, &UNLUCK, &SLOW_FALLING, &CONDUIT_POWER, &DOLPHINS_GRACE, &BAD_OMEN, &HERO_OF_THE_VILLAGE;
}  // namespace Effects

}  // namespace mc::potion
