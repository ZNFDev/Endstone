#pragma once
// Player farming actions: HoeItem.useOn (till grass/dirt into farmland) and BoneMealItem (force crop growth).
#include "world/World.hpp"

namespace mc::farming {

// Returns true when the block was tilled.
bool till(World& w, int x, int y, int z);
// Returns true when bone meal advanced a crop / stem to its final age.
bool fertilize(World& w, int x, int y, int z);

}  // namespace mc::farming
