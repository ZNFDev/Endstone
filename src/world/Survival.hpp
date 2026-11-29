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
    bool empty() const { return id == kNoItem || count <= 0; }
};

// LootTable for the block state, mined with `tool` (no enchantments). Empty if the block drops nothing.
std::vector<ItemStack> blockDrops(BlockId state, ItemId tool, JavaRandom& rng);
// Any loot table by path ("entities/pig", "entities/sheep/white"); `byPlayer` = killed_by_player
std::vector<ItemStack> lootDrops(const std::string& table, BlockId state, ItemId tool, bool byPlayer, JavaRandom& rng, int depth = 0);

// ToolItem.getDestroySpeed
float toolSpeed(ItemId tool, BlockId state);
// PlayerEntity.canHarvestBlock (material needs no tool, or the tool can harvest it)
bool canHarvest(ItemId tool, BlockId state);
// Block.getPlayerRelativeBlockHardness: break progress per tick (>= 1 breaks); 0 = unbreakable
float breakProgress(BlockId state, ItemId tool, bool onGround, bool eyesInWater);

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
