#include "world/TileEntities.hpp"

#include "world/BlockBehaviour.hpp"
#include "world/Crafting.hpp"

namespace mc::tile {

namespace {

std::string chestName(const World& w, int x, int y, int z) {
    if (y < 0 || y >= kChunkHeight) return {};
    const std::string n = stateDesc(w.getBlock(x, y, z)).name;
    return isChest(n) ? n : std::string{};
}

// The single adjacent chest of the same type (vanilla only pairs two chests side by side).
BlockPos neighbour(const World& w, BlockPos p) {
    static const int dx[4] = {-1, 1, 0, 0}, dz[4] = {0, 0, -1, 1};
    const std::string n = stateDesc(w.getBlock(p.x, p.y, p.z)).name;
    for (int i = 0; i < 4; ++i) {
        const int x = p.x + dx[i], z = p.z + dz[i];
        if (chestName(w, x, p.y, z) == n) return {x, p.y, z};
    }
    return p;
}

}  // namespace

bool isChest(const std::string& n) { return n == "chest" || n == "trapped_chest"; }

BlockPos chestPrimary(const World& w, BlockPos pos) {
    const BlockPos other = neighbour(w, pos);
    if (other.x == pos.x && other.z == pos.z) return pos;
    return other.x < pos.x || (other.x == pos.x && other.z < pos.z) ? other : pos;
}

int containerSlots(const World& w, BlockPos pos) {
    const std::string n = stateDesc(w.getBlock(pos.x, pos.y, pos.z)).name;
    if (isChest(n)) {
        const BlockPos other = neighbour(w, pos);
        if (other.x != pos.x || other.z != pos.z) return 54;
    }
    return containerSize(n);
}

void updateChestShape(World& w, BlockPos pos) {
    const BlockId s = w.getBlock(pos.x, pos.y, pos.z);
    if (!isChest(stateDesc(s).name)) return;
    const BlockPos other = neighbour(w, pos);
    if (other.x == pos.x && other.z == pos.z) {
        if (propertyOf(s, "type") != "single") w.setBlock(pos.x, pos.y, pos.z, withProperty(s, "type", "single"));
        return;
    }
    const bool alongX = other.x != pos.x;
    const bool first = alongX ? pos.x < other.x : pos.z < other.z;
    const char* type = first ? "left" : "right";
    if (propertyOf(s, "type") != type) w.setBlock(pos.x, pos.y, pos.z, withProperty(s, "type", type));
}

void onChestChanged(World& w, BlockPos pos) {
    updateChestShape(w, pos);
    static const int dx[4] = {-1, 1, 0, 0}, dz[4] = {0, 0, -1, 1};
    for (int i = 0; i < 4; ++i) updateChestShape(w, {pos.x + dx[i], pos.y, pos.z + dz[i]});
}

}  // namespace mc::tile
