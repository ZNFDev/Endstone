// World ticking (ServerWorld.tick / tickChunk / TickList) and the random-tick behaviour of vanilla 1.14 blocks:
// grass and mycelium spreading or dying, crops, stems, saplings growing into trees, leaves decaying, cactus, sugar
// cane, kelp, bamboo, cocoa, nether wart, sweet berries, mushrooms, farmland moisture, ice and snow melting, redstone
// ore dimming. Scheduled ticks drive fluids (world/Fluids.cpp) and coral dying out of water.
#include <algorithm>
#include <cstdlib>
#include <string>
#include <unordered_set>
#include <vector>

#include "world/BlockBehaviour.hpp"
#include "world/Fluids.hpp"
#include "world/World.hpp"
#include "world/gen/Features.hpp"
#include "world/Redstone.hpp"
#include "world/TileEntities.hpp"

namespace mc {

namespace {

int64_t posKey(BlockPos p) {
    return (static_cast<int64_t>(p.x & 0x3FFFFFF) << 38) | (static_cast<int64_t>(p.z & 0x3FFFFFF) << 12) | static_cast<int64_t>(p.y & 0xFFF);
}

BlockId get(const World& w, BlockPos p) { return w.getBlock(p.x, p.y, p.z); }
void set(World& w, BlockPos p, BlockId s) { w.setBlock(p.x, p.y, p.z, s); }
BlockPos add(BlockPos p, int dx, int dy, int dz) { return {p.x + dx, p.y + dy, p.z + dz}; }
BlockPos off(BlockPos p, int f) { return add(p, kFaceDx[f], kFaceDy[f], kFaceDz[f]); }
const std::string& nameOf(BlockId s) { return stateDesc(s).name; }
bool isAirState(BlockId s) { return s == BlockId::Air || nameOf(s) == "cave_air" || nameOf(s) == "void_air"; }
int intProp(BlockId s, const char* key) { return std::atoi(propertyOf(s, key).c_str()); }
BlockId withInt(BlockId s, const char* key, int v) { return withProperty(s, key, std::to_string(v)); }
bool endsWith(const std::string& s, const char* e) {
    const size_t n = std::char_traits<char>::length(e);
    return s.size() >= n && s.compare(s.size() - n, n, e) == 0;
}
constexpr int kHorizontal[4] = {FaceNorth, FaceEast, FaceSouth, FaceWest};  // Direction.Plane.HORIZONTAL

// ---------------------------------------------------------------------------------------------------------------
// light (the renderer owns the real light maps; ticks use this local estimate)

// Sky light: 15 above the column top, minus the opacity of what is above, plus one step of sideways spread.
int skyLight(const World& w, BlockPos p) {
    auto column = [&](int x, int y, int z) {
        const Chunk* c = w.getChunk(x >> 4, z >> 4);
        if (!c) return 15;
        const int top = c->height(x & 15, z & 15);
        if (y >= top) return 15;
        int l = 15;
        for (int yy = top - 1; yy > y && l > 0; --yy) l -= blockInfo(c->get(x & 15, yy, z & 15)).lightOpacity;
        return std::max(l, 0);
    };
    int l = column(p.x, p.y, p.z);
    if (l < 15)
        for (int d : kHorizontal) {
            const BlockPos n = off(p, d);
            if (!blockInfo(get(w, n)).opaque) l = std::max(l, column(n.x, n.y, n.z) - 1);
        }
    return l;
}

// Block light from emitters within reach (occlusion ignored); only searched as far as `need` requires.
int blockLight(const World& w, BlockPos p, int need) {
    const int r = 15 - need;
    int best = 0;
    for (int dy = -r; dy <= r; ++dy)
        for (int dx = -r + std::abs(dy); dx <= r - std::abs(dy); ++dx)
            for (int dz = -r + std::abs(dy) + std::abs(dx); dz <= r - std::abs(dy) - std::abs(dx); ++dz) {
                const int e = blockInfo(get(w, add(p, dx, dy, dz))).lightEmission;
                if (e) best = std::max(best, e - std::abs(dx) - std::abs(dy) - std::abs(dz));
            }
    return best;
}

// World.getLightSubtracted(pos, 0) >= need (sky light without night darkening)
bool rawLightAtLeast(const World& w, BlockPos p, int need) { return skyLight(w, p) >= need || blockLight(w, p, need) >= need; }
// World.getLight(pos) >= need
bool lightAtLeast(const World& w, BlockPos p, int need) { return skyLight(w, p) - w.skyDarken() >= need || blockLight(w, p, need) >= need; }

// ---------------------------------------------------------------------------------------------------------------
// random tick kinds, resolved once per block state

enum class RT : uint8_t {
    None, Grass, Mycelium, Crop, Beetroot, Stem, Sapling, Leaves, Cactus, SugarCane, Kelp, Bamboo, BambooSapling, Cocoa,
    NetherWart, Berry, Mushroom, Farmland, Ice, Snow, RedstoneOre
};

std::vector<RT> g_rt;
int g_rtVersion = -1;

RT rtKind(BlockId s) {
    if (g_rtVersion != blockRegistryVersion()) {
        g_rt.assign(static_cast<size_t>(blockCount()), RT::None);
        for (int i = 0; i < blockCount(); ++i) {
            const BlockInfo& b = blockInfo(i);
            if (!b.ticksRandomly) continue;
            const std::string& n = stateDesc(static_cast<BlockId>(i)).name;
            RT k = RT::None;
            if (n == "grass_block") k = RT::Grass;
            else if (n == "mycelium") k = RT::Mycelium;
            else if (n == "beetroots") k = RT::Beetroot;
            else if (isA(b, "CropsBlock")) k = RT::Crop;
            else if (n == "pumpkin_stem" || n == "melon_stem") k = RT::Stem;
            else if (isA(b, "SaplingBlock")) k = RT::Sapling;
            else if (isA(b, "LeavesBlock")) k = RT::Leaves;
            else if (n == "cactus") k = RT::Cactus;
            else if (n == "sugar_cane") k = RT::SugarCane;
            else if (n == "kelp") k = RT::Kelp;
            else if (n == "bamboo") k = RT::Bamboo;
            else if (n == "bamboo_sapling") k = RT::BambooSapling;
            else if (n == "cocoa") k = RT::Cocoa;
            else if (n == "nether_wart") k = RT::NetherWart;
            else if (n == "sweet_berry_bush") k = RT::Berry;
            else if (n == "brown_mushroom" || n == "red_mushroom") k = RT::Mushroom;
            else if (n == "farmland") k = RT::Farmland;
            else if (n == "ice") k = RT::Ice;
            else if (n == "snow") k = RT::Snow;
            else if (n == "redstone_ore") k = RT::RedstoneOre;
            g_rt[static_cast<size_t>(i)] = k;
        }
        g_rtVersion = blockRegistryVersion();
    }
    const size_t i = static_cast<size_t>(s);
    return i < g_rt.size() ? g_rt[i] : RT::None;
}

// ---------------------------------------------------------------------------------------------------------------
// behaviours

// SpreadableSnowyDirtBlock.func_220257_b: can grass stay (nothing opaque on top)
bool grassCanStay(const World& w, BlockPos pos) {
    const BlockId above = get(w, off(pos, FaceUp));
    if (nameOf(above) == "snow" && intProp(above, "layers") == 1) return true;
    const BlockInfo& a = blockInfo(above);
    return !(a.opaque || a.lightOpacity >= 15);
}

void tickSpreadable(World& w, BlockPos pos, BlockId self, JavaRandom& r) {
    if (!grassCanStay(w, pos)) {
        set(w, pos, BlockId::Dirt);
        return;
    }
    if (!lightAtLeast(w, off(pos, FaceUp), 9)) return;
    const BlockId base = vanillaDefaultState(stateDesc(self).name == "mycelium" ? vanillaBlockIndex("mycelium") : vanillaBlockIndex("grass_block"));
    for (int i = 0; i < 4; ++i) {
        const int dx = r.nextInt(3) - 1, dy = r.nextInt(5) - 3, dz = r.nextInt(3) - 1;
        const BlockPos p = add(pos, dx, dy, dz);
        if (get(w, p) != BlockId::Dirt) continue;
        // func_220256_c: can stay there and no water on top
        if (!grassCanStay(w, p) || fluidState(get(w, off(p, FaceUp))).type == FluidType::Water) continue;
        const std::string& above = nameOf(get(w, off(p, FaceUp)));
        set(w, p, withProperty(base, "snowy", above == "snow" || above == "snow_block" ? "true" : "false"));
    }
}

// CropsBlock.getGrowthChance
float growthChance(const World& w, BlockPos pos, const std::string& block) {
    float f = 1.0f;
    const BlockPos down = off(pos, FaceDown);
    for (int i = -1; i <= 1; ++i)
        for (int j = -1; j <= 1; ++j) {
            float f1 = 0.0f;
            const BlockId s = get(w, add(down, i, 0, j));
            if (nameOf(s) == "farmland") {
                f1 = 1.0f;
                if (intProp(s, "moisture") > 0) f1 = 3.0f;
            }
            if (i != 0 || j != 0) f1 /= 4.0f;
            f += f1;
        }
    auto same = [&](int dx, int dz) { return nameOf(get(w, add(pos, dx, 0, dz))) == block; };
    const bool ew = same(-1, 0) || same(1, 0), ns = same(0, -1) || same(0, 1);
    if (ew && ns) f /= 2.0f;
    else if (same(-1, -1) || same(1, -1) || same(1, 1) || same(-1, 1)) f /= 2.0f;
    return f;
}

void tickCrop(World& w, BlockPos pos, BlockId s, JavaRandom& r, int maxAge) {
    if (!rawLightAtLeast(w, off(pos, FaceUp), 9)) return;
    const int age = intProp(s, "age");
    if (age >= maxAge) return;
    const float f = growthChance(w, pos, nameOf(s));
    if (r.nextInt(static_cast<int>(25.0f / f) + 1) == 0) set(w, pos, withInt(s, "age", age + 1));
}

void tickStem(World& w, BlockPos pos, BlockId s, JavaRandom& r) {
    if (!rawLightAtLeast(w, pos, 9)) return;
    const float f = growthChance(w, pos, nameOf(s));
    if (r.nextInt(static_cast<int>(25.0f / f) + 1) != 0) return;
    const int age = intProp(s, "age");
    if (age < 7) {
        set(w, pos, withInt(s, "age", age + 1));
        return;
    }
    const bool melon = nameOf(s) == "melon_stem";
    const int dir = kHorizontal[r.nextInt(4)];
    const BlockPos p = off(pos, dir);
    const std::string& soil = nameOf(get(w, off(p, FaceDown)));
    if (isAirState(get(w, p)) && (soil == "farmland" || soil == "dirt" || soil == "coarse_dirt" || soil == "podzol" || soil == "grass_block")) {
        set(w, p, blockState(melon ? "melon" : "pumpkin"));
        static const char* kNames[6] = {"down", "up", "north", "south", "west", "east"};
        set(w, pos, blockState(melon ? "attached_melon_stem" : "attached_pumpkin_stem", {{"facing", kNames[dir]}}));
    }
}

// Tree.spawn / BigTree.spawn
void growTree(World& w, BlockPos pos, BlockId sapling, JavaRandom& r) {
    const std::string& n = nameOf(sapling);
    const std::string kind = n.substr(0, n.size() - 8);  // "oak_sapling" -> "oak"
    if (kind == "spruce" || kind == "jungle" || kind == "dark_oak") {
        for (int i = 0; i >= -1; --i)
            for (int j = 0; j >= -1; --j) {
                const BlockPos c[4] = {add(pos, i, 0, j), add(pos, i + 1, 0, j), add(pos, i, 0, j + 1), add(pos, i + 1, 0, j + 1)};
                bool all = true;
                for (const BlockPos& p : c) all = all && nameOf(get(w, p)) == n;
                if (!all) continue;
                const char* feature = kind == "jungle" ? "MEGA_JUNGLE_TREE" : kind == "dark_oak" ? "DARK_OAK_TREE"
                                                       : (r.nextBoolean() ? "MEGA_SPRUCE_TREE" : "MEGA_PINE_TREE");
                BlockId old[4];
                for (int k = 0; k < 4; ++k) { old[k] = get(w, c[k]); set(w, c[k], BlockId::Air); }
                if (!gen::placeNamedFeature(w, r, feature, c[0]))
                    for (int k = 0; k < 4; ++k) set(w, c[k], old[k]);
                return;
            }
    }
    const char* feature = kind == "oak" ? (r.nextInt(10) == 0 ? "FANCY_TREE" : "NORMAL_TREE") : kind == "birch" ? "BIRCH_TREE"
                        : kind == "spruce" ? "SPRUCE_TREE" : kind == "jungle" ? "JUNGLE_SAPLING_TREE" : kind == "acacia" ? "SAVANNA_TREE" : nullptr;
    if (!feature) return;  // dark oak needs four saplings
    set(w, pos, BlockId::Air);
    if (!gen::placeNamedFeature(w, r, feature, pos)) set(w, pos, sapling);
}

void tickSapling(World& w, BlockPos pos, BlockId s, JavaRandom& r) {
    if (!lightAtLeast(w, off(pos, FaceUp), 9) || r.nextInt(7) != 0) return;
    if (intProp(s, "stage") == 0) set(w, pos, withInt(s, "stage", 1));
    else growTree(w, pos, s, r);
}

// LeavesBlock: non-persistent leaves more than 6 steps (through leaves) from a log decay
void tickLeaves(World& w, BlockPos pos, BlockId s) {
    if (propertyOf(s, "persistent") == "true") return;
    std::vector<BlockPos> frontier{pos}, next;
    std::unordered_set<int64_t> seen{posKey(pos)};
    for (int dist = 1; dist <= 6; ++dist) {
        next.clear();
        for (const BlockPos& p : frontier)
            for (int f = 0; f < 6; ++f) {
                const BlockPos q = off(p, f);
                if (!seen.insert(posKey(q)).second) continue;
                const BlockId qs = get(w, q);
                const BlockInfo& qi = blockInfo(qs);
                if (isA(qi, "LogBlock") || endsWith(nameOf(qs), "_log") || endsWith(nameOf(qs), "_wood")) return;  // BlockTags.LOGS
                if (isA(qi, "LeavesBlock")) next.push_back(q);
            }
        frontier.swap(next);
        if (frontier.empty()) break;
    }
    set(w, pos, BlockId::Air);
    updateAround(w, pos);
}

// CactusBlock / SugarCaneBlock
void tickColumnPlant(World& w, BlockPos pos, BlockId s) {
    if (!canSurvive(w, s, pos)) {
        breakBlock(w, pos);
        return;
    }
    const BlockPos up = off(pos, FaceUp);
    if (!isAirState(get(w, up))) return;
    int i = 1;
    while (nameOf(get(w, add(pos, 0, -i, 0))) == nameOf(s)) ++i;
    if (i >= 3) return;
    const int age = intProp(s, "age");
    if (age == 15) {
        set(w, up, withInt(s, "age", 0));
        set(w, pos, withInt(s, "age", 0));
        updateAround(w, up);
    } else {
        set(w, pos, withInt(s, "age", age + 1));
    }
}

void tickKelp(World& w, BlockPos pos, BlockId s, JavaRandom& r) {
    const BlockPos up = off(pos, FaceUp);
    const int age = intProp(s, "age");
    if (nameOf(get(w, up)) == "water" && age < 25 && r.nextDouble() < 0.14) {
        set(w, up, withInt(s, "age", age + 1));
        set(w, pos, blockState("kelp_plant"));  // KelpTopBlock.updatePostPlacement
    }
}

int bambooBelow(const World& w, BlockPos pos) {
    int i = 0;
    while (i < 16 && nameOf(get(w, add(pos, 0, -(i + 1), 0))) == "bamboo") ++i;
    return i;
}

// BambooBlock.func_220258_a
void growBamboo(World& w, BlockPos pos, BlockId s, JavaRandom& r, int height) {
    const BlockId below = get(w, off(pos, FaceDown));
    const BlockPos p2 = add(pos, 0, -2, 0);
    const BlockId below2 = get(w, p2);
    std::string leaves = "none";
    if (height >= 1) {
        if (nameOf(below) == "bamboo" && propertyOf(below, "leaves") != "none") {
            leaves = "large";
            if (nameOf(below2) == "bamboo") {
                set(w, off(pos, FaceDown), withProperty(below, "leaves", "small"));
                set(w, p2, withProperty(below2, "leaves", "none"));
            }
        } else {
            leaves = "small";
        }
    }
    const int age = intProp(s, "age") != 1 && nameOf(below2) != "bamboo" ? 0 : 1;
    const int stage = ((height < 11 || !(r.nextFloat() < 0.25f)) && height != 15) ? 0 : 1;
    set(w, off(pos, FaceUp), blockState("bamboo", {{"age", std::to_string(age)}, {"leaves", leaves}, {"stage", std::to_string(stage)}}));
}

void tickMushroom(World& w, BlockPos pos, BlockId s, JavaRandom& r) {
    if (r.nextInt(25) != 0) return;
    int i = 5;
    for (int dx = -4; dx <= 4; ++dx)
        for (int dy = -1; dy <= 1; ++dy)
            for (int dz = -4; dz <= 4; ++dz)
                if (get(w, add(pos, dx, dy, dz)) == s && --i <= 0) return;
    auto canStay = [&](BlockPos p) {
        const std::string& below = nameOf(get(w, off(p, FaceDown)));
        return canSurvive(w, s, p) && (below == "mycelium" || below == "podzol" || !rawLightAtLeast(w, p, 13));
    };
    BlockPos p1 = add(pos, r.nextInt(3) - 1, r.nextInt(2) - r.nextInt(2), r.nextInt(3) - 1);
    for (int k = 0; k < 4; ++k) {
        if (isAirState(get(w, p1)) && canStay(p1)) pos = p1;
        p1 = add(pos, r.nextInt(3) - 1, r.nextInt(2) - r.nextInt(2), r.nextInt(3) - 1);
    }
    if (isAirState(get(w, p1)) && canStay(p1)) set(w, p1, s);
}

void tickFarmland(World& w, BlockPos pos, BlockId s) {
    bool water = false;
    for (int dx = -4; dx <= 4 && !water; ++dx)
        for (int dy = 0; dy <= 1 && !water; ++dy)
            for (int dz = -4; dz <= 4 && !water; ++dz) water = fluidState(get(w, add(pos, dx, dy, dz))).type == FluidType::Water;
    const int moisture = intProp(s, "moisture");
    if (water) {
        if (moisture < 7) set(w, pos, withInt(s, "moisture", 7));
        return;
    }
    if (moisture > 0) {
        set(w, pos, withInt(s, "moisture", moisture - 1));
        return;
    }
    const BlockInfo& above = blockInfo(get(w, off(pos, FaceUp)));
    if (!(isA(above, "CropsBlock") || isA(above, "StemBlock") || isA(above, "AttachedStemBlock"))) {  // FarmlandBlock.hasCrops
        set(w, pos, BlockId::Dirt);
        updateAround(w, pos);
    }
}

void randomTick(World& w, BlockPos pos, BlockId s, JavaRandom& r) {
    switch (rtKind(s)) {
        case RT::Grass: case RT::Mycelium: tickSpreadable(w, pos, s, r); break;
        case RT::Crop: tickCrop(w, pos, s, r, 7); break;
        case RT::Beetroot: if (r.nextInt(3) != 0) tickCrop(w, pos, s, r, 3); break;
        case RT::Stem: tickStem(w, pos, s, r); break;
        case RT::Sapling: tickSapling(w, pos, s, r); break;
        case RT::Leaves: tickLeaves(w, pos, s); break;
        case RT::Cactus: case RT::SugarCane: tickColumnPlant(w, pos, s); break;
        case RT::Kelp: tickKelp(w, pos, s, r); break;
        case RT::Bamboo:
            if (intProp(s, "stage") == 0 && r.nextInt(3) == 0 && isAirState(get(w, off(pos, FaceUp))) && rawLightAtLeast(w, off(pos, FaceUp), 9)) {
                const int h = bambooBelow(w, pos) + 1;
                if (h < 16) growBamboo(w, pos, s, r, h);
            }
            break;
        case RT::BambooSapling:  // BambooSaplingBlock.growBamboo
            if (r.nextInt(3) == 0 && isAirState(get(w, off(pos, FaceUp))) && rawLightAtLeast(w, off(pos, FaceUp), 9))
                set(w, off(pos, FaceUp), blockState("bamboo", {{"leaves", "small"}}));
            break;
        case RT::Cocoa:
            if (r.nextInt(5) == 0 && intProp(s, "age") < 2) set(w, pos, withInt(s, "age", intProp(s, "age") + 1));
            break;
        case RT::NetherWart:
            if (intProp(s, "age") < 3 && r.nextInt(10) == 0) set(w, pos, withInt(s, "age", intProp(s, "age") + 1));
            break;
        case RT::Berry:
            if (intProp(s, "age") < 3 && r.nextInt(5) == 0 && rawLightAtLeast(w, off(pos, FaceUp), 9)) set(w, pos, withInt(s, "age", intProp(s, "age") + 1));
            break;
        case RT::Mushroom: tickMushroom(w, pos, s, r); break;
        case RT::Farmland: tickFarmland(w, pos, s); break;
        case RT::Ice:  // IceBlock.randomTick: block light > 11 - opacity
            if (blockLight(w, pos, 11) > 11 - blockInfo(s).lightOpacity) {
                set(w, pos, BlockId::Water);
                updateAround(w, pos);
            }
            break;
        case RT::Snow:  // SnowBlock.randomTick
            if (blockLight(w, pos, 12) > 11) {
                set(w, pos, BlockId::Air);
                updateAround(w, pos);
            }
            break;
        case RT::RedstoneOre:
            if (propertyOf(s, "lit") == "true") set(w, pos, withProperty(s, "lit", "false"));
            break;
        default: break;
    }
}

// ---------------------------------------------------------------------------------------------------------------
// reactions to edits (neighborChanged / onBlockAdded) and scheduled block ticks

bool isCoral(const std::string& n) {
    return n.rfind("dead_", 0) != 0 && (endsWith(n, "_coral") || endsWith(n, "_coral_block") || endsWith(n, "_coral_fan") || endsWith(n, "_coral_wall_fan"));
}

bool coralInWater(const World& w, BlockPos pos, BlockId s) {
    if (endsWith(nameOf(s), "_coral_block")) {  // CoralBlock.canLive: any neighbour is water
        for (int f = 0; f < 6; ++f)
            if (fluidState(get(w, off(pos, f))).type == FluidType::Water) return true;
        return false;
    }
    return propertyOf(s, "waterlogged") == "true";  // CoralPlantBlock / CoralFanBlock.isInWater
}

void onChanged(World& w, BlockPos pos) {
    const BlockId s = get(w, pos);
    const FluidState fs = fluidState(s);
    if (!fs.empty() && (stateDesc(s).name == "water" || stateDesc(s).name == "lava")) {
        if (fs.type == FluidType::Water) {  // FarmlandBlock.updatePostPlacement: hydrate nearby farmland at once
            for (int dy = 0; dy <= 1; ++dy)
                for (int dz = -4; dz <= 4; ++dz)
                    for (int dx = -4; dx <= 4; ++dx) {
                        const BlockPos f = add(pos, dx, dy, dz);
                        const BlockId fs2 = get(w, f);
                        if (nameOf(fs2) == "farmland" && intProp(fs2, "moisture") < 7)
                            set(w, f, withInt(fs2, "moisture", 7));
                    }
        }
        if (fluidReact(w, pos)) w.scheduleFluidTick(pos, fluidTickRate(fs.type));
        return;
    }
    if (!fs.empty()) w.scheduleFluidTick(pos, fluidTickRate(fs.type));  // waterlogged blocks
    const std::string& n = nameOf(s);
    if (isCoral(n) && !coralInWater(w, pos, s)) w.scheduleBlockTick(pos, 60 + w.random().nextInt(40));
    if (endsWith(n, "_concrete_powder")) {  // ConcretePowderBlock: hardens next to water
        for (int f = 0; f < 6; ++f)
            if (fluidState(get(w, off(pos, f))).type == FluidType::Water) {
                set(w, pos, blockState(n.substr(0, n.size() - 7)));
                break;
            }
    }
}

void scheduledBlockTick(World& w, BlockPos pos) {
    redstone::scheduledTick(w, pos);
    const BlockId s = get(w, pos);
    const std::string& n = nameOf(s);
    if (isCoral(n) && !coralInWater(w, pos, s)) {
        StateProps props = stateDesc(s).props;
        set(w, pos, blockState("dead_" + n, props));
    }
}

}  // namespace

namespace growth {

bool forceGrow(World& w, BlockPos pos) {
    const BlockId s = get(w, pos);
    const std::string n = nameOf(s);
    JavaRandom& r = w.random();
    if (n.find("sapling") != std::string::npos) {
        if (n == "bamboo_sapling") {
            set(w, off(pos, FaceUp), blockState("bamboo", {{"age", "0"}, {"leaves", "none"}, {"stage", "0"}}));
            return true;
        }
        growTree(w, pos, s, r);
        return nameOf(get(w, pos)) != n;
    }
    if (n == "bamboo") {
        growBamboo(w, pos, s, r, bambooBelow(w, pos));
        return true;
    }
    if (n == "sweet_berry_bush") {
        const int age = intProp(s, "age");
        if (age < 3) { set(w, pos, withInt(s, "age", 3)); return true; }
    }
    if (n == "sugar_cane" || n == "cactus") {
        const BlockId above = get(w, off(pos, FaceUp));
        if (nameOf(above) == "air") { set(w, off(pos, FaceUp), s); return true; }
    }
    return false;
}

}  // namespace growth

// ================================================================================================ containers
Container* World::container(BlockPos pos) {
    const int n = tile::containerSlots(*this, pos);
    if (n == 0) return nullptr;
    const BlockPos key = tile::isChest(stateDesc(getBlock(pos.x, pos.y, pos.z)).name) ? tile::chestPrimary(*this, pos) : pos;
    auto& e = containers_[posKey(key)];
    e.first = key;
    // Generated structure chest: roll the loot table once, before the slot vector is sized
    // (resize fills with empty stacks, so the emptiness probe must run on the virgin entry).
    if (e.second.items.empty() && e.second.burn == 0 && e.second.cook == 0) {
        static const char* kTables[] = {"chests/simple_dungeon", "chests/abandoned_mineshaft", "chests/desert_pyramid",
                                        "chests/jungle_temple", "chests/stronghold_corridor", "chests/shipwreck_treasure",
                                        "chests/underwater_ruin_small", "chests/pillager_outpost", "chests/woodland_mansion"};
        const char* table;
        if (dimension_ == Dimension::End) {
            table = "chests/end_city_treasure";  // LockableLootTileEntity: every End chest uses the city table
        } else {
            const uint64_t h = static_cast<uint64_t>(posKey(pos)) * 6364136223846793005ULL + 1442695040888963407ULL;
            table = kTables[(h >> 33) % (sizeof(kTables) / sizeof(kTables[0]))];
        }
        e.second.items = lootDrops(table, BlockId::Air, kNoItem, false, random());
    }
    if (static_cast<int>(e.second.items.size()) < n) e.second.items.resize(static_cast<size_t>(n));
    return &e.second;
}

Container* World::findContainer(BlockPos pos) {
    const BlockPos key = tile::isChest(stateDesc(getBlock(pos.x, pos.y, pos.z)).name) ? tile::chestPrimary(*this, pos) : pos;
    auto it = containers_.find(posKey(key));
    return it == containers_.end() ? nullptr : &it->second.second;
}

std::vector<ItemStack> World::takeContainer(BlockPos pos) {
    std::vector<ItemStack> out;
    const BlockPos key = tile::isChest(stateDesc(getBlock(pos.x, pos.y, pos.z)).name) ? tile::chestPrimary(*this, pos) : pos;
    auto it = containers_.find(posKey(key));
    if (it == containers_.end()) return out;
    for (const ItemStack& s : it->second.second.items)
        if (!s.empty()) out.push_back(s);
    containers_.erase(it);
    return out;
}

// ================================================================================================ World ticking
void World::scheduleFluidTick(BlockPos pos, int delay) {
    if (!fluidTickSet_.insert(posKey(pos)).second) return;
    fluidTicks_.push({time_ + delay, tickSeq_++, pos});
}

void World::scheduleBlockTick(BlockPos pos, int delay) {
    if (!blockTickSet_.insert(posKey(pos)).second) return;
    blockTicks_.push({time_ + delay, tickSeq_++, pos});
}

void World::tick(int pcx, int pcz, int radius, int skyDarken) {
    ++time_;
    redstone::tick(*this);
    skyDarken_ = skyDarken;

    // edits since the last tick: fluids next to them start flowing, lava meets water, coral checks its water
    if (!changes_.empty()) {
        std::vector<BlockPos> changed;
        changed.swap(changes_);
        std::unordered_set<int64_t> done;
        for (const BlockPos& c : changed)
            for (int f = -1; f < 6; ++f) {
                const BlockPos p = f < 0 ? c : off(c, f);
                if (p.y < 0 || p.y >= kChunkHeight || !done.insert(posKey(p)).second) continue;
                onChanged(*this, p);
            }
    }

    // TickList.tick: due ticks in order (block ticks, then fluid ticks), at most 65536 each
    auto run = [&](TickQueue& q, std::unordered_set<int64_t>& pending, bool fluid) {
        std::vector<PendingTick> due;
        while (!q.empty() && q.top().time <= time_ && due.size() < 65536) {
            due.push_back(q.top());
            q.pop();
        }
        for (const PendingTick& t : due) pending.erase(posKey(t.pos));
        for (const PendingTick& t : due) {
            if (!getChunk(t.pos.x >> 4, t.pos.z >> 4)) continue;
            if (fluid) fluidTick(*this, t.pos, random_);
            else scheduledBlockTick(*this, t.pos);
        }
    };
    run(blockTicks_, blockTickSet_, false);

    // furnaces (AbstractFurnaceTileEntity.tick), and dropping inventories of blocks that are gone
    for (auto it = containers_.begin(); it != containers_.end();) {
        const BlockPos p = it->second.first;
        if (!getChunk(p.x >> 4, p.z >> 4)) { ++it; continue; }
        const BlockId s = getBlock(p.x, p.y, p.z);
        const std::string& n = stateDesc(s).name;
        if (containerSize(n) == 0) { it = containers_.erase(it); continue; }
        if (n == "brewing_stand") brewingTick(it->second.second);
        else if (containerSize(n) == 3 && n != "anvil" && n != "chipped_anvil" && n != "damaged_anvil" && n != "grindstone") {
            const bool lit = furnaceTick(it->second.second, n);
            if ((propertyOf(s, "lit") == "true") != lit) setBlock(p.x, p.y, p.z, withProperty(s, "lit", lit ? "true" : "false"));
        }
        ++it;
    }
    run(fluidTicks_, fluidTickSet_, true);

    // random ticks (ServerWorld.tickChunk): 3 per non-empty 16^3 section
    static uint32_t lcg = 0x5DEECE6u;
    std::vector<Chunk*> ticking;
    for (auto& [cp, chunk] : chunks_) {
        const int dx = cp.x - pcx, dz = cp.z - pcz;
        if (chunk->status != Chunk::Status::Decorated || dx * dx + dz * dz > radius * radius + radius) continue;
        ticking.push_back(chunk.get());
    }
    for (Chunk* chunk : ticking) {
        for (int sec = 0; sec < kSectionCount; ++sec) {
            if (chunk->sectionEmpty(sec)) continue;
            for (int k = 0; k < 3; ++k) {
                lcg = lcg * 3u + 1013904223u;
                const uint32_t j = lcg >> 2;
                const int x = static_cast<int>(j & 15), z = static_cast<int>((j >> 8) & 15), y = static_cast<int>((j >> 16) & 15) + sec * 16;
                const BlockId s = chunk->get(x, y, z);
                if (!blockInfo(s).ticksRandomly) continue;
                randomTick(*this, {chunk->pos.x * 16 + x, y, chunk->pos.z * 16 + z}, s, random_);
            }
        }
    }
}

}  // namespace mc
