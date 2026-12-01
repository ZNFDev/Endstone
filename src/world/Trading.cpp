#include "world/Trading.hpp"

#include <algorithm>

#include "world/Item.hpp"

namespace mc {

const char* const kVillagerProfessions[] = {
    "farmer", "librarian", "blacksmith", "priest", "butcher", "nitwit",
    "fisherman", "fletcher", "shepherd", "cartographer", "mason", "toolsmith", "weaponsmith", "leatherworker"
};
const int kVillagerProfessionCount = static_cast<int>(sizeof(kVillagerProfessions) / sizeof(kVillagerProfessions[0]));

const char* professionForWorkstation(const std::string& n) {
    if (n == "composter") return "farmer";
    if (n == "lectern") return "librarian";
    if (n == "blast_furnace") return "blacksmith";
    if (n == "brewing_stand") return "priest";
    if (n == "smoker") return "butcher";
    if (n == "barrel") return "fisherman";
    if (n == "fletching_table") return "fletcher";
    if (n == "loom") return "shepherd";
    if (n == "cartography_table") return "cartographer";
    if (n == "stonecutter") return "mason";
    if (n == "anvil") return "toolsmith";
    if (n == "grindstone") return "weaponsmith";
    if (n == "cauldron") return "leatherworker";
    return nullptr;
}

std::vector<TradeOffer> tradesFor(const std::string& profession, int level) {
    level = std::max(1, std::min(5, level));
    auto offer = [](const char* in, int count, const char* out, int outCount, int uses = 16) {
        return TradeOffer{{findItem(in), count}, {findItem(out), outCount}, uses};
    };
    std::vector<TradeOffer> out;
    if (profession == "librarian") {
        out = {offer("paper", 24, "emerald", 1), offer("emerald", 1, "bookshelf", 1)};
        if (level >= 2) out.push_back(offer("emerald", 5, "enchanted_book", 1));
        if (level >= 3) out.push_back(offer("emerald", 8, "clock", 1));
        if (level >= 4) out.push_back(offer("emerald", 10, "compass", 1));
    } else if (profession == "blacksmith") {
        out = {offer("iron_ingot", 4, "emerald", 1), offer("emerald", 1, "iron_axe", 1)};
        if (level >= 2) out.push_back(offer("emerald", 3, "diamond_axe", 1));
        if (level >= 3) out.push_back(offer("emerald", 6, "iron_helmet", 1));
        if (level >= 4) out.push_back(offer("emerald", 12, "diamond_chestplate", 1));
    } else if (profession == "priest") {
        out = {offer("emerald", 1, "redstone", 4), offer("emerald", 1, "glowstone", 2)};
        if (level >= 2) out.push_back(offer("emerald", 4, "eye_of_ender", 1));
        if (level >= 3) out.push_back(offer("emerald", 6, "ender_pearl", 2));
    } else if (profession == "butcher") {
        out = {offer("raw_beef", 8, "emerald", 1), offer("emerald", 1, "cooked_beef", 6)};
        if (level >= 2) out.push_back(offer("emerald", 1, "cooked_chicken", 8));
    } else if (profession == "farmer") {
        out = {offer("wheat", 20, "emerald", 1), offer("emerald", 1, "bread", 6)};
        if (level >= 2) out.push_back(offer("emerald", 1, "carrot", 6));
        if (level >= 3) out.push_back(offer("emerald", 1, "pumpkin_pie", 1));
        if (level >= 4) out.push_back(offer("emerald", 1, "cake", 1));
    } else if (profession == "fisherman") {
        out = {offer("raw_cod", 6, "emerald", 1), offer("emerald", 1, "cooked_cod", 6)};
        if (level >= 2) out.push_back(offer("emerald", 1, "fishing_rod", 1));
    } else if (profession == "fletcher") {
        out = {offer("stick", 32, "emerald", 1), offer("emerald", 1, "arrow", 16)};
        if (level >= 2) out.push_back(offer("emerald", 2, "bow", 1));
    } else if (profession == "shepherd") {
        out = {offer("white_wool", 18, "emerald", 1), offer("emerald", 1, "shears", 1)};
        if (level >= 2) out.push_back(offer("emerald", 3, "white_bed", 1));
    } else if (profession == "cartographer") {
        out = {offer("paper", 8, "emerald", 1), offer("emerald", 1, "map", 1)};
    } else if (profession == "mason") {
        out = {offer("stone", 20, "emerald", 1), offer("emerald", 1, "stone_bricks", 4)};
    } else if (profession == "toolsmith") {
        out = {offer("iron_ingot", 8, "emerald", 1), offer("emerald", 2, "iron_pickaxe", 1)};
    } else if (profession == "weaponsmith") {
        out = {offer("iron_ingot", 8, "emerald", 1), offer("emerald", 2, "iron_sword", 1)};
    } else if (profession == "leatherworker") {
        out = {offer("leather", 6, "emerald", 1), offer("emerald", 1, "leather_chestplate", 1)};
    } else {
        out = {offer("emerald", 1, "bread", 4)};  // nitwit / unemployed
    }
    return out;
}

}  // namespace mc
