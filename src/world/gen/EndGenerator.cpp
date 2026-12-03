#include "world/gen/EndGenerator.hpp"

#include <algorithm>
#include <cmath>

#include "core/JavaRandom.hpp"
#include "core/MathHelper.hpp"
#include "world/Block.hpp"
#include "world/BlockBehaviour.hpp"
#include "world/World.hpp"

namespace mc::gen {

namespace {

// EndChunkGenerator terrain noise constants (1.14).
constexpr double kXzScale = 1368.824;
constexpr double kYScale = 684.412;
constexpr double kMainXz = 17.110300000000002;
constexpr double kMainY = 4.277575000000001;
constexpr int kTopBlendStart = 14;  // (noiseSizeY + 1 - 4) / 2 with noiseSizeY = 32
constexpr int kTopBlendRange = 64;
constexpr double kTopBlendTarget = -3000.0;
constexpr int kBottomBlendEnd = 8;
constexpr double kBottomBlendTarget = -30.0;

BlockId named(const char* name) { return blockState(name); }

}  // namespace

EndGenerator::EndGenerator(int64_t seed) : seed_(seed) {
    JavaRandom rng(seed);
    minLimit_ = std::make_unique<OctavesNoise>(rng, 16);
    maxLimit_ = std::make_unique<OctavesNoise>(rng, 16);
    mainNoise_ = std::make_unique<OctavesNoise>(rng, 8);

    JavaRandom shelfRng(seed);
    shelfRng.skip(17292);  // EndBiomeProvider consumes one simplex generator before its island noise
    shelfNoise_ = std::make_unique<SimplexNoise>(shelfRng);
}

double EndGenerator::sampleNoise(int x, int y, int z) const {
    double d0 = 0.0, d1 = 0.0, d2 = 0.0, d3 = 1.0;
    for (int i = 0; i < 16; ++i) {
        const double d4 = OctavesNoise::maintainPrecision(x * kXzScale * d3);
        const double d5 = OctavesNoise::maintainPrecision(y * kYScale * d3);
        const double d6 = OctavesNoise::maintainPrecision(z * kXzScale * d3);
        const double d7 = kYScale * d3;
        d0 += minLimit_->octave(i).noise(d4, d5, d6, d7, y * d7) / d3;
        d1 += maxLimit_->octave(i).noise(d4, d5, d6, d7, y * d7) / d3;
        if (i < 8)
            d2 += mainNoise_->octave(i).noise(OctavesNoise::maintainPrecision(x * kMainXz * d3),
                                              OctavesNoise::maintainPrecision(y * kMainY * d3),
                                              OctavesNoise::maintainPrecision(z * kMainXz * d3), kMainY * d3,
                                              y * kMainY * d3) / d3;
        d3 /= 2.0;
    }
    return math::clampedLerp(d0 / 512.0, d1 / 512.0, (d2 / 10.0 + 1.0) / 2.0);
}

float EndGenerator::shelf(int x, int z) const {
    const int i = x / 2;
    const int j = z / 2;
    const int k = x % 2;
    const int l = z % 2;
    float f = 100.0f - static_cast<float>(std::sqrt(static_cast<float>(x * x + z * z))) * 8.0f;
    f = std::clamp(f, -100.0f, 80.0f);
    for (int i1 = -12; i1 <= 12; ++i1) {
        for (int j1 = -12; j1 <= 12; ++j1) {
            const int64_t k1 = static_cast<int64_t>(i + i1);
            const int64_t l1 = static_cast<int64_t>(j + j1);
            if (k1 * k1 + l1 * l1 > 4096LL && shelfNoise_->getValue(static_cast<double>(k1), static_cast<double>(l1)) < -0.9) {
                const float f1 = static_cast<float>(std::fmod(std::fabs(static_cast<float>(k1)) * 3439.0f +
                                                                  std::fabs(static_cast<float>(l1)) * 147.0f,
                                                              13.0f)) + 9.0f;
                const float f2 = static_cast<float>(k - i1 * 2);
                const float f3 = static_cast<float>(l - j1 * 2);
                float f4 = 100.0f - static_cast<float>(std::sqrt(f2 * f2 + f3 * f3)) * f1;
                f4 = std::clamp(f4, -100.0f, 80.0f);
                f = std::max(f, f4);
            }
        }
    }
    return f;
}

BiomeId EndGenerator::biomeAt(int x, int z) const {
    const int i = x >> 4;
    const int j = z >> 4;
    if (static_cast<int64_t>(i) * i + static_cast<int64_t>(j) * j <= 4096LL) return BiomeId::TheEnd;
    const float f = shelf(i * 2 + 1, j * 2 + 1);
    if (f > 40.0f) return BiomeId::EndHighlands;
    if (f >= 0.0f) return BiomeId::EndMidlands;
    return f < -20.0f ? BiomeId::SmallEndIslands : BiomeId::EndBarrens;
}

void EndGenerator::fillNoiseColumn(double* column, int cellX, int cellZ) const {
    const double depth = 8.0 - static_cast<double>(shelf(cellX, cellZ));
    for (int i = 0; i < kColumnSize; ++i) {
        double d = sampleNoise(cellX, i, cellZ) - depth;
        if (i > kTopBlendStart)
            d = math::clampedLerp(d, kTopBlendTarget, static_cast<double>(i - kTopBlendStart) / kTopBlendRange);
        else if (i < kBottomBlendEnd)
            d = math::clampedLerp(d, kBottomBlendTarget, static_cast<double>(kBottomBlendEnd - i) / (kBottomBlendEnd - 1));
        column[i] = d;
    }
}

void EndGenerator::generateBase(Chunk& chunk) const {
    const int cx = chunk.pos.x, cz = chunk.pos.z;
    const BlockId endStone = named("end_stone");

    double noise[kNoiseSizeX + 1][kNoiseSizeZ + 1][kColumnSize];
    for (int nx = 0; nx <= kNoiseSizeX; ++nx)
        for (int nz = 0; nz <= kNoiseSizeZ; ++nz)
            fillNoiseColumn(noise[nx][nz], cx * kNoiseSizeX + nx, cz * kNoiseSizeZ + nz);

    for (int nx = 0; nx < kNoiseSizeX; ++nx) {
        for (int nz = 0; nz < kNoiseSizeZ; ++nz) {
            for (int ny = kNoiseSizeY - 1; ny >= 0; --ny) {
                const double x0z0 = noise[nx][nz][ny], x0z1 = noise[nx][nz + 1][ny];
                const double x1z0 = noise[nx + 1][nz][ny], x1z1 = noise[nx + 1][nz + 1][ny];
                const double x0z0t = noise[nx][nz][ny + 1], x0z1t = noise[nx][nz + 1][ny + 1];
                const double x1z0t = noise[nx + 1][nz][ny + 1], x1z1t = noise[nx + 1][nz + 1][ny + 1];
                for (int sy = kVerticalGranularity - 1; sy >= 0; --sy) {
                    const int y = ny * kVerticalGranularity + sy;
                    const double fy = static_cast<double>(sy) / kVerticalGranularity;
                    const double a = math::lerp(fy, x0z0, x0z0t);
                    const double b = math::lerp(fy, x1z0, x1z0t);
                    const double c = math::lerp(fy, x0z1, x0z1t);
                    const double d = math::lerp(fy, x1z1, x1z1t);
                    for (int sx = 0; sx < kHorizontalGranularity; ++sx) {
                        const int lx = nx * kHorizontalGranularity + sx;
                        const double fx = static_cast<double>(sx) / kHorizontalGranularity;
                        const double e = math::lerp(fx, a, b);
                        const double f = math::lerp(fx, c, d);
                        for (int sz = 0; sz < kHorizontalGranularity; ++sz) {
                            const int lz = nz * kHorizontalGranularity + sz;
                            const double fz = static_cast<double>(sz) / kHorizontalGranularity;
                            if (math::lerp(fz, e, f) > 0.0) chunk.set(lx, y, lz, endStone);
                        }
                    }
                }
            }
        }
    }

    for (int x = 0; x < 16; ++x)
        for (int z = 0; z < 16; ++z) chunk.setBiome(x, z, biomeAt((cx << 4) + x, (cz << 4) + z));

    chunk.status = Chunk::Status::Base;
}

std::vector<EndGenerator::Spike> EndGenerator::spikes(int64_t worldSeed) {
    JavaRandom seedRng(worldSeed);
    const int64_t spikeSeed = seedRng.nextLong() & 65535LL;
    JavaRandom rng(spikeSeed);
    std::vector<int> order(10);
    for (int i = 0; i < 10; ++i) order[i] = i;
    for (int i = 10; i > 1; --i) std::swap(order[i - 1], order[rng.nextInt(i)]);

    std::vector<Spike> out;
    out.reserve(10);
    for (int i = 0; i < 10; ++i) {
        const double angle = 2.0 * (-3.14159265358979323846 + (3.14159265358979323846 / 10.0) * static_cast<double>(i));
        Spike s;
        s.centerX = static_cast<int>(std::floor(42.0 * std::cos(angle)));
        s.centerZ = static_cast<int>(std::floor(42.0 * std::sin(angle)));
        const int l = order[i];
        s.radius = 2 + l / 3;
        s.height = 76 + l * 3;
        s.guarded = l == 1 || l == 2;
        out.push_back(s);
    }
    return out;
}

void EndGenerator::decorate(World& world, int cx, int cz) const {
    const int ox = cx << 4, oz = cz << 4;

    // EndSpikeFeature: obsidian pillars, guarded cages and the bedrock caps that support the fight crystals.
    const BlockId obsidian = named("obsidian");
    const BlockId bedrock = named("bedrock");
    const BlockId bars = named("iron_bars");
    for (const Spike& s : spikes(world.seed())) {
        if ((s.centerX >> 4) != cx || (s.centerZ >> 4) != cz) continue;
        for (int x = s.centerX - s.radius; x <= s.centerX + s.radius; ++x) {
            for (int z = s.centerZ - s.radius; z <= s.centerZ + s.radius; ++z) {
                const int dx = x - s.centerX, dz = z - s.centerZ;
                const bool inside = dx * dx + dz * dz <= s.radius * s.radius;
                for (int y = 0; y <= s.height + 10; ++y) {
                    if (inside && y < s.height) {
                        world.setBlock(x, y, z, obsidian);
                    } else if (y > 65) {
                        world.setBlock(x, y, z, BlockId::Air);
                    }
                }
            }
        }
        if (s.guarded) {
            for (int k = -2; k <= 2; ++k) {
                for (int l = -2; l <= 2; ++l) {
                    for (int i1 = 0; i1 <= 3; ++i1) {
                        const bool flag = std::abs(k) == 2;
                        const bool flag1 = std::abs(l) == 2;
                        const bool flag2 = i1 == 3;
                        if (!(flag || flag1 || flag2)) continue;
                        BlockId bar = bars;
                        if (flag) bar = withProperty(bar, "north", (l != -2) ? "true" : "false"), bar = withProperty(bar, "south", (l != 2) ? "true" : "false");
                        if (flag1) bar = withProperty(bar, "west", (k != -2) ? "true" : "false"), bar = withProperty(bar, "east", (k != 2) ? "true" : "false");
                        world.setBlock(s.centerX + k, s.height + i1, s.centerZ + l, bar);
                    }
                }
            }
        }
        world.setBlock(s.centerX, s.height, s.centerZ, bedrock);
    }

    if (cx != 0 || cz != 0) return;

    // EndPodiumFeature (inactive until the dragon is defeated): bedrock disc, end-stone ring, empty centre,
    // the four-block exit column and the wall torches.
    const int topY = world.surfaceHeight(0, 0) - 1;
    const int posY = std::max(1, topY);
    const BlockId endStone = named("end_stone");
    const BlockId wallTorch = named("wall_torch");
    auto set = [&](int x, int y, int z, BlockId id) {
        if (y >= 0 && y < kChunkHeight) world.setBlock(x, y, z, id);
    };
    for (int x = -4; x <= 4; ++x) {
        for (int z = -4; z <= 4; ++z) {
            for (int y = posY - 1; y <= posY + 32; ++y) {
                // BlockPos.withinDistance compares block centres: the +0.5 cancels against pos (0,posY,0).
                const double dx = x, dy = y - posY, dz = z;
                const double distSq = dx * dx + dy * dy + dz * dz;
                const bool centre = distSq < 2.5 * 2.5;
                const bool ring = distSq < 3.5 * 3.5;
                if (!centre && !ring) continue;
                if (y < posY) {
                    set(x, y, z, centre ? bedrock : endStone);
                } else if (y > posY) {
                    set(x, y, z, BlockId::Air);
                } else if (!centre) {
                    set(x, y, z, bedrock);
                } else {
                    set(x, y, z, BlockId::Air);  // the fight activates the exit
                }
            }
        }
    }
    for (int i = 0; i < 4; ++i) set(0, posY + i, 0, bedrock);
    const int torchY = posY + 2;
    set(0, torchY, -1, withProperty(wallTorch, "facing", "north"));
    set(1, torchY, 0, withProperty(wallTorch, "facing", "east"));
    set(0, torchY, 1, withProperty(wallTorch, "facing", "south"));
    set(-1, torchY, 0, withProperty(wallTorch, "facing", "west"));
}

int EndGenerator::podiumY(const World& world) {
    int top = kChunkHeight - 1;
    const BlockId bedrock = named("bedrock");
    while (top > 3 && world.getBlock(0, top, 0) != bedrock) --top;
    return top - 3;
}

void EndGenerator::activatePodium(World& world, bool egg) {
    world.ensureArea(-1, -1, 0, 0);
    const int y = podiumY(world);
    for (int x = -2; x <= 2; ++x) for (int z = -2; z <= 2; ++z)
        if ((x || z) && x*x + z*z <= 6) world.setBlock(x, y, z, named("end_portal"));
    if (egg) world.setBlock(0, y + 4, 0, named("dragon_egg"));
}

int EndGenerator::terrainHeight(int x, int z) const {
    const int i = math::floorDiv(x, kHorizontalGranularity);
    const int j = math::floorDiv(z, kHorizontalGranularity);
    const double d0 = static_cast<double>(math::floorMod(x, kHorizontalGranularity)) / kHorizontalGranularity;
    const double d1 = static_cast<double>(math::floorMod(z, kHorizontalGranularity)) / kHorizontalGranularity;
    double cols[4][kColumnSize];
    fillNoiseColumn(cols[0], i, j);
    fillNoiseColumn(cols[1], i, j + 1);
    fillNoiseColumn(cols[2], i + 1, j);
    fillNoiseColumn(cols[3], i + 1, j + 1);
    for (int ny = kNoiseSizeY - 1; ny >= 0; --ny) {
        const double d2 = cols[0][ny], d3 = cols[1][ny], d4 = cols[2][ny], d5 = cols[3][ny];
        const double d6 = cols[0][ny + 1], d7 = cols[1][ny + 1], d8 = cols[2][ny + 1], d9 = cols[3][ny + 1];
        for (int sy = kVerticalGranularity - 1; sy >= 0; --sy) {
            const double fy = static_cast<double>(sy) / kVerticalGranularity;
            const double d = math::lerp3(fy, d0, d1, d2, d6, d4, d8, d3, d7, d5, d9);
            if (d > 0.0) return ny * kVerticalGranularity + sy + 1;
        }
    }
    return 0;
}

}  // namespace mc::gen
