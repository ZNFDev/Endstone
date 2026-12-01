#pragma once
// Villager trade offers (1.14 VillagerTrades, emerald exchanges with per-level offers and restocking).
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

// All 1.14 profession names (the old names are kept as aliases).
extern const char* const kVillagerProfessions[];
extern const int kVillagerProfessionCount;
// Workstation block -> profession (VillagerProfession.getWorkstation).
const char* professionForWorkstation(const std::string& blockName);
// Offers for a profession and villager level (1..5). Level is clamped to that range.
std::vector<TradeOffer> tradesFor(const std::string& profession, int level = 1);

}  // namespace mc
