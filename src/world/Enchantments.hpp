#pragma once
// Enchantment registry and EnchantmentHelper-style generation / queries. Enchantments live on ItemStack.enchants.
#include <string>
#include <vector>

#include "world/Survival.hpp"

namespace mc::enchant {

struct Enchantment {
    int id;
    const char* name;
    int maxLevel;
    int weight;
};

const std::vector<Enchantment>& all();
const Enchantment* byId(int id);
const Enchantment* byName(const std::string& name);
bool canApply(int id, const ItemStack& stack);

// EnchantmentHelper.enchantItems: rolls up to three candidates from the table and applies one weighted pick.
// Returns the number of enchantments applied. `level` is the enchanting power (1..30).
int generate(ItemStack& stack, int seed, int level);
int level(const ItemStack& stack, int id);
bool has(const ItemStack& stack, int id);
void add(ItemStack& stack, int id, int level);

// Gameplay hooks.
int protectionLevel(const std::vector<ItemStack>& armor, const std::string& damageType);
float damageMultiplier(const ItemStack& weapon, const std::string& mobClass);
float miningMultiplier(const ItemStack& tool);
int unbreakingLevel(const ItemStack& stack);
int fortuneLevel(const ItemStack& tool);
bool silkTouch(const ItemStack& tool);
int lootingLevel(const ItemStack& weapon);
int knockbackLevel(const ItemStack& weapon);

}  // namespace mc::enchant
