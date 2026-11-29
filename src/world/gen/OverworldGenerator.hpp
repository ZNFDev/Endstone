#pragma once
#include <memory>
#include <vector>

#include "core/JavaRandom.hpp"
#include "world/Chunk.hpp"
#include "world/gen/BiomeProvider.hpp"
#include "world/gen/Carvers.hpp"
#include "world/gen/Noise.hpp"
#include "world/gen/SurfaceBuilders.hpp"

namespace mc::gen {

// Jigsaw structures near a chunk (NoiseChunkGenerator.makeBase): terrain is pulled towards rigid pieces and junctions.
struct TerrainAdaptation {
    struct Piece { int minX, minY, minZ, maxX, maxZ, groundLevelDelta; };
    struct Junction { int x, groundY, z; };
    std::vector<Piece> rigid;
    std::vector<Junction> junctions;
    bool empty() const { return rigid.empty() && junctions.empty(); }
};

// Port of NoiseChunkGenerator + OverworldChunkGenerator (terrain shape, surface, bedrock).
class OverworldGenerator {
public:
    explicit OverworldGenerator(int64_t seed);

    // Fills terrain, surface layers, bedrock and the chunk biome grid.
    void generateBase(Chunk& chunk, const TerrainAdaptation* adapt = nullptr) const;

    // NoiseChunkGenerator.func_222529_a: top y + 1 of the terrain at (x, z) without generating a
    // chunk. `includeWater` selects WORLD_SURFACE (true) or OCEAN_FLOOR (false).
    int terrainHeight(int x, int z, bool includeWater) const;

    const BiomeProvider& biomes() const { return biomes_; }
    int64_t seed() const { return seed_; }

private:
    static constexpr int kHorizontalGranularity = 4;  // noise cell width (blocks)
    static constexpr int kVerticalGranularity = 8;    // noise cell height (blocks)
    static constexpr int kNoiseSizeX = 16 / kHorizontalGranularity;
    static constexpr int kNoiseSizeZ = 16 / kHorizontalGranularity;
    static constexpr int kNoiseSizeY = 256 / kVerticalGranularity;
    static constexpr int kColumnSize = kNoiseSizeY + 1;

    double sampleNoise(int x, int y, int z, double xzScale, double yScale, double mainXz,
                       double mainY) const;
    void fillNoiseColumn(double* column, int cellX, int cellZ) const;
    void biomeDepthScale(int cellX, int cellZ, double out[2]) const;
    double depthNoise(int cellX, int cellZ) const;
    static double densityOffset(double depth, double scale, int y);

    void makeBedrock(Chunk& chunk, JavaRandom& rng) const;

    int64_t seed_;
    BiomeProvider biomes_;
    SurfaceBuilders surfaces_;
    Carvers carvers_;
    // Noise instances are created in the exact order vanilla consumes the seeded RNG.
    std::unique_ptr<OctavesNoise> minLimit_, maxLimit_, mainNoise_, depthNoise_;
    std::unique_ptr<PerlinNoise> surfaceDepth_;
    float biomeWeights_[25];
};

}  // namespace mc::gen
