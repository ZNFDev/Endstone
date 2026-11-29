#pragma once
// Port of net.minecraft.world.gen.layer.* / area.* : the lazy "GenLayer" stack that decides which
// biome lives at every position of the world. Bit-compatible with vanilla 1.14, so the same seed
// produces the same biome map.
#include <cstdint>
#include <functional>
#include <memory>
#include <unordered_map>

#include "world/gen/Noise.hpp"

namespace mc::gen {

// LazyAreaLayerContext: per-layer deterministic random source.
class LayerContext {
public:
    LayerContext(int64_t worldSeed, int64_t seedModifier);
    void setPosition(int64_t x, int64_t z);
    int random(int bound);
    const ImprovedNoise& noise() const { return *noise_; }

    // IExtendedNoiseRandom helpers
    int pick2(int a, int b) { return random(2) == 0 ? a : b; }
    int pick4(int a, int b, int c, int d) {
        const int i = random(4);
        return i == 0 ? a : (i == 1 ? b : (i == 2 ? c : d));
    }

private:
    uint64_t base_;      // field_215717_a
    uint64_t seedMix_;   // field_215719_e
    uint64_t position_;  // field_215720_f
    std::unique_ptr<ImprovedNoise> noise_;
};

// A node of the layer graph. Values are memoised per coordinate.
class Area {
public:
    explicit Area(std::function<int(int, int)> fn) : fn_(std::move(fn)) {}
    int get(int x, int z);

private:
    std::function<int(int, int)> fn_;
    std::unordered_map<int64_t, int> cache_;
};
using AreaPtr = std::shared_ptr<Area>;

struct OverworldLayers {
    AreaPtr genBiomes;     // 1 cell = 4 blocks   (BiomeProvider.func_222366_b)
    AreaPtr biomeFactory;  // 1 cell = 1 block    (BiomeProvider.getBiome, after Voronoi zoom)
};

// LayerUtil.buildOverworldProcedure for the default world type; `largeBiomes` = WorldType.LARGE_BIOMES.
OverworldLayers buildOverworldLayers(int64_t seed, bool largeBiomes);

}  // namespace mc::gen
