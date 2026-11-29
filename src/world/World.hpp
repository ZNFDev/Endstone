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
#include "world/gen/OverworldGenerator.hpp"

namespace mc {

class World {
public:
    explicit World(int64_t seed);

    int64_t seed() const { return seed_; }
    const gen::OverworldGenerator& generator() const { return generator_; }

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
    // Removes and returns the items of the container at `pos` (when the block is broken).
    std::vector<ItemStack> takeContainer(BlockPos pos);

private:
    void decorate(int cx, int cz);
    Chunk& generateBase(int cx, int cz);

    int64_t seed_;
    gen::OverworldGenerator generator_;
    std::unordered_map<ChunkPos, std::unique_ptr<Chunk>, ChunkPosHash> chunks_;
    std::vector<ChunkPos> edited_;
    std::vector<ChunkPos> unloaded_;
    bool inDecoration_ = false;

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
