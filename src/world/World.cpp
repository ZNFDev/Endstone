#include "world/World.hpp"
#include "world/gen/Structures.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>

#include "world/gen/Features.hpp"

namespace mc {

namespace {

using Clock = std::chrono::steady_clock;

double elapsedMs(Clock::time_point since) {
    return std::chrono::duration<double, std::milli>(Clock::now() - since).count();
}

// Chunk offsets sorted by distance from the origin, so loading always works nearest-first.
const std::vector<std::pair<int, int>>& sortedOffsets(int radius) {
    static std::map<int, std::vector<std::pair<int, int>>> cache;
    auto it = cache.find(radius);
    if (it != cache.end()) return it->second;
    std::vector<std::pair<int, int>> offsets;
    for (int dx = -radius; dx <= radius; ++dx)
        for (int dz = -radius; dz <= radius; ++dz)
            if (dx * dx + dz * dz <= radius * radius + radius) offsets.emplace_back(dx, dz);
    std::sort(offsets.begin(), offsets.end(), [](const auto& a, const auto& b) {
        return a.first * a.first + a.second * a.second < b.first * b.first + b.second * b.second;
    });
    return cache.emplace(radius, std::move(offsets)).first->second;
}

}  // namespace

World::World(int64_t seed) : seed_(seed), generator_(seed) {}

const Chunk* World::getChunk(int cx, int cz) const {
    auto it = chunks_.find({cx, cz});
    return it == chunks_.end() ? nullptr : it->second.get();
}
Chunk* World::getChunk(int cx, int cz) {
    auto it = chunks_.find({cx, cz});
    return it == chunks_.end() ? nullptr : it->second.get();
}

BlockId World::getBlock(int x, int y, int z) const {
    if (y < 0 || y >= kChunkHeight) return BlockId::Air;
    const Chunk* c = getChunk(x >> 4, z >> 4);
    return c ? c->get(x & 15, y, z & 15) : BlockId::Air;
}

bool World::setBlock(int x, int y, int z, BlockId id) {
    if (y < 0 || y >= kChunkHeight) return false;
    const int cx = x >> 4, cz = z >> 4;
    Chunk* c = getChunk(cx, cz);
    if (!c) return false;
    const int lx = x & 15, lz = z & 15;
    if (c->get(lx, y, lz) == id) return true;
    c->set(lx, y, lz, id);

    if (!inDecoration_) {
        changes_.push_back({x, y, z});
        auto mark = [&](int dx, int dz) {
            const ChunkPos p{cx + dx, cz + dz};
            if (std::find(edited_.begin(), edited_.end(), p) == edited_.end()) edited_.push_back(p);
        };
        mark(0, 0);
        const int ex = lx == 0 ? -1 : (lx == 15 ? 1 : 0);
        const int ez = lz == 0 ? -1 : (lz == 15 ? 1 : 0);
        if (ex) mark(ex, 0);
        if (ez) mark(0, ez);
        if (ex && ez) mark(ex, ez);
    }
    return true;
}

int World::getHeight(Hm type, int x, int z) const {
    const Chunk* c = getChunk(x >> 4, z >> 4);
    if (!c) return 0;
    const int lx = x & 15, lz = z & 15;
    int y = c->height(lx, lz);  // top non-air block + 1 (WORLD_SURFACE)
    if (type == Hm::WorldSurface || type == Hm::WorldSurfaceWg) return y;
    while (y > 0) {
        const BlockInfo& info = blockInfo(c->get(lx, y - 1, lz));
        bool counts;
        switch (type) {
            case Hm::OceanFloor: case Hm::OceanFloorWg: counts = info.collidable; break;
            case Hm::MotionBlocking: counts = info.collidable || info.shape == RenderShape::Liquid; break;
            default: {  // MotionBlockingNoLeaves
                const bool leaves = info.cullSame == false && info.lightOpacity == 1 && info.shape == RenderShape::Cube;
                counts = (info.collidable && !leaves) || info.shape == RenderShape::Liquid;
            }
        }
        if (counts) break;
        --y;
    }
    return y;
}

int World::surfaceHeight(int x, int z) const {
    const Chunk* c = getChunk(x >> 4, z >> 4);
    return c ? c->height(x & 15, z & 15) : 0;
}

BiomeId World::getBiome(int x, int z) const {
    const Chunk* c = getChunk(x >> 4, z >> 4);
    return c ? c->biome(x & 15, z & 15) : generator_.biomes().getBiome(x, z);
}

Chunk& World::generateBase(int cx, int cz) {
    auto chunk = std::make_unique<Chunk>(ChunkPos{cx, cz});
    gen::TerrainAdaptation adapt;
    gen::collectTerrainAdaptation(*this, cx, cz, adapt);  // villages / outposts reshape the terrain around them
    generator_.generateBase(*chunk, &adapt);
    Chunk& ref = *chunk;
    chunks_[{cx, cz}] = std::move(chunk);
    return ref;
}

void World::decorate(int cx, int cz) {
    inDecoration_ = true;
    gen::decorateChunk(*this, seed_, cx, cz);
    inDecoration_ = false;
    getChunk(cx, cz)->status = Chunk::Status::Decorated;
}

bool World::isFinal(int cx, int cz) const {
    for (int dx = -1; dx <= 1; ++dx) {
        for (int dz = -1; dz <= 1; ++dz) {
            const Chunk* c = getChunk(cx + dx, cz + dz);
            if (!c || c->status != Chunk::Status::Decorated) return false;
        }
    }
    return true;
}

bool World::isMeshable(int cx, int cz) const {
    for (int dx = -1; dx <= 1; ++dx)
        for (int dz = -1; dz <= 1; ++dz)
            if (!isFinal(cx + dx, cz + dz)) return false;
    return true;
}

void World::updateLoading(int pcx, int pcz, int radius, double budgetMs) {
    const auto start = Clock::now();

    // Unload far-away chunks.
    const int keep = radius + 7;
    for (auto it = chunks_.begin(); it != chunks_.end();) {
        const ChunkPos p = it->first;
        if (std::abs(p.x - pcx) > keep || std::abs(p.z - pcz) > keep) {
            unloaded_.push_back(p);
            it = chunks_.erase(it);
        } else {
            ++it;
        }
    }

    // Decorate (needs the 3x3 region around the chunk at Base status), then generate new base terrain.
    const auto& decorateOffsets = sortedOffsets(radius + 3);
    for (auto [dx, dz] : decorateOffsets) {
        if (elapsedMs(start) > budgetMs * 0.5) break;
        const int cx = pcx + dx, cz = pcz + dz;
        Chunk* c = getChunk(cx, cz);
        if (!c || c->status != Chunk::Status::Base) continue;
        bool ready = true;
        for (int ox = -1; ox <= 1 && ready; ++ox)
            for (int oz = -1; oz <= 1; ++oz) {
                const Chunk* n = getChunk(cx + ox, cz + oz);
                if (!n || n->status == Chunk::Status::Empty) { ready = false; break; }
            }
        if (ready) decorate(cx, cz);
    }

    const auto& baseOffsets = sortedOffsets(radius + 4);
    for (auto [dx, dz] : baseOffsets) {
        if (elapsedMs(start) > budgetMs) break;
        const int cx = pcx + dx, cz = pcz + dz;
        if (!getChunk(cx, cz)) generateBase(cx, cz);
    }
}

std::vector<ChunkPos> World::takeEditedChunks() {
    std::vector<ChunkPos> out;
    out.swap(edited_);
    return out;
}

std::vector<ChunkPos> World::takeUnloadedChunks() {
    std::vector<ChunkPos> out;
    out.swap(unloaded_);
    return out;
}

}  // namespace mc
