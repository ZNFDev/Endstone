#include "world/Survival.hpp"
#include "world/Enchantments.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <map>
#include <mutex>
#include <sstream>

#include "core/Json.hpp"
#include "world/BlockBehaviour.hpp"

namespace mc {

namespace {

std::string strip(const std::string& s) {
    const size_t c = s.find(':');
    return c == std::string::npos ? s : s.substr(c + 1);
}

std::mutex g_lootMutex;
std::map<std::string, Json> g_tables;

const Json* lootTable(const std::string& path) {
    std::lock_guard<std::mutex> lock(g_lootMutex);
    auto it = g_tables.find(path);
    if (it == g_tables.end()) {
        if (dataRoot().empty()) return nullptr;  // no pack mounted: do not cache the miss
        Json j;
        std::ifstream f(dataRoot() + "loot_tables/" + path + ".json", std::ios::binary);
        if (f) {
            std::stringstream ss;
            ss << f.rdbuf();
            j = Json::parse(ss.str());
        }
        it = g_tables.emplace(path, std::move(j)).first;
    }
    return it->second.isObject() ? &it->second : nullptr;
}

struct LootCtx {
    BlockId state;
    ItemId tool;
    JavaRandom& rng;
    bool byPlayer = false;
};

// number provider: constant, {"type":"uniform","min","max"}, {"type":"binomial","n","p"}, or {"min","max"}
float numberOf(const Json& j, LootCtx& c, float def) {
    if (j.isNumber()) return static_cast<float>(j.number());
    if (!j.isObject()) return def;
    const std::string type = strip(j["type"].isString() ? j["type"].string() : "uniform");
    if (type == "binomial") {
        const int n = static_cast<int>(j["n"].number());
        const float p = static_cast<float>(j["p"].number());
        int k = 0;
        for (int i = 0; i < n; ++i) k += c.rng.nextFloat() < p ? 1 : 0;
        return static_cast<float>(k);
    }
    const float lo = static_cast<float>(j["min"].number()), hi = static_cast<float>(j["max"].number(lo));
    return lo + c.rng.nextFloat() * (hi - lo);
}

bool conditionsPass(const Json* list, LootCtx& c);

bool toolMatches(const Json& pred, LootCtx& c) {
    if (pred.find("enchantments")) return false;  // silk touch / fortune: tools carry no enchantments
    const std::string tool = itemInfo(c.tool).name;
    if (const Json* item = pred.find("item")) return strip(item->string()) == tool;
    if (const Json* items = pred.find("items")) {
        for (const Json& i : items->arr)
            if (strip(i.string()) == tool) return true;
        return false;
    }
    if (pred.find("tag")) return false;
    return true;
}

bool condition(const Json& j, LootCtx& c) {
    const std::string type = strip(j["condition"].string());
    if (type == "survives_explosion") return true;
    if (type == "inverted") return !condition(j["term"], c);
    if (type == "alternative") {
        for (const Json& t : j["terms"].arr)
            if (condition(t, c)) return true;
        return false;
    }
    if (type == "match_tool") return toolMatches(j["predicate"], c);
    if (type == "killed_by_player") return c.byPlayer;
    if (type == "random_chance") return c.rng.nextFloat() < j["chance"].number();
    if (type == "table_bonus") {
        const Json& ch = j["chances"];
        return !ch.arr.empty() && c.rng.nextFloat() < ch.arr[0].number();
    }
    if (type == "block_state_property") {
        if (const Json* b = j.find("block"))
            if (strip(b->string()) != stateDesc(c.state).name) return false;
        if (const Json* props = j.find("properties"))
            for (const auto& [k, v] : props->obj) {
                const std::string want = v.isString() ? v.string() : (v.type == Json::Type::Bool ? (v.b ? "true" : "false") : std::to_string(static_cast<int>(v.number())));
                if (propertyOf(c.state, k.c_str()) != want) return false;
            }
        return true;
    }
    return false;  // entity_properties, killed_by_player, weather...
}

bool conditionsPass(const Json* list, LootCtx& c) {
    if (!list) return true;
    for (const Json& j : list->arr)
        if (!condition(j, c)) return false;
    return true;
}

void applyFunctions(const Json* list, ItemStack& s, LootCtx& c) {
    if (!list) return;
    for (const Json& f : list->arr) {
        if (!conditionsPass(f.find("conditions"), c)) continue;
        const std::string fn = strip(f["function"].string());
        if (fn == "set_count") {
            s.count = static_cast<int>(numberOf(f["count"], c, 1.0f));
        } else if (fn == "apply_bonus") {  // fortune level 0
            if (strip(f["formula"].string()) == "binomial_with_bonus_count") {
                const Json& p = f["parameters"];
                const int n = static_cast<int>(p["extra"].number());
                for (int i = 0; i < n; ++i) s.count += c.rng.nextFloat() < p["probability"].number() ? 1 : 0;
            }
        } else if (fn == "limit_count") {
            const Json& l = f["limit"];
            if (l.isNumber()) s.count = std::min(s.count, static_cast<int>(l.number()));
            else {
                if (l.find("min")) s.count = std::max(s.count, static_cast<int>(l["min"].number()));
                if (l.find("max")) s.count = std::min(s.count, static_cast<int>(l["max"].number()));
            }
        }
    }
}

// Expands an entry into the leaf items it yields (alternatives pick their first passing child)
void collect(const Json& e, LootCtx& c, std::vector<const Json*>& out) {
    if (!conditionsPass(e.find("conditions"), c)) return;
    const std::string type = strip(e["type"].string());
    if (type == "alternatives") {
        for (const Json& ch : e["children"].arr) {
            const size_t before = out.size();
            collect(ch, c, out);
            if (out.size() > before) return;
        }
    } else if (type == "group" || type == "sequence") {
        for (const Json& ch : e["children"].arr) collect(ch, c, out);
    } else if (type == "item" || type == "loot_table") {
        out.push_back(&e);
    }
}

}  // namespace

std::vector<ItemStack> lootDrops(const std::string& table, BlockId state, ItemId tool, bool byPlayer, JavaRandom& rng, int depth) {
    std::vector<ItemStack> drops;
    const Json* t = lootTable(table);
    if (!t || depth > 4) return drops;
    LootCtx c{state, tool, rng, byPlayer};
    for (const Json& pool : (*t)["pools"].arr) {
        if (!conditionsPass(pool.find("conditions"), c)) continue;
        const int rolls = static_cast<int>(std::floor(numberOf(pool["rolls"], c, 1.0f)));
        for (int r = 0; r < rolls; ++r) {
            std::vector<const Json*> leaves;
            for (const Json& e : pool["entries"].arr) collect(e, c, leaves);
            if (leaves.empty()) continue;
            int total = 0;
            for (const Json* l : leaves) total += static_cast<int>((*l)["weight"].number(1));
            int pick = total > 0 ? rng.nextInt(total) : 0;
            const Json* chosen = leaves.front();
            for (const Json* l : leaves) {
                pick -= static_cast<int>((*l)["weight"].number(1));
                if (pick < 0) { chosen = l; break; }
            }
            if (strip((*chosen)["type"].string()) == "loot_table") {
                for (const ItemStack& s : lootDrops(strip((*chosen)["name"].string()), state, tool, byPlayer, rng, depth + 1)) drops.push_back(s);
                continue;
            }
            ItemStack s{findItem((*chosen)["name"].string()), 1};
            applyFunctions(chosen->find("functions"), s, c);
            applyFunctions(pool.find("functions"), s, c);
            if (!s.empty()) drops.push_back(s);
        }
    }
    return drops;
}

std::vector<ItemStack> blockDrops(BlockId state, ItemId tool, JavaRandom& rng) {
    return lootDrops("blocks/" + stateDesc(state).name, state, tool, false, rng, 0);
}

// ---------------------------------------------------------------------------------------------------------------
namespace {

// ItemTier: efficiency, harvest level
bool toolTier(const std::string& name, float& speed, int& level) {
    struct T { const char* prefix; float speed; int level; };
    static const T kTiers[] = {{"wooden_", 2, 0}, {"stone_", 4, 1}, {"iron_", 6, 2}, {"diamond_", 8, 3}, {"golden_", 12, 0}};
    for (const T& t : kTiers)
        if (name.rfind(t.prefix, 0) == 0) { speed = t.speed; level = t.level; return true; }
    return false;
}

bool oneOf(const std::string& n, std::initializer_list<const char*> names) {
    for (const char* s : names)
        if (n == s) return true;
    return false;
}

bool endsWith(const std::string& s, const char* e) {
    const size_t n = std::strlen(e);
    return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}

}  // namespace

float toolSpeed(ItemId tool, BlockId state) {
    const ItemInfo& it = itemInfo(tool);
    const std::string cls = it.cls, item = it.name, n = stateDesc(state).name, mat = blockInfo(state).material;
    float speed = 1.0f;
    int level = 0;
    const bool tiered = toolTier(item, speed, level);
    if (cls == "PickaxeItem" && tiered)
        return (mat == "ROCK" || mat == "IRON" || mat == "ANVIL" || oneOf(n, {"ice", "packed_ice", "blue_ice", "rail", "powered_rail", "detector_rail", "activator_rail"})) ? speed : 1.0f;
    if (cls == "AxeItem" && tiered)
        return (mat == "WOOD" || mat == "PLANTS" || mat == "TALL_PLANTS" || mat == "BAMBOO" ||
                oneOf(n, {"ladder", "scaffolding", "pumpkin", "carved_pumpkin", "jack_o_lantern", "melon", "bookshelf"})) ? speed : 1.0f;
    if (cls == "ShovelItem" && tiered)
        return (oneOf(n, {"clay", "dirt", "coarse_dirt", "podzol", "farmland", "grass_block", "gravel", "mycelium", "sand", "red_sand",
                          "snow_block", "snow", "soul_sand", "grass_path"}) || endsWith(n, "_concrete_powder")) ? speed : 1.0f;
    if (cls == "SwordItem") {
        if (n == "cobweb") return 15.0f;
        return (mat == "PLANTS" || mat == "TALL_PLANTS" || mat == "CORAL" || mat == "LEAVES" || mat == "GOURD") ? 1.5f : 1.0f;
    }
    if (cls == "ShearsItem") {
        if (n == "cobweb" || isA(blockInfo(state), "LeavesBlock")) return 15.0f;
        if (endsWith(n, "_wool")) return 5.0f;
        return (n == "vine" || n == "glow_lichen") ? 2.0f : 1.0f;
    }
    return 1.0f;
}

bool canHarvest(ItemId tool, BlockId state) {
    const BlockInfo& b = blockInfo(state);
    if (!b.requiresTool) return true;
    const ItemInfo& it = itemInfo(tool);
    const std::string cls = it.cls, n = stateDesc(state).name, mat = b.material;
    float speed = 1.0f;
    int level = -1;
    toolTier(it.name, speed, level);
    if (cls == "PickaxeItem") {
        if (n == "obsidian") return level >= 3;
        if (oneOf(n, {"diamond_block", "diamond_ore", "emerald_ore", "emerald_block", "gold_block", "gold_ore", "redstone_ore"})) return level >= 2;
        if (oneOf(n, {"iron_block", "iron_ore", "lapis_block", "lapis_ore"})) return level >= 1;
        return mat == "ROCK" || mat == "IRON" || mat == "ANVIL";
    }
    if (cls == "ShovelItem") return n == "snow" || n == "snow_block";
    if (cls == "SwordItem" || cls == "ShearsItem") return n == "cobweb" || (cls == "ShearsItem" && n == "redstone_wire");
    return false;
}

float toolSpeed(const ItemStack& tool, BlockId state) {
    return toolSpeed(tool.id, state) * enchant::miningMultiplier(tool);
}

float breakProgress(BlockId state, const ItemStack& tool, bool onGround, bool eyesInWater) {
    const float hardness = blockInfo(state).hardness;
    if (hardness < 0.0f) return 0.0f;
    if (hardness == 0.0f) return 1.0f;
    float speed = toolSpeed(tool, state);
    if (eyesInWater) speed /= 5.0f;
    if (!onGround) speed /= 5.0f;
    return speed / hardness / (canHarvest(tool.id, state) ? 30.0f : 100.0f);
}

float breakProgress(BlockId state, ItemId tool, bool onGround, bool eyesInWater) {
    const float hardness = blockInfo(state).hardness;
    if (hardness < 0.0f) return 0.0f;
    if (hardness == 0.0f) return 1.0f;
    float speed = toolSpeed(tool, state);
    if (eyesInWater) speed /= 5.0f;
    if (!onGround) speed /= 5.0f;
    return speed / hardness / (canHarvest(tool, state) ? 30.0f : 100.0f);
}

void FoodStats::add(int hunger, float mod) {
    food = std::min(hunger + food, 20);
    saturation = std::min(saturation + hunger * mod * 2.0f, static_cast<float>(food));
}

float FoodStats::tick(float health, float maxHealth) {
    if (exhaustion > 4.0f) {
        exhaustion -= 4.0f;
        if (saturation > 0.0f) saturation = std::max(saturation - 1.0f, 0.0f);
        else food = std::max(food - 1, 0);
    }
    const bool hurt = health > 0 && health < maxHealth;
    if (saturation > 0.0f && hurt && food >= 20) {
        if (++timer >= 10) {
            const float f = std::min(saturation, 6.0f);
            addExhaustion(f);
            timer = 0;
            return f / 6.0f;
        }
    } else if (food >= 18 && hurt) {
        if (++timer >= 80) {
            addExhaustion(6.0f);
            timer = 0;
            return 1.0f;
        }
    } else if (food <= 0) {
        if (++timer >= 80) {
            timer = 0;
            if (health > 1.0f) return -1.0f;  // normal difficulty starves down to half a heart
        }
    } else {
        timer = 0;
    }
    return 0.0f;
}

bool damageItem(ItemStack& stack, int amount) {
    if (stack.empty() || amount <= 0) return false;
    const int unbreaking = enchant::unbreakingLevel(stack);
    if (unbreaking > 0 && std::rand() % (unbreaking + 1) == 0) return false;  // Unbreaking chance to avoid wear
    const int max = itemInfo(stack.id).maxDamage;
    if (max <= 0) return false;  // tools/armour only
    stack.damage += amount;
    if (stack.damage >= max) {
        stack = {};
        return true;
    }
    return false;
}

bool isArmor(ItemId id) { return armorSlotFor(id) >= 0; }

int armorSlotFor(ItemId id) {
    const std::string n = itemInfo(id).name ? itemInfo(id).name : "";
    if (n == "elytra") return 2;
    if (n.size() >= 6 && n.compare(n.size() - 6, 6, "helmet") == 0) return 3;
    if (n.size() >= 10 && n.compare(n.size() - 10, 10, "chestplate") == 0) return 2;
    if (n.size() >= 8 && n.compare(n.size() - 8, 8, "leggings") == 0) return 1;
    if (n.size() >= 5 && n.compare(n.size() - 5, 5, "boots") == 0) return 0;
    return -1;
}

int armorPoints(ItemId id) {
    const std::string n = itemInfo(id).name ? itemInfo(id).name : "";
    const int slot = armorSlotFor(id);
    if (slot < 0 || n=="elytra") return 0;
    // Slot order is boots, leggings, chestplate, helmet; values are Minecraft 1.14's ArmorMaterial defence points.
    if (n.rfind("diamond", 0) == 0) return slot == 2 ? 8 : slot == 1 ? 6 : 3;   // 3/6/8/3 = 20
    if (n.rfind("leather", 0) == 0) return slot == 2 ? 3 : slot == 1 ? 2 : 1;   // 1/2/3/1 = 7
    if (n.rfind("gold", 0) == 0) return slot == 2 ? 5 : slot == 1 ? 3 : slot == 0 ? 1 : 2;  // 1/3/5/2 = 11
    if (n.rfind("chainmail", 0) == 0) return slot == 2 ? 5 : slot == 1 ? 4 : slot == 0 ? 1 : 2;  // 1/4/5/2 = 12
    return slot == 2 ? 6 : slot == 1 ? 5 : 2;  // iron 2/5/6/2 = 15
}

float armorToughness(ItemId id) {
    const std::string n = itemInfo(id).name ? itemInfo(id).name : "";
    return n.rfind("diamond", 0) == 0 ? 2.0f : 0.0f;
}

}  // namespace mc
