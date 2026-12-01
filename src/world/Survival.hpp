#pragma once
// Survival rules: block loot tables (data/minecraft/loot_tables/blocks), tool speed / harvest checks
// (PickaxeItem, AxeItem, ShovelItem, SwordItem, ShearsItem, Block.getPlayerRelativeBlockHardness) and FoodStats.
#include <string>
#include <utility>
#include <vector>

#include "core/JavaRandom.hpp"
#include "world/Block.hpp"
#include "world/Item.hpp"

namespace mc {

struct ItemStack {
    ItemId id = kNoItem;
    int count = 0;
    int damage = 0;  // ItemStack.getDamage(): durability used, 0 = pristine (potion id for potion items)
    std::vector<std::pair<int, int>> enchants;  // (enchantment id, level), empty when unenchanted
    bool empty() const { return id == kNoItem || count <= 0; }
};

// ItemStack.damageItem: wears the stack by `amount`, breaking it when the durability runs out.
// Returns true when the item broke.
bool damageItem(ItemStack& stack, int amount);
// Armour helpers (1.14 armour points: leather 1/3/2/1, iron & gold 2/5/4/2, diamond 3/6/5/3).
bool isArmor(ItemId id);
int armorSlotFor(ItemId id);  // 0 boots, 1 leggings, 2 chestplate, 3 helmet, -1 not armour
int armorPoints(ItemId id);
float armorToughness(ItemId id);

// LootTable for the block state, mined with `tool` (no enchantments). Empty if the block drops nothing.
std::vector<ItemStack> blockDrops(BlockId state, ItemId tool, JavaRandom& rng);
// Any loot table by path ("entities/pig", "entities/sheep/white"); `byPlayer` = killed_by_player
std::vector<ItemStack> lootDrops(const std::string& table, BlockId state, ItemId tool, bool byPlayer, JavaRandom& rng, int depth = 0);

// ToolItem.getDestroySpeed
float toolSpeed(ItemId tool, BlockId state);
float toolSpeed(const ItemStack& tool, BlockId state);  // includes the Efficiency enchantment
// PlayerEntity.canHarvestBlock (material needs no tool, or the tool can harvest it)
bool canHarvest(ItemId tool, BlockId state);
// Block.getPlayerRelativeBlockHardness: break progress per tick (>= 1 breaks); 0 = unbreakable
float breakProgress(BlockId state, ItemId tool, bool onGround, bool eyesInWater);
float breakProgress(BlockId state, const ItemStack& tool, bool onGround, bool eyesInWater);

// FoodStats (1.14)
struct FoodStats {
    int food = 20;
    float saturation = 5.0f, exhaustion = 0.0f;
    int timer = 0;
    void add(int hunger, float saturationModifier);
    void addExhaustion(float e) { exhaustion = std::min(exhaustion + e, 40.0f); }
    // Returns the health change for this tick (+ heal / - starve) at difficulty normal.
    float tick(float health, float maxHealth);
};

}  // namespace mc
