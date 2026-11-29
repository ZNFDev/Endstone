#pragma once
#include <array>
#include <cstdint>

#include "core/Types.hpp"
#include "world/Biome.hpp"
#include "world/Block.hpp"

namespace mc {

// A 16 x 256 x 16 column of blocks. Pure data: no rendering state lives here.
class Chunk {
public:
    enum class Status : uint8_t { Empty, Base, Decorated };

    explicit Chunk(ChunkPos p) : pos(p) {
        blocks_.fill(0);
        biomes_.fill(static_cast<uint8_t>(BiomeId::Plains));
        height_.fill(0);
        sectionBlocks_.fill(0);
    }

    static int index(int x, int y, int z) { return (y << 8) | (z << 4) | x; }

    BlockId get(int x, int y, int z) const { return static_cast<BlockId>(blocks_[index(x, y, z)]); }
    const uint16_t* data() const { return blocks_.data(); }

    // Updates the per-section counters and the column heightmap.
    void set(int x, int y, int z, BlockId id) {
        uint16_t& cell = blocks_[index(x, y, z)];
        const bool wasAir = cell == 0;
        const bool nowAir = id == BlockId::Air;
        cell = static_cast<uint16_t>(id);
        if (wasAir != nowAir) sectionBlocks_[y >> 4] += nowAir ? -1 : 1;
        int16_t& h = height_[(z << 4) | x];
        if (!nowAir) {
            if (y + 1 > h) h = static_cast<int16_t>(y + 1);
        } else if (y + 1 == h) {
            int ny = y - 1;
            while (ny >= 0 && blocks_[index(x, ny, z)] == 0) --ny;
            h = static_cast<int16_t>(ny + 1);
        }
    }

    // Highest non-air block + 1 (the WORLD_SURFACE heightmap).
    int height(int x, int z) const { return height_[(z << 4) | x]; }

    BiomeId biome(int x, int z) const { return static_cast<BiomeId>(biomes_[(z << 4) | x]); }
    void setBiome(int x, int z, BiomeId b) { biomes_[(z << 4) | x] = static_cast<uint8_t>(b); }

    bool sectionEmpty(int section) const { return sectionBlocks_[section] == 0; }

    ChunkPos pos;
    Status status = Status::Empty;

private:
    std::array<uint16_t, 16 * 16 * kChunkHeight> blocks_;
    std::array<uint8_t, 256> biomes_;
    std::array<int16_t, 256> height_;
    std::array<int32_t, kSectionCount> sectionBlocks_;
};

}  // namespace mc
