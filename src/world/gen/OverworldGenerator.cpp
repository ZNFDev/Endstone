#include "world/gen/OverworldGenerator.hpp"

#include <cmath>
#include <cstring>
#include <vector>

#include <algorithm>
#include <cmath>

#include "core/MathHelper.hpp"

namespace mc::gen {

namespace {
// (double)684.412F etc. -- vanilla widens float literals, so keep the float rounding.
const double kCoordScale = static_cast<double>(684.412f);
const double kMainXz = 8.555149841308594;
const double kMainY = 4.277574920654297;
}  // namespace

OverworldGenerator::OverworldGenerator(int64_t seed) : seed_(seed), biomes_(seed), surfaces_(seed), carvers_(seed) {
    JavaRandom rng(seed);
    minLimit_ = std::make_unique<OctavesNoise>(rng, 16);
    maxLimit_ = std::make_unique<OctavesNoise>(rng, 16);
    mainNoise_ = std::make_unique<OctavesNoise>(rng, 8);
    surfaceDepth_ = std::make_unique<PerlinNoise>(rng, 4);
    rng.skip(2620);
    depthNoise_ = std::make_unique<OctavesNoise>(rng, 16);

    for (int i = -2; i <= 2; ++i)
        for (int j = -2; j <= 2; ++j)
            biomeWeights_[i + 2 + (j + 2) * 5] = 10.0f / std::sqrt(static_cast<float>(i * i + j * j) + 0.2f);
}

// ---------------------------------------------------------------------------- density field
double OverworldGenerator::sampleNoise(int x, int y, int z, double xzScale, double yScale, double mainXz,
                                       double mainY) const {
    double d0 = 0.0, d1 = 0.0, d2 = 0.0, d3 = 1.0;
    for (int i = 0; i < 16; ++i) {
        const double d4 = OctavesNoise::maintainPrecision(x * xzScale * d3);
        const double d5 = OctavesNoise::maintainPrecision(y * yScale * d3);
        const double d6 = OctavesNoise::maintainPrecision(z * xzScale * d3);
        const double d7 = yScale * d3;
        d0 += minLimit_->octave(i).noise(d4, d5, d6, d7, y * d7) / d3;
        d1 += maxLimit_->octave(i).noise(d4, d5, d6, d7, y * d7) / d3;
        if (i < 8) {
            d2 += mainNoise_->octave(i).noise(OctavesNoise::maintainPrecision(x * mainXz * d3),
                                              OctavesNoise::maintainPrecision(y * mainY * d3),
                                              OctavesNoise::maintainPrecision(z * mainXz * d3), mainY * d3,
                                              y * mainY * d3) / d3;
        }
        d3 /= 2.0;
    }
    return math::clampedLerp(d0 / 512.0, d1 / 512.0, (d2 / 10.0 + 1.0) / 2.0);
}

double OverworldGenerator::depthNoise(int cellX, int cellZ) const {
    double d0 = depthNoise_->noise(cellX * 200, 10.0, cellZ * 200, 1.0, 0.0, true) / 8000.0;
    if (d0 < 0.0) d0 = -d0 * 0.3;
    d0 = d0 * 3.0 - 2.0;
    if (d0 < 0.0) {
        d0 /= 28.0;
    } else {
        if (d0 > 1.0) d0 = 1.0;
        d0 /= 40.0;
    }
    return d0;
}

void OverworldGenerator::biomeDepthScale(int cellX, int cellZ, double out[2]) const {
    float f = 0.0f, f1 = 0.0f, f2 = 0.0f;
    const float centerDepth = biomeInfo(biomes_.getNoiseBiome(cellX, cellZ)).depth;
    for (int j = -2; j <= 2; ++j) {
        for (int k = -2; k <= 2; ++k) {
            const BiomeInfo& b = biomeInfo(biomes_.getNoiseBiome(cellX + j, cellZ + k));
            const float depth = b.depth;
            const float scale = b.scale;
            float w = biomeWeights_[j + 2 + (k + 2) * 5] / (depth + 2.0f);
            if (b.depth > centerDepth) w /= 2.0f;
            f += scale * w;
            f1 += depth * w;
            f2 += w;
        }
    }
    f /= f2;
    f1 /= f2;
    f = f * 0.9f + 0.1f;
    f1 = (f1 * 4.0f - 1.0f) / 8.0f;
    out[0] = static_cast<double>(f1) + depthNoise(cellX, cellZ);
    out[1] = static_cast<double>(f);
}

double OverworldGenerator::densityOffset(double depth, double scale, int y) {
    double d = (y - (8.5 + depth * 8.5 / 8.0 * 4.0)) * 12.0 * 128.0 / 256.0 / scale;
    if (d < 0.0) d *= 4.0;
    return d;
}

void OverworldGenerator::fillNoiseColumn(double* column, int cellX, int cellZ) const {
    double ds[2];
    biomeDepthScale(cellX, cellZ, ds);
    const double topSlideStart = kColumnSize - 4;  // func_222551_g()
    for (int i = 0; i < kColumnSize; ++i) {
        double d = sampleNoise(cellX, i, cellZ, kCoordScale, kCoordScale, kMainXz, kMainY);
        d -= densityOffset(ds[0], ds[1], i);
        if (i > topSlideStart) d = math::clampedLerp(d, -10.0, (i - topSlideStart) / 3.0);
        column[i] = d;
    }
}

// ---------------------------------------------------------------------------- chunk generation
namespace {
// NoiseChunkGenerator.field_222561_h / func_222554_b / func_222556_a: the density kernel around jigsaw pieces
double fastInvSqrt(double number) {
    const double half = 0.5 * number;
    int64_t i;
    std::memcpy(&i, &number, 8);
    i = 6910469410427058090LL - (i >> 1);
    std::memcpy(&number, &i, 8);
    return number * (1.5 - half * number * number);
}
const float* beardTable() {
    static const std::vector<float> t = [] {
        std::vector<float> v(24 * 24 * 24);
        for (int i = 0; i < 24; ++i)
            for (int j = 0; j < 24; ++j)
                for (int k = 0; k < 24; ++k) {
                    const int x = j - 12, y = k - 12, z = i - 12;
                    const double d0 = static_cast<double>(x * x + z * z);
                    const double d1 = static_cast<double>(y) + 0.5;
                    const double d2 = d1 * d1;
                    const double d3 = std::pow(2.718281828459045, -(d2 / 16.0 + d0 / 16.0));
                    const double d4 = -d1 * fastInvSqrt(d2 / 2.0 + d0 / 2.0) / 2.0;
                    v[i * 24 * 24 + j * 24 + k] = static_cast<float>(d4 * d3);
                }
        return v;
    }();
    return t.data();
}
double beard(int x, int y, int z) {
    const int i = x + 12, j = y + 12, k = z + 12;
    if (i < 0 || i >= 24 || j < 0 || j >= 24 || k < 0 || k >= 24) return 0.0;
    return beardTable()[k * 24 * 24 + i * 24 + j];
}
}  // namespace

void OverworldGenerator::generateBase(Chunk& chunk, const TerrainAdaptation* adapt) const {
    if (adapt && adapt->empty()) adapt = nullptr;
    const int cx = chunk.pos.x, cz = chunk.pos.z;
    const int originX = cx << 4, originZ = cz << 4;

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
                            if (adapt) {
                                const int wx = originX + lx, wz = originZ + lz;
                                for (const TerrainAdaptation::Piece& p : adapt->rigid) {
                                    const int k4 = std::max(0, std::max(p.minX - wx, wx - p.maxX));
                                    const int l4 = y - (p.minY + p.groundLevelDelta);
                                    const int i5 = std::max(0, std::max(p.minZ - wz, wz - p.maxZ));
                                    v += beard(k4, l4, i5) * 0.8;
                                }
                                for (const TerrainAdaptation::Junction& j : adapt->junctions) v += beard(wx - j.x, y - j.groundY, wz - j.z) * 0.4;
                            }
                            if (v > 0.0) {
                                chunk.set(lx, y, lz, BlockId::Stone);
                            } else if (y < kSeaLevel) {
                                chunk.set(lx, y, lz, BlockId::Water);
                            }
                        }
                    }
                }
            }
        }
    }

    // Surface layers
    JavaRandom rng;
    rng.setBaseChunkSeed(cx, cz);
    for (int x = 0; x < 16; ++x) {
        for (int z = 0; z < 16; ++z) {
            const int wx = originX + x, wz = originZ + z;
            const BiomeId biome = biomes_.getBiome(wx, wz);
            chunk.setBiome(x, z, biome);
            const double n = surfaceDepth_->surfaceNoise(wx * 0.0625, wz * 0.0625);
            surfaces_.build(biomeInfo(biome), rng, chunk, wx, wz, chunk.height(x, z), n);
        }
    }
    makeBedrock(chunk, rng);
    carvers_.carveChunk(chunk);  // caves, canyons and ocean ravines (ChunkStatus.CARVERS / LIQUID_CARVERS)
    chunk.status = Chunk::Status::Base;
}

void OverworldGenerator::makeBedrock(Chunk& chunk, JavaRandom& rng) const {
    for (int z = 0; z < 16; ++z)
        for (int x = 0; x < 16; ++x)
            for (int y = 4; y >= 0; --y)
                if (y <= rng.nextInt(5)) chunk.set(x, y, z, BlockId::Bedrock);
}

// ---------------------------------------------------------------------------- height query
int OverworldGenerator::terrainHeight(int x, int z, bool includeWater) const {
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
            if (d > 0.0) return y + 1;
            if (includeWater && y < kSeaLevel) return y + 1;
        }
    }
    return 0;
}

}  // namespace mc::gen
