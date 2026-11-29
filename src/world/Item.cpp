#include "world/Item.hpp"

#include <cctype>
#include <deque>
#include <fstream>
#include <sstream>
#include <unordered_map>
#include <vector>

#include "core/Json.hpp"

namespace mc {

namespace {

struct VanillaItem {
    const char* name;
    const char* cls;
    const char* group;
    int maxStack, maxDamage;
    const char* block;
    const char* wall;
    int hunger;
    float saturation;
    int egg1, egg2;
};

#include "world/VanillaItems.inc"

std::vector<ItemInfo> g_items;
std::unordered_map<std::string, ItemId> g_byName;
std::vector<ItemId> g_byBlock;
std::deque<std::string> g_strings;

const char* keep(const std::string& s) {
    g_strings.push_back(s);
    return g_strings.back().c_str();
}

Json loadJsonFile(const std::string& path) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return Json{};
    std::stringstream ss;
    ss << f.rdbuf();
    return Json::parse(ss.str());
}

std::string strip(std::string s) {
    if (const size_t c = s.find(':'); c != std::string::npos) s = s.substr(c + 1);
    return s;
}

// models/item/<name>.json along the parent chain: the "layer0"/"layer1" textures ("" for block-model items), and
// whether it ends in builtin/entity (drawn by a tile-entity renderer)
struct ItemModelInfo {
    std::string layer[2];
    bool builtinEntity = false;
};

void readItemModel(const std::string& root, const std::string& model, ItemModelInfo& out, int depth = 0) {
    if (depth > 8) return;
    const Json j = loadJsonFile(root + "models/" + model + ".json");
    if (!j.isObject()) return;
    if (const Json* t = j.find("textures"))
        for (int i = 0; i < 2; ++i)
            if (out.layer[i].empty())
                if (const Json* l = t->find(i == 0 ? "layer0" : "layer1")) out.layer[i] = strip(l->string());
    if (const Json* p = j.find("parent")) {
        const std::string parent = strip(p->string());
        if (parent == "builtin/entity") out.builtinEntity = true;
        else if (parent.rfind("item/", 0) == 0) readItemModel(root, parent, out, depth + 1);
    }
}

// ItemColors.init (1.14) for items that have no block colour
void itemColors(const std::string& n, ItemInfo& it) {
    if (n == "leather_helmet" || n == "leather_chestplate" || n == "leather_leggings" || n == "leather_boots" || n == "leather_horse_armor")
        it.layerRgb[0] = 0xA06540;  // IDyeableArmorItem default colour
    else if (n == "potion" || n == "splash_potion" || n == "lingering_potion" || n == "tipped_arrow")
        it.layerRgb[0] = 0x385DC6;  // water: PotionUtils.getPotionColorFromEffectList(no effects)
    else if (n == "firework_star")
        it.layerRgb[1] = 0x8A8A8A;
    else if (n == "filled_map")
        it.layerRgb[1] = 0x46402E;
    else if (it.eggColor[0] >= 0) {
        it.layerRgb[0] = it.eggColor[0];
        it.layerRgb[1] = it.eggColor[1];
    }
}

// Block items whose flat icon takes the block colour (ItemColors' BlockColors delegation list)
bool blockColoredItem(const std::string& n) {
    return n == "grass" || n == "fern" || n == "tall_grass" || n == "large_fern" || n == "vine" || n == "lily_pad";
}

std::string pretty(std::string s) {
    bool up = true;
    for (char& c : s) {
        if (c == '_') { c = ' '; up = true; }
        else if (up) { c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); up = false; }
    }
    return s;
}

}  // namespace

void initItems(const TileResolver& tile, const std::string& assetRoot) {
    g_items.clear();
    g_byName.clear();
    g_strings.clear();
    g_byBlock.assign(static_cast<size_t>(vanillaBlockCount()), kNoItem);
    std::string root = assetRoot;
    if (!root.empty() && root.back() != '/' && root.back() != '\\') root += '/';
    const Json lang = root.empty() ? Json{} : loadJsonFile(root + "lang/en_us.json");
    for (const VanillaItem& v : kVanillaItems) {
        ItemInfo it;
        it.name = v.name;
        it.cls = v.cls;
        it.group = v.group;
        it.maxStack = v.maxStack;
        it.maxDamage = v.maxDamage;
        it.hunger = v.hunger;
        it.saturation = v.saturation;
        it.block = v.block[0] ? vanillaBlockIndex(v.block) : -1;
        it.wallBlock = v.wall[0] ? vanillaBlockIndex(v.wall) : -1;
        const std::string n = v.name;
        std::string display;
        if (lang.isObject()) {
            if (const Json* s = lang.find("item.minecraft." + n)) display = s->string();
            else if (const Json* b = lang.find("block.minecraft." + n)) display = b->string();
        }
        it.displayName = keep(display.empty() ? pretty(n) : display);
        it.eggColor[0] = v.egg1;
        it.eggColor[1] = v.egg2;
        if (!root.empty()) {
            ItemModelInfo im;
            readItemModel(root, "item/" + n, im);
            const auto texTile = [&](const std::string& t) { return tile(t.rfind("block/", 0) == 0 ? t.substr(6) : t); };
            if (!im.layer[0].empty()) {
                it.flatIcon = true;
                it.icon = texTile(im.layer[0]);
                if (!im.layer[1].empty()) it.icon2 = texTile(im.layer[1]);
                if (it.block >= 0 && blockColoredItem(n)) {  // grass, vines, lily pads: the block colour
                    const BlockInfo& b = blockInfo(vanillaDefaultState(it.block));
                    it.iconTint = b.topTint != Tint::None ? b.topTint : b.sideTint;
                }
                itemColors(n, it);
            } else if (it.block >= 0 || im.builtinEntity) {
                it.flatIcon = false;
                if (it.block >= 0) {
                    const BlockInfo& b = blockInfo(vanillaDefaultState(it.block));
                    it.icon = b.icon;
                    it.iconTint = b.topTint != Tint::None ? b.topTint : b.sideTint;
                }
                // the item model's own elements (fence/wall/button "_inventory" models, stairs, anvils...);
                // builtin/entity items (chests, beds, skulls, shield...) are drawn by the client's entity models
                it.model = bakeItemModel(n, [&](const std::string& t) { return tile(t); }, it.gui);
                it.entityIcon = im.builtinEntity;
                if (it.model < 0 && !it.entityIcon && it.block >= 0) it.model = blockInfo(vanillaDefaultState(it.block)).model;
            }
        }
        const ItemId id = static_cast<ItemId>(g_items.size());
        g_byName.emplace(n, id);
        if (it.block >= 0 && g_byBlock[it.block] == kNoItem) g_byBlock[it.block] = id;
        if (it.wallBlock >= 0 && g_byBlock[it.wallBlock] == kNoItem) g_byBlock[it.wallBlock] = id;
        g_items.push_back(it);
    }
}

int itemCount() { return static_cast<int>(g_items.size()); }

const ItemInfo& itemInfo(ItemId id) {
    static const ItemInfo kAir;
    return id < g_items.size() ? g_items[id] : kAir;
}

ItemId findItem(const std::string& name) {
    auto it = g_byName.find(strip(name));
    return it == g_byName.end() ? kNoItem : it->second;
}

ItemId itemForBlock(int vanillaBlock) {
    return vanillaBlock >= 0 && vanillaBlock < static_cast<int>(g_byBlock.size()) ? g_byBlock[vanillaBlock] : kNoItem;
}

ItemId itemForState(BlockId state) { return itemForBlock(blockInfo(state).block); }

}  // namespace mc
