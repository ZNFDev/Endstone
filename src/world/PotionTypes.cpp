#include "world/PotionTypes.hpp"

namespace mc::potiontypes {

int brewResult(const std::string& n) {
    if (n == "nether_wart") return Awkward;
    if (n == "sugar") return Swiftness;
    if (n == "spider_eye") return Poison;
    if (n == "fermented_spider_eye") return Weakness;
    if (n == "blaze_powder" || n == "magma_cream") return FireResistance;
    if (n == "glistering_melon_slice") return Healing;
    if (n == "ghast_tear") return Regeneration;
    if (n == "golden_carrot") return NightVision;
    if (n == "rabbit_foot") return Leaping;
    if (n == "phantom_membrane") return Slowness;
    if (n == "gunpowder") return -2;  // splash transformation
    return -1;
}

const potion::Potion& potionFor(int id) {
    switch (id) {
        case Healing: return potion::Potions::HEALING();
        case Harming: return potion::Potions::HARMING();
        case Regeneration: return potion::Potions::REGENERATION();
        case Swiftness: return potion::Potions::SWIFTNESS();
        case FireResistance: return potion::Potions::FIRE_RESISTANCE();
        case Poison: return potion::Potions::POISON();
        case Weakness: return potion::Potions::WEAKNESS();
        case WaterBreathing: return potion::Potions::WATER_BREATHING();
        case Invisibility: return potion::Potions::INVISIBILITY();
        case NightVision: return potion::Potions::NIGHT_VISION();
        case Leaping: return potion::Potions::LEAPING();
        case TurtleMastery: return potion::Potions::TURTLE_MASTERY();
        case Slowness: return potion::Potions::SLOWNESS();
        case Luck: return potion::Potions::LUCK();
        default: return potion::Potions::WATER();
    }
}

bool drinkable(int id) { return id != Water && id != Awkward && id != Thick; }

}  // namespace mc::potiontypes
