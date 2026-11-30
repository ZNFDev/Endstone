#pragma once
// Tile-entity helpers shared by world ticking, placement and the client: double-chest pairing and container sizing.
#include "world/World.hpp"

namespace mc::tile {

bool isChest(const std::string& blockName);
// Canonical position of a chest's inventory: the lower x/z half of a double chest, or the block itself.
BlockPos chestPrimary(const World& w, BlockPos pos);
// Slot count at `pos` (54 for a double chest, otherwise the block's normal container size).
int containerSlots(const World& w, BlockPos pos);
// Refresh the `type` (single/left/right) state of a chest and its neighbour after placement or removal.
void updateChestShape(World& w, BlockPos pos);
void onChestChanged(World& w, BlockPos pos);

}  // namespace mc::tile
