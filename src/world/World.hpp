#pragma once
#include <memory>
#include <queue>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "core/JavaRandom.hpp"
#include "world/Crafting.hpp"

#include "core/Types.hpp"
#include "world/Chunk.hpp"
#include "world/gen/Carvers.hpp"
#include "world/gen/OverworldGenerator.hpp"
#include "world/gen/NetherGenerator.hpp"
#include "world/gen/EndGenerator.hpp"

namespace mc {

class World {
public:
    explicit World(int64_t seed, Dimension dimension = Dimension::Overworld);
    ~World();

    int64_t seed() const { return seed_; }
    Dimension dimension() const { return dimension_; }
    const gen::OverworldGenerator& generator() const { return generator_; }
    const gen::NetherGenerator& netherGenerator() const { return netherGenerator_; }
    const gen::EndGenerator& endGenerator() const { return endGenerator_; }

    struct CityMarker { BlockPos pos; Rotation rotation; bool elytra; };
    std::vector<CityMarker> pendingCityMarkers;  // drained by the owning game after chunk decoration

    // ---- block access (world coordinates) ----
    BlockId getBlock(int x, int y, int z) const;
    // Returns false if the chunk is not loaded or y is out of range. Edits made through this call
    // are recorded so the renderer can rebuild the affected chunks.
    bool setBlock(int x, int y, int z, BlockId id);
    // WORLD_SURFACE heightmap (top non-air block + 1); 0 if unloaded.
    int surfaceHeight(int x, int z) const;
    BiomeId getBiome(int x, int z) const;
    // Heightmap.Type lookup: y of the first free cell above the topmost block that counts for `type`.
    int getHeight(Hm type, int x, int z) const;

    const Chunk* getChunk(int cx, int cz) const;
    Chunk* getChunk(int cx, int cz);
    size_t loadedChunkCount() const { return chunks_.size(); }

    // ---- streaming ----
    // Generates / decorates chunks around the player (nearest first) within `budgetMs`, and
    // unloads chunks that are out of range.
    void updateLoading(int playerChunkX, int playerChunkZ, int radius, double budgetMs);
    // Forces a rectangular chunk area to base generation and decoration (portal destination / teleport safety).
    void ensureArea(int minCx, int minCz, int maxCx, int maxCz);
    int terrainHeight(int x, int z, bool includeWater = true) const;

    // Vanilla decorates a chunk from its own origin with a 3x3 region, so a chunk is final once it and its
    // 8 neighbours are decorated.
    bool isFinal(int cx, int cz) const;
    // A chunk can be meshed once it and its 8 neighbours are final.
    bool isMeshable(int cx, int cz) const;

    // ---- change notifications for the renderer ----
    std::vector<ChunkPos> takeEditedChunks();    // chunks changed by setBlock()
    std::vector<ChunkPos> takeUnloadedChunks();  // chunks removed from memory

    const std::unordered_map<ChunkPos, std::unique_ptr<Chunk>, ChunkPosHash>& chunks() const {
        return chunks_;
    }

    // ---- persistence: player-made block edits ----
    // Only edits made outside world generation are kept; the rest of the terrain is regenerated from the seed.
    struct BlockEdit { int x, y, z; BlockId id; };
    std::vector<BlockEdit> edits() const;
    // Replaces the edit set (used when loading a save) and applies it to every loaded chunk.
    void setEdits(const std::vector<BlockEdit>& e);
    void clearEdits();
    void setGameTime(int64_t t) { time_ = t; }

    // ---- persistence: block entity inventories ----
    const std::unordered_map<int64_t, std::pair<BlockPos, Container>>& containers() const { return containers_; }
    void setContainer(BlockPos pos, const Container& c) { containers_[editKey(pos)] = {pos, c}; }

    // ---- ticking (world/Ticking.cpp) ----
    int64_t gameTime() const { return time_; }
    // TickList.scheduleTick: ignored when the same kind of tick is already pending at `pos`
    void scheduleFluidTick(BlockPos pos, int delay);
    void scheduleBlockTick(BlockPos pos, int delay);
    // One game tick (ServerWorld.tick): reactions to last tick's edits, due block then fluid ticks, and random ticks
    // (randomTickSpeed 3) in the chunks within `radius` of the player. `skyDarken` is World.skylightSubtracted.
    void tick(int playerChunkX, int playerChunkZ, int radius, int skyDarken);
    int skyDarken() const { return skyDarken_; }
    JavaRandom& random() { return random_; }

    // ---- block entity inventories ----
    // The container at `pos` (created empty for container blocks); nullptr if the block holds none.
    Container* container(BlockPos pos);
    // Like container(), but never creates an entry — used by hoppers and other tile entities.
    Container* findContainer(BlockPos pos);
    // Removes and returns the items of the container at `pos` (when the block is broken).
    std::vector<ItemStack> takeContainer(BlockPos pos);

private:
    void decorate(int cx, int cz);
    Chunk& generateBase(int cx, int cz);
    void applyEdits(Chunk& c, int cx, int cz) const;
    static int64_t editKey(BlockPos p) {
        return (static_cast<int64_t>(p.x & 0x3FFFFFF) << 38) | (static_cast<int64_t>(p.z & 0x3FFFFFF) << 12) | static_cast<int64_t>(p.y & 0xFFF);
    }

    int64_t seed_;
    Dimension dimension_;
    gen::OverworldGenerator generator_;
    gen::NetherGenerator netherGenerator_;
    gen::EndGenerator endGenerator_;
    gen::Carvers carvers_;
    std::unordered_map<ChunkPos, std::unique_ptr<Chunk>, ChunkPosHash> chunks_;
    std::vector<ChunkPos> edited_;
    std::vector<ChunkPos> unloaded_;
    bool inDecoration_ = false;
    // Persistent player edits, keyed by block position and indexed by chunk so regenerated chunks can be overlaid.
    std::unordered_map<int64_t, uint16_t> edits_;
    std::unordered_map<int64_t, std::vector<int64_t>> editsByChunk_;

    struct PendingTick {
        int64_t time, seq;
        BlockPos pos;
        bool operator>(const PendingTick& o) const { return time != o.time ? time > o.time : seq > o.seq; }
    };
    using TickQueue = std::priority_queue<PendingTick, std::vector<PendingTick>, std::greater<PendingTick>>;
    TickQueue blockTicks_, fluidTicks_;
    std::unordered_set<int64_t> blockTickSet_, fluidTickSet_;
    std::vector<BlockPos> changes_;
    std::unordered_map<int64_t, std::pair<BlockPos, Container>> containers_;  // positions edited outside of world generation, since the last tick
    int64_t time_ = 0, tickSeq_ = 0;
    int skyDarken_ = 0;
    JavaRandom random_{0};
};

}  // namespace mc
