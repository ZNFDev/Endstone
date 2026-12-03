// EndCityStructure + EndCityPieces (1.14.4): purpur tower complexes on the outer End islands.
// Averaged 20-chunk grid (separation 11, salt 10387313), pure terrain-height start Y, recursive
// template assembly (house tower / tower / bridge / fat tower / ship) under structures/end_city/*.nbt.
#include "world/gen/EndCity.hpp"

#include <algorithm>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/JavaRandom.hpp"
#include "core/Types.hpp"
#include "world/Block.hpp"
#include "world/Template.hpp"
#include "world/World.hpp"
#include "world/gen/EndGenerator.hpp"
#include "world/gen/Structures.hpp"

namespace mc::gen {

namespace {

constexpr int kDistance = 20;
constexpr int kSeparation = 11;
constexpr int kSalt = 10387313;

Rotation addRot(Rotation a, Rotation b) { return static_cast<Rotation>((static_cast<int>(a) + static_cast<int>(b)) & 3); }

// EndCityStructure.getYPosForStructure: pure (no chunk loads), Java int-overflow seed, min of four corners.
int endCityY(int chunkX, int chunkZ, const EndGenerator& gen) {
    const uint32_t mixed = static_cast<uint32_t>(chunkX) + static_cast<uint32_t>(chunkZ) * static_cast<uint32_t>(kSalt);
    JavaRandom r(static_cast<int64_t>(static_cast<int32_t>(mixed)));
    const Rotation rot = static_cast<Rotation>(r.nextInt(4));
    int i = 5, j = 5;
    if (rot == Rotation::Cw90) i = -5;
    else if (rot == Rotation::Cw180) { i = -5; j = -5; }
    else if (rot == Rotation::Ccw90) j = -5;
    const int k = (chunkX << 4) + 7, l = (chunkZ << 4) + 7;
    auto h = [&](int x, int z) { return gen.terrainHeight(x, z); };
    return std::min(std::min(h(k, l), h(k, l + j)), std::min(h(k + i, l), h(k + i, l + j)));
}

// Template.calculateConnectedPos with centerOffset always 0: child's ZERO term vanishes.
BlockPos connectedPos(const PlacementSettings& parentS, BlockPos offset, const PlacementSettings& childS) {
    const BlockPos a = templateTransformedPos(parentS, offset);
    const BlockPos b = templateTransformedPos(childS, {0, 0, 0});
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}

// ---- CityTemplate
class CityTemplate : public TemplatePiece {
public:
    CityTemplate(const std::string& name, BlockPos pos, Rotation rot, bool overwrite) {
        PlacementSettings s;
        s.ignoreEntities = true;
        s.rotation = rot;
        s.processors = {overwrite ? StructureProcessor::ignore({"structure_block"})
                                  : StructureProcessor::ignore({"air", "structure_block"})};
        setup(loadTemplate("end_city/" + name), pos, s);
    }

    const BlockPos& pos() const { return templatePosition_; }
    const PlacementSettings& placeSettings() const { return settings_; }

protected:
    void handleDataMarker(const std::string& function, BlockPos pos, World& w, JavaRandom& rand, const BoundingBox& bb) override {
        if (function.rfind("Chest", 0) == 0) {  // LockableLootTileEntity.setLootTable on pos.down()
            const BlockPos below{pos.x, pos.y - 1, pos.z};
            if (bb.contains(below) && stateDesc(w.getBlock(below.x, below.y, below.z)).name == "chest") rand.nextLong();
        }
        if (bb.contains(pos) && (function == "Sentry" || function == "Elytra"))
            w.pendingCityMarkers.push_back({pos, settings_.rotation, function == "Elytra"});
    }
};

// ---- piece assembly
CityTemplate* addHelper(PieceList& list, std::unique_ptr<CityTemplate> p) {
    CityTemplate* raw = p.get();
    list.push_back(std::move(p));
    return raw;
}

CityTemplate* addPiece(PieceList& list, CityTemplate* parent, BlockPos offset, const char* name, Rotation rot, bool overwrite) {
    auto child = std::make_unique<CityTemplate>(name, parent->pos(), rot, overwrite);
    const BlockPos delta = connectedPos(parent->placeSettings(), offset, child->placeSettings());
    child->offset(delta.x, delta.y, delta.z);
    return addHelper(list, std::move(child));
}

struct GenCtx {
    bool shipCreated = false;
};

enum class Gen : uint8_t { HouseTower, Tower, TowerBridge, FatTower };

bool recursiveChildren(Gen g, int depth, CityTemplate* parent, BlockPos* offset, PieceList& existing, JavaRandom& rand, GenCtx& ctx);

// HOUSE_TOWER_GENERATOR
bool genHouseTower(int depth, CityTemplate* parent, const BlockPos& offset, PieceList& out, JavaRandom& rand, GenCtx& ctx) {
    if (depth > 8) return false;
    const Rotation rotation = parent->placeSettings().rotation;
    CityTemplate* base = addPiece(out, parent, offset, "base_floor", rotation, true);
    const int i = rand.nextInt(3);
    if (i == 0) {
        addPiece(out, base, {-1, 4, -1}, "base_roof", rotation, true);
    } else if (i == 1) {
        CityTemplate* second = addPiece(out, base, {-1, 0, -1}, "second_floor_2", rotation, false);
        CityTemplate* roof = addPiece(out, second, {-1, 8, -1}, "second_roof", rotation, false);
        recursiveChildren(Gen::Tower, depth + 1, roof, nullptr, out, rand, ctx);
    } else if (i == 2) {
        CityTemplate* second = addPiece(out, base, {-1, 0, -1}, "second_floor_2", rotation, false);
        CityTemplate* third = addPiece(out, second, {-1, 4, -1}, "third_floor_2", rotation, false);
        CityTemplate* roof = addPiece(out, third, {-1, 8, -1}, "third_roof", rotation, true);
        recursiveChildren(Gen::Tower, depth + 1, roof, nullptr, out, rand, ctx);
    }
    return true;
}

struct BridgeDef { Rotation rot; BlockPos offset; };
const BridgeDef kTowerBridges[] = {
    {Rotation::None, {1, -1, 0}}, {Rotation::Cw90, {6, -1, 1}}, {Rotation::Ccw90, {0, -1, 5}}, {Rotation::Cw180, {5, -1, 6}},
};
const BridgeDef kFatTowerBridges[] = {
    {Rotation::None, {4, -1, 0}}, {Rotation::Cw90, {12, -1, 4}}, {Rotation::Ccw90, {0, -1, 8}}, {Rotation::Cw180, {8, -1, 12}},
};

// TOWER_GENERATOR
bool genTower(int depth, CityTemplate* parent, PieceList& out, JavaRandom& rand, GenCtx& ctx) {
    const Rotation rotation = parent->placeSettings().rotation;
    CityTemplate* piece = addPiece(out, parent, {3 + rand.nextInt(2), -3, 3 + rand.nextInt(2)}, "tower_base", rotation, true);
    piece = addPiece(out, piece, {0, 7, 0}, "tower_piece", rotation, true);
    CityTemplate* bridgeCandidate = rand.nextInt(3) == 0 ? piece : nullptr;
    const int i = 1 + rand.nextInt(3);
    for (int j = 0; j < i; ++j) {
        piece = addPiece(out, piece, {0, 4, 0}, "tower_piece", rotation, true);
        if (j < i - 1 && rand.nextBoolean()) bridgeCandidate = piece;
    }
    if (bridgeCandidate) {
        for (const BridgeDef& b : kTowerBridges) {
            if (rand.nextBoolean()) {
                CityTemplate* end = addPiece(out, bridgeCandidate, b.offset, "bridge_end", addRot(rotation, b.rot), true);
                recursiveChildren(Gen::TowerBridge, depth + 1, end, nullptr, out, rand, ctx);
            }
        }
        addPiece(out, piece, {-1, 4, -1}, "tower_top", rotation, true);
    } else {
        if (depth != 7) return recursiveChildren(Gen::FatTower, depth + 1, piece, nullptr, out, rand, ctx);
        addPiece(out, piece, {-1, 4, -1}, "tower_top", rotation, true);
    }
    return true;
}

// TOWER_BRIDGE_GENERATOR (shipCreated lives on GenCtx, reset per start)
bool genTowerBridge(int depth, CityTemplate* parent, PieceList& out, JavaRandom& rand, GenCtx& ctx) {
    const Rotation rotation = parent->placeSettings().rotation;
    const int i = rand.nextInt(4) + 1;
    CityTemplate* piece = addPiece(out, parent, {0, 0, -4}, "bridge_piece", rotation, true);
    piece->componentType = -1;
    int j = 0;
    for (int k = 0; k < i; ++k) {
        if (rand.nextBoolean()) {
            piece = addPiece(out, piece, {0, j, -4}, "bridge_piece", rotation, true);
            j = 0;
        } else {
            if (rand.nextBoolean())
                piece = addPiece(out, piece, {0, j, -4}, "bridge_steep_stairs", rotation, true);
            else
                piece = addPiece(out, piece, {0, j, -8}, "bridge_gentle_stairs", rotation, true);
            j = 4;
        }
    }
    if (!ctx.shipCreated && rand.nextInt(10 - depth) == 0) {
        addPiece(out, piece, {-8 + rand.nextInt(8), j, -70 + rand.nextInt(10)}, "ship", rotation, true);
        ctx.shipCreated = true;
    } else {
        BlockPos houseOff{-3, j + 1, -11};
        if (!recursiveChildren(Gen::HouseTower, depth + 1, piece, &houseOff, out, rand, ctx)) return false;
    }
    piece = addPiece(out, piece, {4, j, 0}, "bridge_end", addRot(rotation, Rotation::Cw180), true);
    piece->componentType = -1;
    return true;
}

// FAT_TOWER_GENERATOR
bool genFatTower(int depth, CityTemplate* parent, PieceList& out, JavaRandom& rand, GenCtx& ctx) {
    const Rotation rotation = parent->placeSettings().rotation;
    CityTemplate* piece = addPiece(out, parent, {-3, 4, -3}, "fat_tower_base", rotation, true);
    piece = addPiece(out, piece, {0, 4, 0}, "fat_tower_middle", rotation, true);
    for (int i = 0; i < 2 && rand.nextInt(3) != 0; ++i) {
        piece = addPiece(out, piece, {0, 8, 0}, "fat_tower_middle", rotation, true);
        for (const BridgeDef& b : kFatTowerBridges) {
            if (rand.nextBoolean()) {
                CityTemplate* end = addPiece(out, piece, b.offset, "bridge_end", addRot(rotation, b.rot), true);
                recursiveChildren(Gen::TowerBridge, depth + 1, end, nullptr, out, rand, ctx);
            }
        }
    }
    addPiece(out, piece, {-2, 8, -2}, "fat_tower_top", rotation, true);
    return true;
}

bool runGen(Gen g, int depth, CityTemplate* parent, BlockPos* offset, PieceList& out, JavaRandom& rand, GenCtx& ctx) {
    switch (g) {
        case Gen::HouseTower:
            if (!offset) return false;
            return genHouseTower(depth, parent, *offset, out, rand, ctx);
        case Gen::Tower: return genTower(depth, parent, out, rand, ctx);
        case Gen::TowerBridge: return genTowerBridge(depth, parent, out, rand, ctx);
        case Gen::FatTower: return genFatTower(depth, parent, out, rand, ctx);
    }
    return false;
}

// EndCityPieces.recursiveChildren: local batch, componentType stamp, conflict against `existing`.
bool recursiveChildren(Gen g, int depth, CityTemplate* parent, BlockPos* offset, PieceList& existing, JavaRandom& rand, GenCtx& ctx) {
    if (depth > 8) return false;
    PieceList batch;
    if (!runGen(g, depth, parent, offset, batch, rand, ctx)) return false;
    const int compId = rand.nextInt();
    for (auto& p : batch) {
        p->componentType = compId;
        if (StructurePiece* hit = findIntersecting(existing, p->box))
            if (hit->componentType != parent->componentType) return false;
    }
    for (auto& p : batch) existing.push_back(std::move(p));
    return true;
}

// EndCityPieces.startHouseTower
void startHouseTower(BlockPos pos, Rotation rot, PieceList& out, JavaRandom& rand, GenCtx& ctx) {
    CityTemplate* base = addHelper(out, std::make_unique<CityTemplate>("base_floor", pos, rot, true));
    CityTemplate* second = addPiece(out, base, {-1, 0, -1}, "second_floor_1", rot, false);
    CityTemplate* third = addPiece(out, second, {-1, 4, -1}, "third_floor_1", rot, false);
    CityTemplate* roof = addPiece(out, third, {-1, 8, -1}, "third_roof", rot, true);
    recursiveChildren(Gen::Tower, 1, roof, nullptr, out, rand, ctx);
}

// ---- start cache (per world seed), fortress pattern
struct EndCityStart {
    PieceList pieces;
    BoundingBox bounds, refBounds;
    bool valid = false;
};

std::unordered_map<uint64_t, std::unique_ptr<EndCityStart>> g_cities;
int64_t g_citySeed = 0;
bool g_cityValid = false;
std::mutex g_cityMutex;

uint64_t cityKey(int cx, int cz) { return static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32 | static_cast<uint32_t>(cz); }

std::unique_ptr<EndCityStart> createEndCityStart(World& w, int cx, int cz) {
    auto s = std::make_unique<EndCityStart>();
    if (!isEndCityStart(w, cx, cz)) return s;  // valid=false: no start at these coords
    const int y = endCityY(cx, cz, w.endGenerator());
    if (y < 60) return s;
    s->valid = true;
    JavaRandom rand;
    rand.setLargeFeatureSeed(w.seed(), cx, cz);  // StructureStart.rand
    GenCtx ctx;
    const BlockPos pos{(cx << 4) + 8, y, (cz << 4) + 8};
    startHouseTower(pos, static_cast<Rotation>(rand.nextInt(4)), s->pieces, rand, ctx);
    s->bounds = {INT32_MAX / 2, INT32_MAX / 2, INT32_MAX / 2, INT32_MIN / 2, INT32_MIN / 2, INT32_MIN / 2};
    for (const auto& p : s->pieces) s->bounds.expandTo(p->box);
    s->refBounds = s->bounds;
    if (s->pieces.empty()) s->valid = false;
    return s;
}

EndCityStart* getEndCityStart(World& w, int cx, int cz) {
    if (!g_cityValid || g_citySeed != w.seed()) {
        g_cities.clear();
        g_citySeed = w.seed();
        g_cityValid = true;
    }
    const uint64_t key = cityKey(cx, cz);
    auto it = g_cities.find(key);
    if (it == g_cities.end()) it = g_cities.emplace(key, createEndCityStart(w, cx, cz)).first;
    return it->second->valid ? it->second.get() : nullptr;
}

}  // namespace

ChunkPos endCityStartChunk(int64_t seed, int x, int z) {
    // EndCityStructure.getStartPositionForPosition: averaged (nextInt+nextInt)/2 offsets
    const int i = x < 0 ? x - kDistance + 1 : x;
    const int j = z < 0 ? z - kDistance + 1 : z;
    int k = i / kDistance, l = j / kDistance;
    JavaRandom r;
    r.setLargeFeatureSeedWithSalt(seed, k, l, kSalt);
    k *= kDistance;
    l *= kDistance;
    k += (r.nextInt(kDistance - kSeparation) + r.nextInt(kDistance - kSeparation)) / 2;
    l += (r.nextInt(kDistance - kSeparation) + r.nextInt(kDistance - kSeparation)) / 2;
    return {k, l};
}

bool isEndCityStart(World& world, int cx, int cz) {
    const ChunkPos at = endCityStartChunk(world.seed(), cx, cz);
    if (at.x != cx || at.z != cz) return false;
    const BiomeId b = world.endGenerator().biomeAt((cx << 4) + 9, (cz << 4) + 9);
    if (b != BiomeId::EndMidlands && b != BiomeId::EndHighlands) return false;
    return endCityY(cx, cz, world.endGenerator()) >= 60;
}

bool endCityStartAt(World& world, int cx, int cz, BoundingBox* out) {
    std::lock_guard<std::mutex> lock(g_cityMutex);
    EndCityStart* s = getEndCityStart(world, cx, cz);
    if (s && out) *out = s->refBounds;
    return s != nullptr;
}

bool findEndCityStart(World& world, int& outCx, int& outCz) {
    for (int gx = -24; gx <= 24; ++gx)
        for (int gz = -24; gz <= 24; ++gz) {
            const ChunkPos at = endCityStartChunk(world.seed(), gx * kDistance, gz * kDistance);
            if (isEndCityStart(world, at.x, at.z)) {
                outCx = at.x;
                outCz = at.z;
                return true;
            }
        }
    return false;
}

void placeEndCity(World& world, int cx, int cz) {
    std::lock_guard<std::mutex> lock(g_cityMutex);
    const int k = cx << 4, l = cz << 4;
    const BoundingBox chunkBox{k, 0, l, k + 15, kChunkHeight - 1, l + 15};
    JavaRandom rand;
    rand.setLargeFeatureSeed(world.seed(), cx, cz);  // StructureManager placement random
    for (int sx = cx - 8; sx <= cx + 8; ++sx)
        for (int sz = cz - 8; sz <= cz + 8; ++sz) {
            EndCityStart* s = getEndCityStart(world, sx, sz);
            if (!s || !s->refBounds.intersectsXZ(k, l, k + 15, l + 15)) continue;
            for (size_t i = 0; i < s->pieces.size();) {
                StructurePiece& p = *s->pieces[i];
                if (p.box.intersects(chunkBox) && !p.addComponentParts(world, rand, chunkBox, {cx, cz}))
                    s->pieces.erase(s->pieces.begin() + static_cast<long>(i));
                else
                    ++i;
            }
        }
}

}  // namespace mc::gen
