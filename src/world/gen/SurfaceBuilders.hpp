#pragma once
#include <array>
#include <cstdint>
#include <memory>

#include "core/JavaRandom.hpp"
#include "world/Biome.hpp"
#include "world/Chunk.hpp"
#include "world/gen/Noise.hpp"

namespace mc::gen {

// Ports of net.minecraft.world.gen.surfacebuilders.* (default, mountain, savanna, gravelly, giant
// tree taiga, swamp, badlands x3, frozen ocean).
class SurfaceBuilders {
public:
    explicit SurfaceBuilders(int64_t worldSeed);
    void build(const BiomeInfo& biome, JavaRandom& rng, Chunk& chunk, int x, int z, int startHeight, double noise) const;

private:
    struct Config { BlockId top, under, underwater; };
    void defaultBuild(JavaRandom& rng, Chunk& chunk, const BiomeInfo& biome, int x, int z, int startHeight, double noise,
                      const Config& cfg) const;
    void badlands(JavaRandom& rng, Chunk& chunk, const BiomeInfo& biome, int x, int z, int startHeight, double noise,
                  SurfaceKind kind) const;
    void frozenOcean(JavaRandom& rng, Chunk& chunk, const BiomeInfo& biome, int x, int z, int startHeight, double noise) const;
    void swamp(JavaRandom& rng, Chunk& chunk, const BiomeInfo& biome, int x, int z, int startHeight, double noise) const;
    BlockId bandAt(int x, int y, int z) const;
    bool isTerracotta(BlockId b) const { return terracotta_[static_cast<int>(b)]; }

    std::unique_ptr<PerlinNoise> badlandsA_, badlandsB_, clay_;     // Badlands: 4 levels, 1, 1
    std::unique_ptr<PerlinNoise> frozenA_, frozenB_;                // FrozenOcean: 4 levels, 1
    std::unique_ptr<PerlinNoise> info_;                             // Biome.INFO_NOISE
    std::array<BlockId, 64> bands_{};
    std::array<bool, kMaxBlockIds> terracotta_{};
    BlockId air_, stone_, water_, gravel_, ice_, packedIce_, snowBlock_, sand_, sandstone_, coarseDirt_, grass_,
        podzol_, whiteT_, orangeT_, plainT_, yellowT_, brownT_, redT_, lightGrayT_;
    int64_t seed_;
};

}  // namespace mc::gen
