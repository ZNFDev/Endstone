// FortressPieces + FortressStructure (net.minecraft.world.gen.feature.structure, 1.14.4).
// Code-built nether brick complex: a Crossing3 start, primary bridge pieces and secondary interior pieces,
// shifted vertically into the 48..70 band. One start per 16x16 chunk cell at a 1-in-3 roll.
#include "world/gen/NetherFortress.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

#include "core/JavaRandom.hpp"
#include "core/Types.hpp"
#include "world/Block.hpp"
#include "world/Crafting.hpp"
#include "world/Template.hpp"
#include "world/World.hpp"
#include "world/gen/Structures.hpp"

namespace mc::gen {
namespace {

// ---- block states (defaults; setBlockState rotates them with the piece)
BlockId nb() { static const BlockId v = blockState("nether_bricks"); return v; }
BlockId airB() { return BlockId::Air; }
BlockId fenceNS() { static const BlockId v = blockState("nether_brick_fence", {{"north", "true"}, {"south", "true"}}); return v; }
BlockId fenceWE() { static const BlockId v = blockState("nether_brick_fence", {{"west", "true"}, {"east", "true"}}); return v; }
BlockId fenceN() { static const BlockId v = blockState("nether_brick_fence", {{"north", "true"}}); return v; }
BlockId fenceS() { static const BlockId v = blockState("nether_brick_fence", {{"south", "true"}}); return v; }
BlockId fenceW() { static const BlockId v = blockState("nether_brick_fence", {{"west", "true"}}); return v; }
BlockId fenceE() { static const BlockId v = blockState("nether_brick_fence", {{"east", "true"}}); return v; }
BlockId fenceNE() { static const BlockId v = blockState("nether_brick_fence", {{"north", "true"}, {"east", "true"}}); return v; }
BlockId fenceSE() { static const BlockId v = blockState("nether_brick_fence", {{"south", "true"}, {"east", "true"}}); return v; }
BlockId fenceSW() { static const BlockId v = blockState("nether_brick_fence", {{"south", "true"}, {"west", "true"}}); return v; }
BlockId fenceNW() { static const BlockId v = blockState("nether_brick_fence", {{"north", "true"}, {"west", "true"}}); return v; }
BlockId fenceNSE() { static const BlockId v = blockState("nether_brick_fence", {{"north", "true"}, {"south", "true"}, {"east", "true"}}); return v; }
BlockId fenceNSW() { static const BlockId v = blockState("nether_brick_fence", {{"north", "true"}, {"south", "true"}, {"west", "true"}}); return v; }
BlockId stairsS() { static const BlockId v = blockState("nether_brick_stairs", {{"facing", "south"}}); return v; }
BlockId stairsN() { static const BlockId v = blockState("nether_brick_stairs", {{"facing", "north"}}); return v; }
BlockId stairsE() { static const BlockId v = blockState("nether_brick_stairs", {{"facing", "east"}}); return v; }
BlockId stairsW() { static const BlockId v = blockState("nether_brick_stairs", {{"facing", "west"}}); return v; }
BlockId soulSand() { static const BlockId v = blockState("soul_sand"); return v; }
BlockId netherWart() { static const BlockId v = blockState("nether_wart"); return v; }
BlockId lavaB() { static const BlockId v = blockState("lava"); return v; }
BlockId spawnerB() { static const BlockId v = blockState("spawner"); return v; }

// ---- piece weights (FortressPieces.PieceWeight)
enum PieceId { kStraight, kCrossing3, kCrossing, kStairs, kThrone, kEntrance, kCorridor5, kCrossing2, kCorridor2, kCorridor, kCorridor3, kCorridor4, kNetherStalk };

struct PieceWeight {
    PieceId id;
    int weight;
    int maxPlaceCount;
    bool allowInRow;
    int placeCount = 0;
    bool doPlace() const { return maxPlaceCount == 0 || placeCount < maxPlaceCount; }
    bool isValid() const { return maxPlaceCount == 0 || placeCount < maxPlaceCount; }
};

struct FortStartPiece;  // holds the weight lists while the start builds

// ---- FortressPieces.Piece
class FPiece : public StructurePiece {
public:
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& chunkBox, ChunkPos chunk) override { return true; }

protected:
    int totalWeight(const std::vector<PieceWeight>& ws) const {
        bool any = false;
        int i = 0;
        for (const PieceWeight& pw : ws) {
            if (pw.maxPlaceCount > 0 && pw.placeCount < pw.maxPlaceCount) any = true;
            i += pw.weight;
        }
        return any ? i : -1;
    }

    FPiece* generatePiece(FortStartPiece& start, std::vector<PieceWeight>& ws, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size);
    StructurePiece* generateAndAddPiece(FortStartPiece& start, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size, bool secondary);

    // getNextComponentNormal / X / Z: the attach points, mirrored per coordBaseMode
    StructurePiece* getNextComponentNormal(FortStartPiece& start, PieceList& list, JavaRandom& rand, int dx, int dy, bool secondary);
    StructurePiece* getNextComponentX(FortStartPiece& start, PieceList& list, JavaRandom& rand, int dy, int dz, bool secondary);
    StructurePiece* getNextComponentZ(FortStartPiece& start, PieceList& list, JavaRandom& rand, int dy, int dz, bool secondary);

    static bool isAboveGround(const BoundingBox& b) { return b.minY > 10; }
};

// ---- pieces
class StraightPiece : public FPiece {
public:
    StraightPiece(int size, JavaRandom&, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class Crossing3Piece : public FPiece {
public:
    Crossing3Piece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    Crossing3Piece(JavaRandom& rand, int x, int z) {  // the protected start constructor: y fixed at 64
        static const int kH[4] = {FaceNorth, FaceEast, FaceSouth, FaceWest};
        setCoordBaseMode(kH[rand.nextInt(4)]);
        box = {x, 64, z, x + 18, 73, z + 18};
    }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class CrossingPiece : public FPiece {
public:
    CrossingPiece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class StairsPiece : public FPiece {
public:
    StairsPiece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int size, int facing);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class ThronePiece : public FPiece {
public:
    ThronePiece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int size, int facing);
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;

private:
    bool hasSpawner_ = false;
};

class EntrancePiece : public FPiece {
public:
    EntrancePiece(int size, JavaRandom&, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class NetherStalkPiece : public FPiece {
public:
    NetherStalkPiece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class Corridor5Piece : public FPiece {
public:
    Corridor5Piece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class Corridor2Piece : public FPiece {
public:
    Corridor2Piece(int size, JavaRandom& rand, const BoundingBox& b, int facing) {
        componentType = size;
        box = b;
        setCoordBaseMode(facing);
        chest_ = rand.nextInt(3) == 0;
    }
    static FPiece* createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;

private:
    bool chest_;
};

class CorridorPiece : public FPiece {
public:
    CorridorPiece(int size, JavaRandom& rand, const BoundingBox& b, int facing) {
        componentType = size;
        box = b;
        setCoordBaseMode(facing);
        chest_ = rand.nextInt(3) == 0;
    }
    static FPiece* createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;

private:
    bool chest_;
};

class Corridor3Piece : public FPiece {
public:
    Corridor3Piece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class Corridor4Piece : public FPiece {
public:
    Corridor4Piece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class Crossing2Piece : public FPiece {
public:
    Crossing2Piece(int size, const BoundingBox& b, int facing) { componentType = size; box = b; setCoordBaseMode(facing); }
    static FPiece* createPiece(PieceList& list, int x, int y, int z, int facing, int size);
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override;
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;
};

class EndPiece : public FPiece {
public:
    EndPiece(int size, JavaRandom& rand, const BoundingBox& b, int facing) {
        componentType = size;
        box = b;
        setCoordBaseMode(facing);
        fillSeed_ = rand.nextInt();
    }
    static FPiece* createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size);
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override;

private:
    int fillSeed_;
};

// ---- FortressPieces.Start: a Crossing3 carrying the weight lists
struct FortStartPiece : public Crossing3Piece {
    FortStartPiece(JavaRandom& rand, int x, int z) : Crossing3Piece(rand, x, z) {
        for (const PieceWeight& pw : primaryPool()) primaryWeights.push_back(pw);
        for (const PieceWeight& pw : secondaryPool()) secondaryWeights.push_back(pw);
    }
    PieceWeight* lastPlaced = nullptr;
    std::vector<PieceWeight> primaryWeights;
    std::vector<PieceWeight> secondaryWeights;
    std::vector<StructurePiece*> pendingChildren;

    static const std::vector<PieceWeight>& primaryPool() {
        static const std::vector<PieceWeight> v = {
            {kStraight, 30, 0, true}, {kCrossing3, 10, 4, false}, {kCrossing, 10, 4, false},
            {kStairs, 10, 3, false},  {kThrone, 5, 2, false},     {kEntrance, 5, 1, false},
        };
        return v;
    }
    static const std::vector<PieceWeight>& secondaryPool() {
        static const std::vector<PieceWeight> v = {
            {kCorridor5, 25, 0, true}, {kCrossing2, 15, 5, false}, {kCorridor2, 5, 10, false}, {kCorridor, 5, 10, false},
            {kCorridor3, 10, 3, true}, {kCorridor4, 7, 2, false},  {kNetherStalk, 5, 2, false},
        };
        return v;
    }
};

// ---- findAndCreateBridgePieceFactory
FPiece* FPiece::generatePiece(FortStartPiece& start, std::vector<PieceWeight>& ws, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size) {
    int total = totalWeight(ws);
    bool flag = total > 0 && size <= 30;
    for (int attempt = 0; attempt < 5 && flag; ++attempt) {
        int k = rand.nextInt(total);
        for (PieceWeight& pw : ws) {
            k -= pw.weight;
            if (k < 0) {
                if (!pw.doPlace() || (&pw == start.lastPlaced && !pw.allowInRow)) break;
                FPiece* piece = nullptr;
                switch (pw.id) {
                    case kStraight: piece = StraightPiece::createPiece(list, rand, x, y, z, facing, size); break;
                    case kCrossing3: piece = Crossing3Piece::createPiece(list, x, y, z, facing, size); break;
                    case kCrossing: piece = CrossingPiece::createPiece(list, x, y, z, facing, size); break;
                    case kStairs: piece = StairsPiece::createPiece(list, x, y, z, size, facing); break;
                    case kThrone: piece = ThronePiece::createPiece(list, x, y, z, size, facing); break;
                    case kEntrance: piece = EntrancePiece::createPiece(list, rand, x, y, z, facing, size); break;
                    case kCorridor5: piece = Corridor5Piece::createPiece(list, x, y, z, facing, size); break;
                    case kCrossing2: piece = Crossing2Piece::createPiece(list, x, y, z, facing, size); break;
                    case kCorridor2: piece = Corridor2Piece::createPiece(list, rand, x, y, z, facing, size); break;
                    case kCorridor: piece = CorridorPiece::createPiece(list, rand, x, y, z, facing, size); break;
                    case kCorridor3: piece = Corridor3Piece::createPiece(list, x, y, z, facing, size); break;
                    case kCorridor4: piece = Corridor4Piece::createPiece(list, x, y, z, facing, size); break;
                    case kNetherStalk: piece = NetherStalkPiece::createPiece(list, x, y, z, facing, size); break;
                }
                if (piece != nullptr) {
                    ++pw.placeCount;
                    start.lastPlaced = &pw;
                    if (!pw.isValid()) ws.erase(std::find_if(ws.begin(), ws.end(), [&](const PieceWeight& c) { return c.id == pw.id; }));
                    return piece;
                }
            }
        }
    }
    return EndPiece::createPiece(list, rand, x, y, z, facing, size);
}

StructurePiece* FPiece::generateAndAddPiece(FortStartPiece& start, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size, bool secondary) {
    if (std::abs(x - start.box.minX) <= 112 && std::abs(z - start.box.minZ) <= 112) {
        std::vector<PieceWeight>& ws = secondary ? start.secondaryWeights : start.primaryWeights;
        StructurePiece* piece = generatePiece(start, ws, list, rand, x, y, z, facing, size + 1);
        if (piece != nullptr) {
            list.push_back(std::unique_ptr<StructurePiece>(piece));
            start.pendingChildren.push_back(piece);
        }
        return piece;
    }
    return EndPiece::createPiece(list, rand, x, y, z, facing, size);
}

StructurePiece* FPiece::getNextComponentNormal(FortStartPiece& start, PieceList& list, JavaRandom& rand, int dx, int dy, bool secondary) {
    switch (coordBaseMode()) {
        case FaceNorth: return generateAndAddPiece(start, list, rand, box.minX + dx, box.minY + dy, box.minZ - 1, FaceNorth, componentType, secondary);
        case FaceSouth: return generateAndAddPiece(start, list, rand, box.minX + dx, box.minY + dy, box.maxZ + 1, FaceSouth, componentType, secondary);
        case FaceWest: return generateAndAddPiece(start, list, rand, box.minX - 1, box.minY + dy, box.minZ + dx, FaceWest, componentType, secondary);
        case FaceEast: return generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY + dy, box.minZ + dx, FaceEast, componentType, secondary);
        default: return nullptr;
    }
}

StructurePiece* FPiece::getNextComponentX(FortStartPiece& start, PieceList& list, JavaRandom& rand, int dy, int dz, bool secondary) {
    switch (coordBaseMode()) {
        case FaceNorth:
        case FaceSouth: return generateAndAddPiece(start, list, rand, box.minX - 1, box.minY + dy, box.minZ + dz, FaceWest, componentType, secondary);
        case FaceWest:
        case FaceEast: return generateAndAddPiece(start, list, rand, box.minX + dz, box.minY + dy, box.minZ - 1, FaceNorth, componentType, secondary);
        default: return nullptr;
    }
}

StructurePiece* FPiece::getNextComponentZ(FortStartPiece& start, PieceList& list, JavaRandom& rand, int dy, int dz, bool secondary) {
    switch (coordBaseMode()) {
        case FaceNorth:
        case FaceSouth: return generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY + dy, box.minZ + dz, FaceEast, componentType, secondary);
        case FaceWest:
        case FaceEast: return generateAndAddPiece(start, list, rand, box.minX + dz, box.minY + dy, box.maxZ + 1, FaceSouth, componentType, secondary);
        default: return nullptr;
    }
}

// ============================================================================ pieces
FPiece* StraightPiece::createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -1, -3, 0, 5, 10, 19, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new StraightPiece(size, rand, b, facing) : nullptr;
}

void StraightPiece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 1, 3, false);
}

bool StraightPiece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 3, 0, 4, 4, 18, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 5, 0, 3, 7, 18, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 5, 0, 0, 5, 18, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 5, 0, 4, 5, 18, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 4, 2, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 13, 4, 2, 18, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 0, 0, 4, 1, 3, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 0, 15, 4, 1, 18, nb(), nb(), false);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 2; ++j) {
            replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
            replaceAirAndLiquidDownwards(w, nb(), i, -1, 18 - j, bb);
        }
    fillWithBlocks(w, bb, 0, 1, 1, 0, 4, 1, fenceNSE(), fenceNSE(), false);
    fillWithBlocks(w, bb, 0, 3, 4, 0, 4, 4, fenceNSE(), fenceNSE(), false);
    fillWithBlocks(w, bb, 0, 3, 14, 0, 4, 14, fenceNSE(), fenceNSE(), false);
    fillWithBlocks(w, bb, 0, 1, 17, 0, 4, 17, fenceNSE(), fenceNSE(), false);
    fillWithBlocks(w, bb, 4, 1, 1, 4, 4, 1, fenceNSW(), fenceNSW(), false);
    fillWithBlocks(w, bb, 4, 3, 4, 4, 4, 4, fenceNSW(), fenceNSW(), false);
    fillWithBlocks(w, bb, 4, 3, 14, 4, 4, 14, fenceNSW(), fenceNSW(), false);
    fillWithBlocks(w, bb, 4, 1, 17, 4, 4, 17, fenceNSW(), fenceNSW(), false);
    return true;
}

FPiece* Crossing3Piece::createPiece(PieceList& list, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -8, -3, 0, 19, 10, 19, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new Crossing3Piece(size, b, facing) : nullptr;
}

void Crossing3Piece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 8, 3, false);
    getNextComponentX(static_cast<FortStartPiece&>(*start), list, rand, 3, 8, false);
    getNextComponentZ(static_cast<FortStartPiece&>(*start), list, rand, 3, 8, false);
}

bool Crossing3Piece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 7, 3, 0, 11, 4, 18, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 3, 7, 18, 4, 11, nb(), nb(), false);
    fillWithBlocks(w, bb, 8, 5, 0, 10, 7, 18, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 5, 8, 18, 7, 10, airB(), airB(), false);
    fillWithBlocks(w, bb, 7, 5, 0, 7, 5, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 7, 5, 11, 7, 5, 18, nb(), nb(), false);
    fillWithBlocks(w, bb, 11, 5, 0, 11, 5, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 11, 5, 11, 11, 5, 18, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 5, 7, 7, 5, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 11, 5, 7, 18, 5, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 5, 11, 7, 5, 11, nb(), nb(), false);
    fillWithBlocks(w, bb, 11, 5, 11, 18, 5, 11, nb(), nb(), false);
    fillWithBlocks(w, bb, 7, 2, 0, 11, 2, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 7, 2, 13, 11, 2, 18, nb(), nb(), false);
    fillWithBlocks(w, bb, 7, 0, 0, 11, 1, 3, nb(), nb(), false);
    fillWithBlocks(w, bb, 7, 0, 15, 11, 1, 18, nb(), nb(), false);
    for (int i = 7; i <= 11; ++i)
        for (int j = 0; j <= 2; ++j) {
            replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
            replaceAirAndLiquidDownwards(w, nb(), i, -1, 18 - j, bb);
        }
    fillWithBlocks(w, bb, 0, 2, 7, 5, 2, 11, nb(), nb(), false);
    fillWithBlocks(w, bb, 13, 2, 7, 18, 2, 11, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 0, 7, 3, 1, 11, nb(), nb(), false);
    fillWithBlocks(w, bb, 15, 0, 7, 18, 1, 11, nb(), nb(), false);
    for (int k = 0; k <= 2; ++k)
        for (int l = 7; l <= 11; ++l) {
            replaceAirAndLiquidDownwards(w, nb(), k, -1, l, bb);
            replaceAirAndLiquidDownwards(w, nb(), 18 - k, -1, l, bb);
        }
    return true;
}

FPiece* CrossingPiece::createPiece(PieceList& list, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -2, 0, 0, 7, 9, 7, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new CrossingPiece(size, b, facing) : nullptr;
}

void CrossingPiece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 2, 0, false);
    getNextComponentX(static_cast<FortStartPiece&>(*start), list, rand, 0, 2, false);
    getNextComponentZ(static_cast<FortStartPiece&>(*start), list, rand, 0, 2, false);
}

bool CrossingPiece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 0, 0, 6, 1, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 6, 7, 6, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 1, 6, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 6, 1, 6, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 2, 0, 6, 6, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 2, 6, 6, 6, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 0, 6, 1, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 5, 0, 6, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 2, 0, 6, 6, 1, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 2, 5, 6, 6, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 6, 0, 4, 6, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 0, 4, 5, 0, fenceWE(), fenceWE(), false);
    fillWithBlocks(w, bb, 2, 6, 6, 4, 6, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 6, 4, 5, 6, fenceWE(), fenceWE(), false);
    fillWithBlocks(w, bb, 0, 6, 2, 0, 6, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 5, 2, 0, 5, 4, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 6, 6, 2, 6, 6, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 5, 2, 6, 5, 4, fenceNS(), fenceNS(), false);
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 6; ++j) replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
    return true;
}

FPiece* StairsPiece::createPiece(PieceList& list, int x, int y, int z, int size, int facing) {
    BoundingBox b = componentBox(x, y, z, -2, 0, 0, 7, 11, 7, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new StairsPiece(size, b, facing) : nullptr;
}

void StairsPiece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentZ(static_cast<FortStartPiece&>(*start), list, rand, 6, 2, false);
}

bool StairsPiece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 0, 0, 6, 1, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 6, 10, 6, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 1, 8, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 2, 0, 6, 8, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 1, 0, 8, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 2, 1, 6, 8, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 2, 6, 5, 8, 6, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 3, 2, 0, 5, 4, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 6, 3, 2, 6, 5, 2, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 6, 3, 4, 6, 5, 4, fenceNS(), fenceNS(), false);
    setBlockState(w, nb(), 5, 2, 5, bb);
    fillWithBlocks(w, bb, 4, 2, 5, 4, 3, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 3, 2, 5, 3, 4, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 2, 5, 2, 5, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 2, 5, 1, 6, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 7, 1, 5, 7, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 8, 2, 6, 8, 4, airB(), airB(), false);
    fillWithBlocks(w, bb, 2, 6, 0, 4, 8, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 0, 4, 5, 0, fenceWE(), fenceWE(), false);
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 6; ++j) replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
    return true;
}

FPiece* ThronePiece::createPiece(PieceList& list, int x, int y, int z, int size, int facing) {
    BoundingBox b = componentBox(x, y, z, -2, 0, 0, 7, 8, 9, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new ThronePiece(size, b, facing) : nullptr;
}

bool ThronePiece::addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 2, 0, 6, 7, 7, airB(), airB(), false);
    fillWithBlocks(w, bb, 1, 0, 0, 5, 1, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 2, 1, 5, 2, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 3, 2, 5, 3, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 4, 3, 5, 4, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 2, 0, 1, 4, 2, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 2, 0, 5, 4, 2, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 5, 2, 1, 5, 3, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 5, 2, 5, 5, 3, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 5, 3, 0, 5, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 5, 3, 6, 5, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 5, 8, 5, 5, 8, nb(), nb(), false);
    setBlockState(w, fenceW(), 1, 6, 3, bb);
    setBlockState(w, fenceE(), 5, 6, 3, bb);
    setBlockState(w, fenceNE(), 0, 6, 3, bb);
    setBlockState(w, fenceNW(), 6, 6, 3, bb);
    fillWithBlocks(w, bb, 0, 6, 4, 0, 6, 7, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 6, 6, 4, 6, 6, 7, fenceNS(), fenceNS(), false);
    setBlockState(w, fenceSE(), 0, 6, 8, bb);
    setBlockState(w, fenceSW(), 6, 6, 8, bb);
    fillWithBlocks(w, bb, 1, 6, 8, 5, 6, 8, fenceWE(), fenceWE(), false);
    setBlockState(w, fenceE(), 1, 7, 8, bb);
    fillWithBlocks(w, bb, 2, 7, 8, 4, 7, 8, fenceWE(), fenceWE(), false);
    setBlockState(w, fenceW(), 5, 7, 8, bb);
    setBlockState(w, fenceE(), 2, 8, 8, bb);
    setBlockState(w, fenceWE(), 3, 8, 8, bb);
    setBlockState(w, fenceW(), 4, 8, 8, bb);
    if (!hasSpawner_) {  // MonsterSpawnerLogic.setEntityType(BLAZE)
        const BlockPos p{getXWithOffset(3, 5), getYWithOffset(5), getZWithOffset(3, 5)};
        if (bb.contains(p)) {
            hasSpawner_ = true;
            w.setBlock(p.x, p.y, p.z, spawnerB());
            Container sc;
            sc.spawnType = "blaze";
            sc.spawnDelay = 20 + rand.nextInt(61);
            w.setContainer(p, sc);
        }
    }
    for (int i = 0; i <= 6; ++i)
        for (int j = 0; j <= 6; ++j) replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
    return true;
}

FPiece* EntrancePiece::createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -5, -3, 0, 13, 14, 13, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new EntrancePiece(size, rand, b, facing) : nullptr;
}

void EntrancePiece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 5, 3, true);
}

bool EntrancePiece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 3, 0, 12, 4, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 5, 0, 12, 13, 12, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 5, 0, 1, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 11, 5, 0, 12, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 11, 4, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 8, 5, 11, 10, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 9, 11, 7, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 0, 4, 12, 1, nb(), nb(), false);
    fillWithBlocks(w, bb, 8, 5, 0, 10, 12, 1, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 9, 0, 7, 12, 1, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 11, 2, 10, 12, 10, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 8, 0, 7, 8, 0, blockState("nether_brick_fence"), blockState("nether_brick_fence"), false);
    for (int i = 1; i <= 11; i += 2) {
        fillWithBlocks(w, bb, i, 10, 0, i, 11, 0, fenceWE(), fenceWE(), false);
        fillWithBlocks(w, bb, i, 10, 12, i, 11, 12, fenceWE(), fenceWE(), false);
        fillWithBlocks(w, bb, 0, 10, i, 0, 11, i, fenceNS(), fenceNS(), false);
        fillWithBlocks(w, bb, 12, 10, i, 12, 11, i, fenceNS(), fenceNS(), false);
        setBlockState(w, nb(), i, 13, 0, bb);
        setBlockState(w, nb(), i, 13, 12, bb);
        setBlockState(w, nb(), 0, 13, i, bb);
        setBlockState(w, nb(), 12, 13, i, bb);
        if (i != 11) {
            setBlockState(w, fenceWE(), i + 1, 13, 0, bb);
            setBlockState(w, fenceWE(), i + 1, 13, 12, bb);
            setBlockState(w, fenceNS(), 0, 13, i + 1, bb);
            setBlockState(w, fenceNS(), 12, 13, i + 1, bb);
        }
    }
    setBlockState(w, fenceNE(), 0, 13, 0, bb);
    setBlockState(w, fenceSE(), 0, 13, 12, bb);
    setBlockState(w, fenceSW(), 12, 13, 12, bb);
    setBlockState(w, fenceNW(), 12, 13, 0, bb);
    for (int k = 3; k <= 9; k += 2) {
        fillWithBlocks(w, bb, 1, 7, k, 1, 8, k, fenceNSW(), fenceNSW(), false);
        fillWithBlocks(w, bb, 11, 7, k, 11, 8, k, fenceNSE(), fenceNSE(), false);
    }
    fillWithBlocks(w, bb, 4, 2, 0, 8, 2, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 4, 12, 2, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 0, 0, 8, 1, 3, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 0, 9, 8, 1, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 0, 4, 3, 1, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 9, 0, 4, 12, 1, 8, nb(), nb(), false);
    for (int l = 4; l <= 8; ++l)
        for (int j = 0; j <= 2; ++j) {
            replaceAirAndLiquidDownwards(w, nb(), l, -1, j, bb);
            replaceAirAndLiquidDownwards(w, nb(), l, -1, 12 - j, bb);
        }
    for (int i1 = 0; i1 <= 2; ++i1)
        for (int j1 = 4; j1 <= 8; ++j1) {
            replaceAirAndLiquidDownwards(w, nb(), i1, -1, j1, bb);
            replaceAirAndLiquidDownwards(w, nb(), 12 - i1, -1, j1, bb);
        }
    fillWithBlocks(w, bb, 5, 5, 5, 7, 5, 7, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 1, 6, 6, 4, 6, airB(), airB(), false);
    setBlockState(w, nb(), 6, 0, 6, bb);
    setBlockState(w, lavaB(), 6, 5, 6, bb);  // the scheduleTick for the lava follows on the fluid's own update
    return true;
}

FPiece* NetherStalkPiece::createPiece(PieceList& list, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -5, -3, 0, 13, 14, 13, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new NetherStalkPiece(size, b, facing) : nullptr;
}

void NetherStalkPiece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 5, 3, true);
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 5, 11, true);
}

bool NetherStalkPiece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 3, 0, 12, 4, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 5, 0, 12, 13, 12, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 5, 0, 1, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 11, 5, 0, 12, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 11, 4, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 8, 5, 11, 10, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 9, 11, 7, 12, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 0, 4, 12, 1, nb(), nb(), false);
    fillWithBlocks(w, bb, 8, 5, 0, 10, 12, 1, nb(), nb(), false);
    fillWithBlocks(w, bb, 5, 9, 0, 7, 12, 1, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 11, 2, 10, 12, 10, nb(), nb(), false);
    for (int i = 1; i <= 11; i += 2) {
        fillWithBlocks(w, bb, i, 10, 0, i, 11, 0, fenceWE(), fenceWE(), false);
        fillWithBlocks(w, bb, i, 10, 12, i, 11, 12, fenceWE(), fenceWE(), false);
        fillWithBlocks(w, bb, 0, 10, i, 0, 11, i, fenceNS(), fenceNS(), false);
        fillWithBlocks(w, bb, 12, 10, i, 12, 11, i, fenceNS(), fenceNS(), false);
        setBlockState(w, nb(), i, 13, 0, bb);
        setBlockState(w, nb(), i, 13, 12, bb);
        setBlockState(w, nb(), 0, 13, i, bb);
        setBlockState(w, nb(), 12, 13, i, bb);
        if (i != 11) {
            setBlockState(w, fenceWE(), i + 1, 13, 0, bb);
            setBlockState(w, fenceWE(), i + 1, 13, 12, bb);
            setBlockState(w, fenceNS(), 0, 13, i + 1, bb);
            setBlockState(w, fenceNS(), 12, 13, i + 1, bb);
        }
    }
    setBlockState(w, fenceNE(), 0, 13, 0, bb);
    setBlockState(w, fenceSE(), 0, 13, 12, bb);
    setBlockState(w, fenceSW(), 12, 13, 12, bb);
    setBlockState(w, fenceNW(), 12, 13, 0, bb);
    for (int j1 = 3; j1 <= 9; j1 += 2) {
        fillWithBlocks(w, bb, 1, 7, j1, 1, 8, j1, fenceNSW(), fenceNSW(), false);
        fillWithBlocks(w, bb, 11, 7, j1, 11, 8, j1, fenceNSE(), fenceNSE(), false);
    }
    for (int j = 0; j <= 6; ++j) {
        int k = j + 4;
        for (int l = 5; l <= 7; ++l) setBlockState(w, stairsN(), l, 5 + j, k, bb);
        if (k >= 5 && k <= 8) fillWithBlocks(w, bb, 5, 5, k, 7, j + 4, k, nb(), nb(), false);
        else if (k >= 9 && k <= 10) fillWithBlocks(w, bb, 5, 8, k, 7, j + 4, k, nb(), nb(), false);
        if (j >= 1) fillWithBlocks(w, bb, 5, 6 + j, k, 7, 9 + j, k, airB(), airB(), false);
    }
    for (int k1 = 5; k1 <= 7; ++k1) setBlockState(w, stairsN(), k1, 12, 11, bb);
    fillWithBlocks(w, bb, 5, 6, 7, 5, 7, 7, fenceNSE(), fenceNSE(), false);
    fillWithBlocks(w, bb, 7, 6, 7, 7, 7, 7, fenceNSW(), fenceNSW(), false);
    fillWithBlocks(w, bb, 5, 13, 12, 7, 13, 12, airB(), airB(), false);
    fillWithBlocks(w, bb, 2, 5, 2, 3, 5, 3, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 9, 3, 5, 10, nb(), nb(), false);
    fillWithBlocks(w, bb, 2, 5, 4, 2, 5, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 9, 5, 2, 10, 5, 3, nb(), nb(), false);
    fillWithBlocks(w, bb, 9, 5, 9, 10, 5, 10, nb(), nb(), false);
    fillWithBlocks(w, bb, 10, 5, 4, 10, 5, 8, nb(), nb(), false);
    setBlockState(w, stairsW(), 4, 5, 2, bb);
    setBlockState(w, stairsW(), 4, 5, 3, bb);
    setBlockState(w, stairsW(), 4, 5, 9, bb);
    setBlockState(w, stairsW(), 4, 5, 10, bb);
    setBlockState(w, stairsE(), 8, 5, 2, bb);
    setBlockState(w, stairsE(), 8, 5, 3, bb);
    setBlockState(w, stairsE(), 8, 5, 9, bb);
    setBlockState(w, stairsE(), 8, 5, 10, bb);
    fillWithBlocks(w, bb, 3, 4, 4, 4, 4, 8, soulSand(), soulSand(), false);
    fillWithBlocks(w, bb, 8, 4, 4, 9, 4, 8, soulSand(), soulSand(), false);
    fillWithBlocks(w, bb, 3, 5, 4, 4, 5, 8, netherWart(), netherWart(), false);
    fillWithBlocks(w, bb, 8, 5, 4, 9, 5, 8, netherWart(), netherWart(), false);
    fillWithBlocks(w, bb, 4, 2, 0, 8, 2, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 4, 12, 2, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 0, 0, 8, 1, 3, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 0, 9, 8, 1, 12, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 0, 4, 3, 1, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 9, 0, 4, 12, 1, 8, nb(), nb(), false);
    for (int l1 = 4; l1 <= 8; ++l1)
        for (int i1 = 0; i1 <= 2; ++i1) {
            replaceAirAndLiquidDownwards(w, nb(), l1, -1, i1, bb);
            replaceAirAndLiquidDownwards(w, nb(), l1, -1, 12 - i1, bb);
        }
    for (int i2 = 0; i2 <= 2; ++i2)
        for (int j2 = 4; j2 <= 8; ++j2) {
            replaceAirAndLiquidDownwards(w, nb(), i2, -1, j2, bb);
            replaceAirAndLiquidDownwards(w, nb(), 12 - i2, -1, j2, bb);
        }
    return true;
}

FPiece* Corridor5Piece::createPiece(PieceList& list, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -1, 0, 0, 5, 7, 5, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new Corridor5Piece(size, b, facing) : nullptr;
}

void Corridor5Piece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 1, 0, true);
}

bool Corridor5Piece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 0, 0, 4, 1, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 4, 5, 4, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 0, 5, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 2, 0, 4, 5, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 3, 1, 0, 4, 1, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 0, 3, 3, 0, 4, 3, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 4, 3, 1, 4, 4, 1, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 4, 3, 3, 4, 4, 3, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 0, 6, 0, 4, 6, 4, nb(), nb(), false);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
    return true;
}

FPiece* Corridor2Piece::createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -1, 0, 0, 5, 7, 5, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new Corridor2Piece(size, rand, b, facing) : nullptr;
}

void Corridor2Piece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentZ(static_cast<FortStartPiece&>(*start), list, rand, 0, 1, true);
}

bool Corridor2Piece::addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 0, 0, 4, 1, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 4, 5, 4, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 0, 5, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 3, 1, 0, 4, 1, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 0, 3, 3, 0, 4, 3, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 4, 2, 0, 4, 5, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 2, 4, 4, 5, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 3, 4, 1, 4, 4, fenceWE(), fenceWE(), false);
    fillWithBlocks(w, bb, 3, 3, 4, 3, 4, 4, fenceWE(), fenceWE(), false);
    if (chest_ && bb.contains({getXWithOffset(1, 3), getYWithOffset(2), getZWithOffset(1, 3)})) {
        chest_ = false;
        generateChest(w, bb, rand, 1, 2, 3);
    }
    fillWithBlocks(w, bb, 0, 6, 0, 4, 6, 4, nb(), nb(), false);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
    return true;
}

FPiece* CorridorPiece::createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -1, 0, 0, 5, 7, 5, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new CorridorPiece(size, rand, b, facing) : nullptr;
}

void CorridorPiece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentX(static_cast<FortStartPiece&>(*start), list, rand, 0, 1, true);
}

bool CorridorPiece::addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 0, 0, 4, 1, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 4, 5, 4, airB(), airB(), false);
    fillWithBlocks(w, bb, 4, 2, 0, 4, 5, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 3, 1, 4, 4, 1, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 4, 3, 3, 4, 4, 3, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 0, 5, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 4, 3, 5, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 3, 4, 1, 4, 4, fenceWE(), fenceWE(), false);
    fillWithBlocks(w, bb, 3, 3, 4, 3, 4, 4, fenceWE(), fenceWE(), false);
    if (chest_ && bb.contains({getXWithOffset(3, 3), getYWithOffset(2), getZWithOffset(3, 3)})) {
        chest_ = false;
        generateChest(w, bb, rand, 3, 2, 3);
    }
    fillWithBlocks(w, bb, 0, 6, 0, 4, 6, 4, nb(), nb(), false);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
    return true;
}

FPiece* Corridor3Piece::createPiece(PieceList& list, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -1, -7, 0, 5, 14, 10, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new Corridor3Piece(size, b, facing) : nullptr;
}

void Corridor3Piece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 1, 0, true);
}

bool Corridor3Piece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    for (int i = 0; i <= 9; ++i) {
        int j = std::max(1, 7 - i);
        int k = std::min(std::max(j + 5, 14 - i), 13);
        int l = i;
        fillWithBlocks(w, bb, 0, 0, i, 4, j, i, nb(), nb(), false);
        fillWithBlocks(w, bb, 1, j + 1, i, 3, k - 1, i, airB(), airB(), false);
        if (i <= 6) {
            setBlockState(w, stairsS(), 1, j + 1, i, bb);
            setBlockState(w, stairsS(), 2, j + 1, i, bb);
            setBlockState(w, stairsS(), 3, j + 1, i, bb);
        }
        fillWithBlocks(w, bb, 0, k, i, 4, k, i, nb(), nb(), false);
        fillWithBlocks(w, bb, 0, j + 1, i, 0, k - 1, i, nb(), nb(), false);
        fillWithBlocks(w, bb, 4, j + 1, i, 4, k - 1, i, nb(), nb(), false);
        if ((i & 1) == 0) {
            fillWithBlocks(w, bb, 0, j + 2, i, 0, j + 3, i, fenceNS(), fenceNS(), false);
            fillWithBlocks(w, bb, 4, j + 2, i, 4, j + 3, i, fenceNS(), fenceNS(), false);
        }
        for (int i1 = 0; i1 <= 4; ++i1) replaceAirAndLiquidDownwards(w, nb(), i1, -1, l, bb);
    }
    return true;
}

FPiece* Corridor4Piece::createPiece(PieceList& list, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -3, 0, 0, 9, 7, 9, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new Corridor4Piece(size, b, facing) : nullptr;
}

void Corridor4Piece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    int i = 1;
    const int facing = coordBaseMode();
    if (facing == FaceWest || facing == FaceNorth) i = 5;
    getNextComponentX(static_cast<FortStartPiece&>(*start), list, rand, 0, i, rand.nextInt(8) > 0);
    getNextComponentZ(static_cast<FortStartPiece&>(*start), list, rand, 0, i, rand.nextInt(8) > 0);
}

bool Corridor4Piece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 0, 0, 8, 1, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 8, 5, 8, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 6, 0, 8, 6, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 2, 5, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 2, 0, 8, 5, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 3, 0, 1, 4, 0, fenceWE(), fenceWE(), false);
    fillWithBlocks(w, bb, 7, 3, 0, 7, 4, 0, fenceWE(), fenceWE(), false);
    fillWithBlocks(w, bb, 0, 2, 4, 8, 2, 8, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 1, 4, 2, 2, 4, airB(), airB(), false);
    fillWithBlocks(w, bb, 6, 1, 4, 7, 2, 4, airB(), airB(), false);
    fillWithBlocks(w, bb, 1, 3, 8, 7, 3, 8, fenceWE(), fenceWE(), false);
    setBlockState(w, fenceNE(), 0, 3, 8, bb);
    setBlockState(w, fenceNW(), 8, 3, 8, bb);
    fillWithBlocks(w, bb, 0, 3, 6, 0, 3, 7, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 8, 3, 6, 8, 3, 7, fenceNS(), fenceNS(), false);
    fillWithBlocks(w, bb, 0, 3, 4, 0, 5, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 8, 3, 4, 8, 5, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 3, 5, 2, 5, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 6, 3, 5, 7, 5, 5, nb(), nb(), false);
    fillWithBlocks(w, bb, 1, 4, 5, 1, 5, 5, fenceWE(), fenceWE(), false);
    fillWithBlocks(w, bb, 7, 4, 5, 7, 5, 5, fenceWE(), fenceWE(), false);
    for (int i = 0; i <= 5; ++i)
        for (int j = 0; j <= 8; ++j) replaceAirAndLiquidDownwards(w, nb(), j, -1, i, bb);
    return true;
}

FPiece* Crossing2Piece::createPiece(PieceList& list, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -1, 0, 0, 5, 7, 5, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new Crossing2Piece(size, b, facing) : nullptr;
}

void Crossing2Piece::buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {
    getNextComponentNormal(static_cast<FortStartPiece&>(*start), list, rand, 1, 0, true);
    getNextComponentX(static_cast<FortStartPiece&>(*start), list, rand, 0, 1, true);
    getNextComponentZ(static_cast<FortStartPiece&>(*start), list, rand, 0, 1, true);
}

bool Crossing2Piece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    fillWithBlocks(w, bb, 0, 0, 0, 4, 1, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 4, 5, 4, airB(), airB(), false);
    fillWithBlocks(w, bb, 0, 2, 0, 0, 5, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 2, 0, 4, 5, 0, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 2, 4, 0, 5, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 4, 2, 4, 4, 5, 4, nb(), nb(), false);
    fillWithBlocks(w, bb, 0, 6, 0, 4, 6, 4, nb(), nb(), false);
    for (int i = 0; i <= 4; ++i)
        for (int j = 0; j <= 4; ++j) replaceAirAndLiquidDownwards(w, nb(), i, -1, j, bb);
    return true;
}

FPiece* EndPiece::createPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int size) {
    BoundingBox b = componentBox(x, y, z, -1, -3, 0, 5, 10, 8, facing);
    return isAboveGround(b) && findIntersecting(list, b) == nullptr ? new EndPiece(size, rand, b, facing) : nullptr;
}

bool EndPiece::addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) {
    JavaRandom r;
    r.setSeed(fillSeed_);
    for (int i = 0; i <= 4; ++i)
        for (int j = 3; j <= 4; ++j) {
            int k = r.nextInt(8);
            fillWithBlocks(w, bb, i, j, 0, i, j, k, nb(), nb(), false);
        }
    int l = r.nextInt(8);
    fillWithBlocks(w, bb, 0, 5, 0, 0, 5, l, nb(), nb(), false);
    l = r.nextInt(8);
    fillWithBlocks(w, bb, 4, 5, 0, 4, 5, l, nb(), nb(), false);
    for (int i1 = 0; i1 <= 4; ++i1) {
        int k1 = r.nextInt(5);
        fillWithBlocks(w, bb, i1, 2, 0, i1, 2, k1, nb(), nb(), false);
    }
    for (int j1 = 0; j1 <= 4; ++j1)
        for (int l1 = 0; l1 <= 1; ++l1) {
            int i2 = r.nextInt(3);
            fillWithBlocks(w, bb, j1, l1, 0, j1, l1, i2, nb(), nb(), false);
        }
    return true;
}

// ============================================================================ FortressStructure
struct FortStart {
    PieceList pieces;
    BoundingBox bounds, refBounds;
    bool valid = false;  // the roll failed: no start at these chunk coords
};

std::unordered_map<uint64_t, std::unique_ptr<FortStart>> g_forts;
int64_t g_fortSeed = 0;
bool g_fortValid = false;
std::mutex g_fortMutex;

uint64_t fortKey(int cx, int cz) { return (uint64_t)(uint32_t)cx << 32 | (uint32_t)cz; }

bool fortHasStartAt(const World& w, int cx, int cz) {  // FortressStructure.hasStartAt
    const int i = cx >> 4, j = cz >> 4;
    JavaRandom r;
    r.setSeed((int64_t)(i ^ (j << 4)) ^ w.seed());
    r.nextInt();
    if (r.nextInt(3) != 0) return false;
    if (cx != (i << 4) + 4 + r.nextInt(8)) return false;
    if (cz != (j << 4) + 4 + r.nextInt(8)) return false;
    return true;  // every nether biome carries Feature.NETHER_BRIDGE
}

std::unique_ptr<FortStart> createFortStart(const World& w, int cx, int cz) {
    auto fs = std::make_unique<FortStart>();
    if (!fortHasStartAt(w, cx, cz)) {
        fs->valid = false;
        return fs;
    }
    fs->valid = true;
    JavaRandom rand;
    rand.setLargeFeatureSeed(w.seed(), cx, cz);  // StructureStart.rand (SharedSeedRandom)
    auto start = std::make_unique<FortStartPiece>(rand, (cx << 4) + 2, (cz << 4) + 2);
    FortStartPiece& sp = *start;
    fs->pieces.push_back(std::move(start));
    sp.buildComponent(&sp, fs->pieces, rand);
    while (!sp.pendingChildren.empty()) {  // StructureStart.init: children build in random order
        size_t i = (size_t)rand.nextInt((int)sp.pendingChildren.size());
        StructurePiece* child = sp.pendingChildren[i];
        sp.pendingChildren.erase(sp.pendingChildren.begin() + (long)i);
        child->buildComponent(&sp, fs->pieces, rand);
    }
    fs->bounds = {INT32_MAX / 2, INT32_MAX / 2, INT32_MAX / 2, INT32_MIN / 2, INT32_MIN / 2, INT32_MIN / 2};
    for (const auto& p : fs->pieces) fs->bounds.expandTo(p->box);
    fs->refBounds = fs->bounds;
    // StructureStart.func_214626_a(rand, 48, 70): drop the whole start into the y band
    const int i = 70 - 48 + 1 - fs->bounds.ySize();
    const int j = i > 1 ? 48 + rand.nextInt(i) : 48;
    const int k = j - fs->bounds.minY;
    fs->bounds.offset(0, k, 0);
    fs->refBounds.offset(0, k, 0);
    for (const auto& p : fs->pieces) p->offset(0, k, 0);
    return fs;
}

FortStart* getFortStart(const World& w, int cx, int cz) {
    if (!g_fortValid || g_fortSeed != w.seed()) {
        g_forts.clear();
        g_fortSeed = w.seed();
        g_fortValid = true;
    }
    auto it = g_forts.find(fortKey(cx, cz));
    if (it == g_forts.end()) it = g_forts.emplace(fortKey(cx, cz), createFortStart(w, cx, cz)).first;
    return it->second->valid ? it->second.get() : nullptr;
}

}  // namespace

void placeNetherFortress(World& world, int cx, int cz) {
    std::lock_guard<std::mutex> lock(g_fortMutex);
    const int k = cx << 4, l = cz << 4;
    const BoundingBox chunkBox{k, 0, l, k + 15, 127, l + 15};
    JavaRandom rand;
    rand.setLargeFeatureSeed(world.seed(), cx, cz);  // StructureManager's placement random
    for (int sx = cx - 8; sx <= cx + 8; ++sx)
        for (int sz = cz - 8; sz <= cz + 8; ++sz) {
            FortStart* s = getFortStart(world, sx, sz);
            if (!s || !s->refBounds.intersectsXZ(k, l, k + 15, l + 15)) continue;
            for (size_t i = 0; i < s->pieces.size();) {
                StructurePiece& p = *s->pieces[i];
                if (p.box.intersects(chunkBox) && !p.addComponentParts(world, rand, chunkBox, {cx, cz}))
                    s->pieces.erase(s->pieces.begin() + (long)i);
                else
                    ++i;
            }
        }
}

bool insideFortress(const World& world, int x, int y, int z) {
    std::lock_guard<std::mutex> lock(g_fortMutex);
    const int cx = x >> 4, cz = z >> 4;
    for (int sx = cx - 8; sx <= cx + 8; ++sx)
        for (int sz = cz - 8; sz <= cz + 8; ++sz) {
            FortStart* s = getFortStart(world, sx, sz);
            if (!s || !s->refBounds.contains({x, y, z})) continue;
            for (const auto& p : s->pieces)
                if (p->box.contains({x, y, z})) return true;
        }
    return false;
}

}  // namespace mc::gen
