#include "world/gen/Features.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/JavaRandom.hpp"
#include "core/MathHelper.hpp"
#include "world/Biome.hpp"
#include "world/Template.hpp"
#include "world/World.hpp"
#include "world/gen/Noise.hpp"
#include "world/gen/Structures.hpp"

namespace mc::gen {

namespace {

// ============================================================================ definitions
enum class Stage : uint8_t {
    RawGeneration, LocalModifications, UndergroundStructures, SurfaceStructures, UndergroundOres, UndergroundDecoration,
    VegetalDecoration, TopLayerModification
};

enum class Feat : uint8_t {
    None,  // unported (structures, dungeons, fossils, ...): occupies its index but does nothing
    Ore, Disk, Lake, Spring, ForestRock, Grass, TaigaGrass, JungleGrass, DeadBush, Bush, Cactus, Reed, Pumpkin, Melon,
    Waterlily, FlowerDefault, FlowerPlains, FlowerSwamp, FlowerForest, FlowerGeneralForest, DoublePlant, ReplaceBlock,
    FreezeTopLayer, Seagrass, Kelp, IceSpike, IcePatch, BlueIce, Iceberg, HugeBrownMushroom, HugeRedMushroom,
    TreeNormal, TreeFancy, TreeBirch, TreeSuperBirch, TreeSpruce, TreePine, TreeMegaSpruce, TreeMegaPine, TreeSavanna,
    TreeJungle, TreeJungleBush, TreeMegaJungle, TreeSwamp, TreeDarkOak,
    Structure,  // a structure slot (count = StructureType): generates the starts referencing this chunk
    Fossil, BlockPile, Bamboo, SweetBerryBush, CoralTree, CoralClaw, CoralMushroom, SeaPickle, DesertWell, Dungeon,
    SimpleRandom,    // SIMPLE_RANDOM_SELECTOR: one entry picked uniformly
    Selector,        // RANDOM_SELECTOR: first entry whose chance roll succeeds, else the fallback
    RandomRandom,    // RANDOM_RANDOM_SELECTOR
    Boolean          // RANDOM_BOOLEAN_SELECTOR
};

enum class Place : uint8_t {
    Nope, CountHeightmap, CountTopSolid, CountHeightmap32, CountHeightmapDouble, CountHeight64, NoiseHeightmap32,
    NoiseHeightmapDouble, ChanceHeightmap, ChanceHeightmapDouble, ChancePassthrough, ChanceTopSolidHeightmap,
    CountExtraHeightmap, CountRange, CountBiasedRange, CountVeryBiasedRange, RandomCountRange, ChanceRange,
    CountChanceHeightmap, CountChanceHeightmapDouble, CountDepthAverage, TopSolidHeightmap, TopSolidHeightmapRange,
    TopSolidHeightmapNoiseBiased, CarvingMask, ForestRock, EmeraldOre, LavaLake, WaterLake, Dungeons, DarkOakTree, Iceberg
};

struct Cf;
using CfP = std::shared_ptr<const Cf>;

struct Cf {
    Feat kind = Feat::None;
    BlockId block = BlockId::Air;          // state / ore / flower variant
    BlockId block2 = BlockId::Air;         // replace target
    std::vector<BlockId> targets;          // disk targets
    int size = 0, radius = 0, ySize = 0, count = 0;
    double prob = 0.0;
    std::vector<std::pair<float, CfP>> chances;  // Selector
    CfP fallback;                                // Selector
    std::vector<CfP> list;                       // RandomRandom
    CfP onTrue, onFalse;                         // Boolean
    int plantIndex = 0;                          // DoublePlant: which double plant
};

struct Pp {
    int count = 0;
    int a = 0, b = 0, c = 0;     // CountRange: bottom, topOffset, maximum | DepthAverage: baseline, spread | min,max
    int chance = 0;
    float chanceF = 0.0f, extraChance = 0.0f;
    int extraCount = 0;
    double noiseLevel = 0, noiseFactor = 0, noiseOffset = 0;
    int below = 0, above = 0;
    int ratio = 0;
    Hm hm = Hm::OceanFloorWg;
};

struct Entry {
    Stage stage;
    CfP feature;
    Place place;
    Pp pp;
};

// Block ids resolved from the registry.
struct Bl {
    BlockId air = BlockId::Air, stone, granite, diorite, andesite, dirt, coarse, podzol, grass, snowyGrass, sand, redSand, gravel,
        clay, water, lava, ice, packedIce, blueIce, snowLayer, mossy, emerald, infested, cactus, sugarCane, lilyPad, pumpkin, melon,
        deadBush, fern, tallGrass, dandelion, poppy, blueOrchid, allium, azure, redTulip, orangeTulip, whiteTulip, pinkTulip, oxeye,
        cornflower, lily, brownMushroom, redMushroom, seagrass, tallSeagrass, tallSeagrassTop, kelp, kelpPlant, mycelium, snowBlock;
    BlockId dbl[6][2];  // tall_grass, large_fern, lilac, rose_bush, peony, sunflower
    BlockId oakLogX, oakLogZ, brownCap[64], redCap[64], mushroomStem, darkOakLog, darkOakLeaves, vineE, vineW, vineN, vineS, acaciaLog, acaciaLeaves, jungleLog, jungleLeaves, spruceLog, spruceLeaves;
    std::array<bool, kMaxBlockIds> terracotta{}, logs{}, saplings{}, vines{}, tallPlants{};
    // Blocks that only exist with the pack's JSON models; Air when missing (the feature then does nothing).
    BlockId bamboo, bambooSmall, bambooLarge, bambooTop, berryBush, sandstone, sandstoneSlab, cobble, spawner, chest;
    BlockId coralBlock[5], coral[10], wallFan[5][4], seaPickle[4];  // coral: 5 plants then 5 fans; wallFan: N, E, S, W
    std::array<bool, kMaxBlockIds> corals{};
};

Bl makeBl() {
    Bl b;
    auto f = [](const char* k) { return findBlock(k); };
    b.stone = f("stone"); b.granite = f("granite"); b.diorite = f("diorite"); b.andesite = f("andesite"); b.dirt = f("dirt");
    b.coarse = f("coarse_dirt"); b.podzol = f("podzol"); b.grass = f("grass_block"); b.snowyGrass = f("snowy_grass_block");
    b.sand = f("sand"); b.redSand = f("red_sand"); b.gravel = f("gravel"); b.clay = f("clay"); b.water = f("water");
    b.lava = f("lava"); b.ice = f("ice"); b.packedIce = f("packed_ice"); b.blueIce = f("blue_ice"); b.snowLayer = f("snow_layer");
    b.mossy = f("mossy_cobblestone"); b.emerald = f("emerald_ore"); b.infested = f("infested_stone"); b.cactus = f("cactus");
    b.sugarCane = f("sugar_cane"); b.lilyPad = f("lily_pad"); b.pumpkin = f("pumpkin"); b.melon = f("melon");
    b.deadBush = f("dead_bush"); b.fern = f("fern"); b.tallGrass = f("grass"); b.dandelion = f("dandelion"); b.poppy = f("poppy");
    b.blueOrchid = f("blue_orchid"); b.allium = f("allium"); b.azure = f("azure_bluet"); b.redTulip = f("red_tulip");
    b.orangeTulip = f("orange_tulip"); b.whiteTulip = f("white_tulip"); b.pinkTulip = f("pink_tulip"); b.oxeye = f("oxeye_daisy");
    b.cornflower = f("cornflower"); b.lily = f("lily_of_the_valley"); b.brownMushroom = f("brown_mushroom");
    b.redMushroom = f("red_mushroom"); b.seagrass = f("seagrass"); b.tallSeagrass = f("tall_seagrass");
    b.tallSeagrassTop = f("tall_seagrass_upper"); b.kelp = f("kelp"); b.kelpPlant = f("kelp_plant"); b.mycelium = f("mycelium");
    b.snowBlock = f("snow_block");
    const char* names[6] = {"tall_grass", "large_fern", "lilac", "rose_bush", "peony", "sunflower"};
    for (int i = 0; i < 6; ++i) {
        b.dbl[i][0] = f(names[i]);
        b.dbl[i][1] = f((std::string(names[i]) + "_upper").c_str());
    }
    for (const char* d : {"white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray", "light_gray", "cyan",
                          "purple", "blue", "brown", "green", "red", "black"})
        b.terracotta[static_cast<int>(f((std::string(d) + "_terracotta").c_str()))] = true;
    b.terracotta[static_cast<int>(f("terracotta"))] = true;
    b.vineE = f("vine_east"); b.vineW = f("vine_west"); b.vineN = f("vine_north"); b.vineS = f("vine_south");
    b.oakLogX = f("oak_log_x"); b.oakLogZ = f("oak_log_z"); b.mushroomStem = f("mushroom_stem");
    for (int m = 0; m < 64; ++m) {
        b.brownCap[m] = f(("brown_mushroom_block_" + std::to_string(m)).c_str());
        b.redCap[m] = f(("red_mushroom_block_" + std::to_string(m)).c_str());
    }
    b.darkOakLog = f("dark_oak_log"); b.darkOakLeaves = f("dark_oak_leaves");
    b.acaciaLog = f("acacia_log"); b.acaciaLeaves = f("acacia_leaves"); b.jungleLog = f("jungle_log");
    b.jungleLeaves = f("jungle_leaves"); b.spruceLog = BlockId::SpruceLog; b.spruceLeaves = BlockId::SpruceLeaves;
    for (int i = 1; i < blockCount(); ++i) {
        const std::string n = blockInfo(i).name;
        auto ends = [&](const char* suf) { const size_t l = std::strlen(suf); return n.size() >= l && n.compare(n.size() - l, l, suf) == 0; };
        const std::string& vn = stateDesc(static_cast<BlockId>(i)).name;  // vanilla block name of every state
        auto vends = [&](const char* suf) { const size_t l = std::strlen(suf); return vn.size() >= l && vn.compare(vn.size() - l, l, suf) == 0; };
        (void)ends;
        if (vends("_log") || vends("_wood")) b.logs[i] = true;  // BlockTags.LOGS
        if (vends("_sapling")) b.saplings[i] = true;
        if (vn == "vine") b.vines[i] = true;
    }
    auto opt = [](const std::string& k) { const BlockId id = findBlock(k); return id == BlockId::Stone ? BlockId::Air : id; };
    // BambooFeature states: stalk (age 1), small / large leaves, and the large-leaved top (stage 1)
    b.bamboo = blockState("bamboo", {{"age", "1"}, {"leaves", "none"}, {"stage", "0"}});
    b.bambooSmall = blockState("bamboo", {{"age", "1"}, {"leaves", "small"}, {"stage", "0"}});
    b.bambooLarge = blockState("bamboo", {{"age", "1"}, {"leaves", "large"}, {"stage", "0"}});
    b.bambooTop = blockState("bamboo", {{"age", "1"}, {"leaves", "large"}, {"stage", "1"}});
    b.berryBush = opt("sweet_berry_bush"); b.sandstone = BlockId::Sandstone; b.sandstoneSlab = opt("sandstone_slab");
    b.cobble = BlockId::Cobblestone; b.spawner = opt("spawner"); b.chest = opt("chest");
    const char* coralNames[5] = {"tube", "brain", "bubble", "fire", "horn"};
    const char* dirs[4] = {"north", "east", "south", "west"};
    for (int i = 0; i < 5; ++i) {
        const std::string k = coralNames[i];
        b.coralBlock[i] = opt(k + "_coral_block");
        b.coral[i] = opt(k + "_coral");
        b.coral[5 + i] = opt(k + "_coral_fan");
        for (int d = 0; d < 4; ++d) b.wallFan[i][d] = opt(k + "_coral_wall_fan_" + dirs[d]);
    }
    for (int i = 0; i < 10; ++i) b.corals[static_cast<int>(b.coral[i])] = true;
    b.corals[0] = false;
    for (int n = 0; n < 4; ++n) b.seaPickle[n] = opt(n == 0 ? "sea_pickle" : "sea_pickle_" + std::to_string(n + 1));
    for (BlockId t : {b.tallGrass, b.fern, b.deadBush}) b.tallPlants[static_cast<int>(t)] = true;
    for (int i = 0; i < 6; ++i) { b.tallPlants[static_cast<int>(b.dbl[i][0])] = true; b.tallPlants[static_cast<int>(b.dbl[i][1])] = true; }
    return b;
}

// ============================================================================ world helpers
struct Ctx {
    World& w;
    JavaRandom& rng;
    const Bl& b;
    JavaRandom worldRandom{0};  // stands in for IWorld.getRandom() (used by pumpkin variants)
};

PerlinNoise& infoNoise() {
    static PerlinNoise n = [] { JavaRandom r(2345); return PerlinNoise(r, 1); }();  // Biome.INFO_NOISE
    return n;
}
PerlinNoise& temperatureNoise() {
    static PerlinNoise n = [] { JavaRandom r(1234); return PerlinNoise(r, 1); }();  // Biome.TEMPERATURE_NOISE
    return n;
}

// Biome.func_225486_c
float temperatureAt(const World& w, int x, int y, int z) {
    const float base = biomeInfo(w.getBiome(x, z)).temperature;
    if (y > 64) {
        const float f = static_cast<float>(temperatureNoise().getValue(static_cast<float>(x) / 8.0f, static_cast<float>(z) / 8.0f, false) * 4.0);
        return base - (f + static_cast<float>(y) - 64.0f) * 0.05f / 30.0f;
    }
    return base;
}

bool isAirAt(const Ctx& c, int x, int y, int z) { return c.w.getBlock(x, y, z) == BlockId::Air; }
bool isLeaves(BlockId id) {
    const BlockInfo& i = blockInfo(id);
    return i.shape == RenderShape::Cube && !i.cullSame && i.lightOpacity == 1 && !i.opaque;
}
bool isRock(const Bl& b, BlockId id) { return id == b.stone || id == b.granite || id == b.diorite || id == b.andesite; }
bool isDirt(const Bl& b, BlockId id) { return id == b.dirt || id == b.coarse || id == b.podzol; }
bool isFluid(BlockId id) { return blockInfo(id).shape == RenderShape::Liquid; }
bool isMaterialSolid(BlockId id) {
    const BlockInfo& i = blockInfo(id);
    return i.collidable && !isLeaves(id);
}
bool isReplaceable(const Bl& b, BlockId id) {
    if (id == BlockId::Air || id == b.water || id == b.lava || id == b.snowLayer || id == b.tallGrass || id == b.fern ||
        id == b.deadBush || id == b.seagrass || id == b.tallSeagrass || id == b.tallSeagrassTop)
        return true;
    return false;
}
bool solidTop(const Ctx& c, int x, int y, int z) {
    const BlockInfo& i = blockInfo(c.w.getBlock(x, y, z));
    return i.collidable && i.shape == RenderShape::Cube;
}

// BushBlock.isValidGround
bool plantGround(const Bl& b, BlockId id) {
    return id == b.grass || id == b.dirt || id == b.coarse || id == b.podzol || id == b.snowyGrass;
}
bool deadBushGround(const Bl& b, BlockId id) {
    return id == b.sand || id == b.redSand || b.terracotta[static_cast<int>(id)] || id == b.dirt || id == b.coarse || id == b.podzol;
}
bool validPlant(const Ctx& c, BlockId plant, int x, int y, int z) {
    const Bl& b = c.b;
    const BlockId below = c.w.getBlock(x, y - 1, z);
    if (plant == b.deadBush) return deadBushGround(b, below);
    if (plant == b.brownMushroom || plant == b.redMushroom) return below == b.mycelium || below == b.podzol || solidTop(c, x, y - 1, z);
    if (plant == b.cactus) {
        for (int f = 2; f < 6; ++f) {
            const BlockId n = c.w.getBlock(x + kFaceDx[f], y, z + kFaceDz[f]);
            if (isMaterialSolid(n) || n == b.lava) return false;
        }
        return below == b.cactus || below == b.sand || below == b.redSand;
    }
    if (plant == b.sugarCane) {
        if (below == b.sugarCane) return true;
        if (!(plantGround(b, below) || below == b.sand || below == b.redSand)) return false;
        for (int f = 2; f < 6; ++f)
            if (c.w.getBlock(x + kFaceDx[f], y - 1, z + kFaceDz[f]) == b.water) return true;
        return false;
    }
    if (plant == b.lilyPad) return below == b.water && isAirAt(c, x, y + 1, z);
    return plantGround(b, below);
}

// ============================================================================ trees
// Exact ports of AbstractTreeFeature / TreeFeature / BirchTreeFeature / SwampTreeFeature / SavannaTreeFeature /
// TallTaigaTreeFeature / PointyTaigaTreeFeature. Fancy oak, jungle, mega and dark oak trees are still stand-ins.
struct TreeBlocks { BlockId log, leaf; };

bool isLeafAt(const Ctx& c, int x, int y, int z) { return isLeaves(c.w.getBlock(x, y, z)); }
bool airOrLeaves(const Ctx& c, int x, int y, int z) { const BlockId b = c.w.getBlock(x, y, z); return b == BlockId::Air || isLeaves(b); }
bool tallPlantAt(const Ctx& c, int x, int y, int z) { return c.b.tallPlants[static_cast<int>(c.w.getBlock(x, y, z))]; }
bool isDirtBlock(const Bl& b, BlockId id) { return id == b.dirt || id == b.coarse || id == b.podzol; }
bool dirtOrGrass(const Bl& b, BlockId id) { return isDirtBlock(b, id) || id == b.grass || id == b.snowyGrass; }

// AbstractTreeFeature.func_214587_a: cells a trunk/leaf volume may overlap
bool canGrowInto(const Ctx& c, int x, int y, int z) {
    const Bl& b = c.b;
    const BlockId id = c.w.getBlock(x, y, z);
    return id == BlockId::Air || isLeaves(id) || id == b.grass || id == b.snowyGrass || isDirtBlock(b, id) ||
           b.logs[static_cast<int>(id)] || b.saplings[static_cast<int>(id)] || b.vines[static_cast<int>(id)];
}

void setDirtBelow(Ctx& c, int x, int y, int z) {  // func_214584_a
    if (!isDirtBlock(c.b, c.w.getBlock(x, y, z))) c.w.setBlock(x, y, z, c.b.dirt);
}

// Shared "can the volume be used" scan used by TreeFeature, BirchTreeFeature and the savanna tree.
bool volumeFree(const Ctx& c, BlockPos p, int h) {
    for (int j = p.y; j <= p.y + 1 + h; ++j) {
        int k = 1;
        if (j == p.y) k = 0;
        if (j >= p.y + 1 + h - 2) k = 2;
        for (int l = p.x - k; l <= p.x + k; ++l)
            for (int m = p.z - k; m <= p.z + k; ++m) {
                if (j < 0 || j >= 256) return false;
                if (!canGrowInto(c, l, j, m)) return false;
            }
    }
    return true;
}

void addVine(Ctx& c, int x, int y, int z, BlockId vine) {
    c.w.setBlock(x, y, z, vine);
    int i = 4;
    for (int yy = y - 1; isAirAt(c, x, yy, z) && i > 0; --i, --yy) c.w.setBlock(x, yy, z, vine);
}

bool treeOak(Ctx& c, BlockPos p, TreeBlocks tb, int minHeight, bool vines, int heightRange = 3) {
    JavaRandom& r = c.rng;
    World& w = c.w;
    const int i = minHeight + r.nextInt(heightRange);
    if (!(p.y >= 1 && p.y + i + 1 <= 256)) return false;
    if (!volumeFree(c, p, i)) return false;
    if (!(dirtOrGrass(c.b, w.getBlock(p.x, p.y - 1, p.z)) && p.y < 256 - i - 1)) return false;
    setDirtBelow(c, p.x, p.y - 1, p.z);
    for (int yy = p.y - 3 + i; yy <= p.y + i; ++yy) {
        const int l3 = yy - (p.y + i);
        const int j4 = 1 - l3 / 2;
        for (int x = p.x - j4; x <= p.x + j4; ++x) {
            const int k1 = x - p.x;
            for (int z = p.z - j4; z <= p.z + j4; ++z) {
                const int i2 = z - p.z;
                if (std::abs(k1) != j4 || std::abs(i2) != j4 || (r.nextInt(2) != 0 && l3 != 0)) {
                    if (airOrLeaves(c, x, yy, z) || tallPlantAt(c, x, yy, z)) w.setBlock(x, yy, z, tb.leaf);
                }
            }
        }
    }
    for (int i3 = 0; i3 < i; ++i3) {
        if (airOrLeaves(c, p.x, p.y + i3, p.z) || tallPlantAt(c, p.x, p.y + i3, p.z)) {
            w.setBlock(p.x, p.y + i3, p.z, tb.log);
            if (vines && i3 > 0) {
                if (r.nextInt(3) > 0 && isAirAt(c, p.x - 1, p.y + i3, p.z)) addVine(c, p.x - 1, p.y + i3, p.z, c.b.vineE);
                if (r.nextInt(3) > 0 && isAirAt(c, p.x + 1, p.y + i3, p.z)) addVine(c, p.x + 1, p.y + i3, p.z, c.b.vineW);
                if (r.nextInt(3) > 0 && isAirAt(c, p.x, p.y + i3, p.z - 1)) addVine(c, p.x, p.y + i3, p.z - 1, c.b.vineS);
                if (r.nextInt(3) > 0 && isAirAt(c, p.x, p.y + i3, p.z + 1)) addVine(c, p.x, p.y + i3, p.z + 1, c.b.vineN);
            }
        }
    }
    if (vines) {  // leaf vines + cocoa (cocoa blocks are not implemented, their RNG draws are kept)
        for (int j3 = p.y - 3 + i; j3 <= p.y + i; ++j3) {
            const int i4 = j3 - (p.y + i);
            const int k4 = 2 - i4 / 2;
            for (int x = p.x - k4; x <= p.x + k4; ++x)
                for (int z = p.z - k4; z <= p.z + k4; ++z)
                    if (isLeafAt(c, x, j3, z)) {
                        if (r.nextInt(4) == 0 && isAirAt(c, x - 1, j3, z)) addVine(c, x - 1, j3, z, c.b.vineE);
                        if (r.nextInt(4) == 0 && isAirAt(c, x + 1, j3, z)) addVine(c, x + 1, j3, z, c.b.vineW);
                        if (r.nextInt(4) == 0 && isAirAt(c, x, j3, z - 1)) addVine(c, x, j3, z - 1, c.b.vineS);
                        if (r.nextInt(4) == 0 && isAirAt(c, x, j3, z + 1)) addVine(c, x, j3, z + 1, c.b.vineN);
                    }
        }
        if (r.nextInt(5) == 0 && i > 5)
            for (int k3 = 0; k3 < 2; ++k3)
                for (int d = 0; d < 4; ++d)
                    if (r.nextInt(4 - k3) == 0) r.nextInt(3);
    }
    return true;
}

bool treeBirch(Ctx& c, BlockPos p, bool tall) {
    JavaRandom& r = c.rng;
    World& w = c.w;
    int i = r.nextInt(3) + 5;
    if (tall) i += r.nextInt(7);
    if (!(p.y >= 1 && p.y + i + 1 <= 256)) return false;
    if (!volumeFree(c, p, i)) return false;
    if (!(dirtOrGrass(c.b, w.getBlock(p.x, p.y - 1, p.z)) && p.y < 256 - i - 1)) return false;
    setDirtBelow(c, p.x, p.y - 1, p.z);
    for (int yy = p.y - 3 + i; yy <= p.y + i; ++yy) {
        const int j2 = yy - (p.y + i);
        const int k2 = 1 - j2 / 2;
        for (int x = p.x - k2; x <= p.x + k2; ++x)
            for (int z = p.z - k2; z <= p.z + k2; ++z)
                if (std::abs(x - p.x) != k2 || std::abs(z - p.z) != k2 || (r.nextInt(2) != 0 && j2 != 0))
                    if (airOrLeaves(c, x, yy, z)) w.setBlock(x, yy, z, BlockId::BirchLeaves);
    }
    for (int i2 = 0; i2 < i; ++i2)
        if (airOrLeaves(c, p.x, p.y + i2, p.z)) w.setBlock(p.x, p.y + i2, p.z, BlockId::BirchLog);
    return true;
}

bool treeSwamp(Ctx& c, BlockPos p) {
    JavaRandom& r = c.rng;
    World& w = c.w;
    const int i = r.nextInt(4) + 5;
    p.y = w.getHeight(Hm::OceanFloor, p.x, p.z);
    if (!(p.y >= 1 && p.y + i + 1 <= 256)) return false;
    for (int j = p.y; j <= p.y + 1 + i; ++j) {
        int k = 1;
        if (j == p.y) k = 0;
        if (j >= p.y + 1 + i - 2) k = 3;
        for (int l = p.x - k; l <= p.x + k; ++l)
            for (int m = p.z - k; m <= p.z + k; ++m) {
                if (j < 0 || j >= 256) return false;
                if (!airOrLeaves(c, l, j, m)) {
                    if (w.getBlock(l, j, m) == c.b.water) { if (j > p.y) return false; }
                    else return false;
                }
            }
    }
    if (!(dirtOrGrass(c.b, w.getBlock(p.x, p.y - 1, p.z)) && p.y < 256 - i - 1)) return false;
    setDirtBelow(c, p.x, p.y - 1, p.z);
    for (int l1 = p.y - 3 + i; l1 <= p.y + i; ++l1) {
        const int k2 = l1 - (p.y + i);
        const int i3 = 2 - k2 / 2;
        for (int x = p.x - i3; x <= p.x + i3; ++x) {
            const int l3 = x - p.x;
            for (int z = p.z - i3; z <= p.z + i3; ++z) {
                const int k1 = z - p.z;
                if (std::abs(l3) != i3 || std::abs(k1) != i3 || (r.nextInt(2) != 0 && k2 != 0))
                    if (airOrLeaves(c, x, l1, z) || tallPlantAt(c, x, l1, z)) w.setBlock(x, l1, z, BlockId::OakLeaves);
            }
        }
    }
    for (int i2 = 0; i2 < i; ++i2)
        if (airOrLeaves(c, p.x, p.y + i2, p.z) || w.getBlock(p.x, p.y + i2, p.z) == c.b.water) w.setBlock(p.x, p.y + i2, p.z, BlockId::OakLog);
    for (int j2 = p.y - 3 + i; j2 <= p.y + i; ++j2) {
        const int l2 = j2 - (p.y + i);
        const int j3 = 2 - l2 / 2;
        for (int x = p.x - j3; x <= p.x + j3; ++x)
            for (int z = p.z - j3; z <= p.z + j3; ++z)
                if (isLeafAt(c, x, j2, z)) {
                    if (r.nextInt(4) == 0 && isAirAt(c, x - 1, j2, z)) addVine(c, x - 1, j2, z, c.b.vineE);
                    if (r.nextInt(4) == 0 && isAirAt(c, x + 1, j2, z)) addVine(c, x + 1, j2, z, c.b.vineW);
                    if (r.nextInt(4) == 0 && isAirAt(c, x, j2, z - 1)) addVine(c, x, j2, z - 1, c.b.vineS);
                    if (r.nextInt(4) == 0 && isAirAt(c, x, j2, z + 1)) addVine(c, x, j2, z + 1, c.b.vineN);
                }
    }
    return true;
}

bool treeSavanna(Ctx& c, BlockPos p) {
    JavaRandom& r = c.rng;
    World& w = c.w;
    const int i = r.nextInt(3) + r.nextInt(3) + 5;
    if (!(p.y >= 1 && p.y + i + 1 <= 256)) return false;
    if (!volumeFree(c, p, i)) return false;
    if (!(dirtOrGrass(c.b, w.getBlock(p.x, p.y - 1, p.z)) && p.y < 256 - i - 1)) return false;
    setDirtBelow(c, p.x, p.y - 1, p.z);
    static const int dxs[4] = {0, 1, 0, -1}, dzs[4] = {-1, 0, 1, 0};  // Direction.Plane.HORIZONTAL: N, E, S, W
    const int dir = r.nextInt(4);
    const int k2 = i - r.nextInt(4) - 1;
    int l2 = 3 - r.nextInt(3);
    int x = p.x, z = p.z, top = 0;
    auto leafAt = [&](int lx, int ly, int lz) { if (airOrLeaves(c, lx, ly, lz)) w.setBlock(lx, ly, lz, c.b.acaciaLeaves); };
    for (int k1 = 0; k1 < i; ++k1) {
        const int y = p.y + k1;
        if (k1 >= k2 && l2 > 0) { x += dxs[dir]; z += dzs[dir]; --l2; }
        if (airOrLeaves(c, x, y, z)) { w.setBlock(x, y, z, c.b.acaciaLog); top = y; }
    }
    for (int a = -3; a <= 3; ++a)
        for (int b2 = -3; b2 <= 3; ++b2)
            if (std::abs(a) != 3 || std::abs(b2) != 3) leafAt(x + a, top, z + b2);
    for (int a = -1; a <= 1; ++a)
        for (int b2 = -1; b2 <= 1; ++b2) leafAt(x + a, top + 1, z + b2);
    leafAt(x + 2, top + 1, z); leafAt(x - 2, top + 1, z); leafAt(x, top + 1, z + 2); leafAt(x, top + 1, z - 2);
    x = p.x; z = p.z;
    const int dir1 = r.nextInt(4);
    if (dir1 != dir) {
        const int i4 = k2 - r.nextInt(2) - 1;
        int l4 = 1 + r.nextInt(3);
        top = 0;
        for (int i2 = i4; i2 < i && l4 > 0; --l4) {
            if (i2 >= 1) {
                const int j2 = p.y + i2;
                x += dxs[dir1]; z += dzs[dir1];
                if (airOrLeaves(c, x, j2, z)) { w.setBlock(x, j2, z, c.b.acaciaLog); top = j2; }
            }
            ++i2;
        }
        if (top > 0) {
            for (int a = -2; a <= 2; ++a)
                for (int b2 = -2; b2 <= 2; ++b2)
                    if (std::abs(a) != 2 || std::abs(b2) != 2) leafAt(x + a, top, z + b2);
            for (int a = -1; a <= 1; ++a)
                for (int b2 = -1; b2 <= 1; ++b2) leafAt(x + a, top + 1, z + b2);
        }
    }
    return true;
}

// TallTaigaTreeFeature (SPRUCE_TREE)
bool treeSpruce(Ctx& c, BlockPos p) {
    JavaRandom& r = c.rng;
    World& w = c.w;
    const int i = r.nextInt(4) + 6;
    const int j = 1 + r.nextInt(2);
    const int k = i - j;
    const int l = 2 + r.nextInt(2);
    if (!(p.y >= 1 && p.y + i + 1 <= 256)) return false;
    for (int i1 = p.y; i1 <= p.y + 1 + i; ++i1) {
        const int j1 = (i1 - p.y < j) ? 0 : l;
        for (int x = p.x - j1; x <= p.x + j1; ++x)
            for (int z = p.z - j1; z <= p.z + j1; ++z) {
                if (i1 < 0 || i1 >= 256) return false;
                if (!airOrLeaves(c, x, i1, z)) return false;
            }
    }
    if (!(dirtOrGrass(c.b, w.getBlock(p.x, p.y - 1, p.z)) && p.y < 256 - i - 1)) return false;
    setDirtBelow(c, p.x, p.y - 1, p.z);
    int i3 = r.nextInt(2), j3 = 1, k3 = 0;
    for (int l3 = 0; l3 <= k; ++l3) {
        const int y = p.y + i - l3;
        for (int x = p.x - i3; x <= p.x + i3; ++x)
            for (int z = p.z - i3; z <= p.z + i3; ++z)
                if (std::abs(x - p.x) != i3 || std::abs(z - p.z) != i3 || i3 <= 0)
                    if (airOrLeaves(c, x, y, z) || tallPlantAt(c, x, y, z)) w.setBlock(x, y, z, BlockId::SpruceLeaves);
        if (i3 >= j3) { i3 = k3; k3 = 1; ++j3; if (j3 > l) j3 = l; }
        else ++i3;
    }
    const int i4 = r.nextInt(3);
    for (int k4 = 0; k4 < i - i4; ++k4)
        if (airOrLeaves(c, p.x, p.y + k4, p.z)) w.setBlock(p.x, p.y + k4, p.z, BlockId::SpruceLog);
    return true;
}

// PointyTaigaTreeFeature (PINE_TREE)
bool treePine(Ctx& c, BlockPos p) {
    JavaRandom& r = c.rng;
    World& w = c.w;
    const int i = r.nextInt(5) + 7;
    const int j = i - r.nextInt(2) - 3;
    const int k = i - j;
    const int l = 1 + r.nextInt(k + 1);
    if (!(p.y >= 1 && p.y + i + 1 <= 256)) return false;
    for (int i1 = p.y; i1 <= p.y + 1 + i; ++i1) {
        const int j1 = (i1 - p.y < j) ? 0 : l;
        for (int x = p.x - j1; x <= p.x + j1; ++x)
            for (int z = p.z - j1; z <= p.z + j1; ++z) {
                if (i1 < 0 || i1 >= 256) return false;
                if (!canGrowInto(c, x, i1, z)) return false;
            }
    }
    if (!(dirtOrGrass(c.b, w.getBlock(p.x, p.y - 1, p.z)) && p.y < 256 - i - 1)) return false;
    setDirtBelow(c, p.x, p.y - 1, p.z);
    int j2 = 0;
    for (int k2 = p.y + i; k2 >= p.y + j; --k2) {
        for (int x = p.x - j2; x <= p.x + j2; ++x)
            for (int z = p.z - j2; z <= p.z + j2; ++z)
                if (std::abs(x - p.x) != j2 || std::abs(z - p.z) != j2 || j2 <= 0)
                    if (airOrLeaves(c, x, k2, z)) w.setBlock(x, k2, z, BlockId::SpruceLeaves);
        if (j2 >= 1 && k2 == p.y + j + 1) --j2;
        else if (j2 < l) ++j2;
    }
    for (int l2 = 0; l2 < i - 1; ++l2)
        if (airOrLeaves(c, p.x, p.y + l2, p.z)) w.setBlock(p.x, p.y + l2, p.z, BlockId::SpruceLog);
    return true;
}

// ---- BigTreeFeature (FANCY_TREE). Branch logs are upright: log axis states are not modelled yet.
struct FoliagePos { BlockPos pos; int branchBase; };

int limbGreatest(int dx, int dy, int dz) {
    const int i = std::abs(dx), j = std::abs(dy), k = std::abs(dz);
    if (k > i && k > j) return k;
    return j > i ? j : i;
}

BlockId limbLog(const Ctx& c, BlockPos a, BlockPos b) {  // BigTreeFeature.getLoxAxis
    const int i = std::abs(b.x - a.x), j = std::abs(b.z - a.z);
    const int k = std::max(i, j);
    if (k > 0) {
        if (i == k) return c.b.oakLogX;
        if (j == k) return c.b.oakLogZ;
    }
    return BlockId::OakLog;
}

int makeLimb(Ctx& c, BlockPos a, BlockPos b, bool place) {
    if (!place && a.x == b.x && a.y == b.y && a.z == b.z) return -1;
    const int dx = b.x - a.x, dy = b.y - a.y, dz = b.z - a.z;
    const int i = limbGreatest(dx, dy, dz);
    const float f = static_cast<float>(dx) / static_cast<float>(i);
    const float f1 = static_cast<float>(dy) / static_cast<float>(i);
    const float f2 = static_cast<float>(dz) / static_cast<float>(i);
    for (int j = 0; j <= i; ++j) {
        const int x = a.x + math::floorInt(static_cast<double>(0.5f + static_cast<float>(j) * f));
        const int y = a.y + math::floorInt(static_cast<double>(0.5f + static_cast<float>(j) * f1));
        const int z = a.z + math::floorInt(static_cast<double>(0.5f + static_cast<float>(j) * f2));
        if (place) c.w.setBlock(x, y, z, limbLog(c, a, b));
        else if (!canGrowInto(c, x, y, z)) return j;
    }
    return -1;
}

void crossSection(Ctx& c, BlockPos pos, float radius) {
    const int i = static_cast<int>(static_cast<double>(radius) + 0.618);
    for (int j = -i; j <= i; ++j)
        for (int k = -i; k <= i; ++k)
            if (std::pow(std::abs(j) + 0.5, 2.0) + std::pow(std::abs(k) + 0.5, 2.0) <= static_cast<double>(radius * radius))
                if (airOrLeaves(c, pos.x + j, pos.y, pos.z + k)) c.w.setBlock(pos.x + j, pos.y, pos.z + k, BlockId::OakLeaves);
}

float bigTreeShape(int height, int y) {
    if (static_cast<float>(y) < static_cast<float>(height) * 0.3f) return -1.0f;
    const float f = static_cast<float>(height) / 2.0f;
    const float f1 = f - static_cast<float>(y);
    float f2 = std::sqrt(f * f - f1 * f1);
    if (f1 == 0.0f) f2 = f;
    else if (std::fabs(f1) >= f) return 0.0f;
    return f2 * 0.5f;
}

bool treeFancy(Ctx& c, BlockPos p) {
    World& w = c.w;
    JavaRandom random(c.rng.nextLong());
    // checkLocation
    const int h0 = 5 + random.nextInt(12);
    if (!dirtOrGrass(c.b, w.getBlock(p.x, p.y - 1, p.z))) return false;
    int h;
    {
        const int i = makeLimb(c, p, {p.x, p.y + h0 - 1, p.z}, false);
        if (i == -1) h = h0;
        else if (i < 6) return false;
        else h = i;
    }
    setDirtBelow(c, p.x, p.y - 1, p.z);
    int j = static_cast<int>(static_cast<double>(h) * 0.618);
    if (j >= h) j = h - 1;
    int k = static_cast<int>(1.382 + std::pow(1.0 * static_cast<double>(h) / 13.0, 2.0));
    if (k < 1) k = 1;
    const int l = p.y + j;
    int i1 = h - 5;
    std::vector<FoliagePos> list;
    list.push_back({{p.x, p.y + i1, p.z}, l});
    for (; i1 >= 0; --i1) {
        const float f = bigTreeShape(h, i1);
        if (f < 0.0f) continue;
        for (int j1 = 0; j1 < k; ++j1) {
            const double d2 = 1.0 * static_cast<double>(f) * (static_cast<double>(random.nextFloat()) + 0.328);
            const double d3 = static_cast<double>(random.nextFloat() * 2.0f) * math::kPi;
            const double d4 = d2 * std::sin(d3) + 0.5;
            const double d5 = d2 * std::cos(d3) + 0.5;
            const BlockPos bp{math::floorInt(p.x + d4), math::floorInt(p.y + static_cast<double>(i1 - 1)), math::floorInt(p.z + d5)};
            const BlockPos bp1{bp.x, bp.y + 5, bp.z};
            if (makeLimb(c, bp, bp1, false) == -1) {
                const int k1 = p.x - bp.x, l1 = p.z - bp.z;
                const double d6 = static_cast<double>(bp.y) - std::sqrt(static_cast<double>(k1 * k1 + l1 * l1)) * 0.381;
                const int i2 = d6 > static_cast<double>(l) ? l : static_cast<int>(d6);
                const BlockPos bp2{p.x, i2, p.z};
                if (makeLimb(c, bp2, bp, false) == -1) list.push_back({bp, bp2.y});
            }
        }
    }
    auto trim = [&](int height, int y) { return static_cast<double>(y) >= static_cast<double>(height) * 0.2; };
    for (const FoliagePos& fp : list)  // makeFoliage
        if (trim(h, fp.branchBase - p.y))
            for (int n = 0; n < 5; ++n) {
                const float r = (n >= 0 && n < 5) ? (n != 0 && n != 4 ? 3.0f : 2.0f) : -1.0f;
                crossSection(c, {fp.pos.x, fp.pos.y + n, fp.pos.z}, r);
            }
    makeLimb(c, p, {p.x, p.y + j, p.z}, true);  // makeTrunk
    for (const FoliagePos& fp : list) {         // makeBranches
        const BlockPos base{p.x, fp.branchBase, p.z};
        if (!(base.x == fp.pos.x && base.y == fp.pos.y && base.z == fp.pos.z) && trim(h, fp.branchBase - p.y)) makeLimb(c, base, fp.pos, true);
    }
    return true;
}

// ---- ShrubFeature (JUNGLE_GROUND_BUSH)
bool treeJungleBush(Ctx& c, BlockPos p) {
    World& w = c.w;
    p.y = w.getHeight(Hm::MotionBlockingNoLeaves, p.x, p.z) - 1;
    if (dirtOrGrass(c.b, w.getBlock(p.x, p.y, p.z))) {
        p.y += 1;
        w.setBlock(p.x, p.y, p.z, c.b.jungleLog);
        for (int i = p.y; i <= p.y + 2; ++i) {
            const int k = 2 - (i - p.y);
            for (int x = p.x - k; x <= p.x + k; ++x)
                for (int z = p.z - k; z <= p.z + k; ++z)
                    if (std::abs(x - p.x) != k || std::abs(z - p.z) != k || c.rng.nextInt(2) != 0)
                        if (airOrLeaves(c, x, i, z)) w.setBlock(x, i, z, BlockId::OakLeaves);
        }
    }
    return true;
}

// ---- HugeTreesFeature helpers + MegaPineTree / MegaJungleFeature
bool hugeSpace(Ctx& c, BlockPos p, int height) {
    if (!(p.y >= 1 && p.y + height + 1 <= 256)) return false;
    for (int i = 0; i <= 1 + height; ++i) {
        const int j = i == 0 ? 1 : 2;
        for (int k = -j; k <= j; ++k)
            for (int l = -j; l <= j; ++l)
                if (p.y + i < 0 || p.y + i >= 256 || !canGrowInto(c, p.x + k, p.y + i, p.z + l)) return false;
    }
    return true;
}
bool hugeGround(Ctx& c, BlockPos p) {
    const BlockPos b{p.x, p.y - 1, p.z};
    if (dirtOrGrass(c.b, c.w.getBlock(b.x, b.y, b.z)) && p.y >= 2) {
        setDirtBelow(c, b.x, b.y, b.z); setDirtBelow(c, b.x + 1, b.y, b.z);
        setDirtBelow(c, b.x, b.y, b.z + 1); setDirtBelow(c, b.x + 1, b.y, b.z + 1);
        return true;
    }
    return false;
}
void hugeLeavesDisk(Ctx& c, BlockPos p, int radius, BlockId leaf) {  // func_222839_a
    const int i = radius * radius;
    for (int j = -radius; j <= radius + 1; ++j)
        for (int k = -radius; k <= radius + 1; ++k) {
            const int l = std::min(std::abs(j), std::abs(j - 1)), i1 = std::min(std::abs(k), std::abs(k - 1));
            if (l + i1 < 7 && l * l + i1 * i1 <= i && airOrLeaves(c, p.x + j, p.y, p.z + k)) c.w.setBlock(p.x + j, p.y, p.z + k, leaf);
        }
}
void hugeLeavesCircle(Ctx& c, BlockPos p, int radius, BlockId leaf) {  // func_222838_b
    const int i = radius * radius;
    for (int j = -radius; j <= radius; ++j)
        for (int k = -radius; k <= radius; ++k)
            if (j * j + k * k <= i && airOrLeaves(c, p.x + j, p.y, p.z + k)) c.w.setBlock(p.x + j, p.y, p.z + k, leaf);
}

void podzolAt(Ctx& c, int x, int y, int z) {
    for (int i = 2; i >= -3; --i) {
        const int yy = y + i;
        if (dirtOrGrass(c.b, c.w.getBlock(x, yy, z))) { c.w.setBlock(x, yy, z, c.b.podzol); break; }
        if (!isAirAt(c, x, yy, z) && i < 0) break;
    }
}
void podzolCircle(Ctx& c, int cx, int y, int cz) {
    for (int i = -2; i <= 2; ++i)
        for (int j = -2; j <= 2; ++j)
            if (std::abs(i) != 2 || std::abs(j) != 2) podzolAt(c, cx + i, y, cz + j);
}

bool treeMegaPine(Ctx& c, BlockPos p, bool useBaseHeight) {
    JavaRandom& r = c.rng;
    const int baseHeight = 13, extra = 15;
    int i = r.nextInt(3) + baseHeight;
    i += r.nextInt(extra);
    if (!hugeSpace(c, p, i) || !hugeGround(c, p)) return false;
    {   // func_214596_a: conical canopy
        const int top = p.y + i;
        const int n = r.nextInt(5) + (useBaseHeight ? baseHeight : 3);
        int jj = 0;
        for (int k = top - n; k <= top; ++k) {
            const int l = top - k;
            const int i1 = 0 + math::floorInt(static_cast<double>(static_cast<float>(l) / static_cast<float>(n) * 3.5f));
            hugeLeavesDisk(c, {p.x, k, p.z}, i1 + (l > 0 && i1 == jj && (k & 1) == 0 ? 1 : 0), BlockId::SpruceLeaves);
            jj = i1;
        }
    }
    for (int j = 0; j < i; ++j) {
        if (airOrLeaves(c, p.x, p.y + j, p.z)) c.w.setBlock(p.x, p.y + j, p.z, BlockId::SpruceLog);
        if (j < i - 1) {
            if (airOrLeaves(c, p.x + 1, p.y + j, p.z)) c.w.setBlock(p.x + 1, p.y + j, p.z, BlockId::SpruceLog);
            if (airOrLeaves(c, p.x + 1, p.y + j, p.z + 1)) c.w.setBlock(p.x + 1, p.y + j, p.z + 1, BlockId::SpruceLog);
            if (airOrLeaves(c, p.x, p.y + j, p.z + 1)) c.w.setBlock(p.x, p.y + j, p.z + 1, BlockId::SpruceLog);
        }
    }
    podzolCircle(c, p.x - 1, p.y, p.z - 1);
    podzolCircle(c, p.x + 2, p.y, p.z - 1);
    podzolCircle(c, p.x - 1, p.y, p.z + 2);
    podzolCircle(c, p.x + 2, p.y, p.z + 2);
    for (int n = 0; n < 5; ++n) {
        const int j = r.nextInt(64), k = j % 8, l = j / 8;
        if (k == 0 || k == 7 || l == 0 || l == 7) podzolCircle(c, p.x - 3 + k, p.y, p.z - 3 + l);
    }
    return true;
}

bool treeMegaJungle(Ctx& c, BlockPos p) {
    JavaRandom& r = c.rng;
    const BlockId log = c.b.jungleLog, leaf = c.b.jungleLeaves;
    const int i = r.nextInt(3) + 10 + r.nextInt(20);
    if (!hugeSpace(c, p, i) || !hugeGround(c, p)) return false;
    for (int j = -2; j <= 0; ++j) hugeLeavesDisk(c, {p.x, p.y + i + j, p.z}, 2 + 1 - j, leaf);
    auto tryVine = [&](int x, int y, int z, BlockId vine) { if (r.nextInt(3) > 0 && isAirAt(c, x, y, z)) c.w.setBlock(x, y, z, vine); };
    for (int j = p.y + i - 2 - r.nextInt(4); j > p.y + i / 2; j -= 2 + r.nextInt(4)) {
        const float f = r.nextFloat() * (static_cast<float>(math::kPi) * 2.0f);
        int k = p.x + static_cast<int>(0.5f + math::cosF(f) * 4.0f);
        int l = p.z + static_cast<int>(0.5f + math::sinF(f) * 4.0f);
        for (int i1 = 0; i1 < 5; ++i1) {
            k = p.x + static_cast<int>(1.5f + math::cosF(f) * static_cast<float>(i1));
            l = p.z + static_cast<int>(1.5f + math::sinF(f) * static_cast<float>(i1));
            c.w.setBlock(k, j - 3 + i1 / 2, l, log);
        }
        const int j2 = 1 + r.nextInt(2);
        for (int k1 = j - j2; k1 <= j; ++k1) hugeLeavesCircle(c, {k, k1, l}, 1 - (k1 - j), leaf);
    }
    for (int i2 = 0; i2 < i; ++i2) {
        const BlockPos b{p.x, p.y + i2, p.z};
        if (canGrowInto(c, b.x, b.y, b.z)) {
            c.w.setBlock(b.x, b.y, b.z, log);
            if (i2 > 0) { tryVine(b.x - 1, b.y, b.z, c.b.vineE); tryVine(b.x, b.y, b.z - 1, c.b.vineS); }
        }
        if (i2 < i - 1) {
            if (canGrowInto(c, b.x + 1, b.y, b.z)) {
                c.w.setBlock(b.x + 1, b.y, b.z, log);
                if (i2 > 0) { tryVine(b.x + 2, b.y, b.z, c.b.vineW); tryVine(b.x + 1, b.y, b.z - 1, c.b.vineS); }
            }
            if (canGrowInto(c, b.x + 1, b.y, b.z + 1)) {
                c.w.setBlock(b.x + 1, b.y, b.z + 1, log);
                if (i2 > 0) { tryVine(b.x + 2, b.y, b.z + 1, c.b.vineW); tryVine(b.x + 1, b.y, b.z + 2, c.b.vineN); }
            }
            if (canGrowInto(c, b.x, b.y, b.z + 1)) {
                c.w.setBlock(b.x, b.y, b.z + 1, log);
                if (i2 > 0) { tryVine(b.x - 1, b.y, b.z + 1, c.b.vineE); tryVine(b.x, b.y, b.z + 2, c.b.vineN); }
            }
        }
    }
    return true;
}

// ---- DarkOakTreeFeature
bool treeDarkOak(Ctx& c, BlockPos p) {
    JavaRandom& r = c.rng;
    World& w = c.w;
    const int i = r.nextInt(3) + r.nextInt(2) + 6;
    const int j = p.x, k = p.y, l = p.z;
    if (!(k >= 1 && k + i + 1 < 256)) return false;
    if (!dirtOrGrass(c.b, w.getBlock(j, k - 1, l))) return false;
    for (int m = 0; m <= i + 1; ++m) {
        int i1 = 1;
        if (m == 0) i1 = 0;
        if (m >= i - 1) i1 = 2;
        for (int a = -i1; a <= i1; ++a)
            for (int b2 = -i1; b2 <= i1; ++b2)
                if (!canGrowInto(c, j + a, k + m, l + b2)) return false;
    }
    setDirtBelow(c, j, k - 1, l); setDirtBelow(c, j + 1, k - 1, l); setDirtBelow(c, j, k - 1, l + 1); setDirtBelow(c, j + 1, k - 1, l + 1);
    static const int dxs[4] = {0, 1, 0, -1}, dzs[4] = {-1, 0, 1, 0};
    const int dir = r.nextInt(4);
    const int i1 = i - r.nextInt(4);
    int j1 = 2 - r.nextInt(3);
    int k1 = j, l1 = l;
    const int i2 = k + i - 1;
    auto logAt = [&](int x, int y, int z) { if (canGrowInto(c, x, y, z)) w.setBlock(x, y, z, c.b.darkOakLog); };
    auto leafAt = [&](int x, int y, int z) { if (isAirAt(c, x, y, z)) w.setBlock(x, y, z, c.b.darkOakLeaves); };
    for (int j2 = 0; j2 < i; ++j2) {
        if (j2 >= i1 && j1 > 0) { k1 += dxs[dir]; l1 += dzs[dir]; --j1; }
        const int k2 = k + j2;
        if (airOrLeaves(c, k1, k2, l1)) { logAt(k1, k2, l1); logAt(k1 + 1, k2, l1); logAt(k1, k2, l1 + 1); logAt(k1 + 1, k2, l1 + 1); }
    }
    for (int j3 = -2; j3 <= 0; ++j3)
        for (int i4 = -2; i4 <= 0; ++i4) {
            int l4 = -1;
            leafAt(k1 + j3, i2 + l4, l1 + i4); leafAt(1 + k1 - j3, i2 + l4, l1 + i4);
            leafAt(k1 + j3, i2 + l4, 1 + l1 - i4); leafAt(1 + k1 - j3, i2 + l4, 1 + l1 - i4);
            if ((j3 > -2 || i4 > -1) && (j3 != -1 || i4 != -2)) {
                l4 = 1;
                leafAt(k1 + j3, i2 + l4, l1 + i4); leafAt(1 + k1 - j3, i2 + l4, l1 + i4);
                leafAt(k1 + j3, i2 + l4, 1 + l1 - i4); leafAt(1 + k1 - j3, i2 + l4, 1 + l1 - i4);
            }
        }
    if (r.nextBoolean()) { leafAt(k1, i2 + 2, l1); leafAt(k1 + 1, i2 + 2, l1); leafAt(k1 + 1, i2 + 2, l1 + 1); leafAt(k1, i2 + 2, l1 + 1); }
    for (int k3 = -3; k3 <= 4; ++k3)
        for (int j4 = -3; j4 <= 4; ++j4)
            if ((k3 != -3 || j4 != -3) && (k3 != -3 || j4 != 4) && (k3 != 4 || j4 != -3) && (k3 != 4 || j4 != 4) &&
                (std::abs(k3) < 3 || std::abs(j4) < 3))
                leafAt(k1 + k3, i2, l1 + j4);
    for (int l3 = -1; l3 <= 2; ++l3)
        for (int k4 = -1; k4 <= 2; ++k4)
            if ((l3 < 0 || l3 > 1 || k4 < 0 || k4 > 1) && r.nextInt(3) <= 0) {
                const int i5 = r.nextInt(3) + 2;
                for (int l2 = 0; l2 < i5; ++l2) logAt(j + l3, i2 - l2 - 1, l + k4);
                for (int j5 = -1; j5 <= 1; ++j5)
                    for (int i3 = -1; i3 <= 1; ++i3) leafAt(k1 + l3 + j5, i2, l1 + k4 + i3);
                for (int k5 = -2; k5 <= 2; ++k5)
                    for (int l5 = -2; l5 <= 2; ++l5)
                        if (std::abs(k5) != 2 || std::abs(l5) != 2) leafAt(k1 + l3 + k5, i2 - 1, l1 + k4 + l5);
            }
    return true;
}


// ---- BigBrownMushroomFeature / BigRedMushroomFeature
bool hugeMushroom(Ctx& c, BlockPos pos, bool red) {
    JavaRandom& rand = c.rng;
    World& w = c.w;
    const Bl& b = c.b;
    int i = rand.nextInt(3) + 4;
    if (rand.nextInt(12) == 0) i *= 2;
    const int j = pos.y;
    if (!(j >= 1 && j + i + 1 < 256)) return false;
    const BlockId below = w.getBlock(pos.x, pos.y - 1, pos.z);
    if (!isDirtBlock(b, below) && below != b.grass && below != b.snowyGrass && below != b.mycelium) return false;
    auto opaqueAt = [&](int x, int y, int z) { return blockInfo(w.getBlock(x, y, z)).opaque; };
    if (!red) {
        for (int k = 0; k <= 1 + i; ++k) {
            const int l = k <= 3 ? 0 : 3;
            for (int i1 = -l; i1 <= l; ++i1)
                for (int j1 = -l; j1 <= l; ++j1) {
                    const BlockId id = w.getBlock(pos.x + i1, pos.y + k, pos.z + j1);
                    if (id != BlockId::Air && !isLeaves(id)) return false;
                }
        }
        for (int l1 = -3; l1 <= 3; ++l1)
            for (int i2 = -3; i2 <= 3; ++i2) {
                const bool f9 = l1 == -3, fl = l1 == 3, f1 = i2 == -3, f2 = i2 == 3;
                const bool f3 = f9 || fl, f4 = f1 || f2;
                if (!f3 || !f4) {
                    const int x = pos.x + l1, y = pos.y + i, z = pos.z + i2;
                    if (!opaqueAt(x, y, z)) {
                        const bool west = f9 || (f4 && l1 == -2), east = fl || (f4 && l1 == 2);
                        const bool north = f1 || (f3 && i2 == -2), south = f2 || (f3 && i2 == 2);
                        const int mask = (1 << FaceUp) | (north << FaceNorth) | (south << FaceSouth) | (west << FaceWest) | (east << FaceEast);
                        w.setBlock(x, y, z, b.brownCap[mask]);
                    }
                }
            }
    } else {
        for (int k = 0; k <= i; ++k) {
            int l = 0;
            if (k < i && k >= i - 3) l = 2;
            else if (k == i) l = 1;
            for (int i1 = -l; i1 <= l; ++i1)
                for (int j1 = -l; j1 <= l; ++j1) {
                    const BlockId id = w.getBlock(pos.x + i1, pos.y + k, pos.z + j1);
                    if (id != BlockId::Air && !isLeaves(id)) return false;
                }
        }
        for (int l1 = i - 3; l1 <= i; ++l1) {
            const int i2 = l1 < i ? 2 : 1;
            for (int l2 = -i2; l2 <= i2; ++l2)
                for (int k1 = -i2; k1 <= i2; ++k1) {
                    const bool fa = l2 == -i2, fb = l2 == i2, fc = k1 == -i2, fd = k1 == i2;
                    const bool f4 = fa || fb, f5 = fc || fd;
                    if (l1 >= i || f4 != f5) {
                        const int x = pos.x + l2, y = pos.y + l1, z = pos.z + k1;
                        if (!opaqueAt(x, y, z)) {
                            const int mask = ((l1 >= i - 1) << FaceUp) | ((k1 < 0) << FaceNorth) | ((k1 > 0) << FaceSouth) | ((l2 < 0) << FaceWest) | ((l2 > 0) << FaceEast);
                            w.setBlock(x, y, z, b.redCap[mask]);
                        }
                    }
                }
        }
    }
    for (int j2 = 0; j2 < i; ++j2)
        if (!opaqueAt(pos.x, pos.y + j2, pos.z)) w.setBlock(pos.x, pos.y + j2, pos.z, b.mushroomStem);
    return true;
}

bool placeTree(Ctx& c, Feat kind, BlockPos p) {
    switch (kind) {
        case Feat::TreeNormal: return treeOak(c, p, {BlockId::OakLog, BlockId::OakLeaves}, 4, false);
        case Feat::TreeFancy: return treeFancy(c, p);
        case Feat::TreeBirch: return treeBirch(c, p, false);
        case Feat::TreeSuperBirch: return treeBirch(c, p, true);
        case Feat::TreeSwamp: return treeSwamp(c, p);
        case Feat::TreeSavanna: return treeSavanna(c, p);
        case Feat::TreeSpruce: return treeSpruce(c, p);
        case Feat::TreePine: return treePine(c, p);
        case Feat::TreeJungle: return treeOak(c, p, {c.b.jungleLog, c.b.jungleLeaves}, 4, true, 7);
        case Feat::TreeJungleBush: return treeJungleBush(c, p);
        case Feat::TreeMegaJungle: return treeMegaJungle(c, p);
        case Feat::TreeMegaPine: return treeMegaPine(c, p, false);
        case Feat::TreeMegaSpruce: return treeMegaPine(c, p, true);
        case Feat::TreeDarkOak: return treeDarkOak(c, p);
        default: return false;
    }
}

// ============================================================================ features
bool placeOre(Ctx& c, const Cf& cf, BlockPos pos);
bool place(Ctx& c, const Cf& cf, BlockPos pos);

// OreFeature.func_207803_a
bool placeOre(Ctx& c, const Cf& cf, BlockPos pos) {
    World& world = c.w;
    JavaRandom& rng = c.rng;
    const int size = cf.size;
    const float f = rng.nextFloat() * static_cast<float>(math::kPi);
    const float f1 = static_cast<float>(size) / 8.0f;
    const int i = math::ceilInt((static_cast<float>(size) / 16.0f * 2.0f + 1.0f) / 2.0f);
    const double d0 = pos.x + std::sin(f) * f1, d1 = pos.x - std::sin(f) * f1;
    const double d2 = pos.z + std::cos(f) * f1, d3 = pos.z - std::cos(f) * f1;
    const double d4 = pos.y + rng.nextInt(3) - 2, d5 = pos.y + rng.nextInt(3) - 2;
    const int minX = pos.x - math::ceilInt(f1) - i, minY = pos.y - 2 - i, minZ = pos.z - math::ceilInt(f1) - i;
    const int width = 2 * (math::ceilInt(f1) + i), height = 2 * (2 + i);
    std::vector<double> blobs(static_cast<size_t>(size) * 4);
    for (int j = 0; j < size; ++j) {
        const float t = static_cast<float>(j) / static_cast<float>(size);
        blobs[j * 4] = math::lerp(t, d0, d1);
        blobs[j * 4 + 1] = math::lerp(t, d4, d5);
        blobs[j * 4 + 2] = math::lerp(t, d2, d3);
        const double d6 = rng.nextDouble() * size / 16.0;
        blobs[j * 4 + 3] = ((std::sin(static_cast<float>(math::kPi) * t) + 1.0f) * d6 + 1.0) / 2.0;
    }
    for (int a = 0; a < size - 1; ++a) {
        if (blobs[a * 4 + 3] <= 0.0) continue;
        for (int b2 = a + 1; b2 < size; ++b2) {
            if (blobs[b2 * 4 + 3] <= 0.0) continue;
            const double dx = blobs[a * 4] - blobs[b2 * 4], dy = blobs[a * 4 + 1] - blobs[b2 * 4 + 1];
            const double dz = blobs[a * 4 + 2] - blobs[b2 * 4 + 2], dr = blobs[a * 4 + 3] - blobs[b2 * 4 + 3];
            if (dr * dr > dx * dx + dy * dy + dz * dz) { if (dr > 0.0) blobs[b2 * 4 + 3] = -1.0; else blobs[a * 4 + 3] = -1.0; }
        }
    }
    std::vector<bool> visited(static_cast<size_t>(width + 1) * (height + 1) * (width + 1), false);
    bool any = false;
    for (int n = 0; n < size; ++n) {
        const double r = blobs[n * 4 + 3];
        if (r < 0.0) continue;
        const double cx = blobs[n * 4], cy = blobs[n * 4 + 1], cz = blobs[n * 4 + 2];
        const int x0 = std::max(math::floorInt(cx - r), minX), y0 = std::max(math::floorInt(cy - r), minY),
                  z0 = std::max(math::floorInt(cz - r), minZ);
        const int x1 = std::max(math::floorInt(cx + r), x0), y1 = std::max(math::floorInt(cy + r), y0),
                  z1 = std::max(math::floorInt(cz + r), z0);
        for (int x = x0; x <= x1; ++x) {
            const double ex = (x + 0.5 - cx) / r;
            if (ex * ex >= 1.0) continue;
            for (int y = y0; y <= y1; ++y) {
                const double ey = (y + 0.5 - cy) / r;
                if (ex * ex + ey * ey >= 1.0) continue;
                for (int z = z0; z <= z1; ++z) {
                    const double ez = (z + 0.5 - cz) / r;
                    if (ex * ex + ey * ey + ez * ez >= 1.0) continue;
                    const size_t idx = static_cast<size_t>(x - minX) + static_cast<size_t>(y - minY) * (width + 1) +
                                       static_cast<size_t>(z - minZ) * (width + 1) * (height + 1);
                    if (idx >= visited.size() || visited[idx]) continue;
                    visited[idx] = true;
                    if (y >= 0 && y < kChunkHeight && isRock(c.b, world.getBlock(x, y, z))) { world.setBlock(x, y, z, cf.block); any = true; }
                }
            }
        }
    }
    return any;
}

bool placeDisk(Ctx& c, const Cf& cf, BlockPos pos) {
    if (c.w.getBlock(pos.x, pos.y, pos.z) != c.b.water) return false;
    int n = 0;
    const int r = c.rng.nextInt(cf.radius - 2) + 2;
    for (int x = pos.x - r; x <= pos.x + r; ++x)
        for (int z = pos.z - r; z <= pos.z + r; ++z) {
            const int dx = x - pos.x, dz = z - pos.z;
            if (dx * dx + dz * dz > r * r) continue;
            for (int y = pos.y - cf.ySize; y <= pos.y + cf.ySize; ++y) {
                const BlockId cur = c.w.getBlock(x, y, z);
                for (BlockId t : cf.targets)
                    if (t == cur) { c.w.setBlock(x, y, z, cf.block); ++n; break; }
            }
        }
    return n > 0;
}

// LakesFeature
bool placeLake(Ctx& c, const Cf& cf, BlockPos pos) {
    World& w = c.w;
    JavaRandom& rng = c.rng;
    while (pos.y > 5 && isAirAt(c, pos.x, pos.y, pos.z)) --pos.y;
    if (pos.y <= 4) return false;
    pos.y -= 4;
    static thread_local bool lake[2048];
    std::fill(std::begin(lake), std::end(lake), false);
    const int count = rng.nextInt(4) + 4;
    for (int j = 0; j < count; ++j) {
        const double d0 = rng.nextDouble() * 6.0 + 3.0, d1 = rng.nextDouble() * 4.0 + 2.0, d2 = rng.nextDouble() * 6.0 + 3.0;
        const double d3 = rng.nextDouble() * (16.0 - d0 - 2.0) + 1.0 + d0 / 2.0;
        const double d4 = rng.nextDouble() * (8.0 - d1 - 4.0) + 2.0 + d1 / 2.0;
        const double d5 = rng.nextDouble() * (16.0 - d2 - 2.0) + 1.0 + d2 / 2.0;
        for (int l = 1; l < 15; ++l)
            for (int i1 = 1; i1 < 15; ++i1)
                for (int j1 = 1; j1 < 7; ++j1) {
                    const double d6 = (l - d3) / (d0 / 2.0), d7 = (j1 - d4) / (d1 / 2.0), d8 = (i1 - d5) / (d2 / 2.0);
                    if (d6 * d6 + d7 * d7 + d8 * d8 < 1.0) lake[(l * 16 + i1) * 8 + j1] = true;
                }
    }
    auto L = [&](int x, int z, int y) { return lake[(x * 16 + z) * 8 + y]; };
    auto edge = [&](int x, int z, int y) {
        return !L(x, z, y) && ((x < 15 && L(x + 1, z, y)) || (x > 0 && L(x - 1, z, y)) || (z < 15 && L(x, z + 1, y)) ||
                               (z > 0 && L(x, z - 1, y)) || (y < 7 && L(x, z, y + 1)) || (y > 0 && L(x, z, y - 1)));
    };
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = 0; y < 8; ++y)
                if (edge(x, z, y)) {
                    const BlockId cur = w.getBlock(pos.x + x, pos.y + y, pos.z + z);
                    if (y >= 4 && isFluid(cur)) return false;
                    if (y < 4 && !isMaterialSolid(cur) && cur != cf.block) return false;
                }
    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z)
            for (int y = 0; y < 8; ++y)
                if (L(x, z, y)) w.setBlock(pos.x + x, pos.y + y, pos.z + z, y >= 4 ? BlockId::Air : cf.block);
    // (Vanilla re-grasses dirt shores using sky light, which does not exist yet during world generation.)
    if (cf.block == c.b.lava) {
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = 0; y < 8; ++y)
                    if (edge(x, z, y) && (y < 4 || rng.nextInt(2) != 0) && isMaterialSolid(w.getBlock(pos.x + x, pos.y + y, pos.z + z)))
                        w.setBlock(pos.x + x, pos.y + y, pos.z + z, c.b.stone);
    }
    if (cf.block == c.b.water) {
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z) {
                const int px = pos.x + x, py = pos.y + 4, pz = pos.z + z;
                if (temperatureAt(w, px, py, pz) < 0.15f && w.getBlock(px, py, pz) == c.b.water) w.setBlock(px, py, pz, c.b.ice);
            }
    }
    return true;
}

bool placeSpring(Ctx& c, const Cf& cf, BlockPos p) {
    const Bl& b = c.b;
    World& w = c.w;
    if (!isRock(b, w.getBlock(p.x, p.y + 1, p.z)) || !isRock(b, w.getBlock(p.x, p.y - 1, p.z))) return false;
    const BlockId cur = w.getBlock(p.x, p.y, p.z);
    if (cur != BlockId::Air && !isRock(b, cur)) return false;
    int rock = 0, air = 0;
    for (int f = 2; f < 6; ++f) {
        const BlockId n = w.getBlock(p.x + kFaceDx[f], p.y, p.z + kFaceDz[f]);
        rock += isRock(b, n);
        air += n == BlockId::Air;
    }
    if (rock == 3 && air == 1) { w.setBlock(p.x, p.y, p.z, cf.block); return true; }
    return false;
}

bool placeForestRock(Ctx& c, const Cf& cf, BlockPos pos) {
    World& w = c.w;
    JavaRandom& rng = c.rng;
    for (;;) {
        if (pos.y > 3) {
            if (isAirAt(c, pos.x, pos.y - 1, pos.z)) { --pos.y; continue; }
            const BlockId below = w.getBlock(pos.x, pos.y - 1, pos.z);
            if (below != c.b.grass && !isDirt(c.b, below) && !isRock(c.b, below)) { --pos.y; continue; }
        }
        if (pos.y <= 3) return false;
        int r0 = cf.radius;
        for (int i = 0; r0 >= 0 && i < 3; ++i) {
            const int j = r0 + rng.nextInt(2), k = r0 + rng.nextInt(2), l = r0 + rng.nextInt(2);
            const float f = static_cast<float>(j + k + l) * 0.333f + 0.5f;
            for (int z = pos.z - l; z <= pos.z + l; ++z)
                for (int y = pos.y - k; y <= pos.y + k; ++y)
                    for (int x = pos.x - j; x <= pos.x + j; ++x) {
                        const double dx = x - pos.x, dy = y - pos.y, dz = z - pos.z;
                        if (dx * dx + dy * dy + dz * dz <= static_cast<double>(f) * f) w.setBlock(x, y, z, cf.block);
                    }
            pos.x += -(r0 + 1) + rng.nextInt(2 + r0 * 2);
            pos.y += 0 - rng.nextInt(2);
            pos.z += -(r0 + 1) + rng.nextInt(2 + r0 * 2);
        }
        return true;
    }
}

// Offset used by every "scatter" feature: pos.add(nextInt(8)-nextInt(8), nextInt(4)-nextInt(4), nextInt(8)-nextInt(8))
BlockPos scatter(JavaRandom& r, BlockPos p, int hr = 8, int vr = 4) {
    const int a = r.nextInt(hr), b = r.nextInt(hr);
    const int c = r.nextInt(vr), d = r.nextInt(vr);
    const int e = r.nextInt(hr), f = r.nextInt(hr);
    return {p.x + a - b, p.y + c - d, p.z + e - f};
}

BlockPos descendThroughLeaves(const Ctx& c, BlockPos pos) {
    for (BlockId b = c.w.getBlock(pos.x, pos.y, pos.z); (b == BlockId::Air || isLeaves(b)) && pos.y > 0; b = c.w.getBlock(pos.x, pos.y, pos.z))
        --pos.y;
    return pos;
}

bool placeGrassLike(Ctx& c, BlockPos pos, BlockId plant, bool jungle) {
    pos = descendThroughLeaves(c, pos);
    int n = 0;
    for (int j = 0; j < 128; ++j) {
        const BlockPos p = scatter(c.rng, pos);
        if (!isAirAt(c, p.x, p.y, p.z)) continue;
        if (jungle && c.w.getBlock(p.x, p.y - 1, p.z) == c.b.podzol) continue;
        if (validPlant(c, plant, p.x, p.y, p.z)) { c.w.setBlock(p.x, p.y, p.z, plant); ++n; }
    }
    return n > 0;
}

bool placeFlowers(Ctx& c, BlockId flower, BlockPos pos) {
    int n = 0;
    for (int j = 0; j < 64; ++j) {
        const BlockPos p = scatter(c.rng, pos);
        if (isAirAt(c, p.x, p.y, p.z) && p.y < 255 && validPlant(c, flower, p.x, p.y, p.z)) { c.w.setBlock(p.x, p.y, p.z, flower); ++n; }
    }
    return n > 0;
}

BlockId randomFlower(Ctx& c, Feat kind, BlockPos pos) {
    const Bl& b = c.b;
    JavaRandom& r = c.rng;
    switch (kind) {
        case Feat::FlowerDefault: return r.nextFloat() > 0.6666667f ? b.dandelion : b.poppy;
        case Feat::FlowerSwamp: return b.blueOrchid;
        case Feat::FlowerGeneralForest: return b.lily;
        case Feat::FlowerPlains: {
            const double d0 = infoNoise().getValue(pos.x / 200.0, pos.z / 200.0, false);
            if (d0 < -0.8) {
                switch (r.nextInt(4)) { case 0: return b.orangeTulip; case 1: return b.redTulip; case 2: return b.pinkTulip; default: return b.whiteTulip; }
            }
            if (r.nextInt(3) > 0) {
                switch (r.nextInt(4)) { case 0: return b.poppy; case 1: return b.azure; case 2: return b.oxeye; default: return b.cornflower; }
            }
            return b.dandelion;
        }
        default: {  // FlowerForest
            const BlockId flowers[12] = {b.dandelion, b.poppy, b.blueOrchid, b.allium, b.azure, b.redTulip, b.orangeTulip, b.whiteTulip,
                                         b.pinkTulip, b.oxeye, b.cornflower, b.lily};
            const double d0 = math::clamp((1.0 + infoNoise().getValue(pos.x / 48.0, pos.z / 48.0, false)) / 2.0, 0.0, 0.9999);
            const BlockId f = flowers[static_cast<int>(d0 * 12.0)];
            return f == b.blueOrchid ? b.poppy : f;
        }
    }
}

// ---- ice features (IceSpikeFeature, IcePathFeature, BlueIceFeature, IcebergFeature)
bool iceSpike(Ctx& c, BlockPos pos) {
    World& w = c.w;
    JavaRandom& rand = c.rng;
    const Bl& b = c.b;
    while (isAirAt(c, pos.x, pos.y, pos.z) && pos.y > 2) --pos.y;
    if (w.getBlock(pos.x, pos.y, pos.z) != b.snowBlock) return false;
    pos.y += rand.nextInt(4);
    const int i = rand.nextInt(4) + 7;
    const int j = i / 4 + rand.nextInt(2);
    if (j > 1 && rand.nextInt(60) == 0) pos.y += 10 + rand.nextInt(30);
    auto replaceable = [&](BlockId id) { return id == BlockId::Air || isDirtBlock(b, id) || id == b.snowBlock || id == b.ice; };
    for (int k = 0; k < i; ++k) {
        const float f = (1.0f - static_cast<float>(k) / static_cast<float>(i)) * static_cast<float>(j);
        const int l = static_cast<int>(std::ceil(f));
        for (int i1 = -l; i1 <= l; ++i1) {
            const float f1 = static_cast<float>(std::abs(i1)) - 0.25f;
            for (int j1 = -l; j1 <= l; ++j1) {
                const float f2 = static_cast<float>(std::abs(j1)) - 0.25f;
                if (((i1 == 0 && j1 == 0) || !(f1 * f1 + f2 * f2 > f * f)) && ((i1 != -l && i1 != l && j1 != -l && j1 != l) || !(rand.nextFloat() > 0.75f))) {
                    if (replaceable(w.getBlock(pos.x + i1, pos.y + k, pos.z + j1))) w.setBlock(pos.x + i1, pos.y + k, pos.z + j1, b.packedIce);
                    if (k != 0 && l > 1 && replaceable(w.getBlock(pos.x + i1, pos.y - k, pos.z + j1))) w.setBlock(pos.x + i1, pos.y - k, pos.z + j1, b.packedIce);
                }
            }
        }
    }
    int k1 = j - 1;
    if (k1 < 0) k1 = 0; else if (k1 > 1) k1 = 1;
    for (int l1 = -k1; l1 <= k1; ++l1)
        for (int i2 = -k1; i2 <= k1; ++i2) {
            BlockPos bp{pos.x + l1, pos.y - 1, pos.z + i2};
            int j2 = 50;
            if (std::abs(l1) == 1 && std::abs(i2) == 1) j2 = rand.nextInt(5);
            while (bp.y > 50) {
                const BlockId id = w.getBlock(bp.x, bp.y, bp.z);
                if (!(id == BlockId::Air || isDirtBlock(b, id) || id == b.snowBlock || id == b.ice || id == b.packedIce)) break;
                w.setBlock(bp.x, bp.y, bp.z, b.packedIce);
                --bp.y;
                if (--j2 <= 0) { bp.y -= rand.nextInt(5) + 1; j2 = rand.nextInt(5); }
            }
        }
    return true;
}

bool icePatch(Ctx& c, const Cf& cf, BlockPos pos) {
    World& w = c.w;
    const Bl& b = c.b;
    while (isAirAt(c, pos.x, pos.y, pos.z) && pos.y > 2) --pos.y;
    if (w.getBlock(pos.x, pos.y, pos.z) != b.snowBlock) return false;
    const int i = c.rng.nextInt(cf.radius) + 2;
    for (int x = pos.x - i; x <= pos.x + i; ++x)
        for (int z = pos.z - i; z <= pos.z + i; ++z) {
            const int dx = x - pos.x, dz = z - pos.z;
            if (dx * dx + dz * dz > i * i) continue;
            for (int y = pos.y - 1; y <= pos.y + 1; ++y) {
                const BlockId id = w.getBlock(x, y, z);
                if (isDirtBlock(b, id) || id == b.snowBlock || id == b.ice) w.setBlock(x, y, z, b.packedIce);
            }
        }
    return true;
}

bool blueIce(Ctx& c, BlockPos pos) {
    World& w = c.w;
    const Bl& b = c.b;
    JavaRandom& rand = c.rng;
    if (pos.y > kSeaLevel - 1) return false;
    if (w.getBlock(pos.x, pos.y, pos.z) != b.water && w.getBlock(pos.x, pos.y - 1, pos.z) != b.water) return false;
    bool flag = false;
    for (int f = 0; f < 6; ++f)
        if (f != FaceDown && w.getBlock(pos.x + kFaceDx[f], pos.y + kFaceDy[f], pos.z + kFaceDz[f]) == b.packedIce) { flag = true; break; }
    if (!flag) return false;
    w.setBlock(pos.x, pos.y, pos.z, b.blueIce);
    for (int i = 0; i < 200; ++i) {
        const int j = rand.nextInt(5) - rand.nextInt(6);
        int k = 3;
        if (j < 2) k += j / 2;
        if (k < 1) continue;
        const int a = rand.nextInt(k), a2 = rand.nextInt(k), d = rand.nextInt(k), d2 = rand.nextInt(k);
        const BlockPos bp{pos.x + a - a2, pos.y + j, pos.z + d - d2};
        const BlockId id = w.getBlock(bp.x, bp.y, bp.z);
        if (id == BlockId::Air || id == b.water || id == b.packedIce || id == b.ice)
            for (int f = 0; f < 6; ++f)
                if (w.getBlock(bp.x + kFaceDx[f], bp.y + kFaceDy[f], bp.z + kFaceDz[f]) == b.blueIce) { w.setBlock(bp.x, bp.y, bp.z, b.blueIce); break; }
    }
    return true;
}

struct Iceberg {
    Ctx& c;
    JavaRandom& rand;
    const Bl& b;
    BlockId state;

    bool isIce(BlockId id) const { return id == b.packedIce || id == b.snowBlock || id == b.blueIce; }
    static int ceilF(float f) { return static_cast<int>(std::ceil(f)); }

    int f176(int p1, int p2, int p3) const { int i = p3; if (p1 > 0 && p2 - p1 <= 3) i = p3 - (4 - (p2 - p1)); return i; }
    double f177(int x, int z, int p4) {
        const float f = 10.0f * math::clamp(rand.nextFloat(), 0.2f, 0.8f) / static_cast<float>(p4);
        return static_cast<double>(f) + std::pow(static_cast<double>(x), 2.0) + std::pow(static_cast<double>(z), 2.0) - std::pow(static_cast<double>(p4), 2.0);
    }
    static double f180(int x, int z, BlockPos o, int p4, int p5, double a) {
        return std::pow((static_cast<double>(x - o.x) * std::cos(a) - static_cast<double>(z - o.z) * std::sin(a)) / static_cast<double>(p4), 2.0) +
               std::pow((static_cast<double>(x - o.x) * std::sin(a) + static_cast<double>(z - o.z) * std::cos(a)) / static_cast<double>(p5), 2.0) - 1.0;
    }
    int f183(int p2, int p3, int p4) {
        const float f = 3.5f - rand.nextFloat();
        float f1 = (1.0f - static_cast<float>(std::pow(static_cast<double>(p2), 2.0)) / (static_cast<float>(p3) * f)) * static_cast<float>(p4);
        if (p3 > 15 + rand.nextInt(5)) {
            const int i = p2 < 3 + rand.nextInt(6) ? p2 / 2 : p2;
            f1 = (1.0f - static_cast<float>(i) / (static_cast<float>(p3) * f * 0.4f)) * static_cast<float>(p4);
        }
        return ceilF(f1 / 2.0f);
    }
    int f178b(int p1, int p2, int p3) const {
        const float f1 = (1.0f - static_cast<float>(std::pow(static_cast<double>(p1), 2.0)) / (static_cast<float>(p2) * 1.0f)) * static_cast<float>(p3);
        return ceilF(f1 / 2.0f);
    }
    int f187b(int p2, int p3, int p4) {
        const float f = 1.0f + rand.nextFloat() / 2.0f;
        const float f1 = (1.0f - static_cast<float>(p2) / (static_cast<float>(p3) * f)) * static_cast<float>(p4);
        return ceilF(f1 / 2.0f);
    }

    void f175(BlockPos p, int p4, int p5, bool p6, bool p7) {
        const BlockId id = c.w.getBlock(p.x, p.y, p.z);
        if (id == BlockId::Air || id == b.snowBlock || id == b.ice || id == b.water) {
            const bool flag = !p6 || rand.nextDouble() > 0.05;
            const int i = p6 ? 3 : 2;
            if (p7 && id != b.water && static_cast<double>(p4) <= static_cast<double>(rand.nextInt(std::max(1, p5 / i))) + static_cast<double>(p5) * 0.6 && flag)
                c.w.setBlock(p.x, p.y, p.z, b.snowBlock);
            else
                c.w.setBlock(p.x, p.y, p.z, state);
        }
    }
    void f181(BlockPos pos, int p4, int p5, int p6, int p7, int p8, int p9, bool p10, int p11, double a, bool p14) {
        const double d0 = p10 ? f180(p5, p7, {0, 0, 0}, p9, f176(p6, p4, p11), a) : f177(p5, p7, p8);
        if (d0 < 0.0) {
            const BlockPos bp{pos.x + p5, pos.y + p6, pos.z + p7};
            const double d1 = p10 ? -0.5 : static_cast<double>(-6 - rand.nextInt(3));
            if (d0 > d1 && rand.nextDouble() > 0.9) return;
            f175(bp, p4 - p6, p4, p10, p14);
        }
    }
    void f174(int p1, int p2, BlockPos pos, bool water, double a, BlockPos off, int p9, int p10) {
        const int i = p1 + 1 + p9 / 3;
        const int j = std::min(p1 - 3, 3) + p10 / 2 - 1;
        for (int k = -i; k < i; ++k)
            for (int l = -i; l < i; ++l) {
                if (f180(k, l, off, i, j, a) < 0.0) {
                    const BlockPos bp{pos.x + k, pos.y + p2, pos.z + l};
                    const BlockId id = c.w.getBlock(bp.x, bp.y, bp.z);
                    if (isIce(id) || id == b.snowBlock) {
                        if (water) c.w.setBlock(bp.x, bp.y, bp.z, b.water);
                        else {
                            c.w.setBlock(bp.x, bp.y, bp.z, BlockId::Air);
                            if (c.w.getBlock(bp.x, bp.y + 1, bp.z) == b.snowLayer) c.w.setBlock(bp.x, bp.y + 1, bp.z, BlockId::Air);
                        }
                    }
                }
            }
    }
    void f184(int p3, int p4, BlockPos pos, bool p6, int p7, double p8, int p10) {
        const int i = rand.nextBoolean() ? -1 : 1;
        const int j = rand.nextBoolean() ? -1 : 1;
        int k = rand.nextInt(std::max(p3 / 2 - 2, 1));
        if (rand.nextBoolean()) k = p3 / 2 + 1 - rand.nextInt(std::max(p3 - p3 / 2 - 1, 1));
        int l = rand.nextInt(std::max(p3 / 2 - 2, 1));
        if (rand.nextBoolean()) l = p3 / 2 + 1 - rand.nextInt(std::max(p3 - p3 / 2 - 1, 1));
        if (p6) { k = l = rand.nextInt(std::max(p7 - 5, 1)); }
        const BlockPos off{i * k, 0, j * l};
        const double d0 = p6 ? p8 + math::kPi / 2.0 : rand.nextDouble() * 2.0 * math::kPi;
        for (int i1 = 0; i1 < p4 - 3; ++i1) f174(f183(i1, p4, p3), i1, pos, false, d0, off, p7, p10);
        for (int k1 = -1; k1 > -p4 + rand.nextInt(5); --k1) f174(f187b(-k1, p4, p3), k1, pos, true, d0, off, p7, p10);
    }
    void f186(BlockPos pos, int p3, int p4, bool p5, int p6) {
        const int i = p5 ? p6 : p3 / 2;
        for (int j = -i; j <= i; ++j)
            for (int k = -i; k <= i; ++k)
                for (int l = 0; l <= p4; ++l) {
                    const BlockPos bp{pos.x + j, pos.y + l, pos.z + k};
                    const BlockId id = c.w.getBlock(bp.x, bp.y, bp.z);
                    if (isIce(id) || id == b.snowLayer) {
                        if (c.w.getBlock(bp.x, bp.y - 1, bp.z) == BlockId::Air) {
                            c.w.setBlock(bp.x, bp.y, bp.z, BlockId::Air);
                            c.w.setBlock(bp.x, bp.y + 1, bp.z, BlockId::Air);
                        } else if (isIce(id)) {
                            int n = 0;
                            for (int f : {FaceWest, FaceEast, FaceNorth, FaceSouth})
                                if (!isIce(c.w.getBlock(bp.x + kFaceDx[f], bp.y, bp.z + kFaceDz[f]))) ++n;
                            if (n >= 3) c.w.setBlock(bp.x, bp.y, bp.z, BlockId::Air);
                        }
                    }
                }
    }

    bool place(BlockPos pos) {
        pos.y = kSeaLevel;
        const bool flag = rand.nextDouble() > 0.7;
        const double d0 = rand.nextDouble() * 2.0 * math::kPi;
        const int i = 11 - rand.nextInt(5);
        const int j = 3 + rand.nextInt(3);
        const bool flag1 = rand.nextDouble() > 0.7;
        int l = flag1 ? rand.nextInt(6) + 6 : rand.nextInt(15) + 3;
        if (!flag1 && rand.nextDouble() > 0.9) l += rand.nextInt(19) + 7;
        const int i1 = std::min(l + rand.nextInt(11), 18);
        const int j1 = std::min(l + rand.nextInt(7) - rand.nextInt(5), 11);
        const int k1 = flag1 ? i : 11;
        for (int l1 = -k1; l1 < k1; ++l1)
            for (int i2 = -k1; i2 < k1; ++i2)
                for (int j2 = 0; j2 < l; ++j2) {
                    const int k2 = flag1 ? f178b(j2, l, j1) : f183(j2, l, j1);
                    if (flag1 || l1 < k2) f181(pos, l, l1, j2, i2, k2, k1, flag1, j, d0, flag);
                }
        f186(pos, j1, l, flag1, i);
        for (int i3 = -k1; i3 < k1; ++i3)
            for (int j3 = -k1; j3 < k1; ++j3)
                for (int k3 = -1; k3 > -i1; --k3) {
                    const int l3 = flag1 ? ceilF(static_cast<float>(k1) * (1.0f - static_cast<float>(std::pow(static_cast<double>(k3), 2.0)) / (static_cast<float>(i1) * 8.0f))) : k1;
                    const int l2 = f187b(-k3, i1, j1);
                    if (i3 < l2) f181(pos, i1, i3, k3, j3, l2, l3, flag1, j, d0, flag);
                }
        const bool flag2 = flag1 ? rand.nextDouble() > 0.1 : rand.nextDouble() > 0.7;
        if (flag2) f184(j1, l, pos, flag1, i, d0, j);
        return true;
    }
};

// ---- FossilsFeature: a bone template and its coal-ore twin, buried below the ocean floor. Vanilla draws from the
// world's shared Random (IWorld.getRandom), so its fossils are not seed-reproducible; here that Random is seeded per chunk.
bool fossil(Ctx& c, BlockPos pos) {
    static const char* kNames[8] = {"spine_1", "spine_2", "spine_3", "spine_4", "skull_1", "skull_2", "skull_3", "skull_4"};
    JavaRandom& random = c.worldRandom;
    const Rotation rotation = static_cast<Rotation>(random.nextInt(4));
    const int i = random.nextInt(8);
    const Template* t = loadTemplate(std::string("fossil/") + kNames[i]);
    const Template* coal = loadTemplate(std::string("fossil/") + kNames[i] + "_coal");
    if (!t || !coal) return false;
    const int cx = pos.x >> 4, cz = pos.z >> 4;
    PlacementSettings s;
    s.rotation = rotation;
    s.setBox({cx * 16, 0, cz * 16, cx * 16 + 15, 256, cz * 16 + 15});
    s.random = &random;
    s.processors = {StructureProcessor::ignore({"air", "structure_block"})};
    const BlockPos size = t->transformedSize(static_cast<int>(rotation));
    const int j = random.nextInt(16 - size.x), k = random.nextInt(16 - size.z);
    int l = 256;
    for (int a = 0; a < size.x; ++a)
        for (int b = 0; b < size.z; ++b) l = std::min(l, c.w.getHeight(Hm::OceanFloorWg, pos.x + a + j, pos.z + b + k));
    const int y = std::max(l - 15 - random.nextInt(10), 10);
    const BlockPos at = templateZeroPosition({pos.x + j, y, pos.z + k}, Mirror::None, rotation, t->size.x, t->size.z);
    s.processors = {StructureProcessor::integrityOf(0.9f)};  // func_215219_b clears the ignore processor first
    placeTemplate(c.w, *t, at, s);
    s.processors = {StructureProcessor::integrityOf(0.1f)};
    placeTemplate(c.w, *coal, at, s);
    return true;
}

// ---- BambooFeature, ScatteredPlantFeature (sweet berries), SeaPickleFeature
bool bambooFeature(Ctx& c, BlockPos pos, float probability) {
    const Bl& b = c.b;
    if (b.bamboo == BlockId::Air) return false;
    if (!isAirAt(c, pos.x, pos.y, pos.z)) return false;
    // BambooBlock.isValidPosition: BlockTags.BAMBOO_PLANTABLE_ON
    const BlockId below = c.w.getBlock(pos.x, pos.y - 1, pos.z);
    if (!(below == b.sand || below == b.redSand || below == b.gravel || below == b.dirt || below == b.grass || below == b.podzol ||
          below == b.coarse || below == b.mycelium || below == b.bamboo || below == b.bambooSmall || below == b.bambooLarge))
        return true;
    const int height = c.rng.nextInt(12) + 5;
    if (c.rng.nextFloat() < probability) {
        const int r = c.rng.nextInt(4) + 1;
        for (int x = pos.x - r; x <= pos.x + r; ++x)
            for (int z = pos.z - r; z <= pos.z + r; ++z) {
                const int dx = x - pos.x, dz = z - pos.z;
                if (dx * dx + dz * dz > r * r) continue;
                const int y = c.w.getHeight(Hm::WorldSurface, x, z) - 1;
                const BlockId at = c.w.getBlock(x, y, z);
                if (at == b.dirt || at == b.grass || at == b.podzol || at == b.coarse || at == b.mycelium) c.w.setBlock(x, y, z, b.podzol);
            }
    }
    BlockPos p = pos;
    for (int i = 0; i < height && isAirAt(c, p.x, p.y, p.z); ++i) {
        c.w.setBlock(p.x, p.y, p.z, b.bamboo);
        ++p.y;
    }
    if (p.y - pos.y >= 3) {
        c.w.setBlock(p.x, p.y, p.z, b.bambooTop);
        c.w.setBlock(p.x, p.y - 1, p.z, b.bambooLarge);
        c.w.setBlock(p.x, p.y - 2, p.z, b.bambooSmall);
    }
    return true;
}

bool sweetBerries(Ctx& c, BlockPos pos) {
    const Bl& b = c.b;
    int n = 0;
    for (int j = 0; j < 64; ++j) {
        const int dx = c.rng.nextInt(8) - c.rng.nextInt(8);
        const int dy = c.rng.nextInt(4) - c.rng.nextInt(4);
        const int dz = c.rng.nextInt(8) - c.rng.nextInt(8);
        const BlockPos p{pos.x + dx, pos.y + dy, pos.z + dz};
        if (b.berryBush != BlockId::Air && isAirAt(c, p.x, p.y, p.z) && c.w.getBlock(p.x, p.y - 1, p.z) == b.grass) {
            c.w.setBlock(p.x, p.y, p.z, b.berryBush);
            ++n;
        }
    }
    return n > 0;
}

bool seaPickles(Ctx& c, BlockPos pos, int count) {
    const Bl& b = c.b;
    int n = 0;
    for (int j = 0; j < count; ++j) {
        const int dx = c.rng.nextInt(8) - c.rng.nextInt(8);
        const int dz = c.rng.nextInt(8) - c.rng.nextInt(8);
        const int x = pos.x + dx, z = pos.z + dz;
        const int y = c.w.getHeight(Hm::OceanFloor, x, z);
        const int pickles = c.rng.nextInt(4) + 1;
        if (c.w.getBlock(x, y, z) == b.water && solidTop(c, x, y - 1, z) && b.seaPickle[pickles - 1] != BlockId::Air) {
            c.w.setBlock(x, y, z, b.seaPickle[pickles - 1]);
            ++n;
        }
    }
    return n > 0;
}

// ---- CoralFeature + CoralTree / CoralClaw / CoralMushroom
// Direction.Plane.HORIZONTAL order: north, east, south, west
constexpr int kHdx[4] = {0, 1, 0, -1}, kHdz[4] = {-1, 0, 1, 0};
int rotY(int d) { return (d + 1) & 3; }
int rotYCcw(int d) { return (d + 3) & 3; }
constexpr int kUp = 4;  // pseudo-direction for moves straight up

void movePos(BlockPos& p, int dir, int n = 1) {
    if (dir == kUp) { p.y += n; return; }
    p.x += kHdx[dir] * n;
    p.z += kHdz[dir] * n;
}

template <typename T>
void javaShuffle(std::vector<T>& list, JavaRandom& r) {  // Collections.shuffle(list, rnd)
    for (int i = static_cast<int>(list.size()); i > 1; --i) std::swap(list[i - 1], list[r.nextInt(i)]);
}

// CoralFeature.func_204624_b: one coral block with a plant / pickle on top and wall fans around.
bool coralBlockAt(Ctx& c, BlockPos p, BlockId block) {
    const Bl& b = c.b;
    JavaRandom& r = c.rng;
    const BlockId at = c.w.getBlock(p.x, p.y, p.z);
    if (!((at == b.water || b.corals[static_cast<int>(at)]) && c.w.getBlock(p.x, p.y + 1, p.z) == b.water)) return false;
    c.w.setBlock(p.x, p.y, p.z, block);
    if (r.nextFloat() < 0.25f) {
        const BlockId plant = b.coral[r.nextInt(10)];
        if (plant != BlockId::Air) c.w.setBlock(p.x, p.y + 1, p.z, plant);
    } else if (r.nextFloat() < 0.05f) {
        const BlockId pickle = b.seaPickle[r.nextInt(4)];
        if (pickle != BlockId::Air) c.w.setBlock(p.x, p.y + 1, p.z, pickle);
    }
    for (int d = 0; d < 4; ++d) {
        if (r.nextFloat() < 0.2f) {
            const int x = p.x + kHdx[d], z = p.z + kHdz[d];
            if (c.w.getBlock(x, p.y, z) == b.water) {
                const BlockId fan = b.wallFan[r.nextInt(5)][d];
                if (fan != BlockId::Air) c.w.setBlock(x, p.y, z, fan);
            }
        }
    }
    return true;
}

bool coralTree(Ctx& c, BlockPos pos, BlockId block) {
    JavaRandom& r = c.rng;
    BlockPos m = pos;
    const int trunk = r.nextInt(3) + 1;
    for (int j = 0; j < trunk; ++j) {
        if (!coralBlockAt(c, m, block)) return true;
        ++m.y;
    }
    const BlockPos top = m;
    const int branches = r.nextInt(3) + 2;
    std::vector<int> dirs = {0, 1, 2, 3};
    javaShuffle(dirs, r);
    for (int k = 0; k < branches; ++k) {
        const int dir = dirs[k];
        m = top;
        movePos(m, dir);
        const int len = r.nextInt(5) + 2;
        int run = 0;
        for (int j = 0; j < len && coralBlockAt(c, m, block); ++j) {
            ++run;
            ++m.y;
            if (j == 0 || (run >= 2 && r.nextFloat() < 0.25f)) {
                movePos(m, dir);
                run = 0;
            }
        }
    }
    return true;
}

bool coralClaw(Ctx& c, BlockPos pos, BlockId block) {
    JavaRandom& r = c.rng;
    if (!coralBlockAt(c, pos, block)) return false;
    const int dir = r.nextInt(4);
    const int count = r.nextInt(2) + 2;
    std::vector<int> list = {dir, rotY(dir), rotYCcw(dir)};
    javaShuffle(list, r);
    for (int k = 0; k < count; ++k) {
        const int d1 = list[k];
        BlockPos m = pos;
        const int j = r.nextInt(2) + 1;
        movePos(m, d1);
        int d2, len;
        if (d1 == dir) {
            d2 = dir;
            len = r.nextInt(3) + 2;
        } else {
            ++m.y;
            const int options[2] = {d1, kUp};
            d2 = options[r.nextInt(2)];
            len = r.nextInt(3) + 3;
        }
        for (int l = 0; l < j && coralBlockAt(c, m, block); ++l) movePos(m, d2);
        if (d2 == kUp) m.y -= 1; else movePos(m, d2, -1);
        ++m.y;
        for (int i = 0; i < len; ++i) {
            movePos(m, dir);
            if (!coralBlockAt(c, m, block)) break;
            if (r.nextFloat() < 0.25f) ++m.y;
        }
    }
    return true;
}

bool coralMushroom(Ctx& c, BlockPos pos, BlockId block) {
    JavaRandom& r = c.rng;
    const int i = r.nextInt(3) + 3, j = r.nextInt(3) + 3, k = r.nextInt(3) + 3, l = r.nextInt(3) + 1;
    for (int a = 0; a <= j; ++a)
        for (int bb = 0; bb <= i; ++bb)
            for (int cc = 0; cc <= k; ++cc) {
                const BlockPos p{a + pos.x, bb + pos.y - l, cc + pos.z};
                const bool edgeA = a == 0 || a == j, edgeB = bb == 0 || bb == i, edgeC = cc == 0 || cc == k;
                if ((!edgeA || !edgeB) && (!edgeC || !edgeB) && (!edgeA || !edgeC) && (edgeA || edgeB || edgeC) && !(r.nextFloat() < 0.1f))
                    coralBlockAt(c, p, block);
            }
    return true;
}

bool coral(Ctx& c, Feat kind, BlockPos pos) {
    const BlockId block = c.b.coralBlock[c.rng.nextInt(5)];  // BlockTags.CORAL_BLOCKS.getRandomElement
    if (block == BlockId::Air || block == BlockId::Stone) return false;
    if (kind == Feat::CoralTree) return coralTree(c, pos, block);
    if (kind == Feat::CoralClaw) return coralClaw(c, pos, block);
    return coralMushroom(c, pos, block);
}

// ---- DesertWellsFeature
bool desertWell(Ctx& c, BlockPos pos) {
    const Bl& b = c.b;
    World& w = c.w;
    for (pos.y += 1; isAirAt(c, pos.x, pos.y, pos.z) && pos.y > 2; --pos.y) {}
    if (w.getBlock(pos.x, pos.y, pos.z) != b.sand) return false;
    for (int i = -2; i <= 2; ++i)
        for (int j = -2; j <= 2; ++j)
            if (isAirAt(c, pos.x + i, pos.y - 1, pos.z + j) && isAirAt(c, pos.x + i, pos.y - 2, pos.z + j)) return false;
    const BlockId slab = b.sandstoneSlab != BlockId::Air ? b.sandstoneSlab : b.sandstone;
    for (int l = -1; l <= 0; ++l)
        for (int x = -2; x <= 2; ++x)
            for (int z = -2; z <= 2; ++z) w.setBlock(pos.x + x, pos.y + l, pos.z + z, b.sandstone);
    w.setBlock(pos.x, pos.y, pos.z, b.water);
    for (int d = 0; d < 4; ++d) w.setBlock(pos.x + kHdx[d], pos.y, pos.z + kHdz[d], b.water);
    for (int x = -2; x <= 2; ++x)
        for (int z = -2; z <= 2; ++z)
            if (x == -2 || x == 2 || z == -2 || z == 2) w.setBlock(pos.x + x, pos.y + 1, pos.z + z, b.sandstone);
    w.setBlock(pos.x + 2, pos.y + 1, pos.z, slab);
    w.setBlock(pos.x - 2, pos.y + 1, pos.z, slab);
    w.setBlock(pos.x, pos.y + 1, pos.z + 2, slab);
    w.setBlock(pos.x, pos.y + 1, pos.z - 2, slab);
    for (int x = -1; x <= 1; ++x)
        for (int z = -1; z <= 1; ++z) w.setBlock(pos.x + x, pos.y + 4, pos.z + z, (x == 0 && z == 0) ? b.sandstone : slab);
    for (int y = 1; y <= 3; ++y) {
        w.setBlock(pos.x - 1, pos.y + y, pos.z - 1, b.sandstone);
        w.setBlock(pos.x - 1, pos.y + y, pos.z + 1, b.sandstone);
        w.setBlock(pos.x + 1, pos.y + y, pos.z - 1, b.sandstone);
        w.setBlock(pos.x + 1, pos.y + y, pos.z + 1, b.sandstone);
    }
    return true;
}

// ---- DungeonsFeature (monster room). Chests are plank stand-ins; the spawner has no mob logic yet.
bool dungeon(Ctx& c, BlockPos pos) {
    const Bl& b = c.b;
    World& w = c.w;
    JavaRandom& r = c.rng;
    const int j = r.nextInt(2) + 2, k = -j - 1, l = j + 1;
    const int k1 = r.nextInt(2) + 2, l1 = -k1 - 1, i2 = k1 + 1;
    auto solid = [&](int x, int y, int z) { return y >= 0 && y < kChunkHeight && isMaterialSolid(w.getBlock(x, y, z)); };
    int openings = 0;
    for (int x = k; x <= l; ++x)
        for (int y = -1; y <= 4; ++y)
            for (int z = l1; z <= i2; ++z) {
                const BlockPos p{pos.x + x, pos.y + y, pos.z + z};
                const bool s = solid(p.x, p.y, p.z);
                if ((y == -1 || y == 4) && !s) return false;
                if ((x == k || x == l || z == l1 || z == i2) && y == 0 && isAirAt(c, p.x, p.y, p.z) && isAirAt(c, p.x, p.y + 1, p.z)) ++openings;
            }
    if (openings < 1 || openings > 5) return false;
    for (int x = k; x <= l; ++x)
        for (int y = 3; y >= -1; --y)
            for (int z = l1; z <= i2; ++z) {
                const BlockPos p{pos.x + x, pos.y + y, pos.z + z};
                const BlockId at = w.getBlock(p.x, p.y, p.z);
                if (x != k && y != -1 && z != l1 && x != l && y != 4 && z != i2) {
                    if (at != b.chest || b.chest == BlockId::Air) w.setBlock(p.x, p.y, p.z, BlockId::Air);
                } else if (p.y >= 0 && !solid(p.x, p.y - 1, p.z)) {
                    w.setBlock(p.x, p.y, p.z, BlockId::Air);
                } else if (solid(p.x, p.y, p.z) && (at != b.chest || b.chest == BlockId::Air)) {
                    w.setBlock(p.x, p.y, p.z, (y == -1 && r.nextInt(4) != 0) ? b.mossy : b.cobble);
                }
            }
    for (int n = 0; n < 2; ++n)
        for (int t = 0; t < 3; ++t) {
            const BlockPos p{pos.x + r.nextInt(j * 2 + 1) - j, pos.y, pos.z + r.nextInt(k1 * 2 + 1) - k1};
            if (!isAirAt(c, p.x, p.y, p.z)) continue;
            int walls = 0;
            for (int d = 0; d < 4; ++d)
                if (solid(p.x + kHdx[d], p.y, p.z + kHdz[d])) ++walls;
            if (walls == 1) {
                if (b.chest != BlockId::Air) w.setBlock(p.x, p.y, p.z, b.chest);
                r.nextLong();  // LockableLootTileEntity.setLootTable: loot seed
                break;
            }
        }
    if (b.spawner != BlockId::Air) {
        w.setBlock(pos.x, pos.y, pos.z, b.spawner);
        static const char* kSpawnerMobs[4] = {"skeleton", "zombie", "zombie", "spider"};  // the 1.14 dungeon roll
        Container sc;
        sc.spawnType = kSpawnerMobs[r.nextInt(4)];
        sc.spawnDelay = 20 + r.nextInt(61);
        w.setContainer(pos, sc);
    } else {
        r.nextInt(4);  // the roll is consumed either way so seeds keep matching
    }
    return true;
}



bool place(Ctx& c, const Cf& cf, BlockPos pos) {
    const Bl& b = c.b;
    World& w = c.w;
    JavaRandom& rng = c.rng;
    switch (cf.kind) {
        case Feat::None: return false;
        case Feat::Ore: return placeOre(c, cf, pos);
        case Feat::Disk: return placeDisk(c, cf, pos);
        case Feat::Lake: return placeLake(c, cf, pos);
        case Feat::Spring: return placeSpring(c, cf, pos);
        case Feat::ForestRock: return placeForestRock(c, cf, pos);
        case Feat::Grass: return placeGrassLike(c, pos, cf.block, false);
        case Feat::TaigaGrass: {
            const BlockId plant = rng.nextInt(5) > 0 ? b.fern : b.tallGrass;
            return placeGrassLike(c, pos, plant, false);
        }
        case Feat::JungleGrass: {
            const BlockId plant = rng.nextInt(4) == 0 ? b.fern : b.tallGrass;
            return placeGrassLike(c, pos, plant, true);
        }
        case Feat::DeadBush: {
            pos = descendThroughLeaves(c, pos);
            for (int i = 0; i < 4; ++i) {
                const BlockPos p = scatter(rng, pos);
                if (isAirAt(c, p.x, p.y, p.z) && validPlant(c, b.deadBush, p.x, p.y, p.z)) w.setBlock(p.x, p.y, p.z, b.deadBush);
            }
            return true;
        }
        case Feat::Bush: {
            int n = 0;
            for (int j = 0; j < 64; ++j) {
                const BlockPos p = scatter(rng, pos);
                if (isAirAt(c, p.x, p.y, p.z) && validPlant(c, cf.block, p.x, p.y, p.z)) { w.setBlock(p.x, p.y, p.z, cf.block); ++n; }
            }
            return n > 0;
        }
        case Feat::Cactus: {
            for (int i = 0; i < 10; ++i) {
                const BlockPos p = scatter(rng, pos);
                if (!isAirAt(c, p.x, p.y, p.z)) continue;
                const int j = 1 + rng.nextInt(rng.nextInt(3) + 1);
                for (int k = 0; k < j; ++k)
                    if (validPlant(c, b.cactus, p.x, p.y, p.z)) w.setBlock(p.x, p.y + k, p.z, b.cactus);
            }
            return true;
        }
        case Feat::Reed: {
            int n = 0;
            for (int j = 0; j < 20; ++j) {
                const int a = rng.nextInt(4), a2 = rng.nextInt(4), d = rng.nextInt(4), d2 = rng.nextInt(4);
                const BlockPos p{pos.x + a - a2, pos.y, pos.z + d - d2};
                if (!isAirAt(c, p.x, p.y, p.z)) continue;
                bool water = false;
                for (int f = 2; f < 6; ++f) water |= w.getBlock(p.x + kFaceDx[f], p.y - 1, p.z + kFaceDz[f]) == b.water;
                if (!water) continue;
                const int k = 2 + rng.nextInt(rng.nextInt(3) + 1);
                for (int l = 0; l < k; ++l)
                    if (validPlant(c, b.sugarCane, p.x, p.y, p.z)) { w.setBlock(p.x, p.y + l, p.z, b.sugarCane); ++n; }
            }
            return n > 0;
        }
        case Feat::Pumpkin: {  // BlockPileFeature
            if (pos.y < 5) return false;
            const int i = 2 + rng.nextInt(2), j = 2 + rng.nextInt(2);
            auto tryPlace = [&](int x, int y, int z) {
                if (isAirAt(c, x, y, z) && solidTop(c, x, y - 1, z)) {
                    c.worldRandom.nextFloat();
                    w.setBlock(x, y, z, b.pumpkin);
                }
            };
            for (int z = pos.z - j; z <= pos.z + j; ++z)
                for (int y = pos.y; y <= pos.y + 1; ++y)
                    for (int x = pos.x - i; x <= pos.x + i; ++x) {
                        const int k = pos.x - x, l = pos.z - z;
                        const float a = rng.nextFloat() * 10.0f;
                        const float bb = rng.nextFloat() * 6.0f;
                        if (static_cast<float>(k * k + l * l) <= a - bb) tryPlace(x, y, z);
                        else if (static_cast<double>(rng.nextFloat()) < 0.031) tryPlace(x, y, z);
                    }
            return true;
        }
        case Feat::Melon: {
            for (int i = 0; i < 64; ++i) {
                const BlockPos p = scatter(rng, pos);
                if (isReplaceable(b, w.getBlock(p.x, p.y, p.z)) && w.getBlock(p.x, p.y - 1, p.z) == b.grass) w.setBlock(p.x, p.y, p.z, b.melon);
            }
            return true;
        }
        case Feat::Waterlily: {
            for (int i = 0; i < 10; ++i) {
                const BlockPos p = scatter(rng, pos);
                if (isAirAt(c, p.x, p.y, p.z) && validPlant(c, b.lilyPad, p.x, p.y, p.z)) w.setBlock(p.x, p.y, p.z, b.lilyPad);
            }
            return true;
        }
        case Feat::FlowerDefault: case Feat::FlowerPlains: case Feat::FlowerSwamp: case Feat::FlowerForest:
        case Feat::FlowerGeneralForest: {
            const BlockId flower = randomFlower(c, cf.kind, pos);
            return placeFlowers(c, flower, pos);
        }
        case Feat::DoublePlant: {
            bool any = false;
            const BlockId lo = b.dbl[cf.plantIndex][0], hi = b.dbl[cf.plantIndex][1];
            for (int i = 0; i < 64; ++i) {
                const BlockPos p = scatter(rng, pos);
                if (isAirAt(c, p.x, p.y, p.z) && p.y < 254 && isAirAt(c, p.x, p.y + 1, p.z) && validPlant(c, lo, p.x, p.y, p.z)) {
                    w.setBlock(p.x, p.y, p.z, lo);
                    w.setBlock(p.x, p.y + 1, p.z, hi);
                    any = true;
                }
            }
            return any;
        }
        case Feat::ReplaceBlock:
            if (w.getBlock(pos.x, pos.y, pos.z) == cf.block2) w.setBlock(pos.x, pos.y, pos.z, cf.block);
            return true;
        case Feat::Seagrass: {
            int n = 0;
            for (int j = 0; j < cf.count; ++j) {
                const int k = rng.nextInt(8) - rng.nextInt(8);
                const int l = rng.nextInt(8) - rng.nextInt(8);
                const int y = w.getHeight(Hm::OceanFloor, pos.x + k, pos.z + l);
                const int x = pos.x + k, z = pos.z + l;
                if (w.getBlock(x, y, z) != b.water) continue;
                const bool tall = rng.nextDouble() < cf.prob;
                if (!solidTop(c, x, y - 1, z)) continue;
                if (tall) {
                    if (w.getBlock(x, y + 1, z) == b.water) { w.setBlock(x, y, z, b.tallSeagrass); w.setBlock(x, y + 1, z, b.tallSeagrassTop); }
                } else {
                    w.setBlock(x, y, z, b.seagrass);
                }
                ++n;
            }
            return n > 0;
        }
        case Feat::Kelp: {
            int n = 0;
            const int j = w.getHeight(Hm::OceanFloor, pos.x, pos.z);
            BlockPos p{pos.x, j, pos.z};
            if (w.getBlock(p.x, p.y, p.z) == b.water) {
                auto kelpValid = [&](BlockPos q) {
                    const BlockId below = w.getBlock(q.x, q.y - 1, q.z);
                    return below == b.kelp || below == b.kelpPlant || solidTop(c, q.x, q.y - 1, q.z);
                };
                const int k = 1 + rng.nextInt(10);
                for (int l = 0; l <= k; ++l) {
                    if (w.getBlock(p.x, p.y, p.z) == b.water && w.getBlock(p.x, p.y + 1, p.z) == b.water && kelpValid(p)) {
                        if (l == k) { rng.nextInt(23); w.setBlock(p.x, p.y, p.z, b.kelp); ++n; }
                        else w.setBlock(p.x, p.y, p.z, b.kelpPlant);
                    } else if (l > 0) {
                        const BlockPos q{p.x, p.y - 1, p.z};
                        if (kelpValid(q) && w.getBlock(q.x, q.y - 1, q.z) != b.kelp) { rng.nextInt(23); w.setBlock(q.x, q.y, q.z, b.kelp); ++n; }
                        break;
                    }
                    ++p.y;
                }
            }
            return n > 0;
        }
        case Feat::HugeBrownMushroom: return hugeMushroom(c, pos, false);
        case Feat::HugeRedMushroom: return hugeMushroom(c, pos, true);
        case Feat::IceSpike: return iceSpike(c, pos);
        case Feat::IcePatch: return icePatch(c, cf, pos);
        case Feat::BlueIce: return blueIce(c, pos);
        case Feat::Iceberg: { Iceberg ib{c, rng, b, cf.block}; return ib.place(pos); }
        case Feat::FreezeTopLayer: {
            for (int i = 0; i < 16; ++i)
                for (int j = 0; j < 16; ++j) {
                    const int x = pos.x + i, z = pos.z + j;
                    const int y = w.getHeight(Hm::MotionBlocking, x, z);
                    // doesWaterFreeze(pos.down, mustBeAtEdge = false)
                    if (y > 0 && temperatureAt(w, x, y - 1, z) < 0.15f && w.getBlock(x, y - 1, z) == b.water) w.setBlock(x, y - 1, z, b.ice);
                    // doesSnowGenerate(pos)
                    if (temperatureAt(w, x, y, z) < 0.15f && y >= 0 && y < 256 && isAirAt(c, x, y, z)) {
                        const BlockId below = w.getBlock(x, y - 1, z);
                        const BlockInfo& bi = blockInfo(below);
                        if (bi.collidable && bi.shape == RenderShape::Cube && below != b.ice && below != b.packedIce && below != b.blueIce) {
                            w.setBlock(x, y, z, b.snowLayer);
                            if (below == b.grass) w.setBlock(x, y - 1, z, b.snowyGrass);
                        }
                    }
                }
            return true;
        }
        case Feat::TreeNormal: case Feat::TreeFancy: case Feat::TreeBirch: case Feat::TreeSuperBirch: case Feat::TreeSpruce:
        case Feat::TreePine: case Feat::TreeMegaSpruce: case Feat::TreeMegaPine: case Feat::TreeSavanna: case Feat::TreeJungle:
        case Feat::TreeJungleBush: case Feat::TreeMegaJungle: case Feat::TreeSwamp: case Feat::TreeDarkOak:
            return placeTree(c, cf.kind, pos);
        case Feat::Structure: return placeStructures(c.w, static_cast<StructureType>(cf.count), pos.x >> 4, pos.z >> 4, rng);
        case Feat::Fossil: return fossil(c, pos);
        case Feat::BlockPile: {  // BlockPileFeature (hay / melon / pumpkin / snow / ice piles in villages)
            if (pos.y < 5) return false;
            const int i = 2 + rng.nextInt(2), j = 2 + rng.nextInt(2);
            for (int z = pos.z - j; z <= pos.z + j; ++z)
                for (int y = pos.y; y <= pos.y + 1; ++y)
                    for (int x = pos.x - i; x <= pos.x + i; ++x) {
                        const int k = pos.x - x, l = pos.z - z;
                        bool doPlace = static_cast<float>(k * k + l * l) <= rng.nextFloat() * 10.0f - rng.nextFloat() * 6.0f;
                        if (!doPlace) doPlace = static_cast<double>(rng.nextFloat()) < 0.031;
                        if (!doPlace || !isAirAt(c, x, y, z)) continue;
                        const BlockId below = w.getBlock(x, y - 1, z);
                        const bool canPlace = stateDesc(below).name == "grass_path" ? rng.nextBoolean() : solidTop(c, x, y - 1, z);
                        if (!canPlace) continue;
                        BlockId out;
                        switch (cf.size) {
                            case 0: { static const char* ax[3] = {"x", "y", "z"}; out = blockState("hay_block", {{"axis", ax[c.worldRandom.nextInt(3)]}}); break; }
                            case 1: out = b.melon; break;
                            case 2: out = c.worldRandom.nextFloat() < 0.95f ? b.pumpkin : blockState("jack_o_lantern"); break;
                            case 3: out = b.snowBlock; break;
                            default: out = c.worldRandom.nextInt(7) == 0 ? b.blueIce : b.packedIce; break;
                        }
                        w.setBlock(x, y, z, out);
                    }
            return true;
        }
        case Feat::Bamboo: return bambooFeature(c, pos, static_cast<float>(cf.prob));
        case Feat::SweetBerryBush: return sweetBerries(c, pos);
        case Feat::SeaPickle: return seaPickles(c, pos, cf.count);
        case Feat::CoralTree: case Feat::CoralClaw: case Feat::CoralMushroom: return coral(c, cf.kind, pos);
        case Feat::DesertWell: return desertWell(c, pos);
        case Feat::Dungeon: return dungeon(c, pos);
        case Feat::SimpleRandom: return place(c, *cf.list[rng.nextInt(static_cast<int>(cf.list.size()))], pos);
        case Feat::Selector:
            for (const auto& [chance, f] : cf.chances)
                if (rng.nextFloat() < chance) return place(c, *f, pos);
            return cf.fallback ? place(c, *cf.fallback, pos) : false;
        case Feat::RandomRandom: {
            const int n = rng.nextInt(5) - 3 + cf.count;
            for (int j = 0; j < n; ++j) place(c, *cf.list[rng.nextInt(static_cast<int>(cf.list.size()))], pos);
            return true;
        }
        case Feat::Boolean: return rng.nextBoolean() ? place(c, *cf.onTrue, pos) : place(c, *cf.onFalse, pos);
    }
    return false;
}

// ============================================================================ placements
// Streams in vanilla are lazy: each position is drawn and the feature placed before the next draw.
void forPositions(Ctx& c, const Entry& e, BlockPos o, const std::function<void(BlockPos)>& f) {
    JavaRandom& r = c.rng;
    World& w = c.w;
    const Pp& p = e.pp;
    auto surface = [&](Hm hm, int x, int z) { return w.getHeight(hm, x, z); };
    switch (e.place) {
        case Place::Nope: f(o); break;
        case Place::CountHeightmap:
            for (int n = 0; n < p.count; ++n) { const int i = r.nextInt(16), j = r.nextInt(16); f({o.x + i, surface(Hm::MotionBlocking, o.x + i, o.z + j), o.z + j}); }
            break;
        case Place::CountTopSolid:
            for (int n = 0; n < p.count; ++n) { const int i = r.nextInt(16) + o.x, j = r.nextInt(16) + o.z; f({i, surface(Hm::OceanFloorWg, i, j), j}); }
            break;
        case Place::CountHeightmap32:
            for (int n = 0; n < p.count; ++n) {
                const int i = r.nextInt(16), j = r.nextInt(16);
                const int k = surface(Hm::MotionBlocking, o.x + i, o.z + j) + 32;
                if (k <= 0) continue;
                f({o.x + i, r.nextInt(k), o.z + j});
            }
            break;
        case Place::CountHeightmapDouble:
            for (int n = 0; n < p.count; ++n) {
                const int i = r.nextInt(16), j = r.nextInt(16);
                const int k = surface(Hm::MotionBlocking, o.x + i, o.z + j) * 2;
                if (k <= 0) continue;
                f({o.x + i, r.nextInt(k), o.z + j});
            }
            break;
        case Place::CountHeight64:
            for (int n = 0; n < p.count; ++n) { const int i = r.nextInt(16), k = r.nextInt(16); f({o.x + i, 64, o.z + k}); }
            break;
        case Place::NoiseHeightmap32: case Place::NoiseHeightmapDouble: {
            const double d0 = infoNoise().getValue(o.x / 200.0, o.z / 200.0, false);
            const int cnt = d0 < p.noiseLevel ? p.below : p.above;
            for (int n = 0; n < cnt; ++n) {
                const int i = r.nextInt(16), j = r.nextInt(16);
                const int k = surface(Hm::MotionBlocking, o.x + i, o.z + j) + (e.place == Place::NoiseHeightmap32 ? 32 : 0);
                const int m = e.place == Place::NoiseHeightmap32 ? k : k * 2;
                if (m <= 0) continue;
                f({o.x + i, r.nextInt(m), o.z + j});
            }
            break;
        }
        case Place::ChanceHeightmap:
            if (r.nextFloat() < 1.0f / static_cast<float>(p.chance)) { const int i = r.nextInt(16), j = r.nextInt(16); f({o.x + i, surface(Hm::MotionBlocking, o.x + i, o.z + j), o.z + j}); }
            break;
        case Place::ChanceHeightmapDouble:
            if (r.nextFloat() < 1.0f / static_cast<float>(p.chance)) {
                const int i = r.nextInt(16), j = r.nextInt(16);
                const int k = surface(Hm::MotionBlocking, o.x + i, o.z + j) * 2;
                if (k > 0) f({o.x + i, r.nextInt(k), o.z + j});
            }
            break;
        case Place::ChancePassthrough:
            if (r.nextFloat() < 1.0f / static_cast<float>(p.chance)) f(o);
            break;
        case Place::ChanceTopSolidHeightmap:
            if (r.nextFloat() < 1.0f / static_cast<float>(p.chance)) { const int i = r.nextInt(16), j = r.nextInt(16); f({o.x + i, surface(Hm::OceanFloorWg, o.x + i, o.z + j), o.z + j}); }
            break;
        case Place::CountExtraHeightmap: {
            int n = p.count;
            if (r.nextFloat() < p.extraChance) n += p.extraCount;
            for (int k = 0; k < n; ++k) { const int i = r.nextInt(16), j = r.nextInt(16); f({o.x + i, surface(Hm::MotionBlocking, o.x + i, o.z + j), o.z + j}); }
            break;
        }
        case Place::CountRange:
            for (int n = 0; n < p.count; ++n) { const int i = r.nextInt(16); const int j = r.nextInt(p.c - p.b) + p.a; const int k = r.nextInt(16); f({o.x + i, j, o.z + k}); }
            break;
        case Place::CountBiasedRange:
            for (int n = 0; n < p.count; ++n) {
                const int i = r.nextInt(16);
                const int j = r.nextInt(r.nextInt(p.c - p.b) + p.a);
                const int k = r.nextInt(16);
                f({o.x + i, j, o.z + k});
            }
            break;
        case Place::CountVeryBiasedRange:
            for (int n = 0; n < p.count; ++n) {
                const int i = r.nextInt(16), j = r.nextInt(16);
                const int k = r.nextInt(r.nextInt(r.nextInt(p.c - p.b) + p.a) + p.a);
                f({o.x + i, k, o.z + j});
            }
            break;
        case Place::RandomCountRange: {
            const int cnt = r.nextInt(std::max(p.count, 1));
            for (int n = 0; n < cnt; ++n) { const int i = r.nextInt(16); const int j = r.nextInt(p.c - p.b) + p.a; const int k = r.nextInt(16); f({o.x + i, j, o.z + k}); }
            break;
        }
        case Place::CountChanceHeightmap:
            for (int n = 0; n < p.count; ++n) {
                if (!(r.nextFloat() < p.chanceF)) continue;
                const int i = r.nextInt(16), j = r.nextInt(16);
                f({o.x + i, surface(Hm::MotionBlocking, o.x + i, o.z + j), o.z + j});
            }
            break;
        case Place::CountChanceHeightmapDouble:
            for (int n = 0; n < p.count; ++n) {
                if (!(r.nextFloat() < p.chanceF)) continue;
                const int i = r.nextInt(16), j = r.nextInt(16);
                const int k = surface(Hm::MotionBlocking, o.x + i, o.z + j) * 2;
                if (k <= 0) continue;
                f({o.x + i, r.nextInt(k), o.z + j});
            }
            break;
        case Place::CountDepthAverage:
            for (int n = 0; n < p.count; ++n) {
                const int i = r.nextInt(16);
                const int j = r.nextInt(p.b) + r.nextInt(p.b) - p.b + p.a;
                const int k = r.nextInt(16);
                f({o.x + i, j, o.z + k});
            }
            break;
        case Place::TopSolidHeightmap: { const int i = r.nextInt(16), j = r.nextInt(16); f({o.x + i, surface(Hm::OceanFloorWg, o.x + i, o.z + j), o.z + j}); break; }
        case Place::TopSolidHeightmapRange: {
            const int cnt = r.nextInt(p.b - p.a) + p.a;
            for (int n = 0; n < cnt; ++n) { const int i = r.nextInt(16), j = r.nextInt(16); f({o.x + i, surface(Hm::OceanFloorWg, o.x + i, o.z + j), o.z + j}); }
            break;
        }
        case Place::TopSolidHeightmapNoiseBiased: {
            const double d0 = infoNoise().getValue(o.x / p.noiseFactor, o.z / p.noiseFactor, false);
            const int cnt = static_cast<int>(std::ceil((d0 + p.noiseOffset) * p.ratio));
            for (int n = 0; n < cnt; ++n) { const int i = r.nextInt(16), j = r.nextInt(16); f({o.x + i, surface(p.hm, o.x + i, o.z + j), o.z + j}); }
            break;
        }
        case Place::ForestRock: {
            const int cnt = r.nextInt(p.count);
            for (int n = 0; n < cnt; ++n) { const int i = r.nextInt(16), j = r.nextInt(16); f({o.x + i, surface(Hm::MotionBlocking, o.x + i, o.z + j), o.z + j}); }
            break;
        }
        case Place::EmeraldOre: {
            const int cnt = 3 + r.nextInt(6);
            for (int n = 0; n < cnt; ++n) { const int i = r.nextInt(16), k = r.nextInt(28) + 4, j = r.nextInt(16); f({o.x + i, k, o.z + j}); }
            break;
        }
        case Place::WaterLake:
            if (r.nextInt(p.chance) == 0) { const int i = r.nextInt(16), j = r.nextInt(kChunkHeight), k = r.nextInt(16); f({o.x + i, j, o.z + k}); }
            break;
        case Place::LavaLake:
            if (r.nextInt(p.chance / 10) == 0) {
                const int i = r.nextInt(16);
                const int j = r.nextInt(r.nextInt(kChunkHeight - 8) + 8);
                const int k = r.nextInt(16);
                if (j < kSeaLevel || r.nextInt(p.chance / 8) == 0) f({o.x + i, j, o.z + k});
            }
            break;
        case Place::DarkOakTree:
            for (int n = 0; n < 16; ++n) {
                const int i = n / 4, j = n % 4;
                const int k = i * 4 + 1 + r.nextInt(3), l = j * 4 + 1 + r.nextInt(3);
                f({o.x + k, surface(Hm::MotionBlocking, o.x + k, o.z + l), o.z + l});
            }
            break;
        case Place::Iceberg:
            if (r.nextFloat() < 1.0f / static_cast<float>(p.chance)) {
                const int i = r.nextInt(8) + 4, j = r.nextInt(8) + 4;
                f({o.x + i, surface(Hm::MotionBlocking, o.x + i, o.z + j), o.z + j});
            }
            break;
        case Place::Dungeons:
            for (int n = 0; n < p.count; ++n) {
                const int i = r.nextInt(16), j = r.nextInt(kChunkHeight), k = r.nextInt(16);
                f({o.x + i, j, o.z + k});
            }
            break;
        case Place::CarvingMask: case Place::ChanceRange: break;  // not used by ported features
    }
}

// ============================================================================ feature list construction
struct Builder {
    std::vector<Entry>& out;
    const Bl& b;

    CfP mk(Feat k, const std::function<void(Cf&)>& init = {}) const {
        auto c = std::make_shared<Cf>();
        c->kind = k;
        if (init) init(*c);
        return c;
    }
    void add(Stage s, CfP f, Place p, Pp pp = {}) const { out.push_back({s, std::move(f), p, pp}); }

    static Pp freq(int n) { Pp p; p.count = n; return p; }
    static Pp chance(int n) { Pp p; p.chance = n; return p; }
    static Pp extra(int c, float ec, int xc) { Pp p; p.count = c; p.extraChance = ec; p.extraCount = xc; return p; }
    static Pp range(int count, int bottom, int topOff, int max) { Pp p; p.count = count; p.a = bottom; p.b = topOff; p.c = max; return p; }
    static Pp countChance(int count, float chance) { Pp p; p.count = count; p.chanceF = chance; return p; }
    static Pp noise(double level, int below, int above) { Pp p; p.noiseLevel = level; p.below = below; p.above = above; return p; }

    CfP ore(BlockId id, int size) const { return mk(Feat::Ore, [&](Cf& c) { c.block = id; c.size = size; }); }
    CfP tree(Feat k) const { return mk(k); }
    CfP grass() const { return mk(Feat::Grass, [&](Cf& c) { c.block = b.tallGrass; }); }
    CfP bush(BlockId id) const { return mk(Feat::Bush, [&](Cf& c) { c.block = id; }); }
    CfP dbl(int i) const { return mk(Feat::DoublePlant, [&](Cf& c) { c.plantIndex = i; }); }
    // RANDOM_SELECTOR with (feature, chance) pairs and a fallback
    CfP selector(std::initializer_list<std::pair<Feat, float>> list, Feat fallback) const {
        return mk(Feat::Selector, [&](Cf& c) {
            for (const auto& [k, ch] : list) c.chances.push_back({ch, mk(k)});
            c.fallback = mk(fallback);
        });
    }
    CfP none() const { return mk(Feat::None); }
};

using BuildFn = void (*)(const Builder&);

const Stage V = Stage::VegetalDecoration;

// Names are the (partly obfuscated) Java method names so the generated call lists map one-to-one.
const std::unordered_map<std::string, BuildFn>& buildFns() {
    using B = Builder;
    static const std::unordered_map<std::string, BuildFn> m = {
        {"addCarvers", [](const B&) {}}, {"addOceanCarvers", [](const B&) {}},
        {"addStructures", [](const B& b) {
             int n = 0;
             for (Stage s : {Stage::UndergroundStructures, Stage::SurfaceStructures, Stage::UndergroundStructures, Stage::SurfaceStructures,
                             Stage::SurfaceStructures, Stage::SurfaceStructures, Stage::SurfaceStructures, Stage::SurfaceStructures,
                             Stage::SurfaceStructures, Stage::SurfaceStructures, Stage::SurfaceStructures, Stage::UndergroundStructures,
                             Stage::SurfaceStructures}) {
                 const int index = n++;
                 b.add(s, b.mk(Feat::Structure, [&](Cf& c) { c.count = index; }), Place::Nope);
             }
         }},
        {"addLakes", [](const B& b) {
             b.add(Stage::LocalModifications, b.mk(Feat::Lake, [&](Cf& c) { c.block = b.b.water; }), Place::WaterLake, B::chance(4));
             b.add(Stage::LocalModifications, b.mk(Feat::Lake, [&](Cf& c) { c.block = b.b.lava; }), Place::LavaLake, B::chance(80));
         }},
        {"addDesertLakes", [](const B& b) {
             b.add(Stage::LocalModifications, b.mk(Feat::Lake, [&](Cf& c) { c.block = b.b.lava; }), Place::LavaLake, B::chance(80));
         }},
        {"addMonsterRooms", [](const B& b) { b.add(Stage::UndergroundStructures, b.mk(Feat::Dungeon), Place::Dungeons, B::freq(8)); }},
        {"addStoneVariants", [](const B& b) {
             b.add(Stage::UndergroundOres, b.ore(b.b.dirt, 33), Place::CountRange, B::range(10, 0, 0, 256));
             b.add(Stage::UndergroundOres, b.ore(b.b.gravel, 33), Place::CountRange, B::range(8, 0, 0, 256));
             b.add(Stage::UndergroundOres, b.ore(b.b.granite, 33), Place::CountRange, B::range(10, 0, 0, 80));
             b.add(Stage::UndergroundOres, b.ore(b.b.diorite, 33), Place::CountRange, B::range(10, 0, 0, 80));
             b.add(Stage::UndergroundOres, b.ore(b.b.andesite, 33), Place::CountRange, B::range(10, 0, 0, 80));
         }},
        {"addOres", [](const B& b) {
             b.add(Stage::UndergroundOres, b.ore(findBlock("coal_ore"), 17), Place::CountRange, B::range(20, 0, 0, 128));
             b.add(Stage::UndergroundOres, b.ore(findBlock("iron_ore"), 9), Place::CountRange, B::range(20, 0, 0, 64));
             b.add(Stage::UndergroundOres, b.ore(findBlock("gold_ore"), 9), Place::CountRange, B::range(2, 0, 0, 32));
             b.add(Stage::UndergroundOres, b.ore(findBlock("redstone_ore"), 8), Place::CountRange, B::range(8, 0, 0, 16));
             b.add(Stage::UndergroundOres, b.ore(findBlock("diamond_ore"), 8), Place::CountRange, B::range(1, 0, 0, 16));
             Pp p; p.count = 1; p.a = 16; p.b = 16;
             b.add(Stage::UndergroundOres, b.ore(findBlock("lapis_ore"), 7), Place::CountDepthAverage, p);
         }},
        {"addExtraGoldOre", [](const B& b) { b.add(Stage::UndergroundOres, b.ore(findBlock("gold_ore"), 9), Place::CountRange, B::range(20, 32, 32, 80)); }},
        {"addExtraEmeraldOre", [](const B& b) {
             b.add(Stage::UndergroundOres, b.mk(Feat::ReplaceBlock, [&](Cf& c) { c.block = b.b.emerald; c.block2 = b.b.stone; }), Place::EmeraldOre);
         }},
        {"addInfestedStone", [](const B& b) { b.add(Stage::UndergroundDecoration, b.ore(b.b.infested, 9), Place::CountRange, B::range(7, 0, 0, 64)); }},
        {"addSedimentDisks", [](const B& b) {
             auto disk = [&](BlockId blk, int r, int ys, std::vector<BlockId> t) {
                 return b.mk(Feat::Disk, [&](Cf& c) { c.block = blk; c.radius = r; c.ySize = ys; c.targets = std::move(t); });
             };
             b.add(Stage::UndergroundOres, disk(b.b.sand, 7, 2, {b.b.dirt, b.b.grass}), Place::CountTopSolid, B::freq(3));
             b.add(Stage::UndergroundOres, disk(b.b.clay, 4, 1, {b.b.dirt, b.b.clay}), Place::CountTopSolid, B::freq(1));
             b.add(Stage::UndergroundOres, disk(b.b.gravel, 6, 2, {b.b.dirt, b.b.grass}), Place::CountTopSolid, B::freq(1));
         }},
        {"addSwampClayDisks", [](const B& b) {
             b.add(Stage::UndergroundOres, b.mk(Feat::Disk, [&](Cf& c) { c.block = b.b.clay; c.radius = 4; c.ySize = 1; c.targets = {b.b.dirt, b.b.clay}; }),
                   Place::CountTopSolid, B::freq(1));
         }},
        {"addTaigaRocks", [](const B& b) {
             b.add(Stage::LocalModifications, b.mk(Feat::ForestRock, [&](Cf& c) { c.block = b.b.mossy; c.radius = 0; }), Place::ForestRock, B::freq(3));
         }},
        {"addTaigaLargeFerns", [](const B& b) { b.add(V, b.dbl(1), Place::CountHeightmap32, B::freq(7)); }},
        {"addSparseBerryBushes", [](const B& b) { b.add(V, b.mk(Feat::SweetBerryBush), Place::ChanceHeightmapDouble, B::chance(12)); }},
        {"addBerryBushes", [](const B& b) { b.add(V, b.mk(Feat::SweetBerryBush), Place::CountHeightmapDouble, B::freq(1)); }},
        {"addBamboo", [](const B& b) { b.add(V, b.mk(Feat::Bamboo, [](Cf& c) { c.prob = 0.0; }), Place::CountHeightmapDouble, B::freq(16)); }},
        {"addBambooJungleVegetation", [](const B& b) {
             Pp p; p.ratio = 160; p.noiseFactor = 80.0; p.noiseOffset = 0.3; p.hm = Hm::WorldSurfaceWg;
             b.add(V, b.mk(Feat::Bamboo, [](Cf& c) { c.prob = 0.2; }), Place::TopSolidHeightmapNoiseBiased, p);
             b.add(V, b.selector({{Feat::TreeFancy, 0.05f}, {Feat::TreeJungleBush, 0.15f}, {Feat::TreeMegaJungle, 0.7f}}, Feat::None), Place::CountExtraHeightmap, B::extra(30, 0.1f, 1));
         }},
        {"addTaigaConifers", [](const B& b) { b.add(V, b.selector({{Feat::TreePine, 0.33333334f}}, Feat::TreeSpruce), Place::CountExtraHeightmap, B::extra(10, 0.1f, 1)); }},
        {"func_222296_u", [](const B& b) { b.add(V, b.selector({{Feat::TreeFancy, 0.1f}}, Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(0, 0.1f, 1)); }},
        {"addBirchTrees", [](const B& b) { b.add(V, b.tree(Feat::TreeBirch), Place::CountExtraHeightmap, B::extra(10, 0.1f, 1)); }},
        {"addForestTrees", [](const B& b) { b.add(V, b.selector({{Feat::TreeBirch, 0.2f}, {Feat::TreeFancy, 0.1f}}, Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(10, 0.1f, 1)); }},
        {"func_222336_x", [](const B& b) { b.add(V, b.selector({{Feat::TreeSuperBirch, 0.5f}}, Feat::TreeBirch), Place::CountExtraHeightmap, B::extra(10, 0.1f, 1)); }},
        {"addSavannaTrees", [](const B& b) { b.add(V, b.selector({{Feat::TreeSavanna, 0.8f}}, Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(1, 0.1f, 1)); }},
        {"addShatteredSavannaTrees", [](const B& b) { b.add(V, b.selector({{Feat::TreeSavanna, 0.8f}}, Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(2, 0.1f, 1)); }},
        {"func_222343_A", [](const B& b) { b.add(V, b.selector({{Feat::TreeSpruce, 0.666f}, {Feat::TreeFancy, 0.1f}}, Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(0, 0.1f, 1)); }},
        {"func_222304_B", [](const B& b) { b.add(V, b.selector({{Feat::TreeSpruce, 0.666f}, {Feat::TreeFancy, 0.1f}}, Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(3, 0.1f, 1)); }},
        {"func_222323_C", [](const B& b) { b.add(V, b.selector({{Feat::TreeFancy, 0.1f}, {Feat::TreeJungleBush, 0.5f}, {Feat::TreeMegaJungle, 0.33333334f}}, Feat::TreeJungle), Place::CountExtraHeightmap, B::extra(50, 0.1f, 1)); }},
        {"func_222290_D", [](const B& b) { b.add(V, b.selector({{Feat::TreeFancy, 0.1f}, {Feat::TreeJungleBush, 0.5f}}, Feat::TreeJungle), Place::CountExtraHeightmap, B::extra(2, 0.1f, 1)); }},
        {"func_222327_E", [](const B& b) { b.add(V, b.tree(Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(5, 0.1f, 1)); }},
        {"func_222284_F", [](const B& b) { b.add(V, b.tree(Feat::TreeSpruce), Place::CountExtraHeightmap, B::extra(0, 0.1f, 1)); }},
        {"func_222316_G", [](const B& b) { b.add(V, b.selector({{Feat::TreeMegaSpruce, 0.33333334f}, {Feat::TreePine, 0.33333334f}}, Feat::TreeSpruce), Place::CountExtraHeightmap, B::extra(10, 0.1f, 1)); }},
        {"func_222285_H", [](const B& b) { b.add(V, b.selector({{Feat::TreeMegaSpruce, 0.025641026f}, {Feat::TreeMegaPine, 0.30769232f}, {Feat::TreePine, 0.33333334f}}, Feat::TreeSpruce), Place::CountExtraHeightmap, B::extra(10, 0.1f, 1)); }},
        {"addJungleGrass", [](const B& b) { b.add(V, b.mk(Feat::JungleGrass), Place::CountHeightmapDouble, B::freq(25)); }},
        {"func_222344_J", [](const B& b) { b.add(V, b.dbl(0), Place::CountHeightmap32, B::freq(7)); }},
        {"func_222314_K", [](const B& b) { b.add(V, b.grass(), Place::CountHeightmapDouble, B::freq(5)); }},
        {"func_222339_L", [](const B& b) { b.add(V, b.grass(), Place::CountHeightmapDouble, B::freq(20)); }},
        {"func_222308_M", [](const B& b) {
             b.add(V, b.grass(), Place::CountHeightmapDouble, B::freq(1));
             b.add(V, b.mk(Feat::DeadBush), Place::CountHeightmapDouble, B::freq(20));
         }},
        {"addDoubleFlowers", [](const B& b) {
             b.add(V, b.mk(Feat::RandomRandom, [&](Cf& c) { c.count = 0; c.list = {b.dbl(2), b.dbl(3), b.dbl(4), b.mk(Feat::FlowerGeneralForest)}; }), Place::CountHeightmap32, B::freq(5));
         }},
        {"addGrass", [](const B& b) { b.add(V, b.grass(), Place::CountHeightmapDouble, B::freq(2)); }},
        {"addSwampVegetation", [](const B& b) {
             b.add(V, b.tree(Feat::TreeSwamp), Place::CountExtraHeightmap, B::extra(2, 0.1f, 1));
             b.add(V, b.mk(Feat::FlowerSwamp), Place::CountHeightmap32, B::freq(1));
             b.add(V, b.grass(), Place::CountHeightmapDouble, B::freq(5));
             b.add(V, b.mk(Feat::DeadBush), Place::CountHeightmapDouble, B::freq(1));
             b.add(V, b.mk(Feat::Waterlily), Place::CountHeightmapDouble, B::freq(4));
             b.add(V, b.bush(b.b.brownMushroom), Place::CountChanceHeightmap, B::countChance(8, 0.25f));
             b.add(V, b.bush(b.b.redMushroom), Place::CountChanceHeightmapDouble, B::countChance(8, 0.125f));
         }},
        {"addHugeMushrooms", [](const B& b) {
             b.add(V, b.mk(Feat::Boolean, [&](Cf& c) { c.onTrue = b.mk(Feat::HugeRedMushroom); c.onFalse = b.mk(Feat::HugeBrownMushroom); }), Place::CountHeightmap, B::freq(1));
             b.add(V, b.bush(b.b.brownMushroom), Place::CountChanceHeightmap, B::countChance(1, 0.25f));
             b.add(V, b.bush(b.b.redMushroom), Place::CountChanceHeightmapDouble, B::countChance(1, 0.125f));
         }},
        {"func_222299_R", [](const B& b) {
             b.add(V, b.selector({{Feat::TreeFancy, 0.33333334f}}, Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(0, 0.05f, 1));
             b.add(V, b.mk(Feat::FlowerPlains), Place::NoiseHeightmap32, B::noise(-0.8, 15, 4));
             b.add(V, b.grass(), Place::NoiseHeightmapDouble, B::noise(-0.8, 5, 10));
         }},
        {"addDeadBushes", [](const B& b) { b.add(V, b.mk(Feat::DeadBush), Place::CountHeightmapDouble, B::freq(2)); }},
        {"func_222303_T", [](const B& b) {
             b.add(V, b.mk(Feat::TaigaGrass), Place::CountHeightmapDouble, B::freq(7));
             b.add(V, b.mk(Feat::DeadBush), Place::CountHeightmapDouble, B::freq(1));
             b.add(V, b.bush(b.b.brownMushroom), Place::CountChanceHeightmap, B::countChance(3, 0.25f));
             b.add(V, b.bush(b.b.redMushroom), Place::CountChanceHeightmapDouble, B::countChance(3, 0.125f));
         }},
        {"addDefaultFlowers", [](const B& b) { b.add(V, b.mk(Feat::FlowerDefault), Place::CountHeightmap32, B::freq(2)); }},
        {"addExtraDefaultFlowers", [](const B& b) { b.add(V, b.mk(Feat::FlowerDefault), Place::CountHeightmap32, B::freq(4)); }},
        {"func_222348_W", [](const B& b) { b.add(V, b.grass(), Place::CountHeightmapDouble, B::freq(1)); }},
        {"func_222319_X", [](const B& b) {
             b.add(V, b.mk(Feat::TaigaGrass), Place::CountHeightmapDouble, B::freq(1));
             b.add(V, b.bush(b.b.brownMushroom), Place::CountChanceHeightmap, B::countChance(1, 0.25f));
             b.add(V, b.bush(b.b.redMushroom), Place::CountChanceHeightmapDouble, B::countChance(1, 0.125f));
         }},
        {"func_222283_Y", [](const B& b) { b.add(V, b.dbl(0), Place::NoiseHeightmap32, B::noise(-0.8, 0, 7)); }},
        {"addMushrooms", [](const B& b) {
             b.add(V, b.bush(b.b.brownMushroom), Place::ChanceHeightmapDouble, B::chance(4));
             b.add(V, b.bush(b.b.redMushroom), Place::ChanceHeightmapDouble, B::chance(8));
         }},
        {"addReedsAndPumpkins", [](const B& b) {
             b.add(V, b.mk(Feat::Reed), Place::CountHeightmapDouble, B::freq(10));
             b.add(V, b.mk(Feat::Pumpkin), Place::ChanceHeightmapDouble, B::chance(32));
         }},
        {"addReedsPumpkinsCactus", [](const B& b) {
             b.add(V, b.mk(Feat::Reed), Place::CountHeightmapDouble, B::freq(13));
             b.add(V, b.mk(Feat::Pumpkin), Place::ChanceHeightmapDouble, B::chance(32));
             b.add(V, b.mk(Feat::Cactus), Place::CountHeightmapDouble, B::freq(5));
         }},
        {"addJunglePlants", [](const B& b) {
             b.add(V, b.mk(Feat::Melon), Place::CountHeightmapDouble, B::freq(1));
             b.add(V, b.none(), Place::CountHeight64, B::freq(50));  // vines (not ported)
         }},
        {"addExtraReedsPumpkinsCactus", [](const B& b) {
             b.add(V, b.mk(Feat::Reed), Place::CountHeightmapDouble, B::freq(60));
             b.add(V, b.mk(Feat::Pumpkin), Place::ChanceHeightmapDouble, B::chance(32));
             b.add(V, b.mk(Feat::Cactus), Place::CountHeightmapDouble, B::freq(10));
         }},
        {"func_222329_ae", [](const B& b) {
             b.add(V, b.mk(Feat::Reed), Place::CountHeightmapDouble, B::freq(20));
             b.add(V, b.mk(Feat::Pumpkin), Place::ChanceHeightmapDouble, B::chance(32));
         }},
        {"addDesertFeatures", [](const B& b) {
             b.add(Stage::SurfaceStructures, b.mk(Feat::DesertWell), Place::ChanceHeightmap, B::chance(1000));
             b.add(Stage::UndergroundDecoration, b.mk(Feat::Fossil), Place::ChancePassthrough, B::chance(64));
         }},
        {"addFossils", [](const B& b) { b.add(Stage::UndergroundDecoration, b.mk(Feat::Fossil), Place::ChancePassthrough, B::chance(64)); }},
        {"func_222287_ah", [](const B& b) {
             Pp p; p.ratio = 120; p.noiseFactor = 80.0; p.noiseOffset = 0.0; p.hm = Hm::OceanFloorWg;
             b.add(V, b.mk(Feat::Kelp), Place::TopSolidHeightmapNoiseBiased, p);
         }},
        {"func_222320_ai", [](const B& b) { b.add(V, b.none(), Place::CarvingMask); }},
        {"func_222309_aj", [](const B& b) { b.add(V, b.mk(Feat::Seagrass, [](Cf& c) { c.count = 80; c.prob = 0.3; }), Place::TopSolidHeightmap); }},
        {"func_222340_ak", [](const B& b) { b.add(V, b.mk(Feat::Seagrass, [](Cf& c) { c.count = 80; c.prob = 0.8; }), Place::TopSolidHeightmap); }},
        {"addKelp", [](const B& b) {
             Pp p; p.ratio = 80; p.noiseFactor = 80.0; p.noiseOffset = 0.0; p.hm = Hm::OceanFloorWg;
             b.add(V, b.mk(Feat::Kelp), Place::TopSolidHeightmapNoiseBiased, p);
         }},
        {"addSprings", [](const B& b) {
             b.add(V, b.mk(Feat::Spring, [&](Cf& c) { c.block = b.b.water; }), Place::CountBiasedRange, B::range(50, 8, 8, 256));
             b.add(V, b.mk(Feat::Spring, [&](Cf& c) { c.block = b.b.lava; }), Place::CountVeryBiasedRange, B::range(20, 8, 16, 256));
         }},
        {"addIcebergs", [](const B& b) {
             b.add(Stage::LocalModifications, b.mk(Feat::Iceberg, [&](Cf& c) { c.block = b.b.packedIce; }), Place::Iceberg, B::chance(16));
             b.add(Stage::LocalModifications, b.mk(Feat::Iceberg, [&](Cf& c) { c.block = b.b.blueIce; }), Place::Iceberg, B::chance(200));
         }},
        {"addBlueIce", [](const B& b) { b.add(Stage::SurfaceStructures, b.mk(Feat::BlueIce), Place::RandomCountRange, B::range(20, 30, 32, 64)); }},
        {"addFreezeTopLayer", [](const B& b) { b.add(Stage::TopLayerModification, b.mk(Feat::FreezeTopLayer), Place::Nope); }},
        {"func_225489_aq", [](const B& b) { b.add(Stage::SurfaceStructures, b.none(), Place::Nope); }},
    };
    return m;
}

struct BiomeCalls { int id; const char* cls; std::vector<const char*> calls; };
const std::vector<BiomeCalls>& biomeCalls() {
    static const std::vector<BiomeCalls> v = {
#include "world/gen/BiomeFeatureCalls.inc"
    };
    return v;
}

// Biome-specific inline addFeature calls ("@n").
void inlineFeature(const Builder& b, const std::string& cls, int n) {
    using B = Builder;
    auto seagrass = [&](int count, double prob) {
        b.add(V, b.mk(Feat::Seagrass, [&](Cf& c) { c.count = count; c.prob = prob; }), Place::TopSolidHeightmap);
    };
    if (cls == "OceanBiome") seagrass(48, 0.3);
    else if (cls == "DeepOceanBiome") seagrass(48, 0.8);
    else if (cls == "ColdOceanBiome") seagrass(32, 0.3);
    else if (cls == "DeepColdOceanBiome") seagrass(40, 0.8);
    else if (cls == "RiverBiome") seagrass(48, 0.4);
    else if (cls == "SwampBiome") seagrass(64, 0.6);
    else if (cls == "WarmOceanBiome") {
        if (n == 0) {
            Pp p; p.ratio = 20; p.noiseFactor = 400.0; p.hm = Hm::OceanFloorWg;
            b.add(V, b.mk(Feat::SimpleRandom, [&](Cf& c) { c.list = {b.mk(Feat::CoralTree), b.mk(Feat::CoralClaw), b.mk(Feat::CoralMushroom)}; }),
                  Place::TopSolidHeightmapNoiseBiased, p);
        } else {
            b.add(V, b.mk(Feat::SeaPickle, [](Cf& c) { c.count = 20; }), Place::ChanceTopSolidHeightmap, B::chance(16));
        }
    } else if (cls == "DarkForestBiome" || cls == "DarkForestHillsBiome") {
        b.add(V, b.selector({{Feat::HugeBrownMushroom, 0.025f}, {Feat::HugeRedMushroom, 0.05f}, {Feat::TreeDarkOak, 0.6666667f}, {Feat::TreeFancy, 0.1f}}, Feat::TreeNormal), Place::DarkOakTree);
    } else if (cls == "SunflowerPlainsBiome") {
        if (n == 0) b.add(V, b.dbl(5), Place::CountHeightmap32, B::freq(10));
        else if (n == 1) b.add(V, b.mk(Feat::Reed), Place::CountHeightmapDouble, B::freq(10));
        else b.add(V, b.mk(Feat::Pumpkin), Place::ChanceHeightmapDouble, B::chance(32));
    } else if (cls == "FlowerForestBiome") {
        if (n == 0) b.add(V, b.mk(Feat::RandomRandom, [&](Cf& c) { c.count = 2; c.list = {b.dbl(2), b.dbl(3), b.dbl(4), b.mk(Feat::FlowerGeneralForest)}; }), Place::CountHeightmap32, B::freq(5));
        else if (n == 1) b.add(V, b.selector({{Feat::TreeBirch, 0.2f}, {Feat::TreeFancy, 0.1f}}, Feat::TreeNormal), Place::CountExtraHeightmap, B::extra(6, 0.1f, 1));
        else b.add(V, b.mk(Feat::FlowerForest), Place::CountHeightmap32, B::freq(100));
    } else if (cls == "IceSpikesBiome") {
        if (n == 0) b.add(Stage::SurfaceStructures, b.mk(Feat::IceSpike), Place::CountHeightmap, B::freq(3));
        else b.add(Stage::SurfaceStructures, b.mk(Feat::IcePatch, [](Cf& c) { c.radius = 2; }), Place::CountHeightmap, B::freq(2));
    } else {
        b.add(V, b.none(), Place::Nope);  // nether / end
    }
}

struct CachedList {
    int version = -1;
    std::vector<Entry> entries;
};

const std::vector<Entry>& featuresFor(int biomeId, const Bl& bl) {
    static std::array<CachedList, 256> cache;
    CachedList& cl = cache[biomeId & 255];
    if (cl.version == blockRegistryVersion()) return cl.entries;
    cl.entries.clear();
    cl.version = blockRegistryVersion();
    const Builder builder{cl.entries, bl};
    for (const BiomeCalls& bc : biomeCalls()) {
        if (bc.id != biomeId) continue;
        int inlineIndex = 0;
        for (const char* call : bc.calls) {
            if (call[0] == '@') { inlineFeature(builder, bc.cls, inlineIndex++); continue; }
            auto it = buildFns().find(call);
            if (it != buildFns().end()) it->second(builder);
        }
    }
    return cl.entries;
}

}  // namespace

// ============================================================================ driver
bool placeNamedFeature(World& world, JavaRandom& rng, const std::string& feature, BlockPos pos) {
    static std::mutex blMutex;
    static std::unique_ptr<Bl> cached;
    static int cachedVersion = -1;
    {
        std::lock_guard<std::mutex> lock(blMutex);
        if (cachedVersion != blockRegistryVersion()) { cached = std::make_unique<Bl>(makeBl()); cachedVersion = blockRegistryVersion(); }
    }
    Ctx ctx{world, rng, *cached};
    ctx.worldRandom = JavaRandom(coordinateRandom(pos.x, pos.y, pos.z));
    Cf cf;
    static const std::unordered_map<std::string, Feat> kinds = {
        {"NORMAL_TREE", Feat::TreeNormal}, {"SPRUCE_TREE", Feat::TreeSpruce}, {"PINE_TREE", Feat::TreePine},
        {"SAVANNA_TREE", Feat::TreeSavanna}, {"CACTUS", Feat::Cactus}, {"PLAIN_FLOWER", Feat::FlowerPlains},
        {"TAIGA_GRASS", Feat::TaigaGrass}, {"SWEET_BERRY_BUSH", Feat::SweetBerryBush}, {"HAY_PILE", Feat::BlockPile},
        {"MELON_PILE", Feat::BlockPile}, {"PUMPKIN_PILE", Feat::BlockPile}, {"SNOW_PILE", Feat::BlockPile}, {"ICE_PILE", Feat::BlockPile},
        // saplings (Tree.getTreeFeature / BigTree.getBigTreeFeature)
        {"FANCY_TREE", Feat::TreeFancy}, {"BIRCH_TREE", Feat::TreeBirch}, {"MEGA_JUNGLE_TREE", Feat::TreeMegaJungle},
        {"MEGA_SPRUCE_TREE", Feat::TreeMegaSpruce}, {"MEGA_PINE_TREE", Feat::TreeMegaPine}, {"DARK_OAK_TREE", Feat::TreeDarkOak}};
    if (feature == "JUNGLE_SAPLING_TREE")  // JungleTree: new TreeFeature(4 + rand(7), jungle log / leaves, no vines)
        return treeOak(ctx, pos, {ctx.b.jungleLog, ctx.b.jungleLeaves}, 4 + rng.nextInt(7), false);
    auto it = kinds.find(feature);
    if (it == kinds.end()) return false;
    cf.kind = it->second;
    if (feature == "MELON_PILE") cf.size = 1;
    else if (feature == "PUMPKIN_PILE") cf.size = 2;
    else if (feature == "SNOW_PILE") cf.size = 3;
    else if (feature == "ICE_PILE") cf.size = 4;
    return place(ctx, cf, pos);
}

void decorateChunk(World& world, int64_t worldSeed, int cx, int cz) {
    static std::mutex blMutex;
    static std::unique_ptr<Bl> cachedBl;
    static int cachedVersion = -1;
    {
        std::lock_guard<std::mutex> lock(blMutex);
        if (cachedVersion != blockRegistryVersion()) { cachedBl = std::make_unique<Bl>(makeBl()); cachedVersion = blockRegistryVersion(); }
    }
    const Bl& bl = *cachedBl;
    JavaRandom rng;
    const int64_t decorationSeed = rng.setDecorationSeed(worldSeed, cx * 16, cz * 16);
    const BlockPos origin{cx * 16, 0, cz * 16};
    const BiomeInfo& biome = biomeInfo(world.getBiome(origin.x + 8, origin.z + 8));
    const std::vector<Entry>& list = featuresFor(biome.id, bl);
    Ctx ctx{world, rng, bl};
    ctx.worldRandom = JavaRandom(decorationSeed);  // stands in for the world's shared Random (pumpkins, fossils)
    for (int stage = 0; stage < 8; ++stage) {
        int index = 0;
        for (const Entry& e : list) {
            if (static_cast<int>(e.stage) != stage) continue;
            rng.setFeatureSeed(decorationSeed, index, stage);
            ++index;
            if (e.feature->kind == Feat::None) continue;
            forPositions(ctx, e, origin, [&](BlockPos p) { place(ctx, *e.feature, p); });
        }
    }
    runStructurePostProcessing(world);
}

}  // namespace mc::gen
