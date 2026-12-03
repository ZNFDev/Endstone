#include "world/World.hpp"
#include "world/gen/Structures.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <map>

#include "world/gen/Features.hpp"
#include "world/gen/NetherFortress.hpp"
#include "world/Redstone.hpp"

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

namespace {
int decode26(int64_t v) {
    v &= 0x3FFFFFF;
    return static_cast<int>(v & (1 << 25) ? v | ~static_cast<int64_t>(0x3FFFFFF) : v);
}
}  // namespace

World::World(int64_t seed, Dimension dimension)
    : seed_(seed), dimension_(dimension), generator_(seed), netherGenerator_(seed), endGenerator_(seed), carvers_(seed) {}
World::~World() { redstone::forget(*this); }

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
    redstone::onBlockChanged(*this, x, y, z, id);

    if (!inDecoration_) {
        changes_.push_back({x, y, z});
        const int64_t key = editKey({x, y, z});
        if (edits_.emplace(key, static_cast<uint16_t>(id)).second)
            editsByChunk_[static_cast<int64_t>(cx) | (static_cast<int64_t>(cz) << 32)].push_back(key);
        else
            edits_[key] = static_cast<uint16_t>(id);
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
    if (c) return c->biome(x & 15, z & 15);
    if (dimension_ == Dimension::Nether) return BiomeId::Nether;
    if (dimension_ == Dimension::End) return endGenerator_.biomeAt(x, z);
    return generator_.biomes().getBiome(x, z);
}

Chunk& World::generateBase(int cx, int cz) {
    auto chunk = std::make_unique<Chunk>(ChunkPos{cx, cz});
    if (dimension_ == Dimension::Nether) {
        netherGenerator_.generateBase(*chunk);
    } else if (dimension_ == Dimension::End) {
        endGenerator_.generateBase(*chunk);
    } else {
        gen::TerrainAdaptation adapt;
        gen::collectTerrainAdaptation(*this, cx, cz, adapt);  // villages / outposts reshape the terrain around them
        generator_.generateBase(*chunk, &adapt);
    }
    Chunk& ref = *chunk;
    chunks_[{cx, cz}] = std::move(chunk);
    return ref;
}

void World::applyEdits(Chunk& c, int cx, int cz) const {
    const int64_t ck = static_cast<int64_t>(cx) | (static_cast<int64_t>(cz) << 32);
    auto it = editsByChunk_.find(ck);
    if (it == editsByChunk_.end()) return;
    for (int64_t key : it->second) {
        auto e = edits_.find(key);
        if (e == edits_.end()) continue;
        const int x = decode26(key >> 38);
        const int z = decode26(key >> 12);
        const int y = static_cast<int>(key & 0xFFF);
        if (y >= 0 && y < kChunkHeight) c.set(x & 15, y, z & 15, static_cast<BlockId>(e->second));
    }
}

void World::decorate(int cx, int cz) {
    inDecoration_ = true;
    if (dimension_ == Dimension::Nether) {
        if (Chunk* c = getChunk(cx, cz)) carvers_.carveNether(*c);
        netherGenerator_.decorate(*this, cx, cz);
        gen::placeNetherFortress(*this, cx, cz);  // FortressStructure: bridges carve their own airspace
    } else if (dimension_ == Dimension::End) {
        endGenerator_.decorate(*this, cx, cz);
    }
    else gen::decorateChunk(*this, seed_, cx, cz);
    inDecoration_ = false;
    Chunk& c = *getChunk(cx, cz);
    applyEdits(c, cx, cz);  // player edits win over generated/decorated blocks
    c.status = Chunk::Status::Decorated;
}

std::vector<World::BlockEdit> World::edits() const {
    std::vector<BlockEdit> out;
    out.reserve(edits_.size());
    for (const auto& [key, id] : edits_) {
        out.push_back({decode26(key >> 38), static_cast<int>(key & 0xFFF), decode26(key >> 12), static_cast<BlockId>(id)});
    }
    return out;
}

void World::setEdits(const std::vector<BlockEdit>& e) {
    edits_.clear();
    editsByChunk_.clear();
    for (const BlockEdit& b : e) {
        if (b.y < 0 || b.y >= kChunkHeight) continue;
        const int64_t key = editKey({b.x, b.y, b.z});
        edits_[key] = static_cast<uint16_t>(b.id);
        editsByChunk_[static_cast<int64_t>(b.x >> 4) | (static_cast<int64_t>(b.z >> 4) << 32)].push_back(key);
    }
    for (auto& [pos, chunk] : chunks_) {
        applyEdits(*chunk, pos.x, pos.z);
        // the renderer meshed these chunks before the edits were loaded: force a rebuild
        if (std::find(edited_.begin(), edited_.end(), pos) == edited_.end()) edited_.push_back(pos);
    }
}

void World::clearEdits() {
    edits_.clear();
    editsByChunk_.clear();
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

void World::ensureArea(int minCx, int minCz, int maxCx, int maxCz) {
    // A chunk is decorated from its own origin with a 3x3 neighbourhood, so generate a two-chunk margin
    // before decorating the requested rectangle.
    for (int cx = minCx - 2; cx <= maxCx + 2; ++cx)
        for (int cz = minCz - 2; cz <= maxCz + 2; ++cz)
            if (!getChunk(cx, cz)) generateBase(cx, cz);
    for (int cx = minCx; cx <= maxCx; ++cx) {
        for (int cz = minCz; cz <= maxCz; ++cz) {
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
    }
}

int World::terrainHeight(int x, int z, bool includeWater) const {
    if (dimension_ == Dimension::Nether) return netherGenerator_.terrainHeight(x, z);
    if (dimension_ == Dimension::End) return endGenerator_.terrainHeight(x, z);
    return generator_.terrainHeight(x, z, includeWater);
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
