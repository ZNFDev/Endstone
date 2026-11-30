#pragma once
// Bone-meal growth hooks shared by farming and the random-tick system.
#include "world/World.hpp"

namespace mc::growth {

// Applies the vanilla "force growth" result for the plant at `pos` (tree, bamboo, berry bush, column plant).
bool forceGrow(World& w, BlockPos pos);

}  // namespace mc::growth
