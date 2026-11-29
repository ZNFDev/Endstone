#pragma once
#include <array>
#include <cstdint>
#include <vector>

#include "core/Types.hpp"

namespace mc {
class World;
}

namespace mc::client {

// CPU-side mesh data (no GL objects), so it can be produced on worker threads.
struct MeshBatch {
    std::vector<float> positions;   // xyz
    std::vector<float> uvs;         // uv
    std::vector<uint8_t> colors;    // rgba: rgb = tint*shade*ao, a = sky light (0..255)
    std::vector<float> light2;      // per vertex (block light 0..1, unused): uploaded as the second uv set
    std::vector<uint16_t> indices;
    bool empty() const { return indices.empty(); }
};

struct SectionMesh {
    std::vector<MeshBatch> opaque;  // solid + cutout geometry
    std::vector<MeshBatch> water;   // translucent geometry
};

struct ChunkMeshResult {
    ChunkPos pos;
    uint32_t version = 0;
    std::array<SectionMesh, kSectionCount> sections;
};

// A copy of the 3x3 chunk neighbourhood so meshing needs no access to the live world.
struct MeshSnapshot {
    static constexpr int kSpan = 48;  // 3 chunks
    ChunkPos pos;
    uint32_t version = 0;
    std::vector<uint16_t> blocks;     // [y][z][x], kSpan*256*kSpan
    std::vector<uint8_t> biomes;      // [z][x]
    std::array<bool, kSectionCount> sectionEmpty{};
};

MeshSnapshot makeSnapshot(const World& world, ChunkPos pos, uint32_t version);
ChunkMeshResult buildChunkMesh(const MeshSnapshot& snapshot);

}  // namespace mc::client
