#pragma once
// Potion item type ids (stored in ItemStack.damage, as in 1.14's PotionItem) and brewing recipes.
#include <string>

#include "potion/Potions.hpp"
#include "world/Survival.hpp"

namespace mc::potiontypes {

enum : int {
    Water = 0, Awkward = 1, Thick = 2, Healing = 3, Harming = 4, Regeneration = 5, Swiftness = 6,
    FireResistance = 7, Poison = 8, Weakness = 9, WaterBreathing = 10, Invisibility = 11, NightVision = 12,
    Leaping = 13, TurtleMastery = 14, Slowness = 15, Luck = 16
};

// Ingredient item name -> resulting potion id. -1 means no recipe.
int brewResult(const std::string& ingredientName);
// The base potion for an id (water and awkward have no effects).
const potion::Potion& potionFor(int id);
// True when the id is a drinkable potion (not water).
bool drinkable(int id);

}  // namespace mc::potiontypes
