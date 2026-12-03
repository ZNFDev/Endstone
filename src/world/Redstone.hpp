#pragma once
// Vanilla-style redstone simulation: wire power propagation, diodes, pistons, observers, plates and devices.
#include "world/World.hpp"

namespace mc::redstone {

// One simulation step. Safe to call every world tick; only changes blocks whose redstone state actually differs.
void tick(World& w);
// Strong power supplied by the block at `p` (15 for an active source, 0 otherwise).
int sourcePower(const World& w, int x, int y, int z);
// Press a button / lever: sets `powered` and schedules the button's automatic release.
void press(World& w, int x, int y, int z);
// Keeps the per-world redstone position index in sync with World::setBlock.
void onBlockChanged(World& w, int x, int y, int z, BlockId id);
// Handles a scheduled block tick for a repeater / observer / piston at `pos`.
void scheduledTick(World& w, BlockPos pos);
// Positions currently occupied by entities (player, mobs, item entities) for pressure plates.
void setEntityPresence(World& w, const std::vector<BlockPos>& positions, const std::vector<BlockPos>& carts = {});
// Drops the index and pending timers for a destroyed world.
void forget(World& w);

}  // namespace mc::redstone
