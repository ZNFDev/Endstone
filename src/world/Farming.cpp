#include "world/Farming.hpp"

#include <string>

#include "world/Block.hpp"
#include "world/BlockBehaviour.hpp"

namespace mc::farming {

bool till(World& w, int x, int y, int z) {
    const std::string n = stateDesc(w.getBlock(x, y, z)).name;
    if (n != "grass_block" && n != "dirt" && n != "grass_path" && n != "coarse_dirt") return false;
    const BlockId farmland = findBlock("farmland");
    if (farmland == BlockId::Air) return false;
    return w.setBlock(x, y, z, farmland);
}

bool fertilize(World& w, int x, int y, int z) {
    const BlockId state = w.getBlock(x, y, z);
    const std::string n = stateDesc(state).name;
    int maxAge = -1;
    if (n == "wheat" || n == "carrot" || n == "potato" || n == "melon_stem" || n == "pumpkin_stem") maxAge = 7;
    else if (n == "beetroots") maxAge = 3;
    else if (n == "nether_wart") maxAge = 3;
    else if (n == "cocoa") maxAge = 2;
    if (maxAge < 0) return false;
    const BlockId grown = withProperty(state, "age", std::to_string(maxAge));
    if (grown == state || grown == BlockId::Air) return false;
    return w.setBlock(x, y, z, grown);
}

}  // namespace mc::farming
