#include "world/Enchantments.hpp"

#include <algorithm>
#include <cmath>

#include "core/JavaRandom.hpp"
#include "world/Item.hpp"

namespace mc::enchant {

namespace {

const std::vector<Enchantment> kEnchants = {
    {0, "protection", 4, 10}, {1, "fire_protection", 4, 5}, {2, "feather_falling", 4, 5},
    {3, "blast_protection", 4, 2}, {4, "projectile_protection", 4, 5}, {5, "respiration", 3, 2},
    {6, "aqua_affinity", 1, 1}, {7, "thorns", 3, 1}, {8, "depth_strider", 3, 2}, {9, "frost_walker", 2, 1},
    {10, "sharpness", 5, 10}, {11, "smite", 5, 5}, {12, "bane_of_arthropods", 5, 5}, {13, "knockback", 2, 5},
    {14, "fire_aspect", 2, 2}, {15, "looting", 3, 2}, {16, "sweeping", 3, 2}, {17, "efficiency", 5, 10},
    {18, "silk_touch", 1, 1}, {19, "unbreaking", 3, 6}, {20, "fortune", 3, 2}, {21, "power", 5, 10},
    {22, "punch", 2, 2}, {23, "flame", 1, 2}, {24, "infinity", 1, 1}, {25, "luck_of_the_sea", 3, 3},
    {26, "lure", 3, 3}, {27, "loyalty", 3, 5}, {28, "impaling", 5, 2}, {29, "riptide", 3, 2},
    {30, "channeling", 1, 1}, {31, "multishot", 1, 1}, {32, "piercing", 4, 10}, {33, "quick_charge", 3, 5},
    {34, "mending", 1, 2}, {35, "vanishing_curse", 1, 1}, {36, "binding_curse", 1, 1},
};

bool isArmorItem(const std::string& n) {
    return n.find("_helmet") != std::string::npos || n.find("_chestplate") != std::string::npos ||
           n.find("_leggings") != std::string::npos || n.find("_boots") != std::string::npos;
}
bool isSword(const std::string& n) { return n.find("_sword") != std::string::npos; }
bool isTool(const std::string& n) {
    return n.find("_pickaxe") != std::string::npos || n.find("_axe") != std::string::npos ||
           n.find("_shovel") != std::string::npos || n.find("_hoe") != std::string::npos;
}
bool isBow(const std::string& n) { return n == "bow"; }
bool isTrident(const std::string& n) { return n == "trident"; }
bool isFishingRod(const std::string& n) { return n == "fishing_rod"; }
bool isBook(const std::string& n) { return n == "book" || n == "enchanted_book"; }

}  // namespace

const std::vector<Enchantment>& all() { return kEnchants; }

const Enchantment* byId(int id) {
    if (id < 0 || id >= static_cast<int>(kEnchants.size())) return nullptr;
    return &kEnchants[static_cast<size_t>(id)];
}

const Enchantment* byName(const std::string& name) {
    for (const Enchantment& e : kEnchants) if (name == e.name) return &e;
    return nullptr;
}

bool canApply(int id, const ItemStack& stack) {
    if (stack.empty()) return false;
    const std::string n = itemInfo(stack.id).name;
    switch (id) {
        case 0: case 1: case 3: case 4: case 7: case 19: case 34: case 35: return isArmorItem(n) || isBook(n);
        case 2: case 8: case 9: return isArmorItem(n) && (n.find("_boots") != std::string::npos || isBook(n));
        case 5: case 6: return isArmorItem(n) && n.find("_helmet") != std::string::npos || isBook(n);
        case 10: case 14: case 16: return isSword(n) || isBook(n);
        case 11: case 12: case 15: return isSword(n) || isBook(n);
        case 13: return isSword(n) || isBook(n);
        case 17: case 18: case 20: return isTool(n) || isBook(n);
        case 21: case 22: case 23: case 24: return isBow(n) || isBook(n);
        case 25: case 26: return isFishingRod(n) || isBook(n);
        case 27: case 28: case 29: case 30: return isTrident(n) || isBook(n);
        case 31: case 32: case 33: return isBow(n) || isBook(n);
        case 36: return isArmorItem(n) || isTool(n) || isSword(n) || isBow(n) || isBook(n);
        default: return false;
    }
}

int level(const ItemStack& stack, int id) {
    for (const auto& [e, l] : stack.enchants) if (e == id) return l;
    return 0;
}

bool has(const ItemStack& stack, int id) { return level(stack, id) > 0; }

void add(ItemStack& stack, int id, int l) {
    if (!canApply(id, stack) || l <= 0) return;
    const Enchantment* e = byId(id);
    if (!e) return;
    l = std::min(l, e->maxLevel);
    for (auto& [existing, lv] : stack.enchants)
        if (existing == id) { lv = std::max(lv, l); return; }
    stack.enchants.push_back({id, l});
}

int generate(ItemStack& stack, int seed, int power) {
    if (stack.empty() || power <= 0) return 0;
    JavaRandom r(seed);
    int applied = 0;
    for (int pass = 0; pass < 3; ++pass) {
        std::vector<std::pair<int, int>> candidates;  // (enchant id, effective weight)
        int total = 0;
        for (const Enchantment& e : kEnchants) {
            if (!canApply(e.id, stack) || has(stack, e.id)) continue;
            int w = e.weight;
            int lvl = 1;
            if (power > w * 2) lvl = std::min(e.maxLevel, 1 + (power - w) / 10);
            if (lvl < 1) continue;
            // Higher levels are progressively rarer (EnchantmentManager.getEnchantmentLevel).
            w = std::max(1, w / lvl);
            candidates.push_back({e.id, w});
            total += w;
        }
        if (candidates.empty() || total <= 0) break;
        int pick = r.nextInt(total);
        int chosen = candidates.front().first;
        for (const auto& [id, w] : candidates) {
            pick -= w;
            if (pick < 0) { chosen = id; break; }
        }
        const Enchantment* e = byId(chosen);
        int lvl = 1;
        if (power > e->weight * 2) lvl = std::min(e->maxLevel, 1 + (power - e->weight) / 10);
        add(stack, chosen, lvl);
        ++applied;
    }
    return applied;
}

int protectionLevel(const std::vector<ItemStack>& armor, const std::string& type) {
    int total = 0;
    for (const ItemStack& s : armor) {
        if (s.empty()) continue;
        if (type == "fire") total += level(s, 1) * 2;
        else if (type == "explosion") total += level(s, 3) * 2;
        else if (type == "projectile") total += level(s, 4) * 2;
        else total += level(s, 0);
    }
    return total;
}

float damageMultiplier(const ItemStack& weapon, const std::string& mobClass) {
    const int sharp = level(weapon, 10), smite = level(weapon, 11), arthropod = level(weapon, 12);
    float bonus = 0.0f;
    if (sharp) bonus += 1.0f + 0.25f * (sharp - 1);
    if (smite && (mobClass == "undead" || mobClass == "monster")) bonus += 2.5f * smite;
    if (arthropod && mobClass == "arthropod") bonus += 2.5f * arthropod;
    return 1.0f + bonus;
}

float miningMultiplier(const ItemStack& tool) { return 1.0f + 0.2f * level(tool, 17); }
int unbreakingLevel(const ItemStack& stack) { return level(stack, 19); }
int fortuneLevel(const ItemStack& tool) { return level(tool, 20); }
bool silkTouch(const ItemStack& tool) { return has(tool, 18); }
int lootingLevel(const ItemStack& weapon) { return level(weapon, 15); }
int knockbackLevel(const ItemStack& weapon) { return level(weapon, 13); }

}  // namespace mc::enchant
