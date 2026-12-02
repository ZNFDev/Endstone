#pragma once
// Port of NetherChunkGenerator + NetherSurfaceBuilder for the 1.14 Nether.
// The Nether is a 128-block-high cave world: 3D density noise carved into netherrack, a lava sea at y=32,
// a bedrock floor and roof, and the surface patches of soul sand and gravel that vanilla's Nether biomes use.
#include <cstdint>
#include <memory>

#include "world/Chunk.hpp"
#include "world/gen/Noise.hpp"

namespace mc {
class World;
}

namespace mc::gen {

class NetherGenerator {
public:
    explicit NetherGenerator(int64_t seed);

    // Terrain, lava sea, bedrock and the surface patch layer.
    void generateBase(Chunk& chunk) const;

    // Nether decoration: quartz, magma, glowstone, lava springs, fire and mushrooms.
    void decorate(World& world, int cx, int cz) const;

    // Top y + 1 of the terrain at (x, z) without generating a chunk (Heightmap query).
    int terrainHeight(int x, int z) const;

    int64_t seed() const { return seed_; }

private:
    static constexpr int kHorizontalGranularity = 4;
    static constexpr int kVerticalGranularity = 8;
    static constexpr int kNoiseSizeX = 16 / kHorizontalGranularity;
    static constexpr int kNoiseSizeZ = 16 / kHorizontalGranularity;
    static constexpr int kNoiseSizeY = 128 / kVerticalGranularity;
    static constexpr int kColumnSize = kNoiseSizeY + 1;
    static constexpr int kSeaLevel = 32;

    double sampleNoise(int x, int y, int z) const;
    void fillNoiseColumn(double* column, int cellX, int cellZ) const;

    int64_t seed_;
    std::unique_ptr<OctavesNoise> minLimit_, maxLimit_, mainNoise_, surfaceNoise_;
    double densityOffset_[kColumnSize];
};

}  // namespace mc::gen
