// net.minecraft.potion.Potion / Potions (the base types the witch and splash potions use). Durations are those of the unextended potions.
#pragma once

#include <string>
#include <vector>

#include "potion/Effects.hpp"

namespace mc::potion {

struct Potion {
    std::string name;
    std::vector<EffectInstance> effects;
    bool hasInstantEffect() const { for (const auto& e : effects) if (e.getPotion().isInstant()) return true; return false; }
};

namespace Potions {
inline const Potion& HEALING() { static const Potion p{"healing", {EffectInstance(Effects::INSTANT_HEALTH, 1)}}; return p; }
inline const Potion& HARMING() { static const Potion p{"harming", {EffectInstance(Effects::INSTANT_DAMAGE, 1)}}; return p; }
inline const Potion& REGENERATION() { static const Potion p{"regeneration", {EffectInstance(Effects::REGENERATION, 900)}}; return p; }
inline const Potion& SLOWNESS() { static const Potion p{"slowness", {EffectInstance(Effects::SLOWNESS, 1800)}}; return p; }
inline const Potion& POISON() { static const Potion p{"poison", {EffectInstance(Effects::POISON, 900)}}; return p; }
inline const Potion& WEAKNESS() { static const Potion p{"weakness", {EffectInstance(Effects::WEAKNESS, 1800)}}; return p; }
inline const Potion& SWIFTNESS() { static const Potion p{"swiftness", {EffectInstance(Effects::SPEED, 3600)}}; return p; }
inline const Potion& WATER_BREATHING() { static const Potion p{"water_breathing", {EffectInstance(Effects::WATER_BREATHING, 3600)}}; return p; }
inline const Potion& FIRE_RESISTANCE() { static const Potion p{"fire_resistance", {EffectInstance(Effects::FIRE_RESISTANCE, 3600)}}; return p; }
}  // namespace Potions

}  // namespace mc::potion
