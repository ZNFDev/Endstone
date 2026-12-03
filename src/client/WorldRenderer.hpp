#pragma once
#include <array>
#include <memory>
#include <unordered_map>
#include <vector>

#include <raylib.h>

#include "client/ChunkMesher.hpp"
#include "client/MeshWorker.hpp"
#include "core/Types.hpp"

namespace mc {
class World;
}

namespace mc::client {

struct SkyState {
    float daylight = 1.0f;      // 0 = night, 1 = day
    float gamma = 0.0f;         // vanilla brightness option (0 moody .. 1 bright)
    Color skyColor{120, 167, 255, 255};
    bool underwater = false;
    bool nether = false;
    bool end = false;
};

// Owns all GPU meshes. Decides which chunks to (re)mesh, uploads finished meshes and draws them.
class WorldRenderer {
public:
    WorldRenderer(World& world, Texture2D atlas, int meshThreads);
    ~WorldRenderer();

    // Schedules meshing work and uploads finished meshes. Call once per frame.
    void update(int playerChunkX, int playerChunkZ, int renderDistance);
    void draw(const Camera3D& camera, float aspect, const SkyState& sky, int renderDistance);

    int meshedChunkCount() const;
    int pendingJobs() const { return worker_.pending(); }
    int drawnSections() const { return drawnSections_; }
    // True once every chunk within `radius` of the player has a mesh (used for the loading screen).
    bool areaReady(int cx, int cz, int radius) const;

private:
    struct GpuBatch { Mesh mesh{}; };
    struct GpuSection {
        std::vector<Mesh> opaque, water;
    };
    struct ChunkRender {
        std::array<GpuSection, kSectionCount> sections;
        uint32_t version = 0;       // bumped whenever the chunk becomes dirty
        bool dirty = true;
        bool inFlight = false;
        bool meshed = false;
    };

    void markDirty(ChunkPos p, bool priority);
    void upload(ChunkRender& cr, ChunkMeshResult& result);
    static void freeSection(GpuSection& s);
    static void uploadBatches(const std::vector<MeshBatch>& src, std::vector<Mesh>& dst);

    World& world_;
    Texture2D atlas_;
    Shader shader_{};
    Material material_{};
    int locViewPos_ = -1, locDaylight_ = -1, locAmbient_ = -1, locGamma_ = -1, locFogColor_ = -1, locFogStart_ = -1, locFogEnd_ = -1, locFogDensity_ = -1;

    MeshWorker worker_;
    std::unordered_map<ChunkPos, ChunkRender, ChunkPosHash> chunks_;
    std::vector<ChunkPos> priority_;
    int drawnSections_ = 0;
};

}  // namespace mc::client
