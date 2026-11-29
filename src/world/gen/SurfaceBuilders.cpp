#include "world/gen/SurfaceBuilders.hpp"

#include <algorithm>
#include <cmath>

#include "core/MathHelper.hpp"

namespace mc::gen {

namespace {
constexpr int kSea = kSeaLevel;
}

SurfaceBuilders::SurfaceBuilders(int64_t seed) : seed_(seed) {
    air_ = BlockId::Air; stone_ = BlockId::Stone; water_ = BlockId::Water; gravel_ = BlockId::Gravel; ice_ = BlockId::Ice;
    packedIce_ = findBlock("packed_ice"); snowBlock_ = findBlock("snow_block"); sand_ = BlockId::Sand;
    sandstone_ = BlockId::Sandstone; coarseDirt_ = findBlock("coarse_dirt"); grass_ = BlockId::GrassBlock;
    podzol_ = findBlock("podzol"); whiteT_ = findBlock("white_terracotta"); orangeT_ = findBlock("orange_terracotta");
    plainT_ = findBlock("terracotta"); yellowT_ = findBlock("yellow_terracotta"); brownT_ = findBlock("brown_terracotta");
    redT_ = findBlock("red_terracotta"); lightGrayT_ = findBlock("light_gray_terracotta");
    for (const char* d : {"white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray", "light_gray", "cyan",
                          "purple", "blue", "brown", "green", "red", "black"})
        terracotta_[static_cast<int>(findBlock(std::string(d) + "_terracotta"))] = true;

    // BadlandsSurfaceBuilder.func_215430_b: the coloured clay bands.
    {
        JavaRandom rng;
        JavaRandom shared(seed);
        (void)rng;
        clay_ = std::make_unique<PerlinNoise>(shared, 1);
        bands_.fill(plainT_);
        for (int l1 = 0; l1 < 64; ++l1) {
            l1 += shared.nextInt(5) + 1;
            if (l1 < 64) bands_[l1] = orangeT_;
        }
        const int i2 = shared.nextInt(4) + 2;
        for (int i = 0; i < i2; ++i) {
            const int j = shared.nextInt(3) + 1, k = shared.nextInt(64);
            for (int l = 0; k + l < 64 && l < j; ++l) bands_[k + l] = yellowT_;
        }
        const int j2 = shared.nextInt(4) + 2;
        for (int k2 = 0; k2 < j2; ++k2) {
            const int i3 = shared.nextInt(3) + 2, l3 = shared.nextInt(64);
            for (int i1 = 0; l3 + i1 < 64 && i1 < i3; ++i1) bands_[l3 + i1] = brownT_;
        }
        const int l2 = shared.nextInt(4) + 2;
        for (int j3 = 0; j3 < l2; ++j3) {
            const int i4 = shared.nextInt(3) + 1, k4 = shared.nextInt(64);
            for (int j1 = 0; k4 + j1 < 64 && j1 < i4; ++j1) bands_[k4 + j1] = redT_;
        }
        const int k3 = shared.nextInt(3) + 3;
        int j4 = 0;
        for (int l4 = 0; l4 < k3; ++l4) {
            j4 += shared.nextInt(16) + 4;
            for (int k1 = 0; j4 + k1 < 64 && k1 < 1; ++k1) {
                bands_[j4 + k1] = whiteT_;
                if (j4 + k1 > 1 && shared.nextBoolean()) bands_[j4 + k1 - 1] = lightGrayT_;
                if (j4 + k1 < 63 && shared.nextBoolean()) bands_[j4 + k1 + 1] = lightGrayT_;
            }
        }
    }
    {
        JavaRandom shared(seed);  // new SharedSeedRandom(seed): Perlin(4) then Perlin(1)
        badlandsA_ = std::make_unique<PerlinNoise>(shared, 4);
        badlandsB_ = std::make_unique<PerlinNoise>(shared, 1);
    }
    {
        JavaRandom shared(seed);
        frozenA_ = std::make_unique<PerlinNoise>(shared, 4);
        frozenB_ = std::make_unique<PerlinNoise>(shared, 1);
    }
    {
        JavaRandom r(2345);
        info_ = std::make_unique<PerlinNoise>(r, 1);
    }
}

BlockId SurfaceBuilders::bandAt(int x, int y, int z) const {
    const int i = static_cast<int>(std::llround(clay_->getValue(x / 512.0, z / 512.0, false) * 2.0));
    return bands_[(y + i + 64) % 64];
}

void SurfaceBuilders::build(const BiomeInfo& b, JavaRandom& rng, Chunk& chunk, int x, int z, int startHeight, double noise) const {
    const Config own{b.top, b.under, b.underwater};
    const Config grassCfg{grass_, BlockId::Dirt, gravel_}, stoneCfg{stone_, stone_, gravel_},
        coarseCfg{coarseDirt_, BlockId::Dirt, gravel_}, podzolCfg{podzol_, BlockId::Dirt, gravel_},
        gravelCfg{gravel_, gravel_, gravel_};
    switch (b.surface) {
        case SurfaceKind::MOUNTAIN:
            defaultBuild(rng, chunk, b, x, z, startHeight, noise, noise > 1.0 ? stoneCfg : grassCfg);
            break;
        case SurfaceKind::SHATTERED_SAVANNA:
            defaultBuild(rng, chunk, b, x, z, startHeight, noise, noise > 1.75 ? stoneCfg : (noise > -0.5 ? coarseCfg : grassCfg));
            break;
        case SurfaceKind::GRAVELLY_MOUNTAIN:
            if (!(noise < -1.0) && !(noise > 2.0))
                defaultBuild(rng, chunk, b, x, z, startHeight, noise, noise > 1.0 ? stoneCfg : grassCfg);
            else
                defaultBuild(rng, chunk, b, x, z, startHeight, noise, gravelCfg);
            break;
        case SurfaceKind::GIANT_TREE_TAIGA:
            defaultBuild(rng, chunk, b, x, z, startHeight, noise, noise > 1.75 ? coarseCfg : (noise > -0.95 ? podzolCfg : grassCfg));
            break;
        case SurfaceKind::SWAMP: swamp(rng, chunk, b, x, z, startHeight, noise); break;
        case SurfaceKind::BADLANDS:
        case SurfaceKind::WOODED_BADLANDS:
        case SurfaceKind::ERODED_BADLANDS: badlands(rng, chunk, b, x, z, startHeight, noise, b.surface); break;
        case SurfaceKind::FROZEN_OCEAN: frozenOcean(rng, chunk, b, x, z, startHeight, noise); break;
        case SurfaceKind::NETHER:
        case SurfaceKind::NOPE: break;
        default: defaultBuild(rng, chunk, b, x, z, startHeight, noise, own); break;
    }
}

// DefaultSurfaceBuilder
void SurfaceBuilders::defaultBuild(JavaRandom& rng, Chunk& chunk, const BiomeInfo& biome, int x, int z, int startHeight,
                                   double noise, const Config& cfg) const {
    BlockId b0 = cfg.top, b1 = cfg.under;
    int run = -1;
    const int depth = static_cast<int>(noise / 3.0 + 3.0 + rng.nextDouble() * 0.25);
    const int lx = x & 15, lz = z & 15;
    for (int y = startHeight; y >= 0; --y) {
        const BlockId cur = y >= kChunkHeight ? BlockId::Air : chunk.get(lx, y, lz);
        if (cur == BlockId::Air) {
            run = -1;
        } else if (cur == stone_) {
            if (run == -1) {
                if (depth <= 0) { b0 = air_; b1 = stone_; }
                else if (y >= kSea - 4 && y <= kSea + 1) { b0 = cfg.top; b1 = cfg.under; }
                if (y < kSea && b0 == air_) b0 = biome.temperature < 0.15f ? ice_ : water_;
                run = depth;
                if (y >= kSea - 1) chunk.set(lx, y, lz, b0);
                else if (y < kSea - 7 - depth) { b0 = air_; b1 = stone_; chunk.set(lx, y, lz, cfg.underwater); }
                else chunk.set(lx, y, lz, b1);
            } else if (run > 0) {
                --run;
                chunk.set(lx, y, lz, b1);
                if (run == 0 && b1 == sand_ && depth > 1) {
                    run = rng.nextInt(4) + std::max(0, y - 63);
                    b1 = sandstone_;
                }
            }
        }
    }
}

// SwampSurfaceBuilder
void SurfaceBuilders::swamp(JavaRandom& rng, Chunk& chunk, const BiomeInfo& biome, int x, int z, int startHeight, double noise) const {
    const double d0 = info_->getValue(x * 0.25, z * 0.25, false);
    if (d0 > 0.0) {
        const int lx = x & 15, lz = z & 15;
        for (int k = startHeight; k >= 0; --k) {
            const BlockId cur = k >= kChunkHeight ? BlockId::Air : chunk.get(lx, k, lz);
            if (cur != BlockId::Air) {
                if (k == 62 && cur != water_) chunk.set(lx, k, lz, water_);
                break;
            }
        }
    }
    defaultBuild(rng, chunk, biome, x, z, startHeight, noise, {biome.top, biome.under, biome.underwater});
}

// BadlandsSurfaceBuilder / WoodedBadlandsSurfaceBuilder / ErodedBadlandsSurfaceBuilder
void SurfaceBuilders::badlands(JavaRandom& rng, Chunk& chunk, const BiomeInfo& biome, int x, int z, int startHeight,
                               double noise, SurfaceKind kind) const {
    const int lx = x & 15, lz = z & 15;
    double erodedHeight = 0.0;
    int loopStart = startHeight;
    if (kind == SurfaceKind::ERODED_BADLANDS) {
        const double d1 = std::min(std::fabs(noise), badlandsA_->getValue(x * 0.25, z * 0.25, false));
        if (d1 > 0.0) {
            const double d3 = std::fabs(badlandsB_->getValue(x * 0.001953125, z * 0.001953125, false));
            erodedHeight = d1 * d1 * 2.5;
            const double d4 = std::ceil(d3 * 50.0) + 14.0;
            if (erodedHeight > d4) erodedHeight = d4;
            erodedHeight += 64.0;
        }
        loopStart = std::max(startHeight, static_cast<int>(erodedHeight) + 1);
    }

    BlockId b0 = whiteT_, b1 = biome.under;
    const int k = static_cast<int>(noise / 3.0 + 3.0 + rng.nextDouble() * 0.25);
    const bool flag = std::cos(noise / 3.0 * math::kPi) > 0.0;
    int run = -1;
    bool topLayer = false;
    int counted = 0;

    for (int y = loopStart; y >= 0; --y) {
        if (kind != SurfaceKind::ERODED_BADLANDS && counted >= 15) continue;
        BlockId cur = y >= kChunkHeight ? BlockId::Air : chunk.get(lx, y, lz);
        if (kind == SurfaceKind::ERODED_BADLANDS && cur == BlockId::Air && y < static_cast<int>(erodedHeight) && y < kChunkHeight) {
            chunk.set(lx, y, lz, stone_);
            cur = stone_;
        }
        if (cur == BlockId::Air) {
            run = -1;
        } else if (cur == stone_) {
            if (run == -1) {
                topLayer = false;
                if (k <= 0) { b0 = air_; b1 = stone_; }
                else if (y >= kSea - 4 && y <= kSea + 1) { b0 = whiteT_; b1 = biome.under; }
                if (y < kSea && b0 == air_) b0 = water_;
                run = k + std::max(0, y - kSea);
                if (y >= kSea - 1) {
                    const bool wooded = kind == SurfaceKind::WOODED_BADLANDS;
                    if (wooded && y > 86 + k * 2) {
                        chunk.set(lx, y, lz, flag ? coarseDirt_ : grass_);
                    } else if (kind == SurfaceKind::ERODED_BADLANDS ? y > kSea + 3 + k : y > kSea + 3 + k) {
                        BlockId t;
                        if (y >= 64 && y <= 127) t = flag ? plainT_ : bandAt(x, y, z);
                        else t = orangeT_;
                        chunk.set(lx, y, lz, t);
                    } else {
                        chunk.set(lx, y, lz, biome.top);
                        topLayer = true;
                    }
                } else {
                    chunk.set(lx, y, lz, b1);
                    if (kind == SurfaceKind::WOODED_BADLANDS) {
                        if (b1 == whiteT_) chunk.set(lx, y, lz, orangeT_);
                    } else if (isTerracotta(b1)) {
                        chunk.set(lx, y, lz, orangeT_);
                    }
                }
            } else if (run > 0) {
                --run;
                chunk.set(lx, y, lz, topLayer ? orangeT_ : bandAt(x, y, z));
            }
            ++counted;
        }
    }
}

// FrozenOceanSurfaceBuilder
void SurfaceBuilders::frozenOcean(JavaRandom& rng, Chunk& chunk, const BiomeInfo& biome, int x, int z, int startHeight,
                                  double noise) const {
    double d0 = 0.0, d1 = 0.0;
    const float temp = biome.temperature;  // y = 63: no height adjustment
    const double d2 = std::min(std::fabs(noise), frozenA_->getValue(x * 0.1, z * 0.1, false));
    if (d2 > 1.8) {
        const double d4 = std::fabs(frozenB_->getValue(x * 0.09765625, z * 0.09765625, false));
        d0 = d2 * d2 * 1.2;
        const double d5 = std::ceil(d4 * 40.0) + 14.0;
        if (d0 > d5) d0 = d5;
        if (temp > 0.1f) d0 -= 2.0;
        if (d0 > 2.0) { d1 = kSea - d0 - 7.0; d0 = d0 + kSea; }
        else d0 = 0.0;
    }
    const int lx = x & 15, lz = z & 15;
    BlockId under = biome.under, top = biome.top;
    const int depth = static_cast<int>(noise / 3.0 + 3.0 + rng.nextDouble() * 0.25);
    int run = -1, k = 0;
    const int l = 2 + rng.nextInt(4);
    const int i1 = kSea + 18 + rng.nextInt(10);
    for (int y = std::max(startHeight, static_cast<int>(d0) + 1); y >= 0; --y) {
        BlockId cur = y >= kChunkHeight ? BlockId::Air : chunk.get(lx, y, lz);
        if (cur == BlockId::Air && y < static_cast<int>(d0) && rng.nextDouble() > 0.01) {
            chunk.set(lx, y, lz, packedIce_);
        } else if (cur == water_ && y > static_cast<int>(d1) && y < kSea && d1 != 0.0 && rng.nextDouble() > 0.15) {
            chunk.set(lx, y, lz, packedIce_);
        }
        cur = y >= kChunkHeight ? BlockId::Air : chunk.get(lx, y, lz);
        if (cur == BlockId::Air) {
            run = -1;
        } else if (cur != stone_) {
            if (cur == packedIce_ && k <= l && y > i1) { chunk.set(lx, y, lz, snowBlock_); ++k; }
        } else if (run == -1) {
            if (depth <= 0) { top = air_; under = stone_; }
            else if (y >= kSea - 4 && y <= kSea + 1) { top = biome.top; under = biome.under; }
            if (y < kSea && top == air_) top = biome.temperature < 0.15f ? ice_ : water_;
            run = depth;
            if (y >= kSea - 1) chunk.set(lx, y, lz, top);
            else if (y < kSea - 7 - depth) { top = air_; under = stone_; chunk.set(lx, y, lz, gravel_); }
            else chunk.set(lx, y, lz, under);
        } else if (run > 0) {
            --run;
            chunk.set(lx, y, lz, under);
            if (run == 0 && under == sand_ && depth > 1) {
                run = rng.nextInt(4) + std::max(0, y - 63);
                under = sandstone_;
            }
        }
    }
}

}  // namespace mc::gen
