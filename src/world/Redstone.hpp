#pragma once
// Minimal vanilla-style redstone: wire power propagation, powered devices, button auto-off and daylight output.
#include "world/World.hpp"

namespace mc::redstone {

// One simulation step. Safe to call every world tick; only changes blocks whose redstone state actually differs.
// The first call scans the loaded chunks once, then only the registered redstone positions are visited.
void tick(World& w);
// Strong power supplied by the block at `p` (15 for an active source, 0 otherwise).
int sourcePower(const World& w, int x, int y, int z);
// Press a button / lever: sets `powered` and schedules the button's automatic release.
void press(World& w, int x, int y, int z);
// Keeps the per-world redstone position index in sync with World::setBlock.
void onBlockChanged(World& w, int x, int y, int z, BlockId id);
// Drops the index and pending button timers for a destroyed world.
void forget(World& w);

}  // namespace mc::redstone
