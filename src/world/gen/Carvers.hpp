#pragma once
// Ports of net.minecraft.world.gen.carver.{WorldCarver, CaveWorldCarver, CanyonWorldCarver,
// UnderwaterCaveWorldCarver, UnderwaterCanyonWorldCarver} and the ChunkGenerator.carve driver.
#include <array>
#include <bitset>
#include <cstdint>

#include "core/JavaRandom.hpp"
#include "world/Chunk.hpp"

namespace mc::gen {

class Carvers {
public:
    explicit Carvers(int64_t worldSeed);

    // Runs the AIR stage (caves + canyons) and the LIQUID stage (ocean caves/canyons) for `chunk`.
    void carveChunk(Chunk& chunk) const;
    // NetherCaveWorldCarver: hell caves carve netherrack and fill everything at or below y=31 with lava.
    void carveNether(Chunk& chunk) const;

private:
    enum class Kind { Cave, Canyon, UnderwaterCave, UnderwaterCanyon, NetherCave };
    struct Job;

    void runStage(Chunk& chunk, bool liquidStage) const;
    void caveCarve(Job& j, JavaRandom& rand, int srcX, int srcZ) const;
    void canyonCarve(Job& j, JavaRandom& rand, int srcX, int srcZ) const;
    void caveRoom(Job& j, int64_t seed, double x, double y, double z, float radius, double yScale) const;
    void caveTunnel(Job& j, int64_t seed, double x, double y, double z, float radius, float yaw, float pitch, int start, int length,
                    double yScale) const;
    void canyonTunnel(Job& j, int64_t seed, double x, double y, double z, float width, float yaw, float pitch, int start,
                      int length, double yScale) const;
    bool carveEllipsoid(Job& j, int64_t seed, double x, double y, double z, double hr, double vr,
                        const float* canyonWidthSq = nullptr) const;
    bool carveBlock(Job& j, JavaRandom& rand, bool& grassSeen, int worldX, int worldZ, int lx, int y, int lz) const;
    bool carveBlockUnderwater(Job& j, JavaRandom& rand, int worldX, int worldZ, int lx, int y, int lz) const;
    bool detectsWater(const Job& j, int minX, int maxX, int minY, int maxY, int minZ, int maxZ) const;

    int64_t seed_;
    std::array<bool, kMaxBlockIds> carvableLand_{}, carvableCaveSea_{}, carvableCanyonSea_{};
    BlockId air_, lava_, water_, magma_, obsidian_, sand_, gravel_, dirt_, grass_, mycelium_;
};

}  // namespace mc::gen
