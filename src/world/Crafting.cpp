#include "world/Crafting.hpp"
#include "world/PotionTypes.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "core/Json.hpp"

namespace mc {

namespace {

using Ingredient = std::vector<ItemId>;  // any of these items; empty = empty cell

struct Recipe {
    bool shaped = false;
    int w = 0, h = 0;
    std::vector<Ingredient> cells;  // shaped: w*h; shapeless: the ingredients
    ItemStack result;
};

std::vector<Recipe> g_recipes;
struct Cooking {
    std::string type;
    Ingredient input;
    ItemId result;
    int time;
};
std::vector<Cooking> g_cooking;
struct StoneRecipe { Ingredient in; ItemId result; int count; };
std::vector<StoneRecipe> g_stonecutting;
std::once_flag g_once;

Json loadJson(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return {};
    std::stringstream ss;
    ss << f.rdbuf();
    return Json::parse(ss.str());
}

std::string strip(const std::string& s) {
    const size_t c = s.find(':');
    return c == std::string::npos ? s : s.substr(c + 1);
}

// tags/items/<name>.json, with nested "#tag" values
void tagItems(const std::string& tag, std::vector<ItemId>& out, int depth = 0) {
    if (depth > 8) return;
    const Json j = loadJson(dataRoot() + "tags/items/" + tag + ".json");
    for (const Json& v : j["values"].arr) {
        const std::string s = v.string();
        if (!s.empty() && s[0] == '#') tagItems(strip(s.substr(1)), out, depth + 1);
        else if (ItemId id = findItem(s); id != kNoItem) out.push_back(id);
    }
}

Ingredient ingredient(const Json& j) {
    Ingredient out;
    if (j.isArray()) {
        for (const Json& alt : j.arr) {
            const Ingredient a = ingredient(alt);
            out.insert(out.end(), a.begin(), a.end());
        }
    } else if (const Json* item = j.find("item")) {
        if (ItemId id = findItem(item->string()); id != kNoItem) out.push_back(id);
    } else if (const Json* tag = j.find("tag")) {
        tagItems(strip(tag->string()), out);
    }
    return out;
}

void load() {
    namespace fs = std::filesystem;
    std::error_code ec;
    const std::string dir = dataRoot() + "recipes";
    if (dataRoot().empty() || !fs::is_directory(dir, ec)) return;
    std::vector<std::string> files;
    for (const auto& e : fs::directory_iterator(dir, ec)) files.push_back(e.path().string());
    std::sort(files.begin(), files.end());
    for (const std::string& f : files) {
        const Json j = loadJson(f);
        const std::string type = strip(j["type"].string());
        if (type == "stonecutting") {
            const ItemId res = findItem(j["result"].string());
            if (res != kNoItem) g_stonecutting.push_back({ingredient(j["ingredient"]), res, static_cast<int>(j["count"].number(1))});
            continue;
        }
        if (type == "smelting" || type == "blasting" || type == "smoking") {
            const ItemId res = findItem(j["result"].string());
            if (res != kNoItem) g_cooking.push_back({type, ingredient(j["ingredient"]), res, static_cast<int>(j["cookingtime"].number(200))});
            continue;
        }
        if (type != "crafting_shaped" && type != "crafting_shapeless") continue;
        Recipe r;
        r.result = {findItem(j["result"]["item"].string()), static_cast<int>(j["result"]["count"].number(1))};
        if (r.result.id == kNoItem) continue;
        if (type == "crafting_shaped") {
            r.shaped = true;
            const Json& pattern = j["pattern"];
            r.h = static_cast<int>(pattern.arr.size());
            for (const Json& row : pattern.arr) r.w = std::max(r.w, static_cast<int>(row.string().size()));
            std::map<char, Ingredient> keys;
            for (const auto& [k, v] : j["key"].obj)
                if (!k.empty()) keys[k[0]] = ingredient(v);
            for (const Json& row : pattern.arr) {
                const std::string s = row.string();
                for (int x = 0; x < r.w; ++x) r.cells.push_back(x < static_cast<int>(s.size()) && s[x] != ' ' ? keys[s[x]] : Ingredient{});
            }
        } else {
            for (const Json& i : j["ingredients"].arr) r.cells.push_back(ingredient(i));
        }
        g_recipes.push_back(std::move(r));
    }
}

bool accepts(const Ingredient& ing, const ItemStack& s) {
    if (ing.empty()) return s.empty();
    return !s.empty() && std::find(ing.begin(), ing.end(), s.id) != ing.end();
}

// ShapedRecipe.checkMatch at every offset, plain and mirrored
bool matchShaped(const Recipe& r, const ItemStack* g, int w, int h) {
    for (int ox = 0; ox + r.w <= w; ++ox)
        for (int oy = 0; oy + r.h <= h; ++oy)
            for (int mirror = 0; mirror < 2; ++mirror) {
                bool ok = true;
                for (int y = 0; y < h && ok; ++y)
                    for (int x = 0; x < w && ok; ++x) {
                        const int rx = x - ox, ry = y - oy;
                        Ingredient none;
                        const Ingredient& ing = (rx >= 0 && ry >= 0 && rx < r.w && ry < r.h) ? r.cells[ry * r.w + (mirror ? r.w - 1 - rx : rx)] : none;
                        ok = accepts(ing, g[y * w + x]);
                    }
                if (ok) return true;
            }
    return false;
}

// ShapelessRecipe: every stack used by exactly one ingredient
bool matchShapeless(const Recipe& r, const ItemStack* g, int n) {
    std::vector<const ItemStack*> items;
    for (int i = 0; i < n; ++i)
        if (!g[i].empty()) items.push_back(&g[i]);
    if (items.size() != r.cells.size()) return false;
    std::vector<bool> used(items.size(), false);
    // small sets: greedy with backtracking
    std::vector<int> pick(r.cells.size(), -1);
    size_t k = 0;
    while (k < r.cells.size()) {
        int start = pick[k] + 1;
        if (pick[k] >= 0) used[pick[k]] = false;
        pick[k] = -1;
        for (int i = start; i < static_cast<int>(items.size()); ++i)
            if (!used[i] && accepts(r.cells[k], *items[i])) { pick[k] = i; used[i] = true; break; }
        if (pick[k] >= 0) ++k;
        else if (k == 0) return false;
        else --k;
    }
    return true;
}

}  // namespace

int recipeCount() {
    std::call_once(g_once, load);
    return static_cast<int>(g_recipes.size());
}

ItemStack craftResult(const ItemStack* grid, int w, int h) {
    std::call_once(g_once, load);
    bool any = false;
    for (int i = 0; i < w * h; ++i) any = any || !grid[i].empty();
    if (!any) return {};
    for (const Recipe& r : g_recipes) {
        if (r.shaped ? (r.w <= w && r.h <= h && matchShaped(r, grid, w, h)) : matchShapeless(r, grid, w * h)) return r.result;
    }
    return {};
}

ItemStack stonecutResult(ItemId input) {
    load();
    for (const StoneRecipe& r : g_stonecutting)
        if (accepts(r.in, ItemStack{input, 1})) return {r.result, r.count};
    return {};
}

ItemStack cookResult(ItemId input, const char* type, int& cookTime) {
    std::call_once(g_once, load);
    for (const Cooking& c : g_cooking)
        if (c.type == type && std::find(c.input.begin(), c.input.end(), input) != c.input.end()) {
            cookTime = c.time;
            return {c.result, 1};
        }
    return {};
}

int fuelTime(ItemId fuel) {
    if (fuel == kNoItem) return 0;
    const std::string n = itemInfo(fuel).name, cls = itemInfo(fuel).cls;
    auto ends = [&](const char* e) { const size_t k = std::strlen(e); return n.size() >= k && n.compare(n.size() - k, k, e) == 0; };
    static const std::map<std::string, int> exact = {
        {"lava_bucket", 20000}, {"coal_block", 16000}, {"blaze_rod", 2400}, {"coal", 1600}, {"charcoal", 1600},
        {"dried_kelp_block", 4001}, {"scaffolding", 400}, {"bamboo", 50}, {"stick", 100}, {"bowl", 100},
        {"crafting_table", 300}, {"chest", 300}, {"trapped_chest", 300}, {"bookshelf", 300}, {"jukebox", 300},
        {"note_block", 300}, {"barrel", 300}, {"cartography_table", 300}, {"fletching_table", 300}, {"smithing_table", 300},
        {"loom", 300}, {"lectern", 300}, {"composter", 300}, {"ladder", 300}, {"daylight_detector", 300},
        {"bow", 300}, {"fishing_rod", 300}, {"crossbow", 300}, {"dead_bush", 100}};
    if (auto it = exact.find(n); it != exact.end()) return it->second;
    if (ends("_log") || ends("_wood") || ends("_planks") || ends("_fence") || ends("_fence_gate") || ends("_trapdoor") ||
        ends("_pressure_plate") || (ends("_stairs") && n.find("wooden") == std::string::npos && (n.rfind("oak", 0) == 0 || n.rfind("spruce", 0) == 0 ||
        n.rfind("birch", 0) == 0 || n.rfind("jungle", 0) == 0 || n.rfind("acacia", 0) == 0 || n.rfind("dark_oak", 0) == 0)))
        return (n.find("stone") != std::string::npos || n.find("iron") != std::string::npos || n.find("nether") != std::string::npos ||
                n.find("gold") != std::string::npos || n.find("brick") != std::string::npos) ? 0 : 300;
    if (ends("_slab") && (n.rfind("oak", 0) == 0 || n.rfind("spruce", 0) == 0 || n.rfind("birch", 0) == 0 || n.rfind("jungle", 0) == 0 ||
                          n.rfind("acacia", 0) == 0 || n.rfind("dark_oak", 0) == 0)) return 150;
    if (ends("_door") && n != "iron_door") return 200;
    if (ends("_sign")) return 200;
    if (ends("_boat")) return 400;
    if (ends("_button") && n != "stone_button") return 100;
    if (ends("_sapling")) return 100;
    if (ends("_wool")) return 100;
    if (ends("_carpet")) return 67;
    if (ends("_banner")) return 300;
    if (n.rfind("wooden_", 0) == 0) return 200;  // wooden tools and sword
    (void)cls;
    return 0;
}

int containerSize(const std::string& b) {
    if (b == "furnace" || b == "blast_furnace" || b == "smoker") return 3;
    if (b == "hopper" || b == "brewing_stand") return 5;
    if (b == "enchanting_table") return 2;
    if (b == "anvil" || b == "chipped_anvil" || b == "damaged_anvil" || b == "grindstone") return 3;
    if (b == "dispenser" || b == "dropper") return 9;
    if (b == "chest" || b == "trapped_chest" || b == "barrel" || (b.size() >= 11 && b.compare(b.size() - 11, 11, "shulker_box") == 0)) return 27;
    return 0;
}

bool furnaceTick(Container& c, const std::string& block) {
    if (c.items.size() < 3) c.items.resize(3);
    ItemStack& in = c.items[0];
    ItemStack& fuel = c.items[1];
    ItemStack& out = c.items[2];
    const char* type = block == "blast_furnace" ? "blasting" : block == "smoker" ? "smoking" : "smelting";
    const int fuelDiv = block == "furnace" ? 1 : 2;
    const bool was = c.burn > 0;
    if (c.burn > 0) --c.burn;
    int time = 200;
    const ItemStack res = in.empty() ? ItemStack{} : cookResult(in.id, type, time);
    const bool canSmelt = !res.empty() && (out.empty() || (out.id == res.id && out.count + res.count <= itemInfo(out.id).maxStack));
    if (c.burn > 0 || (!fuel.empty() && !in.empty())) {
        if (c.burn <= 0 && canSmelt) {
            c.burn = fuelTime(fuel.id) / fuelDiv;
            c.burnTotal = c.burn;
            if (c.burn > 0) {
                const bool bucket = std::string(itemInfo(fuel.id).name) == "lava_bucket";
                if (--fuel.count <= 0) fuel = bucket ? ItemStack{findItem("bucket"), 1} : ItemStack{};
            }
        }
        if (c.burn > 0 && canSmelt) {
            c.cookTotal = time;
            if (++c.cook >= c.cookTotal) {
                c.cook = 0;
                if (out.empty()) out = res;
                else out.count += res.count;
                if (--in.count <= 0) in = {};
            }
        } else {
            c.cook = 0;
        }
    } else if (c.burn <= 0 && c.cook > 0) {
        c.cook = std::clamp(c.cook - 2, 0, c.cookTotal);
    }
    (void)was;
    return c.burn > 0;
}

bool brewingTick(Container& c) {
    if (c.items.size() < 5) c.items.resize(5);
    ItemStack& ingredient = c.items[3];
    ItemStack& fuel = c.items[4];
    if (c.fuel <= 0 && !fuel.empty() && std::string(itemInfo(fuel.id).name) == "blaze_powder") {
        c.fuel = 20;
        if (--fuel.count <= 0) fuel = {};
    }
    if (c.fuel <= 0) { c.brew = 0; return false; }
    const int result = ingredient.empty() ? -1 : potiontypes::brewResult(itemInfo(ingredient.id).name);
    bool hasBottle = false;
    for (int i = 0; i < 3; ++i) {
        const std::string n = itemInfo(c.items[i].id).name;
        if (n == "potion" || n == "splash_potion" || n == "lingering_potion") hasBottle = true;
    }
    if (result == -1 || !hasBottle) { c.brew = 0; return true; }
    if (++c.brew < 400) return true;
    c.brew = 0;
    --c.fuel;
    for (int i = 0; i < 3; ++i) {
        ItemStack& b = c.items[i];
        const std::string n = itemInfo(b.id).name;
        if (n != "potion" && n != "splash_potion" && n != "lingering_potion") continue;
        if (result == -2) {  // gunpowder: potion -> splash potion
            if (n == "potion") b.id = findItem("splash_potion");
        } else if (n == "potion") b.damage = result;
    }
    if (--ingredient.count <= 0) ingredient = {};
    return true;
}

}  // namespace mc
