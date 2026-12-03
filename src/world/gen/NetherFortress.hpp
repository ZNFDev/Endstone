#pragma once
// FortressStructure + FortressPieces (1.14.4): the nether brick bridge complex.
// One start per 16x16 chunk cell at 1/3 chance; primary (bridge) and secondary (interior) piece pools.
namespace mc {

class World;

namespace gen {

// StructureManager.startBuilding for the fortress: places every cached start whose pieces touch this chunk.
void placeNetherFortress(World& world, int cx, int cz);

// FortressStructure.getSpawnList applies inside the structure bounds (WorldEntitySpawner's structure check).
bool insideFortress(const World& world, int x, int y, int z);

}  // namespace gen
}  // namespace mc
