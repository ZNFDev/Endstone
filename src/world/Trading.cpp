#include "world/Trading.hpp"

#include "world/Item.hpp"

namespace mc {

std::vector<TradeOffer> tradesFor(const std::string& profession) {
    const ItemId em = findItem("emerald");
    auto offer = [&](const char* in, int count, const char* out, int outCount, int uses = 16) {
        return TradeOffer{{findItem(in), count}, {findItem(out), outCount}, uses};
    };
    if (profession == "librarian") return {offer("paper", 24, "emerald", 1), offer("emerald", 1, "bookshelf", 1), offer("emerald", 5, "enchanted_book", 1)};
    if (profession == "blacksmith") return {offer("iron_ingot", 4, "emerald", 1), offer("emerald", 1, "iron_axe", 1), offer("emerald", 3, "diamond_axe", 1)};
    if (profession == "priest") return {offer("emerald", 1, "redstone", 4), offer("emerald", 1, "glowstone", 2), offer("emerald", 4, "eye_of_ender", 1)};
    if (profession == "butcher") return {offer("raw_beef", 8, "emerald", 1), offer("emerald", 1, "cooked_beef", 6), offer("emerald", 1, "cooked_chicken", 8)};
    if (profession == "farmer") return {offer("wheat", 20, "emerald", 1), offer("emerald", 1, "bread", 6), offer("emerald", 1, "carrot", 6), offer("emerald", 1, "pumpkin_pie", 1)};
    return {offer("emerald", 1, "bread", 4)};  // nitwit / unemployed
}

}  // namespace mc
