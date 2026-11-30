#include "world/Block.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <map>
#include <unordered_map>
#include <vector>

#include "world/Biome.hpp"
#include "world/BlockModel.hpp"

namespace mc {

namespace {

struct VanillaProperty {
    const char* name;
    std::vector<const char*> values;
};
struct VanillaMaterial {
    const char* name;
    bool blocksMovement, opaque, solid, liquid, replaceable, flammable, requiresTool, pushDestroys;
};
struct VanillaBlock {
    const char* name;
    const char* cls;
    int material;
    float hardness, resistance;
    const char* sound;
    int light;
    float slipperiness;
    bool ticksRandomly, blocksMovement, noDrops, variableOpacity;
    std::vector<int> properties;  // indices into kVanillaProperties, sorted by property name
    int propertyCount;
    int defaultIndex;  // index of the default state among the block's states
    int firstState;    // global state id of the block's first state
};

#include "world/VanillaBlocks.inc"

constexpr int kVanillaBlockCount = static_cast<int>(sizeof(kVanillaBlocks) / sizeof(kVanillaBlocks[0]));

int g_version = 0;
std::vector<BlockInfo> g_blocks;     // by state id
std::vector<StateDesc> g_desc;       // by state id
std::vector<uint16_t> g_blockOf;     // state id -> block index
std::unordered_map<std::string, int> g_blockByName;
std::unordered_map<std::string, int> g_byKey;  // legacy / display keys -> state
std::deque<std::string> g_names;
std::vector<void (*)()>& registrars() {
    static std::vector<void (*)()> v;
    return v;
}
std::string g_dataRoot;

const char* keep(const std::string& s) {
    g_names.push_back(s);
    return g_names.back().c_str();
}

std::string pretty(std::string s) {
    bool up = true;
    for (char& c : s) {
        if (c == '_') { c = ' '; up = true; }
        else if (up) { c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); up = false; }
    }
    return s;
}

std::string stripNs(const std::string& n) {
    const size_t c = n.find(':');
    return c == std::string::npos ? n : n.substr(c + 1);
}

bool hasAny(const std::string& n, std::initializer_list<const char*> parts) {
    for (const char* p : parts)
        if (n.find(p) != std::string::npos) return true;
    return false;
}

bool endsWith(const std::string& n, const char* suf) {
    const size_t l = std::strlen(suf);
    return n.size() >= l && n.compare(n.size() - l, l, suf) == 0;
}

bool isFullCube(const BakedModel& m) {
    if (m.quads.size() != 6) return false;
    bool seen[6] = {};
    for (const ModelQuad& q : m.quads) {
        if (q.cull < 0 || q.cull != q.face || seen[q.cull]) return false;
        seen[q.cull] = true;
        const int axis = q.cull < 2 ? 1 : (q.cull < 4 ? 2 : 0);
        for (const auto& v : q.pos)
            for (int i = 0; i < 3; ++i) {
                if (i == axis) continue;
                if (!(std::fabs(v[i]) < 1e-4f || std::fabs(v[i] - 1.0f) < 1e-4f)) return false;
            }
    }
    return true;
}

bool plainCubeUv(const ModelQuad& q) {
    static const float expect[4][2] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
    for (int v = 0; v < 4; ++v)
        if (std::fabs(q.uv[v][0] - expect[v][0]) > 1e-4f || std::fabs(q.uv[v][1] - expect[v][1]) > 1e-4f) return false;
    return true;
}

uint8_t emissionFor(const std::string& n, const StateProps& p);

int stateCount(const VanillaBlock& b) {
    int n = 1;
    for (int i = 0; i < b.propertyCount; ++i) n *= static_cast<int>(kVanillaProperties[b.properties[i]].values.size());
    return n;
}

// state index within a block -> property values (cartesian product, last property fastest)
StateProps propsOf(const VanillaBlock& b, int index) {
    StateProps out;
    for (int i = b.propertyCount - 1; i >= 0; --i) {
        const VanillaProperty& p = kVanillaProperties[b.properties[i]];
        const int n = static_cast<int>(p.values.size());
        out[p.name] = p.values[index % n];
        index /= n;
    }
    return out;
}

// property values -> state index (missing properties take the default state's value); -1 for unknown values
int indexOf(const VanillaBlock& b, const StateProps& props) {
    const StateProps defaults = propsOf(b, b.defaultIndex);
    int index = 0;
    for (int i = 0; i < b.propertyCount; ++i) {
        const VanillaProperty& p = kVanillaProperties[b.properties[i]];
        auto it = props.find(p.name);
        const std::string& v = it != props.end() ? it->second : defaults.at(p.name);
        int k = -1;
        for (size_t j = 0; j < p.values.size(); ++j)
            if (v == p.values[j]) { k = static_cast<int>(j); break; }
        if (k < 0) return -1;
        index = index * static_cast<int>(p.values.size()) + k;
    }
    return index;
}

bool isWaterloggedState(const std::string& n, const StateProps& p) {
    if (n == "seagrass" || n == "tall_seagrass" || n == "kelp" || n == "kelp_plant" || n == "bubble_column") return true;
    auto it = p.find("waterlogged");
    return it != p.end() && it->second == "true";
}

Tint tintFor(const std::string& n) {
    if (n == "grass_block" || n == "grass" || n == "fern" || n == "tall_grass" || n == "large_fern" || n == "sugar_cane" || n == "potted_fern")
        return Tint::Grass;
    if (n == "birch_leaves") return Tint::BirchFoliage;
    if (n == "spruce_leaves") return Tint::SpruceFoliage;
    if (endsWith(n, "_leaves") || n == "vine" || endsWith(n, "_stem")) return Tint::Foliage;
    if (n == "water" || n == "bubble_column") return Tint::Water;
    if (n == "lily_pad") return Tint::LilyPad;
    if (n == "redstone_wire") return Tint::Redstone;  // colour comes from the power state
    return Tint::None;
}

// Model shape of a tile-entity rendered block that has no JSON geometry (chests, beds, shulker boxes): a box stand-in.
int standInModel(const std::string& n, const TileResolver& tile, const TextureExists& exists) {
    if (n == "chest" || n == "trapped_chest") return bakeBox({1, 0, 1}, {15, 14, 15}, tile("oak_planks"));
    if (n == "ender_chest") return bakeBox({1, 0, 1}, {15, 14, 15}, tile("obsidian"));
    if (endsWith(n, "_bed")) {
        const std::string wool = n.substr(0, n.size() - 4) + "_wool";
        return bakeBox({0, 3, 0}, {16, 9, 16}, tile(exists(wool) ? wool : "white_wool"));
    }
    if (endsWith(n, "shulker_box")) {
        const std::string tex = exists(n) ? n : "shulker_box";
        return exists(tex) ? bakeBox({0, 0, 0}, {16, 16, 16}, tile(tex)) : -1;
    }
    return -1;
}

void fillShapeFromModel(BlockInfo& b, int mid, const std::string& n) {
    const BakedModel& m = bakedModel(mid);
    b.shape = RenderShape::Model;
    b.model = static_cast<int16_t>(mid);
    bool tinted = false;
    for (const ModelQuad& q : m.quads) tinted = tinted || q.tint;
    if (tinted) b.topTint = b.sideTint = tintFor(n);
    b.icon = m.quads.front().tile;
    for (const ModelQuad& q : m.quads)
        if (q.face == 2 || q.face == 3) { b.icon = q.tile; break; }
    b.top = b.bottom = b.side = b.icon;
    // full cubes (optionally with a tinted side overlay like grass) go through the cube mesher (smooth light + AO)
    BakedModel base;
    std::vector<ModelQuad> overlay;
    for (const ModelQuad& q : m.quads) {
        bool dup = false;
        for (const ModelQuad& o : base.quads) dup = dup || o.cull == q.cull;
        if (dup) overlay.push_back(q);
        else base.quads.push_back(q);
    }
    if (!isFullCube(base)) return;
    for (const ModelQuad& q : base.quads)
        if (!plainCubeUv(q)) return;
    Tile overlayTile = kNoTile;
    for (const ModelQuad& o : overlay) {
        if (o.cull < 2 || !plainCubeUv(o)) return;  // only side overlays
        if (overlayTile != kNoTile && overlayTile != o.tile) return;
        overlayTile = o.tile;
    }
    if (!overlay.empty() && overlay.size() != 4) return;
    b.shape = RenderShape::Cube;
    b.perFace = true;
    const Tint t = tintFor(n);
    b.topTint = Tint::None;
    b.sideTint = Tint::None;
    for (const ModelQuad& q : base.quads) {
        b.faceTile[q.cull] = q.tile;
        if (q.tint && q.cull == 1) b.topTint = t;
        if (q.tint && q.cull >= 2) b.sideTint = t;
    }
    if (!overlay.empty()) {
        b.sideOverlay = overlayTile;
        b.topTint = t;  // the overlay is drawn with the top tint
    }
    b.top = b.faceTile[1];
    b.bottom = b.faceTile[0];
    b.side = b.faceTile[2];
    b.icon = b.top;
}

void buildState(BlockInfo& b, const VanillaBlock& vb, const StateProps& props, const TileResolver& tile, const TextureExists& exists,
                bool models) {
    const std::string n = vb.name;
    const VanillaMaterial& mat = kVanillaMaterials[vb.material];
    b.name = keep(pretty(n));
    b.ancestry = vb.cls;
    b.cls = keep(std::string(vb.cls).substr(0, std::string(vb.cls).find(' ')));
    b.sound = vb.sound;
    b.hardness = vb.hardness;
    b.resistance = vb.resistance;
    b.slipperiness = vb.slipperiness;
    b.ticksRandomly = vb.ticksRandomly;
    b.noDrops = vb.noDrops;
    b.material = mat.name;
    b.replaceable = mat.replaceable;
    b.liquid = mat.liquid;
    b.flammable = mat.flammable;
    b.requiresTool = mat.requiresTool;
    b.materialSolid = mat.solid;
    b.materialBlocksMovement = mat.blocksMovement;
    b.materialOpaque = mat.opaque;
    b.pushDestroys = mat.pushDestroys;
    b.collidable = vb.blocksMovement;
    b.waterlogged = isWaterloggedState(n, props);
    b.lightEmission = std::max<uint8_t>(static_cast<uint8_t>(vb.light), emissionFor(n, props));
    if (n == "furnace" || n == "smoker" || n == "blast_furnace" || n == "redstone_ore" || n == "redstone_lamp" || n == "campfire" ||
        n == "redstone_torch" || n == "redstone_wall_torch" || n == "sea_pickle")
        b.lightEmission = emissionFor(n, props);  // state-dependent light (lit / pickles)
    if (n == "air" || n == "cave_air" || n == "void_air") return;
    b.targetable = !mat.liquid;

    if (n == "water" || n == "lava" || n == "bubble_column") {
        b.shape = RenderShape::Liquid;
        const bool lava = n == "lava";
        b.top = b.bottom = b.icon = tile(lava ? "lava_still" : "water_still");
        b.side = tile(lava ? "lava_flow" : "water_flow");  // FluidBlockRenderer: flowing tops and all sides
        b.topTint = b.sideTint = lava ? Tint::None : Tint::Water;
        b.translucent = !lava;
        b.emissive = lava;
        b.cullSame = true;
        b.lightOpacity = 1;
        b.waterlogged = !lava;
        return;
    }
    int mid = models ? bakeBlockState(n, props, tile) : -1;
    if (mid < 0 && models) mid = standInModel(n, tile, exists);
    if (mid >= 0) {
        fillShapeFromModel(b, mid, n);
        if (n == "redstone_wire") {
            const auto it = props.find("power");
            b.tintPower = static_cast<uint8_t>(it == props.end() ? 0 : std::atoi(it->second.c_str()));
        }
    } else if (!models && mat.opaque && vb.blocksMovement) {
        b.shape = RenderShape::Cube;  // no resource pack (tests, tools): plain cubes
    }
    const bool full = b.shape == RenderShape::Cube;
    const std::string cls = b.cls;
    const bool seeThrough = cls == "GlassBlock" || cls == "StainedGlassBlock" || cls == "SlimeBlock" || cls == "SpawnerBlock" ||
                            cls == "BeaconBlock" || cls == "IceBlock" || cls == "FrostedIceBlock" || cls == "LeavesBlock" || cls == "BarrierBlock";
    b.opaque = full && mat.opaque && !seeThrough;
    b.cullSame = full && (cls == "GlassBlock" || cls == "StainedGlassBlock" || cls == "IceBlock" || cls == "FrostedIceBlock" || cls == "SlimeBlock");
    b.translucent = cls == "StainedGlassBlock" || cls == "StainedGlassPaneBlock" || cls == "IceBlock" || cls == "FrostedIceBlock" || cls == "SlimeBlock";
    // Block.getOpacity: opaque cubes 15, blocks that do not let sky light straight down 1, the rest 0
    if (b.opaque) b.lightOpacity = 15;
    else if (b.waterlogged || ((full || cls == "LeavesBlock") && cls != "GlassBlock" && cls != "StainedGlassBlock" && cls != "BeaconBlock"))
        b.lightOpacity = 1;
    else b.lightOpacity = 0;
}

}  // namespace

void initBlocks(const TileResolver& tile, const TextureExists& exists, const std::string& assetRoot) {
    ++g_version;
    g_blocks.clear();
    g_desc.clear();
    g_blockOf.clear();
    g_blockByName.clear();
    g_byKey.clear();
    g_names.clear();
    setModelRoot(assetRoot);
    clearBakedModels();
    g_dataRoot.clear();
    if (!assetRoot.empty()) {
        std::string root = assetRoot;
        if (root.back() != '/' && root.back() != '\\') root += '/';
        for (const std::string& c : {root + "../data/minecraft/", root + "data/minecraft/"})
            if (std::ifstream(c + "tags/blocks/logs.json")) { g_dataRoot = c; break; }
    }
    const bool models = !assetRoot.empty() && modelsAvailable();
    g_blocks.resize(VANILLA_STATE_COUNT);
    g_desc.resize(VANILLA_STATE_COUNT);
    g_blockOf.resize(VANILLA_STATE_COUNT);
    for (int bi = 0; bi < kVanillaBlockCount; ++bi) {
        const VanillaBlock& vb = kVanillaBlocks[bi];
        g_blockByName[vb.name] = bi;
        const int count = stateCount(vb);
        for (int k = 0; k < count; ++k) {
            const int id = vb.firstState + k;
            StateProps props = propsOf(vb, k);
            g_blockOf[id] = static_cast<uint16_t>(bi);
            BlockInfo& b = g_blocks[id];
            b.block = static_cast<uint16_t>(bi);
            buildState(b, vb, props, tile, exists, models);
            g_desc[id] = StateDesc{vb.name, std::move(props)};
        }
        g_byKey.emplace(vb.name, vb.firstState + vb.defaultIndex);
    }
    for (auto fn : registrars()) fn();  // nothing to register any more; kept for code that still adds registrars
    initBiomeBlocks();
}

const BlockInfo& blockInfo(BlockId id) {
    const size_t i = static_cast<size_t>(id);
    return g_blocks[i < g_blocks.size() ? i : 0];
}

int blockRegistryVersion() { return g_version; }
int blockCount() { return static_cast<int>(g_blocks.size()); }

int vanillaBlockCount() { return kVanillaBlockCount; }
const char* vanillaBlockName(int block) { return block >= 0 && block < kVanillaBlockCount ? kVanillaBlocks[block].name : "air"; }
int vanillaBlockIndex(const std::string& name) {
    auto it = g_blockByName.find(stripNs(name));
    return it == g_blockByName.end() ? -1 : it->second;
}
BlockId vanillaDefaultState(int block) {
    return block >= 0 && block < kVanillaBlockCount ? static_cast<BlockId>(kVanillaBlocks[block].firstState + kVanillaBlocks[block].defaultIndex) : BlockId::Air;
}
BlockId vanillaFirstState(int block) { return block >= 0 && block < kVanillaBlockCount ? static_cast<BlockId>(kVanillaBlocks[block].firstState) : BlockId::Air; }
int vanillaStateCount(int block) { return block >= 0 && block < kVanillaBlockCount ? stateCount(kVanillaBlocks[block]) : 0; }

BlockId blockState(const std::string& rawName, const StateProps& props) {
    const std::string n = stripNs(rawName);
    auto it = g_blockByName.find(n);
    if (it == g_blockByName.end()) return BlockId::Air;
    const VanillaBlock& vb = kVanillaBlocks[it->second];
    const int index = indexOf(vb, props);
    return index < 0 ? BlockId::Air : static_cast<BlockId>(vb.firstState + index);
}

BlockId findBlock(const std::string& rawKey) {
    const std::string key = stripNs(rawKey);
    if (auto it = g_byKey.find(key); it != g_byKey.end()) return static_cast<BlockId>(it->second);
    // legacy keys with a state suffix
    auto suffixNum = [&](const std::string& base) { return key.size() > base.size() && key.compare(0, base.size(), base) == 0 ? key.substr(base.size()) : std::string(); };
    BlockId out = BlockId::Air;
    if (key == "snowy_grass_block") out = blockState("grass_block", {{"snowy", "true"}});
    else if (key == "snow_layer") out = blockState("snow", {{"layers", "1"}});
    else if (endsWith(key, "_upper")) out = blockState(key.substr(0, key.size() - 6), {{"half", "upper"}});
    else if (endsWith(key, "_log_x") || endsWith(key, "_log_z")) out = blockState(key.substr(0, key.size() - 2), {{"axis", key.substr(key.size() - 1)}});
    else if (key.rfind("vine_", 0) == 0) out = blockState("vine", {{key.substr(5), "true"}});
    else if (!suffixNum("sea_pickle_").empty()) out = blockState("sea_pickle", {{"pickles", suffixNum("sea_pickle_")}});
    else if (key.rfind("brown_mushroom_block_", 0) == 0 || key.rfind("red_mushroom_block_", 0) == 0) {
        const size_t u = key.rfind('_');
        const int mask = std::atoi(key.c_str() + u + 1);
        static const char* faces[6] = {"down", "up", "north", "south", "west", "east"};
        StateProps p;
        for (int f = 0; f < 6; ++f) p[faces[f]] = (mask >> f & 1) ? "true" : "false";
        out = blockState(key.substr(0, u), p);
    } else if (key.find("_coral_wall_fan_") != std::string::npos) {
        const size_t u = key.rfind('_');
        out = blockState(key.substr(0, u), {{"facing", key.substr(u + 1)}});
    }
    return out == BlockId::Air ? BlockId::Stone : out;
}

BlockId blockStateFromString(const std::string& text) {
    const size_t br = text.find('[');
    StateProps props;
    if (br != std::string::npos) {
        const std::string inner = text.substr(br + 1, text.find(']', br) - br - 1);
        size_t s = 0;
        while (s < inner.size()) {
            size_t e = inner.find(',', s);
            if (e == std::string::npos) e = inner.size();
            const std::string kv = inner.substr(s, e - s);
            const size_t eq = kv.find('=');
            if (eq != std::string::npos) props[kv.substr(0, eq)] = kv.substr(eq + 1);
            s = e + 1;
        }
    }
    return blockState(text.substr(0, br), props);
}

const StateDesc& stateDesc(BlockId id) {
    static const StateDesc kNone;
    const size_t i = static_cast<size_t>(id);
    return i < g_desc.size() ? g_desc[i] : kNone;
}

namespace {
// Block.getLightValue overrides (state dependent)
uint8_t emissionFor(const std::string& n, const StateProps& p) {
    auto is = [&](const char* k, const char* v) { auto it = p.find(k); return it != p.end() && it->second == v; };
    if (n == "torch" || n == "wall_torch" || n == "end_rod") return 14;
    if (n == "lava" || n == "fire" || n == "glowstone" || n == "sea_lantern" || n == "jack_o_lantern" || n == "lantern" || n == "beacon" ||
        n == "end_portal" || n == "end_gateway" || n == "conduit")
        return 15;
    if (n == "campfire") return is("lit", "true") ? 15 : 0;
    if (n == "redstone_torch" || n == "redstone_wall_torch") return is("lit", "false") ? 0 : 7;
    if (n == "redstone_lamp") return is("lit", "true") ? 15 : 0;
    if (n == "redstone_ore") return is("lit", "true") ? 9 : 0;
    if (n == "furnace" || n == "smoker" || n == "blast_furnace") return is("lit", "true") ? 13 : 0;
    if (n == "nether_portal") return 11;
    if (n == "magma_block") return 3;
    if (n == "sea_pickle") {
        if (is("waterlogged", "false")) return 0;
        auto it = p.find("pickles");
        return static_cast<uint8_t>(3 + 3 * (it == p.end() ? 1 : std::atoi(it->second.c_str())));
    }
    if (n == "brown_mushroom" || n == "dragon_egg" || n == "end_portal_frame" || n == "brewing_stand") return 1;
    return 0;
}

}  // namespace

StateProps transformProps(const StateProps& props, Mirror m, Rotation r) {
    static const char* H[4] = {"north", "east", "south", "west"};
    auto hidx = [](const std::string& v) {
        for (int i = 0; i < 4; ++i)
            if (v == H[i]) return i;
        return -1;
    };
    const int steps = static_cast<int>(r);
    auto mirrorDir = [&](int d) {
        if (m == Mirror::LeftRight && (d == 0 || d == 2)) return d ^ 2;
        if (m == Mirror::FrontBack && (d == 1 || d == 3)) return d ^ 2;
        return d;
    };
    auto tf = [&](int d) { return (mirrorDir(d) + steps) & 3; };
    // Stairs (and other facing+shape blocks): mirroring across the facing axis swaps left/right (StairsBlock.mirror)
    bool swapSides = false;
    if (auto f = props.find("facing"); f != props.end() && m != Mirror::None) {
        const int d = hidx(f->second);
        swapSides = d >= 0 && ((m == Mirror::LeftRight && (d == 0 || d == 2)) || (m == Mirror::FrontBack && (d == 1 || d == 3)));
    }
    StateProps out;
    for (const auto& [k, v] : props) {
        const int side = hidx(k);
        if (side >= 0) { out[H[tf(side)]] = v; continue; }
        if (k == "facing") { const int d = hidx(v); out[k] = d >= 0 ? H[tf(d)] : v; continue; }
        if (k == "axis") { out[k] = ((steps & 1) && (v == "x" || v == "z")) ? (v == "x" ? "z" : "x") : v; continue; }
        if (k == "rotation") {
            int rv = std::atoi(v.c_str());
            if (m == Mirror::LeftRight) rv = (16 - rv) % 16;
            else if (m == Mirror::FrontBack) rv = (8 - rv + 16) % 16;
            out[k] = std::to_string((rv + steps * 4) % 16);
            continue;
        }
        if (k == "shape") {
            if (v.rfind("ascending_", 0) == 0) { const int d = hidx(v.substr(10)); out[k] = d >= 0 ? "ascending_" + std::string(H[tf(d)]) : v; continue; }
            const size_t u = v.find('_');
            const int a = u == std::string::npos ? -1 : hidx(v.substr(0, u)), b = u == std::string::npos ? -1 : hidx(v.substr(u + 1));
            if (a >= 0 && b >= 0) {  // rail shapes
                const int ta = tf(a), tb = tf(b);
                if ((ta & 1) == (tb & 1)) out[k] = (ta & 1) ? "east_west" : "north_south";
                else out[k] = std::string(H[(ta & 1) ? tb : ta]) + "_" + H[(ta & 1) ? ta : tb];
                continue;
            }
            if (swapSides) {  // stairs
                std::string sv = v;
                if (endsWith(sv, "_left")) sv = sv.substr(0, sv.size() - 5) + "_right";
                else if (endsWith(sv, "_right")) sv = sv.substr(0, sv.size() - 6) + "_left";
                out[k] = sv;
                continue;
            }
            out[k] = v;
            continue;
        }
        if ((k == "hinge" || k == "type") && m != Mirror::None && (v == "left" || v == "right")) { out[k] = v == "left" ? "right" : "left"; continue; }
        out[k] = v;
    }
    return out;
}

BlockId transformState(BlockId id, Mirror m, Rotation r) {
    if (m == Mirror::None && r == Rotation::None) return id;
    // cached per (state, mirror, rotation); world generation calls this for every structure block
    static std::vector<int32_t> cache;
    static int cacheVersion = -1;
    if (cacheVersion != g_version || cache.size() != g_blocks.size() * 12) {
        cache.assign(g_blocks.size() * 12, -1);
        cacheVersion = g_version;
    }
    const size_t slot = static_cast<size_t>(id) * 12 + static_cast<size_t>(m) * 4 + static_cast<size_t>(r);
    if (slot < cache.size() && cache[slot] >= 0) return static_cast<BlockId>(cache[slot]);
    const StateDesc& d = stateDesc(id);
    BlockId out = id;
    if (!d.name.empty()) {
        out = blockState(d.name, transformProps(d.props, m, r));
        if (out == BlockId::Air) out = id;
    }
    if (slot < cache.size()) cache[slot] = static_cast<int32_t>(out);
    return out;
}

bool isA(const BlockInfo& info, const char* cls) {
    const size_t n = std::strlen(cls);
    for (const char* p = info.ancestry; *p;) {
        const char* end = std::strchr(p, ' ');
        const size_t len = end ? static_cast<size_t>(end - p) : std::strlen(p);
        if (len == n && std::strncmp(p, cls, n) == 0) return true;
        if (!end) break;
        p = end + 1;
    }
    return false;
}

void addStateRegistrar(void (*fn)()) { registrars().push_back(fn); }

const std::string& dataRoot() { return g_dataRoot; }

}  // namespace mc
