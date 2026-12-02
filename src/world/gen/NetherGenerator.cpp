#include "world/gen/NetherGenerator.hpp"

#include <algorithm>
#include <cmath>

#include "core/MathHelper.hpp"
#include "world/Block.hpp"
#include "world/World.hpp"

namespace mc::gen {

namespace {
// NetherChunkGenerator scalar fields (1.14 / 1.15-style caves preset).
constexpr double kXzScale = 684.412;
constexpr double kYScale = 2053.236;
constexpr double kMainXz = 8.555150000000001;
constexpr double kMainY = 34.2206;
constexpr int kNetherSeaLevel = 32;

BlockId named(const char* name) { return blockState(name); }

}  // namespace

NetherGenerator::NetherGenerator(int64_t seed) : seed_(seed) {
    JavaRandom rng(seed);
    minLimit_ = std::make_unique<OctavesNoise>(rng, 16);
    maxLimit_ = std::make_unique<OctavesNoise>(rng, 16);
    mainNoise_ = std::make_unique<OctavesNoise>(rng, 8);
    surfaceNoise_ = std::make_unique<OctavesNoise>(rng, 4);

    // NetherChunkGenerator.func_222572_j: the vertical density bias that makes the Nether a roofed cave.
    for (int i = 0; i < kColumnSize; ++i) {
        double v = std::cos(static_cast<double>(i) * 3.14159265358979323846 * 6.0 / kColumnSize) * 2.0;
        double d = static_cast<double>(i);
        if (i > kColumnSize / 2) d = static_cast<double>(kColumnSize - 1 - i);
        if (d < 4.0) {
            d = 4.0 - d;
            v -= d * d * d * 10.0;
        }
        densityOffset_[i] = v;
    }
}

double NetherGenerator::sampleNoise(int x, int y, int z) const {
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

void NetherGenerator::fillNoiseColumn(double* column, int cellX, int cellZ) const {
    for (int i = 0; i < kColumnSize; ++i) {
        double d = sampleNoise(cellX, i, cellZ) - densityOffset_[i];
        if (i > kColumnSize - 4)
            d = math::clampedLerp(d, -10.0, static_cast<double>(i - (kColumnSize - 4)) / 3.0);
        column[i] = d;
    }
}

void NetherGenerator::generateBase(Chunk& chunk) const {
    const int cx = chunk.pos.x, cz = chunk.pos.z;
    const int originX = cx << 4, originZ = cz << 4;
    const BlockId netherrack = named("netherrack");
    const BlockId soulSand = named("soul_sand");
    const BlockId gravel = named("gravel");
    const BlockId lava = BlockId::Lava;
    const BlockId bedrock = BlockId::Bedrock;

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
                            double v = math::clamp(math::lerp(fz, e, f) / 200.0, -1.0, 1.0);
                            v = v / 2.0 - v * v * v / 24.0;
                            if (v > 0.0) chunk.set(lx, y, lz, netherrack);
                            else if (y < kNetherSeaLevel) chunk.set(lx, y, lz, lava);
                        }
                    }
                }
            }
        }
    }

    // NetherSurfaceBuilder: the top few blocks near the lava sea become soul sand / gravel patches.
    JavaRandom rng;
    rng.setBaseChunkSeed(cx, cz);
    for (int x = 0; x < 16; ++x) {
        for (int z = 0; z < 16; ++z) {
            const int wx = originX + x, wz = originZ + z;
            chunk.setBiome(x, z, BiomeId::Nether);
            const double flagNoise = surfaceNoise_->noise(wx * 0.03125, 0.0, wz * 0.03125, 0.0, 0.0, false);
            const bool flag = flagNoise + rng.nextDouble() * 0.2 > 0.0;
            const bool flag1 = surfaceNoise_->noise(wx * 0.03125, 109.0, wz * 0.03125, 0.0, 0.0, false) + rng.nextDouble() * 0.2 > 0.0;
            const double depthNoise = surfaceNoise_->noise(wx * 0.0625, 0.0, wz * 0.0625, 0.0, 0.0, false);
            int depth = static_cast<int>(depthNoise / 3.0 + 3.0 + rng.nextDouble() * 0.25);
            int pending = -1;
            BlockId surface = netherrack;
            BlockId subsurface = netherrack;
            for (int y = 127; y >= 0; --y) {
                const BlockId cur = chunk.get(x, y, z);
                if (cur == BlockId::Air) {
                    pending = -1;
                    continue;
                }
                if (cur != netherrack) continue;
                if (pending == -1) {
                    if (depth <= 0) {
                        surface = BlockId::Air;
                        subsurface = netherrack;
                    } else if (y >= kNetherSeaLevel - 4 && y <= kNetherSeaLevel + 1) {
                        surface = netherrack;
                        subsurface = netherrack;
                        if (flag1) {
                            surface = gravel;
                            subsurface = netherrack;
                        }
                        if (flag) {
                            surface = soulSand;
                            subsurface = soulSand;
                        }
                    }
                    if (y < kNetherSeaLevel && surface == BlockId::Air) surface = lava;
                    pending = depth;
                    chunk.set(x, y, z, y >= kNetherSeaLevel - 1 ? surface : subsurface);
                } else if (pending > 0) {
                    --pending;
                    chunk.set(x, y, z, subsurface);
                }
            }
        }
    }

    // Bedrock floor and roof (NetherGenSettings: floor 0, roof 127).
    for (int x = 0; x < 16; ++x) {
        for (int z = 0; z < 16; ++z) {
            for (int y = 4; y >= 0; --y)
                if (y <= rng.nextInt(5)) chunk.set(x, y, z, bedrock);
            for (int y = 127; y >= 123; --y)
                if (y >= 127 - rng.nextInt(5)) chunk.set(x, y, z, bedrock);
        }
    }

    chunk.status = Chunk::Status::Base;
}

void NetherGenerator::decorate(World& world, int cx, int cz) const {
    const int ox = cx << 4, oz = cz << 4;
    JavaRandom rng;
    rng.setBaseChunkSeed(cx, cz);

    const BlockId netherrack = named("netherrack");
    const BlockId quartz = named("nether_quartz_ore");
    const BlockId magma = named("magma_block");
    const BlockId glowstone = named("glowstone");
    const BlockId lava = BlockId::Lava;
    const BlockId fire = named("fire");
    const BlockId brown = named("brown_mushroom");
    const BlockId red = named("red_mushroom");

    auto set = [&](int x, int y, int z, BlockId id) {
        if (x < 0 || x > 15 || z < 0 || z > 15 || y < 1 || y > 126) return;
        world.setBlock(ox + x, y, oz + z, id);
    };
    auto get = [&](int x, int y, int z) -> BlockId {
        if (x < 0 || x > 15 || z < 0 || z > 15 || y < 0 || y >= kChunkHeight) return BlockId::Air;
        return world.getBlock(ox + x, y, oz + z);
    };
    auto vein = [&](BlockId id, int count, int size, int minY, int maxY) {
        for (int n = 0; n < count; ++n) {
            int x = rng.nextInt(16), y = minY + rng.nextInt(maxY - minY + 1), z = rng.nextInt(16);
            for (int i = 0; i < size; ++i) {
                if (get(x, y, z) == netherrack) set(x, y, z, id);
                x += rng.nextInt(3) - 1;
                y += rng.nextInt(3) - 1;
                z += rng.nextInt(3) - 1;
            }
        }
    };

    vein(quartz, 16, 14, 10, 117);
    vein(magma, 4, 33, 1, 126);

    // Glowstone blobs hanging from the roof.
    for (int n = 0; n < 10; ++n) {
        const int x = rng.nextInt(16), z = rng.nextInt(16);
        int y = 96 + rng.nextInt(30);
        while (y < 126 && get(x, y, z) == BlockId::Air) ++y;
        if (get(x, y, z) != netherrack) continue;
        for (int i = 0; i < 5 + rng.nextInt(8); ++i) {
            const int gx = x + rng.nextInt(3) - 1, gy = y - rng.nextInt(2), gz = z + rng.nextInt(3) - 1;
            if (get(gx, gy, gz) == BlockId::Air) set(gx, gy, gz, glowstone);
        }
    }

    // Lava springs: a netherrack block with open air above becomes a lava source.
    for (int n = 0; n < 8; ++n) {
        const int x = rng.nextInt(16), z = rng.nextInt(16);
        const int y = 4 + rng.nextInt(120);
        if (get(x, y, z) == netherrack && get(x, y + 1, z) == BlockId::Air) set(x, y + 1, z, lava);
    }

    // Fire on netherrack, and the occasional mushroom.
    for (int n = 0; n < 10; ++n) {
        const int x = rng.nextInt(16), z = rng.nextInt(16);
        const int y = 2 + rng.nextInt(124);
        if (get(x, y, z) == netherrack && get(x, y + 1, z) == BlockId::Air) set(x, y + 1, z, fire);
    }
    for (int n = 0; n < 10; ++n) {
        const int x = rng.nextInt(16), z = rng.nextInt(16);
        const int y = 2 + rng.nextInt(124);
        if (get(x, y, z) == netherrack && get(x, y + 1, z) == BlockId::Air) set(x, y + 1, z, rng.nextBoolean() ? brown : red);
    }
}

int NetherGenerator::terrainHeight(int x, int z) const {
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
            const int y = ny * kVerticalGranularity + sy;
            if (d / 200.0 > 0.0) return y + 1;
            if (y < kNetherSeaLevel) return y + 1;
        }
    }
    return 0;
}

}  // namespace mc::gen
