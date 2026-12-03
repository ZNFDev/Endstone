// Port of MineshaftPieces / MineshaftStructure (normal and mesa mineshafts).
#include <optional>

#include "world/World.hpp"
#include "world/gen/Structures.hpp"

namespace mc::gen {

namespace {

const StructState kCaveAir("air");
const StructState kOakPlanks("oak_planks");
const StructState kDarkOakPlanks("dark_oak_planks");
const StructState kOakFenceW("oak_fence[east=false,north=false,south=false,waterlogged=false,west=true]");
const StructState kOakFenceE("oak_fence[east=true,north=false,south=false,waterlogged=false,west=false]");
const StructState kDarkOakFenceW("dark_oak_fence[east=false,north=false,south=false,waterlogged=false,west=true]");
const StructState kDarkOakFenceE("dark_oak_fence[east=true,north=false,south=false,waterlogged=false,west=false]");
const StructState kCobweb("cobweb");
const StructState kTorchN("wall_torch[facing=north]");
const StructState kTorchS("wall_torch[facing=south]");
const StructState kRailNS("rail[shape=north_south]");
const StructState kRailEW("rail[shape=east_west]");
const StructState kSpawner("spawner");
const StructState kDirt("dirt");

class MinePiece : public StructurePiece {
public:
    MinePiece(int type, bool mesa) : mesa_(mesa) { componentType = type; }
    bool mesa_;

protected:
    BlockId planks() const { return mesa_ ? kDarkOakPlanks() : kOakPlanks(); }
    bool isSupportingBox(World& w, const BoundingBox& bb, int x0, int x1, int y, int z) {
        for (int i = x0; i <= x1; ++i)
            if (getBlockStateFromPos(w, i, y + 1, z, bb) == BlockId::Air) return false;
        return true;
    }
};

MinePiece* generateAndAddPiece(StructurePiece* start, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int type);

class Corridor : public MinePiece {
public:
    Corridor(int type, JavaRandom& rand, const BoundingBox& b, int facing, bool mesa) : MinePiece(type, mesa) {
        setCoordBaseMode(facing);
        box = b;
        hasRails_ = rand.nextInt(3) == 0;
        hasSpiders_ = !hasRails_ && rand.nextInt(23) == 0;
        sectionCount_ = isZAxis(facing) ? b.zSize() / 5 : b.xSize() / 5;
    }

    static std::optional<BoundingBox> findCorridorSize(const PieceList& list, JavaRandom& rand, int x, int y, int z, int facing) {
        BoundingBox b{x, y, z, x, y + 3 - 1, z};
        int i;
        for (i = rand.nextInt(3) + 2; i > 0; --i) {
            const int j = i * 5;
            switch (facing) {
                case FaceSouth: b.maxX = x + 3 - 1; b.maxZ = z + j - 1; break;
                case FaceWest: b.minX = x - (j - 1); b.maxZ = z + 3 - 1; break;
                case FaceEast: b.maxX = x + j - 1; b.maxZ = z + 3 - 1; break;
                default: b.maxX = x + 3 - 1; b.minZ = z - (j - 1); break;
            }
            if (!findIntersecting(list, b)) break;
        }
        if (i > 0) return b;
        return std::nullopt;
    }

    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override {
        const int i = componentType;
        const int j = rand.nextInt(4);
        const int d = coordBaseMode();
        switch (d) {
            case FaceSouth:
                if (j <= 1) generateAndAddPiece(start, list, rand, box.minX, box.minY - 1 + rand.nextInt(3), box.maxZ + 1, d, i);
                else if (j == 2) generateAndAddPiece(start, list, rand, box.minX - 1, box.minY - 1 + rand.nextInt(3), box.maxZ - 3, FaceWest, i);
                else generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY - 1 + rand.nextInt(3), box.maxZ - 3, FaceEast, i);
                break;
            case FaceWest:
                if (j <= 1) generateAndAddPiece(start, list, rand, box.minX - 1, box.minY - 1 + rand.nextInt(3), box.minZ, d, i);
                else if (j == 2) generateAndAddPiece(start, list, rand, box.minX, box.minY - 1 + rand.nextInt(3), box.minZ - 1, FaceNorth, i);
                else generateAndAddPiece(start, list, rand, box.minX, box.minY - 1 + rand.nextInt(3), box.maxZ + 1, FaceSouth, i);
                break;
            case FaceEast:
                if (j <= 1) generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY - 1 + rand.nextInt(3), box.minZ, d, i);
                else if (j == 2) generateAndAddPiece(start, list, rand, box.maxX - 3, box.minY - 1 + rand.nextInt(3), box.minZ - 1, FaceNorth, i);
                else generateAndAddPiece(start, list, rand, box.maxX - 3, box.minY - 1 + rand.nextInt(3), box.maxZ + 1, FaceSouth, i);
                break;
            default:
                if (j <= 1) generateAndAddPiece(start, list, rand, box.minX, box.minY - 1 + rand.nextInt(3), box.minZ - 1, d, i);
                else if (j == 2) generateAndAddPiece(start, list, rand, box.minX - 1, box.minY - 1 + rand.nextInt(3), box.minZ, FaceWest, i);
                else generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY - 1 + rand.nextInt(3), box.minZ, FaceEast, i);
                break;
        }
        if (i < 8) {
            if (d != FaceNorth && d != FaceSouth) {
                for (int x = box.minX + 3; x + 3 <= box.maxX; x += 5) {
                    const int r = rand.nextInt(5);
                    if (r == 0) generateAndAddPiece(start, list, rand, x, box.minY, box.minZ - 1, FaceNorth, i + 1);
                    else if (r == 1) generateAndAddPiece(start, list, rand, x, box.minY, box.maxZ + 1, FaceSouth, i + 1);
                }
            } else {
                for (int z = box.minZ + 3; z + 3 <= box.maxZ; z += 5) {
                    const int r = rand.nextInt(5);
                    if (r == 0) generateAndAddPiece(start, list, rand, box.minX - 1, box.minY, z, FaceWest, i + 1);
                    else if (r == 1) generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY, z, FaceEast, i + 1);
                }
            }
        }
    }

    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override {
        if (isLiquidInStructureBoundingBox(w, bb)) return false;
        const int i1 = sectionCount_ * 5 - 1;
        const BlockId plank = planks(), air = kCaveAir();
        fillWithBlocks(w, bb, 0, 0, 0, 2, 1, i1, air, air, false);
        generateMaybeBox(w, bb, rand, 0.8f, 0, 2, 0, 2, 2, i1, air, air, false, false);
        if (hasSpiders_) generateMaybeBox(w, bb, rand, 0.6f, 0, 0, 0, 2, 1, i1, kCobweb(), air, false, true);
        for (int j1 = 0; j1 < sectionCount_; ++j1) {
            const int k1 = 2 + j1 * 5;
            placeSupport(w, bb, 0, 0, k1, 2, 2, rand);
            placeCobWeb(w, bb, rand, 0.1f, 0, 2, k1 - 1);
            placeCobWeb(w, bb, rand, 0.1f, 2, 2, k1 - 1);
            placeCobWeb(w, bb, rand, 0.1f, 0, 2, k1 + 1);
            placeCobWeb(w, bb, rand, 0.1f, 2, 2, k1 + 1);
            placeCobWeb(w, bb, rand, 0.05f, 0, 2, k1 - 2);
            placeCobWeb(w, bb, rand, 0.05f, 2, 2, k1 - 2);
            placeCobWeb(w, bb, rand, 0.05f, 0, 2, k1 + 2);
            placeCobWeb(w, bb, rand, 0.05f, 2, 2, k1 + 2);
            if (rand.nextInt(100) == 0) chestCart(w, bb, rand, 2, 0, k1 - 1);
            if (rand.nextInt(100) == 0) chestCart(w, bb, rand, 0, 0, k1 + 1);
            if (hasSpiders_ && !spawnerPlaced_) {
                const int l1 = getYWithOffset(0);
                const int i2 = k1 - 1 + rand.nextInt(3);
                const int j2 = getXWithOffset(1, i2), k2 = getZWithOffset(1, i2);
                if (bb.contains({j2, l1, k2}) && getSkyBrightness(w, 1, 0, i2, bb)) {
                    spawnerPlaced_ = true;
                    w.setBlock(j2, l1, k2, kSpawner());  // cave spider spawner
                    Container sc;
                    sc.spawnType = "cave_spider";
                    sc.spawnDelay = 20 + rand.nextInt(61);
                    w.setContainer({j2, l1, k2}, sc);
                }
            }
        }
        for (int x = 0; x <= 2; ++x)
            for (int z = 0; z <= i1; ++z)
                if (getBlockStateFromPos(w, x, -1, z, bb) == BlockId::Air && getSkyBrightness(w, x, -1, z, bb)) setBlockState(w, plank, x, -1, z, bb);
        if (hasRails_) {
            const BlockId rail = kRailNS();
            for (int z = 0; z <= i1; ++z) {
                const BlockId below = getBlockStateFromPos(w, 1, -1, z, bb);
                if (below != BlockId::Air && blockInfo(below).opaque) {
                    const float f = getSkyBrightness(w, 1, 0, z, bb) ? 0.7f : 0.9f;
                    randomlyPlaceBlock(w, bb, rand, f, 1, 0, z, rail);
                }
            }
        }
        return true;
    }

private:
    // Corridor.generateChest: a rail with a chest minecart (the minecart itself needs entities)
    void chestCart(World& w, const BoundingBox& bb, JavaRandom& rand, int x, int y, int z) {
        const BlockPos p{getXWithOffset(x, z), getYWithOffset(y), getZWithOffset(x, z)};
        if (!bb.contains(p) || w.getBlock(p.x, p.y, p.z) != BlockId::Air || w.getBlock(p.x, p.y - 1, p.z) == BlockId::Air) return;
        setBlockState(w, rand.nextBoolean() ? kRailNS() : kRailEW(), x, y, z, bb);
        rand.nextLong();  // minecart loot seed
    }
    void placeSupport(World& w, const BoundingBox& bb, int x0, int y0, int z, int y1, int x1, JavaRandom& rand) {
        if (!isSupportingBox(w, bb, x0, x1, y1, z)) return;
        const BlockId plank = planks(), air = kCaveAir();
        fillWithBlocks(w, bb, x0, y0, z, x0, y1 - 1, z, mesa_ ? kDarkOakFenceW() : kOakFenceW(), air, false);
        fillWithBlocks(w, bb, x1, y0, z, x1, y1 - 1, z, mesa_ ? kDarkOakFenceE() : kOakFenceE(), air, false);
        if (rand.nextInt(4) == 0) {
            fillWithBlocks(w, bb, x0, y1, z, x0, y1, z, plank, air, false);
            fillWithBlocks(w, bb, x1, y1, z, x1, y1, z, plank, air, false);
        } else {
            fillWithBlocks(w, bb, x0, y1, z, x1, y1, z, plank, air, false);
            randomlyPlaceBlock(w, bb, rand, 0.05f, x0 + 1, y1, z - 1, kTorchN());
            randomlyPlaceBlock(w, bb, rand, 0.05f, x0 + 1, y1, z + 1, kTorchS());
        }
    }
    void placeCobWeb(World& w, const BoundingBox& bb, JavaRandom& rand, float chance, int x, int y, int z) {
        if (getSkyBrightness(w, x, y, z, bb)) randomlyPlaceBlock(w, bb, rand, chance, x, y, z, kCobweb());
    }
    bool hasRails_, hasSpiders_, spawnerPlaced_ = false;
    int sectionCount_;
};

class Cross : public MinePiece {
public:
    Cross(int type, const BoundingBox& b, int facing, bool mesa) : MinePiece(type, mesa), facing_(facing) {
        box = b;
        multipleFloors_ = b.ySize() > 3;
    }
    static std::optional<BoundingBox> findCrossing(const PieceList& list, JavaRandom& rand, int x, int y, int z, int facing) {
        BoundingBox b{x, y, z, x, y + 3 - 1, z};
        if (rand.nextInt(4) == 0) b.maxY += 4;
        switch (facing) {
            case FaceSouth: b.minX = x - 1; b.maxX = x + 3; b.maxZ = z + 3 + 1; break;
            case FaceWest: b.minX = x - 4; b.minZ = z - 1; b.maxZ = z + 3; break;
            case FaceEast: b.maxX = x + 3 + 1; b.minZ = z - 1; b.maxZ = z + 3; break;
            default: b.minX = x - 1; b.maxX = x + 3; b.minZ = z - 4; break;
        }
        if (findIntersecting(list, b)) return std::nullopt;
        return b;
    }
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override {
        const int i = componentType;
        switch (facing_) {
            case FaceSouth:
                generateAndAddPiece(start, list, rand, box.minX + 1, box.minY, box.maxZ + 1, FaceSouth, i);
                generateAndAddPiece(start, list, rand, box.minX - 1, box.minY, box.minZ + 1, FaceWest, i);
                generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY, box.minZ + 1, FaceEast, i);
                break;
            case FaceWest:
                generateAndAddPiece(start, list, rand, box.minX + 1, box.minY, box.minZ - 1, FaceNorth, i);
                generateAndAddPiece(start, list, rand, box.minX + 1, box.minY, box.maxZ + 1, FaceSouth, i);
                generateAndAddPiece(start, list, rand, box.minX - 1, box.minY, box.minZ + 1, FaceWest, i);
                break;
            case FaceEast:
                generateAndAddPiece(start, list, rand, box.minX + 1, box.minY, box.minZ - 1, FaceNorth, i);
                generateAndAddPiece(start, list, rand, box.minX + 1, box.minY, box.maxZ + 1, FaceSouth, i);
                generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY, box.minZ + 1, FaceEast, i);
                break;
            default:
                generateAndAddPiece(start, list, rand, box.minX + 1, box.minY, box.minZ - 1, FaceNorth, i);
                generateAndAddPiece(start, list, rand, box.minX - 1, box.minY, box.minZ + 1, FaceWest, i);
                generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY, box.minZ + 1, FaceEast, i);
                break;
        }
        if (multipleFloors_) {
            if (rand.nextBoolean()) generateAndAddPiece(start, list, rand, box.minX + 1, box.minY + 3 + 1, box.minZ - 1, FaceNorth, i);
            if (rand.nextBoolean()) generateAndAddPiece(start, list, rand, box.minX - 1, box.minY + 3 + 1, box.minZ + 1, FaceWest, i);
            if (rand.nextBoolean()) generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY + 3 + 1, box.minZ + 1, FaceEast, i);
            if (rand.nextBoolean()) generateAndAddPiece(start, list, rand, box.minX + 1, box.minY + 3 + 1, box.maxZ + 1, FaceSouth, i);
        }
    }
    bool addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) override {
        if (isLiquidInStructureBoundingBox(w, bb)) return false;
        const BlockId plank = planks(), air = kCaveAir();
        const BoundingBox& b = box;
        if (multipleFloors_) {
            fillWithBlocks(w, bb, b.minX + 1, b.minY, b.minZ, b.maxX - 1, b.minY + 3 - 1, b.maxZ, air, air, false);
            fillWithBlocks(w, bb, b.minX, b.minY, b.minZ + 1, b.maxX, b.minY + 3 - 1, b.maxZ - 1, air, air, false);
            fillWithBlocks(w, bb, b.minX + 1, b.maxY - 2, b.minZ, b.maxX - 1, b.maxY, b.maxZ, air, air, false);
            fillWithBlocks(w, bb, b.minX, b.maxY - 2, b.minZ + 1, b.maxX, b.maxY, b.maxZ - 1, air, air, false);
            fillWithBlocks(w, bb, b.minX + 1, b.minY + 3, b.minZ + 1, b.maxX - 1, b.minY + 3, b.maxZ - 1, air, air, false);
        } else {
            fillWithBlocks(w, bb, b.minX + 1, b.minY, b.minZ, b.maxX - 1, b.maxY, b.maxZ, air, air, false);
            fillWithBlocks(w, bb, b.minX, b.minY, b.minZ + 1, b.maxX, b.maxY, b.maxZ - 1, air, air, false);
        }
        pillar(w, bb, b.minX + 1, b.minY, b.minZ + 1, b.maxY);
        pillar(w, bb, b.minX + 1, b.minY, b.maxZ - 1, b.maxY);
        pillar(w, bb, b.maxX - 1, b.minY, b.minZ + 1, b.maxY);
        pillar(w, bb, b.maxX - 1, b.minY, b.maxZ - 1, b.maxY);
        for (int x = b.minX; x <= b.maxX; ++x)
            for (int z = b.minZ; z <= b.maxZ; ++z)
                if (getBlockStateFromPos(w, x, b.minY - 1, z, bb) == BlockId::Air && getSkyBrightness(w, x, b.minY - 1, z, bb))
                    setBlockState(w, plank, x, b.minY - 1, z, bb);
        return true;
    }

private:
    void pillar(World& w, const BoundingBox& bb, int x, int y, int z, int top) {
        if (getBlockStateFromPos(w, x, top + 1, z, bb) != BlockId::Air) fillWithBlocks(w, bb, x, y, z, x, top, z, planks(), kCaveAir(), false);
    }
    int facing_;
    bool multipleFloors_;
};

class Room : public MinePiece {
public:
    Room(int type, JavaRandom& rand, int x, int z, bool mesa) : MinePiece(type, mesa) {
        const int x1 = x + 7 + rand.nextInt(6);
        const int y1 = 54 + rand.nextInt(6);
        const int z1 = z + 7 + rand.nextInt(6);
        box = {x, 50, z, x1, y1, z1};
    }
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override {
        const int i = componentType;
        int j = box.ySize() - 3 - 1;
        if (j <= 0) j = 1;
        int k;
        for (k = 0; k < box.xSize(); k += 4) {
            k += rand.nextInt(box.xSize());
            if (k + 3 > box.xSize()) break;
            if (MinePiece* p = generateAndAddPiece(start, list, rand, box.minX + k, box.minY + rand.nextInt(j) + 1, box.minZ - 1, FaceNorth, i))
                connected_.push_back({p->box.minX, p->box.minY, box.minZ, p->box.maxX, p->box.maxY, box.minZ + 1});
        }
        for (k = 0; k < box.xSize(); k += 4) {
            k += rand.nextInt(box.xSize());
            if (k + 3 > box.xSize()) break;
            if (MinePiece* p = generateAndAddPiece(start, list, rand, box.minX + k, box.minY + rand.nextInt(j) + 1, box.maxZ + 1, FaceSouth, i))
                connected_.push_back({p->box.minX, p->box.minY, box.maxZ - 1, p->box.maxX, p->box.maxY, box.maxZ});
        }
        for (k = 0; k < box.zSize(); k += 4) {
            k += rand.nextInt(box.zSize());
            if (k + 3 > box.zSize()) break;
            if (MinePiece* p = generateAndAddPiece(start, list, rand, box.minX - 1, box.minY + rand.nextInt(j) + 1, box.minZ + k, FaceWest, i))
                connected_.push_back({box.minX, p->box.minY, p->box.minZ, box.minX + 1, p->box.maxY, p->box.maxZ});
        }
        for (k = 0; k < box.zSize(); k += 4) {
            k += rand.nextInt(box.zSize());
            if (k + 3 > box.zSize()) break;
            if (MinePiece* p = generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY + rand.nextInt(j) + 1, box.minZ + k, FaceEast, i))
                connected_.push_back({box.maxX - 1, p->box.minY, p->box.minZ, box.maxX, p->box.maxY, p->box.maxZ});
        }
    }
    bool addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) override {
        if (isLiquidInStructureBoundingBox(w, bb)) return false;
        const BlockId air = kCaveAir();
        fillWithBlocks(w, bb, box.minX, box.minY, box.minZ, box.maxX, box.minY, box.maxZ, kDirt(), air, true);
        fillWithBlocks(w, bb, box.minX, box.minY + 1, box.minZ, box.maxX, std::min(box.minY + 3, box.maxY), box.maxZ, air, air, false);
        for (const BoundingBox& c : connected_) fillWithBlocks(w, bb, c.minX, c.maxY - 2, c.minZ, c.maxX, c.maxY, c.maxZ, air, air, false);
        randomlyRareFillWithBlocks(w, bb, box.minX, box.minY + 4, box.minZ, box.maxX, box.maxY, box.maxZ, air, false);
        return true;
    }
    void offset(int x, int y, int z) override {
        StructurePiece::offset(x, y, z);
        for (BoundingBox& c : connected_) c.offset(x, y, z);
    }

private:
    std::vector<BoundingBox> connected_;
};

class Stairs : public MinePiece {
public:
    Stairs(int type, const BoundingBox& b, int facing, bool mesa) : MinePiece(type, mesa) {
        setCoordBaseMode(facing);
        box = b;
    }
    static std::optional<BoundingBox> findStairs(const PieceList& list, JavaRandom&, int x, int y, int z, int facing) {
        BoundingBox b{x, y - 5, z, x, y + 3 - 1, z};
        switch (facing) {
            case FaceSouth: b.maxX = x + 3 - 1; b.maxZ = z + 8; break;
            case FaceWest: b.minX = x - 8; b.maxZ = z + 3 - 1; break;
            case FaceEast: b.maxX = x + 8; b.maxZ = z + 3 - 1; break;
            default: b.maxX = x + 3 - 1; b.minZ = z - 8; break;
        }
        if (findIntersecting(list, b)) return std::nullopt;
        return b;
    }
    void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) override {
        const int i = componentType;
        switch (coordBaseMode()) {
            case FaceSouth: generateAndAddPiece(start, list, rand, box.minX, box.minY, box.maxZ + 1, FaceSouth, i); break;
            case FaceWest: generateAndAddPiece(start, list, rand, box.minX - 1, box.minY, box.minZ, FaceWest, i); break;
            case FaceEast: generateAndAddPiece(start, list, rand, box.maxX + 1, box.minY, box.minZ, FaceEast, i); break;
            default: generateAndAddPiece(start, list, rand, box.minX, box.minY, box.minZ - 1, FaceNorth, i); break;
        }
    }
    bool addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) override {
        if (isLiquidInStructureBoundingBox(w, bb)) return false;
        const BlockId air = kCaveAir();
        fillWithBlocks(w, bb, 0, 5, 0, 2, 7, 1, air, air, false);
        fillWithBlocks(w, bb, 0, 0, 7, 2, 2, 8, air, air, false);
        for (int i = 0; i < 5; ++i) fillWithBlocks(w, bb, 0, 5 - i - (i < 4 ? 1 : 0), 2 + i, 2, 7 - i, 2 + i, air, air, false);
        return true;
    }
};

MinePiece* createRandomShaftPiece(PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int type, bool mesa) {
    const int i = rand.nextInt(100);
    if (i >= 80) {
        if (auto b = Cross::findCrossing(list, rand, x, y, z, facing)) return new Cross(type, *b, facing, mesa);
    } else if (i >= 70) {
        if (auto b = Stairs::findStairs(list, rand, x, y, z, facing)) return new Stairs(type, *b, facing, mesa);
    } else {
        if (auto b = Corridor::findCorridorSize(list, rand, x, y, z, facing)) return new Corridor(type, rand, *b, facing, mesa);
    }
    return nullptr;
}

MinePiece* generateAndAddPiece(StructurePiece* start, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int type) {
    if (type > 8) return nullptr;
    if (std::abs(x - start->box.minX) > 80 || std::abs(z - start->box.minZ) > 80) return nullptr;
    const bool mesa = static_cast<MinePiece*>(start)->mesa_;
    MinePiece* p = createRandomShaftPiece(list, rand, x, y, z, facing, type + 1, mesa);
    if (p) {
        list.emplace_back(p);
        p->buildComponent(start, list, rand);
    }
    return p;
}

}  // namespace

void buildMineshaft(World&, int cx, int cz, bool mesa, JavaRandom& rand, PieceList& out) {
    auto* room = new Room(0, rand, (cx << 4) + 2, (cz << 4) + 2, mesa);
    out.emplace_back(room);
    room->buildComponent(room, out, rand);
}

}  // namespace mc::gen
