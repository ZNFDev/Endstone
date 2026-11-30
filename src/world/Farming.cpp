#include "world/Farming.hpp"

#include <string>

#include "world/Block.hpp"
#include "world/BlockBehaviour.hpp"
#include "world/Growth.hpp"

namespace mc::farming {

namespace {

bool nearWater(const World& w, int x, int y, int z) {
    for (int dy = 0; dy <= 1; ++dy)
        for (int dz = -4; dz <= 4; ++dz)
            for (int dx = -4; dx <= 4; ++dx) {
                const std::string n = stateDesc(w.getBlock(x + dx, y + dy, z + dz)).name;
                if (n == "water" || n == "bubble_column" || n == "seagrass" || n == "kelp") return true;
            }
    return false;
}

}  // namespace

bool till(World& w, int x, int y, int z) {
    const std::string n = stateDesc(w.getBlock(x, y, z)).name;
    if (n != "grass_block" && n != "dirt" && n != "grass_path" && n != "coarse_dirt") return false;
    const std::string above = stateDesc(w.getBlock(x, y + 1, z)).name;
    if (above != "air" && above != "cave_air" && above != "void_air") return false;
    const BlockId farmland = blockState("farmland", {{"moisture", nearWater(w, x, y, z) ? "7" : "0"}});
    if (farmland == BlockId::Air) return false;
    return w.setBlock(x, y, z, farmland);
}

bool fertilize(World& w, int x, int y, int z) {
    const BlockId state = w.getBlock(x, y, z);
    const std::string n = stateDesc(state).name;
    int maxAge = -1;
    if (n == "wheat" || n == "carrots" || n == "potatoes" || n == "melon_stem" || n == "pumpkin_stem") maxAge = 7;
    else if (n == "beetroots" || n == "nether_wart") maxAge = 3;
    else if (n == "cocoa") maxAge = 2;
    if (maxAge >= 0) {
        const BlockId grown = withProperty(state, "age", std::to_string(maxAge));
        if (grown == state || grown == BlockId::Air) return false;
        return w.setBlock(x, y, z, grown);
    }
    if (n == "farmland") {  // bone meal hydrates farmland instantly
        if (propertyOf(state, "moisture") == "7") return false;
        return w.setBlock(x, y, z, withProperty(state, "moisture", "7"));
    }
    if (n.find("sapling") != std::string::npos || n == "bamboo" || n == "sweet_berry_bush" ||
        n == "sugar_cane" || n == "cactus")
        return growth::forceGrow(w, {x, y, z});
    return false;
}

}  // namespace mc::farming
