#include "world/Biome.hpp"

#include <array>
#include <cctype>
#include <deque>
#include <string>
#include <unordered_map>

namespace mc {

namespace {

using SB = SurfaceKind;
using Cat = BiomeCategory;
using Rain = RainType;

struct Row {
    int id;
    const char* key;
    SurfaceKind surface;
    const char *top, *under, *underwater;
    BiomeCategory category;
    RainType rain;
    float depth, scale, temperature, downfall;
    int waterColor;
    int parent;
};

const Row kRows[] = {
    {0, "ocean", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::OCEAN, Rain::Rain, -1.0f, 0.1f, 0.5f, 0.5f, 4159204, -1},
    {1, "plains", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::PLAINS, Rain::Rain, 0.125f, 0.05f, 0.8f, 0.4f, 4159204, -1},
    {2, "desert", SB::DEFAULT, "sand", "sand", "gravel", Cat::DESERT, Rain::None, 0.125f, 0.05f, 2.0f, 0.0f, 4159204, -1},
    {3, "mountains", SB::MOUNTAIN, "grass_block", "dirt", "gravel", Cat::EXTREME_HILLS, Rain::Rain, 1.0f, 0.5f, 0.2f, 0.3f, 4159204, -1},
    {4, "forest", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.1f, 0.2f, 0.7f, 0.8f, 4159204, -1},
    {5, "taiga", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Rain, 0.2f, 0.2f, 0.25f, 0.8f, 4159204, -1},
    {6, "swamp", SB::SWAMP, "grass_block", "dirt", "gravel", Cat::SWAMP, Rain::Rain, -0.2f, 0.1f, 0.8f, 0.9f, 6388580, -1},
    {7, "river", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::RIVER, Rain::Rain, -0.5f, 0.0f, 0.5f, 0.5f, 4159204, -1},
    {8, "nether", SB::NETHER, "netherrack", "netherrack", "netherrack", Cat::NETHER, Rain::None, 0.1f, 0.2f, 2.0f, 0.0f, 4159204, -1},
    {9, "the_end", SB::DEFAULT, "end_stone", "end_stone", "end_stone", Cat::THEEND, Rain::None, 0.1f, 0.2f, 0.5f, 0.5f, 4159204, -1},
    {10, "frozen_ocean", SB::FROZEN_OCEAN, "grass_block", "dirt", "gravel", Cat::OCEAN, Rain::Snow, -1.0f, 0.1f, 0.0f, 0.5f, 3750089, -1},
    {11, "frozen_river", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::RIVER, Rain::Snow, -0.5f, 0.0f, 0.0f, 0.5f, 3750089, -1},
    {12, "snowy_tundra", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::ICY, Rain::Snow, 0.125f, 0.05f, 0.0f, 0.5f, 4159204, -1},
    {13, "snowy_mountains", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::ICY, Rain::Snow, 0.45f, 0.3f, 0.0f, 0.5f, 4159204, -1},
    {14, "mushroom_fields", SB::DEFAULT, "mycelium", "dirt", "gravel", Cat::MUSHROOM, Rain::Rain, 0.2f, 0.3f, 0.9f, 1.0f, 4159204, -1},
    {15, "mushroom_field_shore", SB::DEFAULT, "mycelium", "dirt", "gravel", Cat::MUSHROOM, Rain::Rain, 0.0f, 0.025f, 0.9f, 1.0f, 4159204, -1},
    {16, "beach", SB::DEFAULT, "sand", "sand", "gravel", Cat::BEACH, Rain::Rain, 0.0f, 0.025f, 0.8f, 0.4f, 4159204, -1},
    {17, "desert_hills", SB::DEFAULT, "sand", "sand", "gravel", Cat::DESERT, Rain::None, 0.45f, 0.3f, 2.0f, 0.0f, 4159204, -1},
    {18, "wooded_hills", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.45f, 0.3f, 0.7f, 0.8f, 4159204, -1},
    {19, "taiga_hills", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Rain, 0.45f, 0.3f, 0.25f, 0.8f, 4159204, -1},
    {20, "mountain_edge", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::EXTREME_HILLS, Rain::Rain, 0.8f, 0.3f, 0.2f, 0.3f, 4159204, -1},
    {21, "jungle", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::JUNGLE, Rain::Rain, 0.1f, 0.2f, 0.95f, 0.9f, 4159204, -1},
    {22, "jungle_hills", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::JUNGLE, Rain::Rain, 0.45f, 0.3f, 0.95f, 0.9f, 4159204, -1},
    {23, "jungle_edge", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::JUNGLE, Rain::Rain, 0.1f, 0.2f, 0.95f, 0.8f, 4159204, -1},
    {24, "deep_ocean", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::OCEAN, Rain::Rain, -1.8f, 0.1f, 0.5f, 0.5f, 4159204, -1},
    {25, "stone_shore", SB::DEFAULT, "stone", "stone", "gravel", Cat::NONE, Rain::Rain, 0.1f, 0.8f, 0.2f, 0.3f, 4159204, -1},
    {26, "snowy_beach", SB::DEFAULT, "sand", "sand", "gravel", Cat::BEACH, Rain::Snow, 0.0f, 0.025f, 0.05f, 0.3f, 4020182, -1},
    {27, "birch_forest", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.1f, 0.2f, 0.6f, 0.6f, 4159204, -1},
    {28, "birch_forest_hills", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.45f, 0.3f, 0.6f, 0.6f, 4159204, -1},
    {29, "dark_forest", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.1f, 0.2f, 0.7f, 0.8f, 4159204, -1},
    {30, "snowy_taiga", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Snow, 0.2f, 0.2f, -0.5f, 0.4f, 4020182, -1},
    {31, "snowy_taiga_hills", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Snow, 0.45f, 0.3f, -0.5f, 0.4f, 4020182, -1},
    {32, "giant_tree_taiga", SB::GIANT_TREE_TAIGA, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Rain, 0.2f, 0.2f, 0.3f, 0.8f, 4159204, -1},
    {33, "giant_tree_taiga_hills", SB::GIANT_TREE_TAIGA, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Rain, 0.45f, 0.3f, 0.3f, 0.8f, 4159204, -1},
    {34, "wooded_mountains", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::EXTREME_HILLS, Rain::Rain, 1.0f, 0.5f, 0.2f, 0.3f, 4159204, -1},
    {35, "savanna", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::SAVANNA, Rain::None, 0.125f, 0.05f, 1.2f, 0.0f, 4159204, -1},
    {36, "savanna_plateau", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::SAVANNA, Rain::None, 1.5f, 0.025f, 1.0f, 0.0f, 4159204, -1},
    {37, "badlands", SB::BADLANDS, "red_sand", "white_terracotta", "gravel", Cat::MESA, Rain::None, 0.1f, 0.2f, 2.0f, 0.0f, 4159204, -1},
    {38, "wooded_badlands_plateau", SB::WOODED_BADLANDS, "red_sand", "white_terracotta", "gravel", Cat::MESA, Rain::None, 1.5f, 0.025f, 2.0f, 0.0f, 4159204, -1},
    {39, "badlands_plateau", SB::BADLANDS, "red_sand", "white_terracotta", "gravel", Cat::MESA, Rain::None, 1.5f, 0.025f, 2.0f, 0.0f, 4159204, -1},
    {40, "small_end_islands", SB::DEFAULT, "end_stone", "end_stone", "end_stone", Cat::THEEND, Rain::None, 0.1f, 0.2f, 0.5f, 0.5f, 4159204, -1},
    {41, "end_midlands", SB::DEFAULT, "end_stone", "end_stone", "end_stone", Cat::THEEND, Rain::None, 0.1f, 0.2f, 0.5f, 0.5f, 4159204, -1},
    {42, "end_highlands", SB::DEFAULT, "end_stone", "end_stone", "end_stone", Cat::THEEND, Rain::None, 0.1f, 0.2f, 0.5f, 0.5f, 4159204, -1},
    {43, "end_barrens", SB::DEFAULT, "end_stone", "end_stone", "end_stone", Cat::THEEND, Rain::None, 0.1f, 0.2f, 0.5f, 0.5f, 4159204, -1},
    {44, "warm_ocean", SB::DEFAULT, "sand", "sand", "sand", Cat::OCEAN, Rain::Rain, -1.0f, 0.1f, 0.5f, 0.5f, 4445678, -1},
    {45, "lukewarm_ocean", SB::DEFAULT, "grass_block", "dirt", "sand", Cat::OCEAN, Rain::Rain, -1.0f, 0.1f, 0.5f, 0.5f, 4566514, -1},
    {46, "cold_ocean", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::OCEAN, Rain::Rain, -1.0f, 0.1f, 0.5f, 0.5f, 4020182, -1},
    {47, "deep_warm_ocean", SB::DEFAULT, "sand", "sand", "sand", Cat::OCEAN, Rain::Rain, -1.8f, 0.1f, 0.5f, 0.5f, 4445678, -1},
    {48, "deep_lukewarm_ocean", SB::DEFAULT, "grass_block", "dirt", "sand", Cat::OCEAN, Rain::Rain, -1.8f, 0.1f, 0.5f, 0.5f, 4566514, -1},
    {49, "deep_cold_ocean", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::OCEAN, Rain::Rain, -1.8f, 0.1f, 0.5f, 0.5f, 4020182, -1},
    {50, "deep_frozen_ocean", SB::FROZEN_OCEAN, "grass_block", "dirt", "gravel", Cat::OCEAN, Rain::Rain, -1.8f, 0.1f, 0.5f, 0.5f, 3750089, -1},
    {127, "the_void", SB::NOPE, "stone", "stone", "gravel", Cat::NONE, Rain::None, 0.1f, 0.2f, 0.5f, 0.5f, 4159204, -1},
    {129, "sunflower_plains", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::PLAINS, Rain::Rain, 0.125f, 0.05f, 0.8f, 0.4f, 4159204, 1},
    {130, "desert_lakes", SB::DEFAULT, "sand", "sand", "gravel", Cat::DESERT, Rain::None, 0.225f, 0.25f, 2.0f, 0.0f, 4159204, 2},
    {131, "gravelly_mountains", SB::GRAVELLY_MOUNTAIN, "grass_block", "dirt", "gravel", Cat::EXTREME_HILLS, Rain::Rain, 1.0f, 0.5f, 0.2f, 0.3f, 4159204, 3},
    {132, "flower_forest", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.1f, 0.4f, 0.7f, 0.8f, 4159204, 4},
    {133, "taiga_mountains", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Rain, 0.3f, 0.4f, 0.25f, 0.8f, 4159204, 5},
    {134, "swamp_hills", SB::SWAMP, "grass_block", "dirt", "gravel", Cat::SWAMP, Rain::Rain, -0.1f, 0.3f, 0.8f, 0.9f, 6388580, 6},
    {140, "ice_spikes", SB::DEFAULT, "snow_block", "dirt", "gravel", Cat::ICY, Rain::Snow, 0.425f, 0.45000002f, 0.0f, 0.5f, 4159204, 12},
    {149, "modified_jungle", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::JUNGLE, Rain::Rain, 0.2f, 0.4f, 0.95f, 0.9f, 4159204, 21},
    {151, "modified_jungle_edge", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::JUNGLE, Rain::Rain, 0.2f, 0.4f, 0.95f, 0.8f, 4159204, 23},
    {155, "tall_birch_forest", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.2f, 0.4f, 0.6f, 0.6f, 4159204, 27},
    {156, "tall_birch_hills", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.55f, 0.5f, 0.6f, 0.6f, 4159204, 28},
    {157, "dark_forest_hills", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::FOREST, Rain::Rain, 0.2f, 0.4f, 0.7f, 0.8f, 4159204, 29},
    {158, "snowy_taiga_mountains", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Snow, 0.3f, 0.4f, -0.5f, 0.4f, 4020182, 30},
    {160, "giant_spruce_taiga", SB::GIANT_TREE_TAIGA, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Rain, 0.2f, 0.2f, 0.25f, 0.8f, 4159204, 32},
    {161, "giant_spruce_taiga_hills", SB::GIANT_TREE_TAIGA, "grass_block", "dirt", "gravel", Cat::TAIGA, Rain::Rain, 0.2f, 0.2f, 0.25f, 0.8f, 4159204, 33},
    {162, "modified_gravelly_mountains", SB::GRAVELLY_MOUNTAIN, "grass_block", "dirt", "gravel", Cat::EXTREME_HILLS, Rain::Rain, 1.0f, 0.5f, 0.2f, 0.3f, 4159204, 34},
    {163, "shattered_savanna", SB::SHATTERED_SAVANNA, "grass_block", "dirt", "gravel", Cat::SAVANNA, Rain::None, 0.3625f, 1.225f, 1.1f, 0.0f, 4159204, 35},
    {164, "shattered_savanna_plateau", SB::SHATTERED_SAVANNA, "grass_block", "dirt", "gravel", Cat::SAVANNA, Rain::None, 1.05f, 1.2125001f, 1.0f, 0.0f, 4159204, 36},
    {165, "eroded_badlands", SB::ERODED_BADLANDS, "red_sand", "white_terracotta", "gravel", Cat::MESA, Rain::None, 0.1f, 0.2f, 2.0f, 0.0f, 4159204, 37},
    {166, "modified_wooded_badlands_plateau", SB::WOODED_BADLANDS, "red_sand", "white_terracotta", "gravel", Cat::MESA, Rain::None, 0.45f, 0.3f, 2.0f, 0.0f, 4159204, 38},
    {167, "modified_badlands_plateau", SB::BADLANDS, "red_sand", "white_terracotta", "gravel", Cat::MESA, Rain::None, 0.45f, 0.3f, 2.0f, 0.0f, 4159204, 39},
    {168, "bamboo_jungle", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::JUNGLE, Rain::Rain, 0.1f, 0.2f, 0.95f, 0.9f, 4159204, -1},
    {169, "bamboo_jungle_hills", SB::DEFAULT, "grass_block", "dirt", "gravel", Cat::JUNGLE, Rain::Rain, 0.45f, 0.3f, 0.95f, 0.9f, 4159204, -1},
};

struct Deco { TreeKind trees; int treeCount, grass, flowers, cacti; };

// Approximates the biome feature lists (trees, grass, flowers, cacti per chunk).
Deco decorationFor(const std::string& k) {
    using T = TreeKind;
    static const std::unordered_map<std::string, Deco> m = {
        {"plains", {T::Oak, 0, 14, 4, 0}},
        {"desert", {T::None, 0, 0, 0, 10}}, {"desert_hills", {T::None, 0, 0, 0, 10}},
        {"forest", {T::Mixed, 10, 4, 2, 0}}, {"wooded_hills", {T::Mixed, 10, 4, 1, 0}},
        {"birch_forest", {T::Birch, 10, 4, 2, 0}}, {"birch_forest_hills", {T::Birch, 10, 4, 1, 0}},
        {"dark_forest", {T::Oak, 8, 4, 0, 0}}, {"taiga", {T::Spruce, 10, 8, 0, 0}},
        {"taiga_hills", {T::Spruce, 10, 6, 0, 0}}, {"snowy_taiga", {T::Spruce, 10, 4, 0, 0}},
        {"snowy_taiga_hills", {T::Spruce, 10, 4, 0, 0}}, {"giant_tree_taiga", {T::Spruce, 7, 8, 0, 0}},
        {"giant_tree_taiga_hills", {T::Spruce, 7, 8, 0, 0}}, {"mountains", {T::Spruce, 1, 1, 0, 0}},
        {"wooded_mountains", {T::Spruce, 3, 2, 0, 0}}, {"mountain_edge", {T::Spruce, 3, 2, 0, 0}},
        {"swamp", {T::Oak, 2, 6, 1, 0}}, {"savanna", {T::Oak, 1, 20, 0, 0}}, {"savanna_plateau", {T::Oak, 1, 20, 0, 0}},
        {"wooded_badlands_plateau", {T::Oak, 5, 0, 0, 0}}, {"badlands", {T::None, 0, 0, 0, 2}},
        {"badlands_plateau", {T::None, 0, 0, 0, 2}}, {"jungle", {T::Jungle, 24, 24, 2, 0}},
        {"jungle_hills", {T::Jungle, 24, 24, 2, 0}}, {"bamboo_jungle", {T::Jungle, 16, 20, 0, 0}},
        {"bamboo_jungle_hills", {T::Jungle, 16, 20, 0, 0}}, {"jungle_edge", {T::Jungle, 2, 12, 0, 0}},
        {"flower_forest", {T::Mixed, 6, 4, 10, 0}}, {"sunflower_plains", {T::Oak, 0, 14, 6, 0}},
    };
    auto it = m.find(k);
    return it == m.end() ? Deco{T::None, 0, 0, 0, 0} : it->second;
}

std::string pretty(const char* key) {
    std::string s = key;
    bool up = true;
    for (char& c : s) {
        if (c == '_') { c = ' '; up = true; }
        else if (up) { c = static_cast<char>(std::toupper(static_cast<unsigned char>(c))); up = false; }
    }
    return s;
}

std::array<BiomeInfo, 256> g_biomes;
std::array<int, 256> g_mutationOf;
std::deque<std::string> g_names;

struct Init {
    Init() {
        g_mutationOf.fill(-1);
        for (const Row& r : kRows) {
            BiomeInfo& b = g_biomes[r.id];
            b.id = r.id; b.key = r.key;
            g_names.push_back(pretty(r.key)); b.name = g_names.back().c_str();
            b.surface = r.surface; b.topKey = r.top; b.underKey = r.under; b.underwaterKey = r.underwater;
            b.category = r.category; b.rain = r.rain; b.depth = r.depth; b.scale = r.scale;
            b.temperature = r.temperature; b.downfall = r.downfall;
            b.waterColor = static_cast<uint32_t>(r.waterColor); b.parent = r.parent; b.valid = true;
            {
                const std::string key = r.key;
                if (key == "warm_ocean" || key == "deep_warm_ocean") b.waterFogColor = 270131;
                else if (key == "lukewarm_ocean" || key == "deep_lukewarm_ocean") b.waterFogColor = 267827;
                else if (key == "swamp" || key == "swamp_hills") b.waterFogColor = 2302743;
            }

            // Client-side colour overrides (Biome / SwampBiome / BadlandsBiome / DarkForestBiome)
            const std::string k = r.key;
            if (k == "swamp" || k == "swamp_hills") { b.grassColor = b.foliageColor = 0x6A7039; }
            if (r.category == BiomeCategory::MESA) { b.grassColor = 0x90814D; b.foliageColor = 0x9E814D; }
            if (k == "dark_forest" || k == "dark_forest_hills") b.darkForestTint = true;

            // Mutations inherit the decoration of their base biome.
            std::string deco = k;
            if (r.parent >= 0) for (const Row& p : kRows) if (p.id == r.parent) deco = p.key;
            const Deco d = decorationFor(deco);
            b.trees = d.trees; b.treesPerChunk = d.treeCount; b.grassPerChunk = d.grass;
            b.flowersPerChunk = d.flowers; b.cactiPerChunk = d.cacti;

            // Biomes.register: MUTATION_TO_BASE_ID_MAP.put(mutation, baseId) -- last registration wins.
            if (r.parent >= 0) g_mutationOf[r.parent] = r.id;
        }
    }
} g_init;

}  // namespace

const BiomeInfo& biomeInfo(BiomeId id) {
    const BiomeInfo& b = g_biomes[static_cast<size_t>(id)];
    return b.valid ? b : g_biomes[1];  // unknown ids fall back to plains
}

int mutationOf(int base) { return base >= 0 && base < 256 ? g_mutationOf[base] : -1; }

void initBiomeBlocks() {
    for (BiomeInfo& b : g_biomes) {
        if (!b.valid) continue;
        b.top = findBlock(b.topKey);
        b.under = findBlock(b.underKey);
        b.underwater = findBlock(b.underwaterKey);
    }
}

}  // namespace mc
