#pragma once
// EndCityStructure + EndCityPieces (1.14.4): the purpur tower complexes on the outer End islands.
// Grid: distance 20, separation 11, salt 10387313, averaged offsets; start needs EndMidlands/EndHighlands
// and a surface y >= 60. Assembly is recursive (house tower / tower / bridge / fat tower / ship) with
// template pieces under structures/end_city/*.nbt.
#include "core/Types.hpp"

namespace mc {

class World;
struct BoundingBox;

namespace gen {

// StructureManager placement for end cities: every cached start whose pieces touch this chunk.
void placeEndCity(World& world, int cx, int cz);

// EndCityStructure.hasStartAt: grid start at (cx, cz) with a valid biome and y.
bool isEndCityStart(World& world, int cx, int cz);

// EndCityStructure.getStartPositionForPosition (averaged grid offsets).
// x/z map into the cell that contains them; the returned chunk is the candidate start.
ChunkPos endCityStartChunk(int64_t seed, int x, int z);

// True when (cx, cz) is a built start; fills out with the start's reference bounds.
bool endCityStartAt(World& world, int cx, int cz, BoundingBox* out = nullptr);

// Scan for the nearest built start (outer islands). Returns false when none exists in range.
bool findEndCityStart(World& world, int& outCx, int& outCz);

}  // namespace gen
}  // namespace mc
