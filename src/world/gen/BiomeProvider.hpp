#pragma once
#include "world/Biome.hpp"
#include "world/gen/Layers.hpp"

namespace mc::gen {

// OverworldBiomeProvider: biome lookups backed by the vanilla layer stack.
class BiomeProvider {
public:
    explicit BiomeProvider(int64_t worldSeed, bool largeBiomes = false) : layers_(buildOverworldLayers(worldSeed, largeBiomes)) {}

    // Biome at a block column (the Voronoi-zoomed layer).
    BiomeId getBiome(int blockX, int blockZ) const {
        return static_cast<BiomeId>(layers_.biomeFactory->get(blockX, blockZ) & 255);
    }
    // Biome used for terrain shaping at noise-cell coordinates (1 cell = 4 blocks): func_222366_b.
    BiomeId getNoiseBiome(int cellX, int cellZ) const {
        return static_cast<BiomeId>(layers_.genBiomes->get(cellX, cellZ) & 255);
    }

private:
    OverworldLayers layers_;
};

}  // namespace mc::gen
