#pragma once
// Villager trade offers (1.14 VillagerTrades, simplified to the common emerald exchanges).
#include <string>
#include <vector>

#include "world/Survival.hpp"

namespace mc {

struct TradeOffer {
    ItemStack input;
    ItemStack output;
    int maxUses = 16;
    int uses = 0;
};

// Offers for a profession name ("farmer", "librarian", "blacksmith", "priest", "butcher", "nitwit").
std::vector<TradeOffer> tradesFor(const std::string& profession);

}  // namespace mc
