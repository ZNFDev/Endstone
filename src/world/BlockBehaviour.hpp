#pragma once
// Block mechanics ported from the vanilla block classes: placement (BlockItem / getStateForPlacement), survival
// (isValidPosition), neighbour shape updates (updatePostPlacement: fences, panes, walls, stairs, snowy grass, double
// blocks), falling blocks, and right-click interactions (doors, trapdoors, gates, levers, repeaters...).
#include <functional>

#include "core/Types.hpp"
#include "world/Block.hpp"
#include "world/Item.hpp"

namespace mc {

class World;

struct UseContext {
    BlockPos clicked;            // the block that was clicked
    int face = FaceUp;           // clicked face (Face)
    float hitX = 0.5f, hitY = 0.5f, hitZ = 0.5f;  // hit point inside the clicked block (0..1)
    float yaw = 0.0f, pitch = 0.0f;               // player look (degrees, vanilla convention)
    bool sneaking = false;
};

// BlockItem.tryPlace for `item`. `blocked(pos)` says whether an entity (the player) is in the way of a collidable block.
// Returns true if a block was placed.
bool placeItem(World& w, ItemId item, const UseContext& c, const std::function<bool(const BlockPos&)>& blocked);
// Block.onBlockActivated (right click). Returns true if the click was used.
bool useBlock(World& w, const UseContext& c);
// Player breaks a block: removes it (and the other half of doors / tall plants / beds) and updates neighbours.
void breakBlock(World& w, BlockPos pos);
// Block.isValidPosition
bool canSurvive(const World& w, BlockId state, BlockPos pos);
// Neighbour updates after a change at `pos`: shape updates, support checks (cascading), falling blocks.
void updateAround(World& w, BlockPos pos);

// Helpers on vanilla state properties
BlockId withProperty(BlockId state, const char* key, const std::string& value);
std::string propertyOf(BlockId state, const char* key);  // "" if the state has no such property

}  // namespace mc
