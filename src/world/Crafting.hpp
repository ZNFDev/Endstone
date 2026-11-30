#pragma once
// Crafting recipes from the data pack (recipes/*.json: crafting_shaped / crafting_shapeless, ingredients by item,
// tag (tags/items) or a list of alternatives), matched like ShapedRecipe / ShapelessRecipe (mirrored patterns,
// any position inside the grid).
#include <string>
#include <vector>

#include "world/Survival.hpp"

namespace mc {

// `grid` is w*h stacks, row-major. Returns the result, or an empty stack.
ItemStack craftResult(const ItemStack* grid, int w, int h);
// Stonecutting recipes (single input, no grid shape). Returns an empty stack when there is no recipe.
ItemStack stonecutResult(ItemId input);
int recipeCount();  // loaded crafting recipes (loads on first use)

// Cooking recipes ("smelting", "blasting", "smoking"): the result for `input`, and its cooking time in ticks.
ItemStack cookResult(ItemId input, const char* type, int& cookTime);
// AbstractFurnaceTileEntity.getBurnTimes (furnace ticks; blast furnaces and smokers burn twice as fast)
int fuelTime(ItemId fuel);

// Block entity inventories (chests, barrels, shulker boxes, furnaces), kept by the World
struct Container {
    std::vector<ItemStack> items;
    int burn = 0, burnTotal = 0, cook = 0, cookTotal = 200;
};
// Slots for a container block ("furnace" 3, chests / barrels / shulker boxes 27), 0 if it has none.
int containerSize(const std::string& block);
// AbstractFurnaceTileEntity.tick. Returns true while burning (the block's "lit").
bool furnaceTick(Container& c, const std::string& block);

}  // namespace mc
