#pragma once
// Biome registry ported from net.minecraft.world.biome.Biomes / Biome (1.14). Ids, depth, scale,
// climate, category, mutation parents and surface configs are generated from the Java classes.
#include <cstdint>

#include "world/Block.hpp"

namespace mc {

enum class BiomeId : uint8_t {
    Ocean = 0,
    Plains = 1,
    Desert = 2,
    Mountains = 3,
    Forest = 4,
    Taiga = 5,
    Swamp = 6,
    River = 7,
    Nether = 8,
    TheEnd = 9,
    FrozenOcean = 10,
    FrozenRiver = 11,
    SnowyTundra = 12,
    SnowyMountains = 13,
    MushroomFields = 14,
    MushroomFieldShore = 15,
    Beach = 16,
    DesertHills = 17,
    WoodedHills = 18,
    TaigaHills = 19,
    MountainEdge = 20,
    Jungle = 21,
    JungleHills = 22,
    JungleEdge = 23,
    DeepOcean = 24,
    StoneShore = 25,
    SnowyBeach = 26,
    BirchForest = 27,
    BirchForestHills = 28,
    DarkForest = 29,
    SnowyTaiga = 30,
    SnowyTaigaHills = 31,
    GiantTreeTaiga = 32,
    GiantTreeTaigaHills = 33,
    WoodedMountains = 34,
    Savanna = 35,
    SavannaPlateau = 36,
    Badlands = 37,
    WoodedBadlandsPlateau = 38,
    BadlandsPlateau = 39,
    SmallEndIslands = 40,
    EndMidlands = 41,
    EndHighlands = 42,
    EndBarrens = 43,
    WarmOcean = 44,
    LukewarmOcean = 45,
    ColdOcean = 46,
    DeepWarmOcean = 47,
    DeepLukewarmOcean = 48,
    DeepColdOcean = 49,
    DeepFrozenOcean = 50,
    TheVoid = 127,
    SunflowerPlains = 129,
    DesertLakes = 130,
    GravellyMountains = 131,
    FlowerForest = 132,
    TaigaMountains = 133,
    SwampHills = 134,
    IceSpikes = 140,
    ModifiedJungle = 149,
    ModifiedJungleEdge = 151,
    TallBirchForest = 155,
    TallBirchHills = 156,
    DarkForestHills = 157,
    SnowyTaigaMountains = 158,
    GiantSpruceTaiga = 160,
    GiantSpruceTaigaHills = 161,
    ModifiedGravellyMountains = 162,
    ShatteredSavanna = 163,
    ShatteredSavannaPlateau = 164,
    ErodedBadlands = 165,
    ModifiedWoodedBadlandsPlateau = 166,
    ModifiedBadlandsPlateau = 167,
    BambooJungle = 168,
    BambooJungleHills = 169
};

enum class BiomeCategory : uint8_t {
    NONE, TAIGA, EXTREME_HILLS, JUNGLE, MESA, PLAINS, SAVANNA, ICY, THEEND, BEACH, FOREST, OCEAN, DESERT, RIVER, SWAMP,
    MUSHROOM, NETHER
};
enum class RainType : uint8_t { None, Rain, Snow };
enum class TempCategory : uint8_t { Ocean, Cold, Medium, Warm };
enum class SurfaceKind : uint8_t {
    DEFAULT, MOUNTAIN, SHATTERED_SAVANNA, GRAVELLY_MOUNTAIN, GIANT_TREE_TAIGA, SWAMP, BADLANDS, WOODED_BADLANDS,
    ERODED_BADLANDS, FROZEN_OCEAN, NETHER, NOPE
};
enum class TreeKind : uint8_t { None, Oak, Birch, Spruce, Mixed, Jungle };

struct BiomeInfo {
    int id = -1;
    const char* key = "";
    const char* name = "";
    SurfaceKind surface = SurfaceKind::DEFAULT;
    const char *topKey = "", *underKey = "", *underwaterKey = "";
    BlockId top = BlockId::Stone, under = BlockId::Stone, underwater = BlockId::Gravel;  // resolved by initBiomeBlocks()
    BiomeCategory category = BiomeCategory::NONE;
    RainType rain = RainType::Rain;
    float depth = 0, scale = 0, temperature = 0.5f, downfall = 0.5f;
    uint32_t waterColor = 0x3F76E4;
    uint32_t waterFogColor = 0x050533;  // Biome.waterFogColor: underwater fog
    int parent = -1;             // base biome if this is a mutation
    // Client colours: 0 = sample the grass/foliage colormap.
    uint32_t grassColor = 0, foliageColor = 0;
    bool darkForestTint = false;
    // Decoration (approximation of the per-biome feature lists)
    TreeKind trees = TreeKind::None;
    int treesPerChunk = 0, grassPerChunk = 0, flowersPerChunk = 0, cactiPerChunk = 0;
    bool valid = false;

    bool isMutation() const { return parent >= 0; }
    TempCategory tempCategory() const {
        if (category == BiomeCategory::OCEAN) return TempCategory::Ocean;
        if (temperature < 0.2f) return TempCategory::Cold;
        return temperature < 1.0f ? TempCategory::Medium : TempCategory::Warm;
    }
};

const BiomeInfo& biomeInfo(BiomeId id);
inline const BiomeInfo& biomeInfo(int id) { return biomeInfo(static_cast<BiomeId>(id & 255)); }
// Biome.getMutationForBiome: the mutation registered for `base`, or -1.
int mutationOf(int base);
// Resolves the surface block keys against the block registry (called at the end of initBlocks()).
void initBiomeBlocks();

}  // namespace mc
