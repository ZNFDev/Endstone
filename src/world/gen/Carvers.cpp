#include "world/gen/Carvers.hpp"

#include <algorithm>
#include <cmath>
#include <memory>

#include "core/MathHelper.hpp"

namespace mc::gen {

namespace {
constexpr float kPiF = 3.14159265358979323846f;
constexpr int kMaxHeight = 256;
constexpr int kSea = kSeaLevel;
}  // namespace

// State of one carve() call (one target chunk, one stage).
struct Carvers::Job {
    Chunk& chunk;
    std::bitset<65536>& mask;
    int tx, tz;      // target chunk
    Kind kind;       // which carver is running (selects the block rules)
    const std::array<bool, kMaxBlockIds>* carvable;
    int maxHeight = kMaxHeight;  // carvers stop 8 blocks below this (128 for the Nether)
};

Carvers::Carvers(int64_t seed) : seed_(seed) {
    air_ = BlockId::Air; lava_ = BlockId::Lava; water_ = BlockId::Water; sand_ = BlockId::Sand; gravel_ = BlockId::Gravel;
    dirt_ = BlockId::Dirt; grass_ = BlockId::GrassBlock; mycelium_ = findBlock("mycelium");
    magma_ = findBlock("magma_block"); obsidian_ = findBlock("obsidian");

    auto mark = [](std::array<bool, kMaxBlockIds>& a, BlockId b) { a[static_cast<int>(b)] = true; };
    for (auto* set : {&carvableLand_, &carvableCaveSea_, &carvableCanyonSea_}) {
        for (BlockId b : {BlockId::Stone, BlockId::Granite, BlockId::Diorite, BlockId::Andesite, BlockId::Dirt, BlockId::GrassBlock,
                          BlockId::Sandstone, findBlock("coarse_dirt"), findBlock("podzol"), findBlock("terracotta"),
                          findBlock("red_sandstone"), findBlock("mycelium")})
            mark(*set, b);
        for (const char* d : {"white", "orange", "magenta", "light_blue", "yellow", "lime", "pink", "gray", "light_gray", "cyan",
                              "purple", "blue", "brown", "green", "red", "black"})
            mark(*set, findBlock(std::string(d) + "_terracotta"));
    }
    mark(carvableLand_, findBlock("packed_ice"));
    mark(carvableLand_, findBlock("netherrack"));  // NetherCaveWorldCarver.carvableBlocks
    mark(carvableCaveSea_, findBlock("packed_ice"));
    for (auto* set : {&carvableCaveSea_, &carvableCanyonSea_})
        for (BlockId b : {BlockId::Sand, BlockId::Gravel, BlockId::Water, BlockId::Lava, obsidian_, BlockId::Air}) mark(*set, b);
}

// ----------------------------------------------------------------------------- driver
void Carvers::carveChunk(Chunk& chunk) const {
    runStage(chunk, false);
    runStage(chunk, true);
}

void Carvers::carveNether(Chunk& chunk) const {
    // NetherBiome: HELL_CAVE with ProbabilityConfig(0.2), one carver.
    auto mask = std::make_unique<std::bitset<65536>>();
    JavaRandom rand;
    const int cx = chunk.pos.x, cz = chunk.pos.z;
    for (int l = cx - 8; l <= cx + 8; ++l) {
        for (int i1 = cz - 8; i1 <= cz + 8; ++i1) {
            rand.setLargeFeatureSeed(seed_, l, i1);
            if (rand.nextFloat() > 0.2f) continue;
            Job job{chunk, *mask, cx, cz, Kind::NetherCave, &carvableLand_, 128};
            caveCarve(job, rand, l, i1);
        }
    }
}

void Carvers::runStage(Chunk& chunk, bool liquidStage) const {
    struct Entry { Kind kind; float probability; };
    const bool ocean = biomeInfo(chunk.biome(0, 0)).category == BiomeCategory::OCEAN;  // chunk.getBiome(BlockPos.ZERO)
    std::array<Entry, 2> list{};
    int count = 0;
    if (!liquidStage) {
        list[count++] = {Kind::Cave, ocean ? 0.06666667f : 0.14285715f};
        list[count++] = {Kind::Canyon, 0.02f};
    } else if (ocean) {
        list[count++] = {Kind::UnderwaterCanyon, 0.02f};
        list[count++] = {Kind::UnderwaterCave, 0.06666667f};
    } else {
        return;
    }

    auto mask = std::make_unique<std::bitset<65536>>();
    JavaRandom rand;
    const int cx = chunk.pos.x, cz = chunk.pos.z;
    for (int l = cx - 8; l <= cx + 8; ++l) {
        for (int i1 = cz - 8; i1 <= cz + 8; ++i1) {
            for (int j1 = 0; j1 < count; ++j1) {
                rand.setLargeFeatureSeed(seed_ + j1, l, i1);
                if (rand.nextFloat() > list[j1].probability) continue;  // shouldCarve
                Job job{chunk, *mask, cx, cz, list[j1].kind,
                        list[j1].kind == Kind::UnderwaterCave ? &carvableCaveSea_
                        : list[j1].kind == Kind::UnderwaterCanyon ? &carvableCanyonSea_ : &carvableLand_};
                if (list[j1].kind == Kind::Cave || list[j1].kind == Kind::UnderwaterCave) caveCarve(job, rand, l, i1);
                else canyonCarve(job, rand, l, i1);
            }
        }
    }
}

// ----------------------------------------------------------------------------- caves
void Carvers::caveCarve(Job& j, JavaRandom& rand, int srcX, int srcZ) const {
    const int i = (4 * 2 - 1) * 16;
    const bool nether = j.kind == Kind::NetherCave;
    // NetherCaveWorldCarver.func_222724_a() = 10 (CaveWorldCarver: 15).
    const int count = rand.nextInt(rand.nextInt(rand.nextInt(nether ? 10 : 15) + 1) + 1);
    for (int k = 0; k < count; ++k) {
        const double d0 = srcX * 16 + rand.nextInt(16);
        // NetherCaveWorldCarver.generateCaveStartY: nextInt(128); the overworld nests nextInt(120) + 8.
        const double d1 = nether ? rand.nextInt(128) : rand.nextInt(rand.nextInt(120) + 8);
        const double d2 = srcZ * 16 + rand.nextInt(16);
        int l = 1;
        if (rand.nextInt(4) == 0) {
            const float f1 = 1.0f + rand.nextFloat() * 6.0f;
            caveRoom(j, rand.nextLong(), d0, d1, d2, f1, 0.5);
            l += rand.nextInt(4);
        }
        // NetherCaveWorldCarver.func_222725_b() = 5.0 (CaveWorldCarver: 1.0).
        const double yScale = nether ? 5.0 : 1.0;
        for (int k1 = 0; k1 < l; ++k1) {
            const float yaw = rand.nextFloat() * (kPiF * 2.0f);
            const float pitch = (rand.nextFloat() - 0.5f) / 4.0f;
            float radius;
            if (nether) {
                // NetherCaveWorldCarver.generateCaveRadius: (nextFloat * 2 + nextFloat) * 2.
                radius = (rand.nextFloat() * 2.0f + rand.nextFloat()) * 2.0f;
            } else {
                radius = rand.nextFloat() * 2.0f + rand.nextFloat();
                if (rand.nextInt(10) == 0) radius *= rand.nextFloat() * rand.nextFloat() * 3.0f + 1.0f;
            }
            const int length = i - rand.nextInt(i / 4);
            caveTunnel(j, rand.nextLong(), d0, d1, d2, radius, yaw, pitch, 0, length, yScale);
        }
    }
}

void Carvers::caveRoom(Job& j, int64_t seed, double x, double y, double z, float radius, double yScale) const {
    const double d0 = 1.5 + static_cast<double>(math::sinF(kPiF / 2.0f) * radius);
    const double d1 = d0 * yScale;
    carveEllipsoid(j, seed, x + 1.0, y, z, d0, d1);
}

void Carvers::caveTunnel(Job& j, int64_t seed, double x, double y, double z, float radius, float yaw, float pitch, int start,
                         int length, double yScale) const {
    JavaRandom random(seed);
    const int i = random.nextInt(length / 2) + length / 4;
    const bool steep = random.nextInt(6) == 0;
    float f = 0.0f, f1 = 0.0f;
    for (int jj = start; jj < length; ++jj) {
        const double d0 = 1.5 + static_cast<double>(math::sinF(kPiF * static_cast<float>(jj) / static_cast<float>(length)) * radius);
        const double d1 = d0 * yScale;
        const float f2 = math::cosF(pitch);
        x += static_cast<double>(math::cosF(yaw) * f2);
        y += static_cast<double>(math::sinF(pitch));
        z += static_cast<double>(math::sinF(yaw) * f2);
        pitch = pitch * (steep ? 0.92f : 0.7f);
        pitch = pitch + f1 * 0.1f;
        yaw += f * 0.1f;
        f1 = f1 * 0.9f;
        f = f * 0.75f;
        f1 = f1 + (random.nextFloat() - random.nextFloat()) * random.nextFloat() * 2.0f;
        f = f + (random.nextFloat() - random.nextFloat()) * random.nextFloat() * 4.0f;
        if (jj == i && radius > 1.0f) {
            {
                const int64_t s = random.nextLong();
                const float r = random.nextFloat() * 0.5f + 0.5f;
                caveTunnel(j, s, x, y, z, r, yaw - kPiF / 2.0f, pitch / 3.0f, jj, length, 1.0);
            }
            {
                const int64_t s = random.nextLong();
                const float r = random.nextFloat() * 0.5f + 0.5f;
                caveTunnel(j, s, x, y, z, r, yaw + kPiF / 2.0f, pitch / 3.0f, jj, length, 1.0);
            }
            return;
        }
        if (random.nextInt(4) != 0) {
            // WorldCarver.func_222702_a: stop once the tunnel can no longer reach the target chunk
            const double dx = x - (j.tx * 16 + 8), dz = z - (j.tz * 16 + 8);
            const double rem = length - jj;
            const double lim = static_cast<double>(radius + 2.0f + 16.0f);
            if (!(dx * dx + dz * dz - rem * rem <= lim * lim)) return;
            carveEllipsoid(j, seed, x, y, z, d0, d1);
        }
    }
}

// ----------------------------------------------------------------------------- canyons
void Carvers::canyonCarve(Job& j, JavaRandom& rand, int srcX, int srcZ) const {
    const int i = (4 * 2 - 1) * 16;
    const double d0 = srcX * 16 + rand.nextInt(16);
    const double d1 = rand.nextInt(rand.nextInt(40) + 8) + 20;
    const double d2 = srcZ * 16 + rand.nextInt(16);
    const float yaw = rand.nextFloat() * (kPiF * 2.0f);
    const float pitch = (rand.nextFloat() - 0.5f) * 2.0f / 8.0f;
    const float width = (rand.nextFloat() * 2.0f + rand.nextFloat()) * 2.0f;
    const int length = i - rand.nextInt(i / 4);
    canyonTunnel(j, rand.nextLong(), d0, d1, d2, width, yaw, pitch, 0, length, 3.0);
}

void Carvers::canyonTunnel(Job& j, int64_t seed, double x, double y, double z, float width, float yaw, float pitch, int start,
                           int length, double yScale) const {
    JavaRandom random(seed);
    float widthSq[1024];
    float f = 1.0f;
    for (int i = 0; i < 256; ++i) {
        if (i == 0 || random.nextInt(3) == 0) f = 1.0f + random.nextFloat() * random.nextFloat();
        widthSq[i] = f * f;
    }
    float f4 = 0.0f, f1 = 0.0f;
    for (int jj = start; jj < length; ++jj) {
        double d0 = 1.5 + static_cast<double>(math::sinF(static_cast<float>(jj) * kPiF / static_cast<float>(length)) * width);
        double d1 = d0 * yScale;
        d0 = d0 * (static_cast<double>(random.nextFloat()) * 0.25 + 0.75);
        d1 = d1 * (static_cast<double>(random.nextFloat()) * 0.25 + 0.75);
        const float f2 = math::cosF(pitch), f3 = math::sinF(pitch);
        x += static_cast<double>(math::cosF(yaw) * f2);
        y += static_cast<double>(f3);
        z += static_cast<double>(math::sinF(yaw) * f2);
        pitch = pitch * 0.7f;
        pitch = pitch + f1 * 0.05f;
        yaw += f4 * 0.05f;
        f1 = f1 * 0.8f;
        f4 = f4 * 0.5f;
        f1 = f1 + (random.nextFloat() - random.nextFloat()) * random.nextFloat() * 2.0f;
        f4 = f4 + (random.nextFloat() - random.nextFloat()) * random.nextFloat() * 4.0f;
        if (random.nextInt(4) != 0) {
            const double dx = x - (j.tx * 16 + 8), dz = z - (j.tz * 16 + 8);
            const double rem = length - jj;
            const double lim = static_cast<double>(width + 2.0f + 16.0f);
            if (!(dx * dx + dz * dz - rem * rem <= lim * lim)) return;
            carveEllipsoid(j, seed, x, y, z, d0, d1, widthSq);
        }
    }
}

// ----------------------------------------------------------------------------- shared helpers
bool Carvers::detectsWater(const Job& j, int minX, int maxX, int minY, int maxY, int minZ, int maxZ) const {
    for (int i = minX; i < maxX; ++i) {
        for (int k2 = minZ; k2 < maxZ; ++k2) {
            for (int k = minY - 1; k <= maxY + 1; ++k) {
                if (k >= 0 && k < kChunkHeight && i < 16 && k2 < 16 && j.chunk.get(i, k, k2) == water_) return true;
                const bool edge = i == minX || i == maxX - 1 || k2 == minZ || k2 == maxZ - 1;
                if (k != maxY + 1 && !edge) k = maxY;
            }
        }
    }
    return false;
}

// WorldCarver.func_222705_a for caves: carves an ellipsoid of horizontal radius hr / vertical vr.
bool Carvers::carveEllipsoid(Job& j, int64_t seed, double x, double y, double z, double hr, double vr,
                             const float* canyonWidthSq) const {
    JavaRandom random(seed + j.tx + j.tz);
    const double cxw = j.tx * 16 + 8, czw = j.tz * 16 + 8;
    if (x < cxw - 16.0 - hr * 2.0 || z < czw - 16.0 - hr * 2.0 || x > cxw + 16.0 + hr * 2.0 || z > czw + 16.0 + hr * 2.0) return false;
    const int i0 = std::max(math::floorInt(x - hr) - j.tx * 16 - 1, 0);
    const int j0 = std::min(math::floorInt(x + hr) - j.tx * 16 + 1, 16);
    const int k0 = std::max(math::floorInt(y - vr) - 1, 1);
    const int l0 = std::min(math::floorInt(y + vr) + 1, j.maxHeight - 8);
    const int i1 = std::max(math::floorInt(z - hr) - j.tz * 16 - 1, 0);
    const int j1 = std::min(math::floorInt(z + hr) - j.tz * 16 + 1, 16);
    const bool underwater = j.kind == Kind::UnderwaterCave || j.kind == Kind::UnderwaterCanyon;
    if (!underwater && detectsWater(j, i0, j0, k0, l0, i1, j1)) return false;

    bool any = false;
    for (int k1 = i0; k1 < j0; ++k1) {
        const int wx = k1 + j.tx * 16;
        const double d2 = (wx + 0.5 - x) / hr;
        for (int i2 = i1; i2 < j1; ++i2) {
            const int wz = i2 + j.tz * 16;
            const double d3 = (wz + 0.5 - z) / hr;
            if (d2 * d2 + d3 * d3 >= 1.0) continue;
            bool grassSeen = false;
            for (int k2 = l0; k2 > k0; --k2) {
                const double d4 = (k2 - 0.5 - y) / vr;
                if (canyonWidthSq) {  // CanyonWorldCarver.func_222708_a
                    if ((d2 * d2 + d3 * d3) * static_cast<double>(canyonWidthSq[k2 - 1]) + d4 * d4 / 6.0 >= 1.0) continue;
                } else if (d4 <= -0.7 || d2 * d2 + d4 * d4 + d3 * d3 >= 1.0) {  // CaveWorldCarver.func_222708_a
                    continue;
                }
                any |= underwater ? carveBlockUnderwater(j, random, wx, wz, k1, k2, i2) : carveBlock(j, random, grassSeen, wx, wz, k1, k2, i2);
            }
        }
    }
    return any;
}

// WorldCarver.carveBlock
bool Carvers::carveBlock(Job& j, JavaRandom&, bool& grassSeen, int, int, int lx, int y, int lz) const {
    const int idx = lx | (lz << 4) | (y << 8);
    if (j.mask[idx]) return false;
    j.mask.set(idx);
    const BlockId cur = j.chunk.get(lx, y, lz);
    if (j.kind == Kind::NetherCave) {
        // NetherCaveWorldCarver.carveBlock: every carved cell at or below y=31 becomes lava.
        if (!(*j.carvable)[static_cast<int>(cur)]) return false;
        j.chunk.set(lx, y, lz, y <= 31 ? lava_ : air_);
        return true;
    }
    const BlockId above = y + 1 < kChunkHeight ? j.chunk.get(lx, y + 1, lz) : BlockId::Air;
    if (cur == grass_ || cur == mycelium_) grassSeen = true;
    const bool carvable = (*j.carvable)[static_cast<int>(cur)] || ((cur == sand_ || cur == gravel_) && above != water_);
    if (!carvable) return false;
    if (y < 11) {
        j.chunk.set(lx, y, lz, lava_);
    } else {
        j.chunk.set(lx, y, lz, air_);
        if (grassSeen && y > 0 && j.chunk.get(lx, y - 1, lz) == dirt_)
            j.chunk.set(lx, y - 1, lz, biomeInfo(j.chunk.biome(lx, lz)).top);
    }
    return true;
}

// UnderwaterCaveWorldCarver.func_222728_a (shared by the underwater canyon)
bool Carvers::carveBlockUnderwater(Job& j, JavaRandom& rand, int, int, int lx, int y, int lz) const {
    if (y >= kSea) return false;
    const int idx = lx | (lz << 4) | (y << 8);
    if (j.mask[idx]) return false;
    j.mask.set(idx);
    const BlockId cur = j.chunk.get(lx, y, lz);
    if (!(*j.carvable)[static_cast<int>(cur)]) return false;
    if (y == 10) {
        j.chunk.set(lx, y, lz, rand.nextFloat() < 0.25 ? magma_ : obsidian_);
        return true;
    }
    if (y < 10) {
        j.chunk.set(lx, y, lz, lava_);
        return false;
    }
    j.chunk.set(lx, y, lz, water_);
    return true;
}

}  // namespace mc::gen
