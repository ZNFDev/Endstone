#pragma once
// Port of EndChunkGenerator + EndBiomeProvider + EndSpikeFeature + EndPodiumFeature for the 1.14 End.
// The End is a floating end-stone island field: a 3D density noise carved against a noise "shelf" value,
// the central island inside a 4096-chunk-radius circle, and the lonely outer islands beyond it.
#include <cstdint>
#include <memory>
#include <vector>

#include "world/Chunk.hpp"
#include "world/gen/Noise.hpp"

namespace mc {
class World;
}

namespace mc::gen {

class EndGenerator {
public:
    struct Spike {
        int centerX = 0, centerZ = 0, radius = 0, height = 0;
        bool guarded = false;
    };

    explicit EndGenerator(int64_t seed);

    void generateBase(Chunk& chunk) const;
    void decorate(World& world, int cx, int cz) const;
    int terrainHeight(int x, int z) const;

    // EndBiomeProvider.getBiome in world coordinates.
    BiomeId biomeAt(int x, int z) const;

    // EndSpikeFeature.getSpikes(world) for a given world seed (10 towers around the centre).
    static std::vector<Spike> spikes(int64_t worldSeed);

    static int podiumY(const World& world);
    static void activatePodium(World& world, bool egg);
    int64_t seed() const { return seed_; }

private:
    static constexpr int kHorizontalGranularity = 8;
    static constexpr int kVerticalGranularity = 4;
    static constexpr int kNoiseSizeX = 16 / kHorizontalGranularity;
    static constexpr int kNoiseSizeZ = 16 / kHorizontalGranularity;
    static constexpr int kNoiseSizeY = 128 / kVerticalGranularity;
    static constexpr int kColumnSize = kNoiseSizeY + 1;
    static constexpr int kSeaLevel = 0;

    double sampleNoise(int x, int y, int z) const;
    void fillNoiseColumn(double* column, int cellX, int cellZ) const;
    // EndBiomeProvider.func_222365_c: the shelf value that decides island shape and biome.
    float shelf(int x, int z) const;

    int64_t seed_;
    std::unique_ptr<SimplexNoise> shelfNoise_;
    std::unique_ptr<OctavesNoise> minLimit_, maxLimit_, mainNoise_;
};

}  // namespace mc::gen
