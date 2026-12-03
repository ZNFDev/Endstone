#pragma once
#include <cstddef>
#include <cstdint>
#include <functional>

namespace mc {

constexpr int kChunkSize = 16;
constexpr int kChunkHeight = 256;
constexpr int kSectionHeight = 16;
constexpr int kSectionCount = kChunkHeight / kSectionHeight;
constexpr int kSeaLevel = 63;

// World dimensions. Each has its own generator; the Nether and End live alongside the Overworld save.
enum class Dimension : uint8_t { Overworld = 0, Nether = 1, End = 2 };

struct BlockPos {
    int x = 0, y = 0, z = 0;
    bool operator==(const BlockPos& o) const { return x == o.x && y == o.y && z == o.z; }
};

struct ChunkPos {
    int x = 0, z = 0;
    bool operator==(const ChunkPos& o) const { return x == o.x && z == o.z; }
    bool operator!=(const ChunkPos& o) const { return !(*this == o); }
    int64_t key() const {
        return (static_cast<int64_t>(x) & 0xFFFFFFFFLL) | ((static_cast<int64_t>(z) & 0xFFFFFFFFLL) << 32);
    }
};

struct ChunkPosHash {
    size_t operator()(const ChunkPos& p) const { return std::hash<int64_t>()(p.key()); }
};

// Heightmap.Type (net.minecraft.world.gen.Heightmap)
enum class Hm : uint8_t { WorldSurfaceWg, OceanFloorWg, WorldSurface, OceanFloor, MotionBlocking, MotionBlockingNoLeaves };

// Face order used by meshing and raycasting (same ordering as net.minecraft.util.Direction).
enum Face : int { FaceDown = 0, FaceUp, FaceNorth, FaceSouth, FaceWest, FaceEast };
constexpr int kFaceDx[6] = {0, 0, 0, 0, -1, 1};
constexpr int kFaceDy[6] = {-1, 1, 0, 0, 0, 0};
constexpr int kFaceDz[6] = {0, 0, -1, 1, 0, 0};

}  // namespace mc
