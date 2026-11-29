// Port of OceanMonumentPieces / OceanMonumentStructure. Room classes translated with tools/port_java.py and fixed up by
// hand; the room graph and fit helpers are hand-written.
#include <memory>
#include <string>
#include <vector>

#include "world/World.hpp"
#include "world/gen/Structures.hpp"

#pragma clang diagnostic ignored "-Wunused-variable"

namespace mc::gen {

namespace {

const StructState kOm0("gold_block");
const StructState kOm1("prismarine");
const StructState kOm2("prismarine_bricks");
const StructState kOm3("dark_prismarine");
const StructState kOm4("sea_lantern");
const StructState kOm5("water");
const StructState kOm6("wet_sponge");


// OceanMonumentPieces.RoomDefinition
struct RoomDefinition {
    int index;
    RoomDefinition* connections[6] = {};
    bool hasOpening[6] = {};
    bool claimed = false, isSource = false;
    int scanIndex = 0;
    explicit RoomDefinition(int i) : index(i) {}
    void setConnection(int dir, RoomDefinition* other) {
        connections[dir] = other;
        other->connections[dir ^ 1] = this;
    }
    void updateOpenings() {
        for (int i = 0; i < 6; ++i) hasOpening[i] = connections[i] != nullptr;
    }
    bool findSource(int scan) {
        if (isSource) return true;
        scanIndex = scan;
        for (int i = 0; i < 6; ++i)
            if (connections[i] && hasOpening[i] && connections[i]->scanIndex != scan && connections[i]->findSource(scan)) return true;
        return false;
    }
    bool isSpecial() const { return index >= 75; }
    int countOpenings() const {
        int n = 0;
        for (bool b : hasOpening) n += b ? 1 : 0;
        return n;
    }
};

// field_212180_g: blocks makeOpening keeps (ice and water)
bool keepsOpening(BlockId id) {
    if (id == BlockId::Water) return true;
    const std::string& n = stateDesc(id).name;
    return n == "ice" || n == "packed_ice" || n == "blue_ice";
}

class Piece : public StructurePiece {
public:
      static BlockId ROUGH_PRISMARINE() { return kOm1(); }
      static BlockId BRICKS_PRISMARINE() { return kOm2(); }
      static BlockId DARK_PRISMARINE() { return kOm3(); }
      static BlockId DOT_DECO_DATA() { return BRICKS_PRISMARINE(); }
      static BlockId SEA_LANTERN() { return kOm4(); }
      static BlockId WATER() { return kOm5(); }
      static constexpr int GRIDROOM_SOURCE_INDEX = 2;
      static constexpr int GRIDROOM_TOP_CONNECT_INDEX = 52;
      static constexpr int GRIDROOM_LEFTWING_CONNECT_INDEX = 25;
      static constexpr int GRIDROOM_RIGHTWING_CONNECT_INDEX = 29;
      RoomDefinition* roomDefinition = nullptr;

      static int getRoomIndex(int p_175820_0_, int p_175820_1_, int p_175820_2_) {
         return p_175820_1_ * 25 + p_175820_2_ * 5 + p_175820_0_;
      }

      Piece(int type, int facing, const BoundingBox& b) {  // pieces with an explicit box (wings, penthouse)
         componentType = type;
         setCoordBaseMode(facing);
         box = b;
      }
      explicit Piece(int type) { componentType = type; }
      Piece(int type, int facing, RoomDefinition* def, int sx, int sy, int sz) {  // grid rooms
         componentType = type;
         setCoordBaseMode(facing);
         roomDefinition = def;
         const int i = def->index, j = i % 5, k = i / 5 % 5, l = i / 25;
         if (facing != FaceNorth && facing != FaceSouth) box = BoundingBox{0, 0, 0, sz * 8 - 1, sy * 4 - 1, sx * 8 - 1};
         else box = BoundingBox{0, 0, 0, sx * 8 - 1, sy * 4 - 1, sz * 8 - 1};
         switch (facing) {
            case FaceNorth: box.offset(j * 8, l * 4, -(k + sz) * 8 + 1); break;
            case FaceSouth: box.offset(j * 8, l * 4, k * 8); break;
            case FaceWest: box.offset(-(k + sz) * 8 + 1, l * 4, j * 8); break;
            default: box.offset(k * 8, l * 4, j * 8); break;
         }
      }

      void makeOpening(World& worldIn, const BoundingBox& boundingBoxIn, int x1, int y1, int z1, int x2, int y2, int z2) {
         for(int i = y1; i <= y2; ++i) {
            for(int j = x1; j <= x2; ++j) {
               for(int k = z1; k <= z2; ++k) {
                  BlockId blockstate = getBlockStateFromPos(worldIn, j, i, k, boundingBoxIn);
                  if (!keepsOpening(blockstate)) {
                     if (getYWithOffset(i) >= kSeaLevel && blockstate != WATER()) {
                        setBlockState(worldIn, BlockId::Air, j, i, k, boundingBoxIn);
                     } else {
                        setBlockState(worldIn, WATER(), j, i, k, boundingBoxIn);
                     }
                  }
               }
            }
         }

      }

      void generateDefaultFloor(World& worldIn, const BoundingBox& p_175821_2_, int x, int z, bool hasOpeningDownwards) {
         if (hasOpeningDownwards) {
            fillWithBlocks(worldIn, p_175821_2_, x + 0, 0, z + 0, x + 2, 0, z + 8 - 1, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175821_2_, x + 5, 0, z + 0, x + 8 - 1, 0, z + 8 - 1, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175821_2_, x + 3, 0, z + 0, x + 4, 0, z + 2, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175821_2_, x + 3, 0, z + 5, x + 4, 0, z + 8 - 1, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175821_2_, x + 3, 0, z + 2, x + 4, 0, z + 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175821_2_, x + 3, 0, z + 5, x + 4, 0, z + 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175821_2_, x + 2, 0, z + 3, x + 2, 0, z + 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175821_2_, x + 5, 0, z + 3, x + 5, 0, z + 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         } else {
            fillWithBlocks(worldIn, p_175821_2_, x + 0, 0, z + 0, x + 8 - 1, 0, z + 8 - 1, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         }

      }

      void generateBoxOnFillOnly(World& worldIn, const BoundingBox& p_175819_2_, int p_175819_3_, int p_175819_4_, int p_175819_5_, int p_175819_6_, int p_175819_7_, int p_175819_8_, BlockId p_175819_9_) {
         for(int i = p_175819_4_; i <= p_175819_7_; ++i) {
            for(int j = p_175819_3_; j <= p_175819_6_; ++j) {
               for(int k = p_175819_5_; k <= p_175819_8_; ++k) {
                  if (getBlockStateFromPos(worldIn, j, i, k, p_175819_2_) == WATER()) {
                     setBlockState(worldIn, p_175819_9_, j, i, k, p_175819_2_);
                  }
               }
            }
         }

      }

      bool doesChunkIntersect(const BoundingBox& p_175818_1_, int p_175818_2_, int p_175818_3_, int p_175818_4_, int p_175818_5_) {
         int i = getXWithOffset(p_175818_2_, p_175818_3_);
         int j = getZWithOffset(p_175818_2_, p_175818_3_);
         int k = getXWithOffset(p_175818_4_, p_175818_5_);
         int l = getZWithOffset(p_175818_4_, p_175818_5_);
         return p_175818_1_.intersectsXZ(std::min(i, k), std::min(j, l), std::max(i, k), std::max(j, l));
      }

      bool spawnElder(World& worldIn, const BoundingBox& p_175817_2_, int p_175817_3_, int p_175817_4_, int p_175817_5_) {
         int i = getXWithOffset(p_175817_3_, p_175817_5_);
         int j = getYWithOffset(p_175817_4_);
         int k = getZWithOffset(p_175817_3_, p_175817_5_);
         if (p_175817_2_.contains(BlockPos{i, j, k})) {
            return true;  // the elder guardian needs entities
         } else {
            return false;
         }
      }
   };

class DoubleXRoom : public Piece {
public:
      DoubleXRoom(int p_i50661_1_, RoomDefinition* p_i50661_2_) : Piece(1, p_i50661_1_, p_i50661_2_, 2, 1, 1) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         RoomDefinition* oceanmonumentpieces$roomdefinition = roomDefinition->connections[FaceEast];
         RoomDefinition* oceanmonumentpieces$roomdefinition1 = roomDefinition;
         if (roomDefinition->index / 25 > 0) {
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 8, 0, oceanmonumentpieces$roomdefinition->hasOpening[FaceDown]);
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 0, oceanmonumentpieces$roomdefinition1->hasOpening[FaceDown]);
         }

         if (oceanmonumentpieces$roomdefinition1->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 4, 1, 7, 4, 6, ROUGH_PRISMARINE());
         }

         if (oceanmonumentpieces$roomdefinition->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 8, 4, 1, 14, 4, 6, ROUGH_PRISMARINE());
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 0, 0, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 15, 3, 0, 15, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 0, 15, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 7, 14, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 0, 0, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 15, 2, 0, 15, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 0, 15, 2, 0, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 7, 14, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 0, 0, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 15, 1, 0, 15, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 0, 15, 1, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 7, 14, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 0, 10, 1, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 2, 0, 9, 2, 3, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 3, 0, 10, 3, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         setBlockState(worldIn, SEA_LANTERN(), 6, 2, 3, structureBoundingBoxIn);
         setBlockState(worldIn, SEA_LANTERN(), 9, 2, 3, structureBoundingBoxIn);
         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 2, 0);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 7, 4, 2, 7);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 1, 3, 0, 2, 4);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 11, 1, 0, 12, 2, 0);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 11, 1, 7, 12, 2, 7);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 15, 1, 3, 15, 2, 4);
         }

         return true;
      }
   };

class DoubleXYRoom : public Piece {
public:
      DoubleXYRoom(int p_i50659_1_, RoomDefinition* p_i50659_2_) : Piece(1, p_i50659_1_, p_i50659_2_, 2, 2, 1) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         RoomDefinition* oceanmonumentpieces$roomdefinition = roomDefinition->connections[FaceEast];
         RoomDefinition* oceanmonumentpieces$roomdefinition1 = roomDefinition;
         RoomDefinition* oceanmonumentpieces$roomdefinition2 = oceanmonumentpieces$roomdefinition1->connections[FaceUp];
         RoomDefinition* oceanmonumentpieces$roomdefinition3 = oceanmonumentpieces$roomdefinition->connections[FaceUp];
         if (roomDefinition->index / 25 > 0) {
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 8, 0, oceanmonumentpieces$roomdefinition->hasOpening[FaceDown]);
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 0, oceanmonumentpieces$roomdefinition1->hasOpening[FaceDown]);
         }

         if (oceanmonumentpieces$roomdefinition2->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 8, 1, 7, 8, 6, ROUGH_PRISMARINE());
         }

         if (oceanmonumentpieces$roomdefinition3->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 8, 8, 1, 14, 8, 6, ROUGH_PRISMARINE());
         }

         for(int i = 1; i <= 7; ++i) {
            BlockId blockstate = BRICKS_PRISMARINE();
            if (i == 2 || i == 6) {
               blockstate = ROUGH_PRISMARINE();
            }

            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, i, 0, 0, i, 7, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 15, i, 0, 15, i, 7, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, i, 0, 15, i, 0, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, i, 7, 14, i, 7, blockstate, blockstate, false);
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 1, 3, 2, 7, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 2, 4, 7, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 5, 4, 7, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 13, 1, 3, 13, 7, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 11, 1, 2, 12, 7, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 11, 1, 5, 12, 7, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 3, 5, 3, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 1, 3, 10, 3, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 7, 2, 10, 7, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 5, 2, 5, 7, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 5, 2, 10, 7, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 5, 5, 5, 7, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 5, 5, 10, 7, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 6, 6, 2, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 9, 6, 2, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 6, 6, 5, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 9, 6, 5, structureBoundingBoxIn);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 4, 3, 6, 4, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 4, 3, 10, 4, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         setBlockState(worldIn, SEA_LANTERN(), 5, 4, 2, structureBoundingBoxIn);
         setBlockState(worldIn, SEA_LANTERN(), 5, 4, 5, structureBoundingBoxIn);
         setBlockState(worldIn, SEA_LANTERN(), 10, 4, 2, structureBoundingBoxIn);
         setBlockState(worldIn, SEA_LANTERN(), 10, 4, 5, structureBoundingBoxIn);
         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 2, 0);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 7, 4, 2, 7);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 1, 3, 0, 2, 4);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 11, 1, 0, 12, 2, 0);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 11, 1, 7, 12, 2, 7);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 15, 1, 3, 15, 2, 4);
         }

         if (oceanmonumentpieces$roomdefinition2->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 5, 0, 4, 6, 0);
         }

         if (oceanmonumentpieces$roomdefinition2->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 5, 7, 4, 6, 7);
         }

         if (oceanmonumentpieces$roomdefinition2->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 5, 3, 0, 6, 4);
         }

         if (oceanmonumentpieces$roomdefinition3->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 11, 5, 0, 12, 6, 0);
         }

         if (oceanmonumentpieces$roomdefinition3->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 11, 5, 7, 12, 6, 7);
         }

         if (oceanmonumentpieces$roomdefinition3->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 15, 5, 3, 15, 6, 4);
         }

         return true;
      }
   };

class DoubleYRoom : public Piece {
public:
      DoubleYRoom(int p_i50657_1_, RoomDefinition* p_i50657_2_) : Piece(1, p_i50657_1_, p_i50657_2_, 1, 2, 1) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         if (roomDefinition->index / 25 > 0) {
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 0, roomDefinition->hasOpening[FaceDown]);
         }

         RoomDefinition* oceanmonumentpieces$roomdefinition = roomDefinition->connections[FaceUp];
         if (oceanmonumentpieces$roomdefinition->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 8, 1, 6, 8, 6, ROUGH_PRISMARINE());
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 4, 0, 0, 4, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 4, 0, 7, 4, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 4, 0, 6, 4, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 4, 7, 6, 4, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 4, 1, 2, 4, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 4, 2, 1, 4, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 4, 1, 5, 4, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 4, 2, 6, 4, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 4, 5, 2, 4, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 4, 5, 1, 4, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 4, 5, 5, 4, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 4, 5, 6, 4, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         RoomDefinition* oceanmonumentpieces$roomdefinition1 = roomDefinition;

         for(int i = 1; i <= 5; i += 4) {
            int j = 0;
            if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceSouth]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 2, i, j, 2, i + 2, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 5, i, j, 5, i + 2, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, i + 2, j, 4, i + 2, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, i, j, 7, i + 2, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, i + 1, j, 7, i + 1, j, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            }

            j = 7;
            if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceNorth]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 2, i, j, 2, i + 2, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 5, i, j, 5, i + 2, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, i + 2, j, 4, i + 2, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, i, j, 7, i + 2, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, i + 1, j, 7, i + 1, j, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            }

            int k = 0;
            if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceWest]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i, 2, k, i + 2, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i, 5, k, i + 2, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i + 2, 3, k, i + 2, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i, 0, k, i + 2, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i + 1, 0, k, i + 1, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            }

            k = 7;
            if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceEast]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i, 2, k, i + 2, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i, 5, k, i + 2, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i + 2, 3, k, i + 2, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i, 0, k, i + 2, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, k, i + 1, 0, k, i + 1, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            }

            oceanmonumentpieces$roomdefinition1 = oceanmonumentpieces$roomdefinition;
         }

         return true;
      }
   };

class DoubleYZRoom : public Piece {
public:
      DoubleYZRoom(int p_i50655_1_, RoomDefinition* p_i50655_2_) : Piece(1, p_i50655_1_, p_i50655_2_, 1, 2, 2) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         RoomDefinition* oceanmonumentpieces$roomdefinition = roomDefinition->connections[FaceNorth];
         RoomDefinition* oceanmonumentpieces$roomdefinition1 = roomDefinition;
         RoomDefinition* oceanmonumentpieces$roomdefinition2 = oceanmonumentpieces$roomdefinition->connections[FaceUp];
         RoomDefinition* oceanmonumentpieces$roomdefinition3 = oceanmonumentpieces$roomdefinition1->connections[FaceUp];
         if (roomDefinition->index / 25 > 0) {
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 8, oceanmonumentpieces$roomdefinition->hasOpening[FaceDown]);
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 0, oceanmonumentpieces$roomdefinition1->hasOpening[FaceDown]);
         }

         if (oceanmonumentpieces$roomdefinition3->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 8, 1, 6, 8, 7, ROUGH_PRISMARINE());
         }

         if (oceanmonumentpieces$roomdefinition2->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 8, 8, 6, 8, 14, ROUGH_PRISMARINE());
         }

         for(int i = 1; i <= 7; ++i) {
            BlockId blockstate = BRICKS_PRISMARINE();
            if (i == 2 || i == 6) {
               blockstate = ROUGH_PRISMARINE();
            }

            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, i, 0, 0, i, 15, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, i, 0, 7, i, 15, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, i, 0, 6, i, 0, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, i, 15, 6, i, 15, blockstate, blockstate, false);
         }

         for(int j = 1; j <= 7; ++j) {
            BlockId blockstate1 = DARK_PRISMARINE();
            if (j == 2 || j == 6) {
               blockstate1 = SEA_LANTERN();
            }

            fillWithBlocks(worldIn, structureBoundingBoxIn, 3, j, 7, 4, j, 8, blockstate1, blockstate1, false);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 2, 0);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 7, 1, 3, 7, 2, 4);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 1, 3, 0, 2, 4);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 15, 4, 2, 15);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 1, 11, 0, 2, 12);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 7, 1, 11, 7, 2, 12);
         }

         if (oceanmonumentpieces$roomdefinition3->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 5, 0, 4, 6, 0);
         }

         if (oceanmonumentpieces$roomdefinition3->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 7, 5, 3, 7, 6, 4);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 4, 2, 6, 4, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 2, 6, 3, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 5, 6, 3, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         }

         if (oceanmonumentpieces$roomdefinition3->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 5, 3, 0, 6, 4);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 4, 2, 2, 4, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 2, 1, 3, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 5, 1, 3, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         }

         if (oceanmonumentpieces$roomdefinition2->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 5, 15, 4, 6, 15);
         }

         if (oceanmonumentpieces$roomdefinition2->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 5, 11, 0, 6, 12);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 4, 10, 2, 4, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 10, 1, 3, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 13, 1, 3, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         }

         if (oceanmonumentpieces$roomdefinition2->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 7, 5, 11, 7, 6, 12);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 4, 10, 6, 4, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 10, 6, 3, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 13, 6, 3, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         }

         return true;
      }
   };

class DoubleZRoom : public Piece {
public:
      DoubleZRoom(int p_i50653_1_, RoomDefinition* p_i50653_2_) : Piece(1, p_i50653_1_, p_i50653_2_, 1, 1, 2) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         RoomDefinition* oceanmonumentpieces$roomdefinition = roomDefinition->connections[FaceNorth];
         RoomDefinition* oceanmonumentpieces$roomdefinition1 = roomDefinition;
         if (roomDefinition->index / 25 > 0) {
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 8, oceanmonumentpieces$roomdefinition->hasOpening[FaceDown]);
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 0, oceanmonumentpieces$roomdefinition1->hasOpening[FaceDown]);
         }

         if (oceanmonumentpieces$roomdefinition1->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 4, 1, 6, 4, 7, ROUGH_PRISMARINE());
         }

         if (oceanmonumentpieces$roomdefinition->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 4, 8, 6, 4, 14, ROUGH_PRISMARINE());
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 0, 0, 3, 15, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 3, 0, 7, 3, 15, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 0, 7, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 15, 6, 3, 15, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 0, 0, 2, 15, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 2, 0, 7, 2, 15, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 0, 7, 2, 0, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 15, 6, 2, 15, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 0, 0, 1, 15, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 0, 7, 1, 15, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 0, 7, 1, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 15, 6, 1, 15, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 1, 1, 1, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 1, 6, 1, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 1, 1, 3, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 3, 1, 6, 3, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 13, 1, 1, 14, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 13, 6, 1, 14, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 13, 1, 3, 14, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 3, 13, 6, 3, 14, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 1, 6, 2, 3, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 6, 5, 3, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 1, 9, 2, 3, 9, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 9, 5, 3, 9, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 2, 6, 4, 2, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 2, 9, 4, 2, 9, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 2, 7, 2, 2, 8, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 2, 7, 5, 2, 8, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         setBlockState(worldIn, SEA_LANTERN(), 2, 2, 5, structureBoundingBoxIn);
         setBlockState(worldIn, SEA_LANTERN(), 5, 2, 5, structureBoundingBoxIn);
         setBlockState(worldIn, SEA_LANTERN(), 2, 2, 10, structureBoundingBoxIn);
         setBlockState(worldIn, SEA_LANTERN(), 5, 2, 10, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 2, 3, 5, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 5, 3, 5, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 2, 3, 10, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 5, 3, 10, structureBoundingBoxIn);
         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 2, 0);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 7, 1, 3, 7, 2, 4);
         }

         if (oceanmonumentpieces$roomdefinition1->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 1, 3, 0, 2, 4);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 15, 4, 2, 15);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 1, 11, 0, 2, 12);
         }

         if (oceanmonumentpieces$roomdefinition->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 7, 1, 11, 7, 2, 12);
         }

         return true;
      }
   };

class EntryRoom : public Piece {
public:
      EntryRoom(int p_i45592_1_, RoomDefinition* p_i45592_2_) : Piece(1, p_i45592_1_, p_i45592_2_, 1, 1, 1) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 0, 2, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 3, 0, 7, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 0, 1, 2, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 2, 0, 7, 2, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 0, 0, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 0, 7, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 7, 7, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 0, 2, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 0, 6, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         if (roomDefinition->hasOpening[FaceNorth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 7, 4, 2, 7);
         }

         if (roomDefinition->hasOpening[FaceWest]) {
            makeOpening(worldIn, structureBoundingBoxIn, 0, 1, 3, 1, 2, 4);
         }

         if (roomDefinition->hasOpening[FaceEast]) {
            makeOpening(worldIn, structureBoundingBoxIn, 6, 1, 3, 7, 2, 4);
         }

         return true;
      }
   };

class MonumentCoreRoom : public Piece {
public:
      MonumentCoreRoom(int p_i50663_1_, RoomDefinition* p_i50663_2_) : Piece(1, p_i50663_1_, p_i50663_2_, 2, 2, 2) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 8, 0, 14, 8, 14, ROUGH_PRISMARINE());
         int i = 7;
         BlockId blockstate = BRICKS_PRISMARINE();
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 7, 0, 0, 7, 15, blockstate, blockstate, false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 15, 7, 0, 15, 7, 15, blockstate, blockstate, false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 7, 0, 15, 7, 0, blockstate, blockstate, false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 7, 15, 14, 7, 15, blockstate, blockstate, false);

         for(int k = 1; k <= 6; ++k) {
            blockstate = BRICKS_PRISMARINE();
            if (k == 2 || k == 6) {
               blockstate = ROUGH_PRISMARINE();
            }

            for(int j = 0; j <= 15; j += 15) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, j, k, 0, j, k, 1, blockstate, blockstate, false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, j, k, 6, j, k, 9, blockstate, blockstate, false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, j, k, 14, j, k, 15, blockstate, blockstate, false);
            }

            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, k, 0, 1, k, 0, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, k, 0, 9, k, 0, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 14, k, 0, 14, k, 0, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, k, 15, 14, k, 15, blockstate, blockstate, false);
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 3, 6, 9, 6, 9, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 4, 7, 8, 5, 8, kOm0(), kOm0(), false);

         for(int l = 3; l <= 6; l += 3) {
            for(int i1 = 6; i1 <= 9; i1 += 3) {
               setBlockState(worldIn, SEA_LANTERN(), i1, l, 6, structureBoundingBoxIn);
               setBlockState(worldIn, SEA_LANTERN(), i1, l, 9, structureBoundingBoxIn);
            }
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 6, 5, 2, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 9, 5, 2, 9, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 1, 6, 10, 2, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 1, 9, 10, 2, 9, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 5, 6, 2, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 1, 5, 9, 2, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 10, 6, 2, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 1, 10, 9, 2, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 2, 5, 5, 6, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 2, 10, 5, 6, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 2, 5, 10, 6, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 2, 10, 10, 6, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 7, 1, 5, 7, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 7, 1, 10, 7, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 7, 9, 5, 7, 14, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 7, 9, 10, 7, 14, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 7, 5, 6, 7, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 7, 10, 6, 7, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 7, 5, 14, 7, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 7, 10, 14, 7, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 1, 2, 2, 1, 3, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 2, 3, 1, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 13, 1, 2, 13, 1, 3, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 12, 1, 2, 12, 1, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 1, 12, 2, 1, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 13, 3, 1, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 13, 1, 12, 13, 1, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 12, 1, 13, 12, 1, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         return true;
      }
   };

class Penthouse : public Piece {
public:
      Penthouse(int p_i45591_1_, const BoundingBox& p_i45591_2_) : Piece(1, p_i45591_1_, p_i45591_2_) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, -1, 2, 11, -1, 11, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, -1, 0, 1, -1, 11, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 12, -1, 0, 13, -1, 11, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, -1, 0, 11, -1, 1, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, -1, 12, 11, -1, 13, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 0, 0, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 13, 0, 0, 13, 0, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 0, 0, 12, 0, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 0, 13, 12, 0, 13, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);

         for(int i = 2; i <= 11; i += 3) {
            setBlockState(worldIn, SEA_LANTERN(), 0, 0, i, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 13, 0, i, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), i, 0, 0, structureBoundingBoxIn);
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 0, 3, 4, 0, 9, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 0, 3, 11, 0, 9, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 0, 9, 9, 0, 11, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 5, 0, 8, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 8, 0, 8, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 10, 0, 10, structureBoundingBoxIn);
         setBlockState(worldIn, BRICKS_PRISMARINE(), 3, 0, 10, structureBoundingBoxIn);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 0, 3, 3, 0, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 0, 3, 10, 0, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 0, 10, 7, 0, 10, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         int l = 3;

         for(int j = 0; j < 2; ++j) {
            for(int k = 2; k <= 8; k += 3) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, l, 0, k, l, 2, k, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            l = 10;
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 0, 10, 5, 2, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 8, 0, 10, 8, 2, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 6, -1, 7, 7, -1, 8, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         makeOpening(worldIn, structureBoundingBoxIn, 6, -1, 3, 7, -1, 4);
         spawnElder(worldIn, structureBoundingBoxIn, 6, 1, 6);
         return true;
      }
   };

class SimpleRoom : public Piece {
public:
      int mainDesign;

      SimpleRoom(int p_i45587_1_, RoomDefinition* p_i45587_2_, JavaRandom& p_i45587_3_) : Piece(1, p_i45587_1_, p_i45587_2_, 1, 1, 1) {
         mainDesign = p_i45587_3_.nextInt(3);
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         if (roomDefinition->index / 25 > 0) {
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 0, roomDefinition->hasOpening[FaceDown]);
         }

         if (roomDefinition->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 4, 1, 6, 4, 6, ROUGH_PRISMARINE());
         }

         bool flag = mainDesign != 0 && randomIn.nextBoolean() && !roomDefinition->hasOpening[FaceDown] && !roomDefinition->hasOpening[FaceUp] && roomDefinition->countOpenings() > 1;
         if (mainDesign == 0) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 0, 2, 1, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 0, 2, 3, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 0, 0, 2, 2, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 0, 2, 2, 0, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            setBlockState(worldIn, SEA_LANTERN(), 1, 2, 1, structureBoundingBoxIn);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 0, 7, 1, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 3, 0, 7, 3, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 2, 0, 7, 2, 2, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 2, 0, 6, 2, 0, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            setBlockState(worldIn, SEA_LANTERN(), 6, 2, 1, structureBoundingBoxIn);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 5, 2, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 5, 2, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 5, 0, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 7, 2, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            setBlockState(worldIn, SEA_LANTERN(), 1, 2, 6, structureBoundingBoxIn);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 5, 7, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 3, 5, 7, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 2, 5, 7, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 2, 7, 6, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            setBlockState(worldIn, SEA_LANTERN(), 6, 2, 6, structureBoundingBoxIn);
            if (roomDefinition->hasOpening[FaceSouth]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 3, 0, 4, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 3, 0, 4, 3, 1, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 2, 0, 4, 2, 0, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 1, 1, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            if (roomDefinition->hasOpening[FaceNorth]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 3, 7, 4, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 3, 6, 4, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 2, 7, 4, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 6, 4, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            if (roomDefinition->hasOpening[FaceWest]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 3, 0, 3, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 3, 1, 3, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 3, 0, 2, 4, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 3, 1, 1, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            if (roomDefinition->hasOpening[FaceEast]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 3, 3, 7, 3, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 3, 3, 7, 3, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 2, 3, 7, 2, 4, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 3, 7, 1, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }
         } else if (mainDesign == 1) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 1, 2, 2, 3, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 2, 1, 5, 2, 3, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 5, 5, 3, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 2, 5, 3, 2, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            setBlockState(worldIn, SEA_LANTERN(), 2, 2, 2, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 2, 2, 5, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 5, 2, 5, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 5, 2, 2, structureBoundingBoxIn);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 0, 1, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 1, 0, 3, 1, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 7, 1, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 6, 0, 3, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 7, 7, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 6, 7, 3, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, 0, 7, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 1, 7, 3, 1, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            setBlockState(worldIn, ROUGH_PRISMARINE(), 1, 2, 0, structureBoundingBoxIn);
            setBlockState(worldIn, ROUGH_PRISMARINE(), 0, 2, 1, structureBoundingBoxIn);
            setBlockState(worldIn, ROUGH_PRISMARINE(), 1, 2, 7, structureBoundingBoxIn);
            setBlockState(worldIn, ROUGH_PRISMARINE(), 0, 2, 6, structureBoundingBoxIn);
            setBlockState(worldIn, ROUGH_PRISMARINE(), 6, 2, 7, structureBoundingBoxIn);
            setBlockState(worldIn, ROUGH_PRISMARINE(), 7, 2, 6, structureBoundingBoxIn);
            setBlockState(worldIn, ROUGH_PRISMARINE(), 6, 2, 0, structureBoundingBoxIn);
            setBlockState(worldIn, ROUGH_PRISMARINE(), 7, 2, 1, structureBoundingBoxIn);
            if (!roomDefinition->hasOpening[FaceSouth]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 0, 6, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 0, 6, 2, 0, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 0, 6, 1, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            if (!roomDefinition->hasOpening[FaceNorth]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 7, 6, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 7, 6, 2, 7, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 7, 6, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            if (!roomDefinition->hasOpening[FaceWest]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 1, 0, 3, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 1, 0, 2, 6, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 1, 0, 1, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            if (!roomDefinition->hasOpening[FaceEast]) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 3, 1, 7, 3, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 2, 1, 7, 2, 6, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 1, 7, 1, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }
         } else if (mainDesign == 2) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 0, 0, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 0, 7, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 0, 6, 1, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 7, 6, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 0, 0, 2, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 2, 0, 7, 2, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 0, 6, 2, 0, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 7, 6, 2, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 0, 0, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 3, 0, 7, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 0, 6, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 7, 6, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 3, 0, 2, 4, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 3, 7, 2, 4, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 2, 0, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 7, 4, 2, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            if (roomDefinition->hasOpening[FaceSouth]) {
               makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 2, 0);
            }

            if (roomDefinition->hasOpening[FaceNorth]) {
               makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 7, 4, 2, 7);
            }

            if (roomDefinition->hasOpening[FaceWest]) {
               makeOpening(worldIn, structureBoundingBoxIn, 0, 1, 3, 0, 2, 4);
            }

            if (roomDefinition->hasOpening[FaceEast]) {
               makeOpening(worldIn, structureBoundingBoxIn, 7, 1, 3, 7, 2, 4);
            }
         }

         if (flag) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 3, 4, 1, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 2, 3, 4, 2, 4, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 3, 3, 4, 3, 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         }

         return true;
      }
   };

class SimpleTopRoom : public Piece {
public:
      SimpleTopRoom(int p_i50644_1_, RoomDefinition* p_i50644_2_) : Piece(1, p_i50644_1_, p_i50644_2_, 1, 1, 1) {
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         if (roomDefinition->index / 25 > 0) {
            generateDefaultFloor(worldIn, structureBoundingBoxIn, 0, 0, roomDefinition->hasOpening[FaceDown]);
         }

         if (roomDefinition->connections[FaceUp] == nullptr) {
            generateBoxOnFillOnly(worldIn, structureBoundingBoxIn, 1, 4, 1, 6, 4, 6, ROUGH_PRISMARINE());
         }

         for(int i = 1; i <= 6; ++i) {
            for(int j = 1; j <= 6; ++j) {
               if (randomIn.nextInt(3) != 0) {
                  int k = 2 + (randomIn.nextInt(4) == 0 ? 0 : 1);
                  BlockId blockstate = kOm6();
                  fillWithBlocks(worldIn, structureBoundingBoxIn, i, k, j, i, 3, j, blockstate, blockstate, false);
               }
            }
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 0, 0, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 0, 7, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 0, 6, 1, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 7, 6, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 2, 0, 0, 2, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 2, 0, 7, 2, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 0, 6, 2, 0, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 2, 7, 6, 2, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 0, 0, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 3, 0, 7, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 0, 6, 3, 0, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 7, 6, 3, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 3, 0, 2, 4, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 3, 7, 2, 4, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 2, 0, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 7, 4, 2, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
         if (roomDefinition->hasOpening[FaceSouth]) {
            makeOpening(worldIn, structureBoundingBoxIn, 3, 1, 0, 4, 2, 0);
         }

         return true;
      }
   };

class WingRoom : public Piece {
public:
      int mainDesign;

      WingRoom(int p_i45585_1_, const BoundingBox& p_i45585_2_, int p_i45585_3_) : Piece(1, p_i45585_1_, p_i45585_2_) {
         mainDesign = p_i45585_3_ & 1;
      }


      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         if (mainDesign == 0) {
            for(int i = 0; i < 4; ++i) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 10 - i, 3 - i, 20 - i, 12 + i, 3 - i, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 0, 6, 15, 0, 16, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 0, 6, 6, 3, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 16, 0, 6, 16, 3, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 7, 7, 1, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 15, 1, 7, 15, 1, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 1, 6, 9, 3, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 13, 1, 6, 15, 3, 6, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 8, 1, 7, 9, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 13, 1, 7, 14, 1, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 0, 5, 13, 0, 5, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 0, 7, 12, 0, 7, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 8, 0, 10, 8, 0, 12, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 14, 0, 10, 14, 0, 12, DARK_PRISMARINE(), DARK_PRISMARINE(), false);

            for(int i1 = 18; i1 >= 7; i1 -= 3) {
               setBlockState(worldIn, SEA_LANTERN(), 6, 3, i1, structureBoundingBoxIn);
               setBlockState(worldIn, SEA_LANTERN(), 16, 3, i1, structureBoundingBoxIn);
            }

            setBlockState(worldIn, SEA_LANTERN(), 10, 0, 10, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 12, 0, 10, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 10, 0, 12, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 12, 0, 12, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 8, 3, 6, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 14, 3, 6, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 4, 2, 4, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 4, 1, 4, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 4, 0, 4, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 18, 2, 4, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 18, 1, 4, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 18, 0, 4, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 4, 2, 18, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 4, 1, 18, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 4, 0, 18, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 18, 2, 18, structureBoundingBoxIn);
            setBlockState(worldIn, SEA_LANTERN(), 18, 1, 18, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 18, 0, 18, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 9, 7, 20, structureBoundingBoxIn);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 13, 7, 20, structureBoundingBoxIn);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 0, 21, 7, 4, 21, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 15, 0, 21, 16, 4, 21, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            spawnElder(worldIn, structureBoundingBoxIn, 11, 2, 16);
         } else if (mainDesign == 1) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 3, 18, 13, 3, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 0, 18, 9, 2, 18, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 13, 0, 18, 13, 2, 18, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            int j1 = 9;
            int j = 20;
            int k = 5;

            for(int l = 0; l < 2; ++l) {
               setBlockState(worldIn, BRICKS_PRISMARINE(), j1, 6, 20, structureBoundingBoxIn);
               setBlockState(worldIn, SEA_LANTERN(), j1, 5, 20, structureBoundingBoxIn);
               setBlockState(worldIn, BRICKS_PRISMARINE(), j1, 4, 20, structureBoundingBoxIn);
               j1 = 13;
            }

            fillWithBlocks(worldIn, structureBoundingBoxIn, 7, 3, 7, 15, 3, 14, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            j1 = 10;

            for(int k1 = 0; k1 < 2; ++k1) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, j1, 0, 10, j1, 6, 10, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, j1, 0, 12, j1, 6, 12, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               setBlockState(worldIn, SEA_LANTERN(), j1, 0, 10, structureBoundingBoxIn);
               setBlockState(worldIn, SEA_LANTERN(), j1, 0, 12, structureBoundingBoxIn);
               setBlockState(worldIn, SEA_LANTERN(), j1, 4, 10, structureBoundingBoxIn);
               setBlockState(worldIn, SEA_LANTERN(), j1, 4, 12, structureBoundingBoxIn);
               j1 = 12;
            }

            j1 = 8;

            for(int l1 = 0; l1 < 2; ++l1) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, j1, 0, 7, j1, 2, 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, j1, 0, 14, j1, 2, 14, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               j1 = 14;
            }

            fillWithBlocks(worldIn, structureBoundingBoxIn, 8, 3, 8, 8, 3, 13, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 14, 3, 8, 14, 3, 13, DARK_PRISMARINE(), DARK_PRISMARINE(), false);
            spawnElder(worldIn, structureBoundingBoxIn, 11, 5, 13);
         }

         return true;
      }
   };


// ---- IMonumentRoomFitHelper implementations
bool fitsX(RoomDefinition* d) { return d->hasOpening[FaceEast] && !d->connections[FaceEast]->claimed; }
Piece* createX(int dir, RoomDefinition* d) { d->claimed = true; d->connections[FaceEast]->claimed = true; return new DoubleXRoom(dir, d); }
bool fitsXY(RoomDefinition* d) {
    if (d->hasOpening[FaceEast] && !d->connections[FaceEast]->claimed && d->hasOpening[FaceUp] && !d->connections[FaceUp]->claimed) {
        RoomDefinition* e = d->connections[FaceEast];
        return e->hasOpening[FaceUp] && !e->connections[FaceUp]->claimed;
    }
    return false;
}
Piece* createXY(int dir, RoomDefinition* d) {
    d->claimed = true;
    d->connections[FaceEast]->claimed = true;
    d->connections[FaceUp]->claimed = true;
    d->connections[FaceEast]->connections[FaceUp]->claimed = true;
    return new DoubleXYRoom(dir, d);
}
bool fitsY(RoomDefinition* d) { return d->hasOpening[FaceUp] && !d->connections[FaceUp]->claimed; }
Piece* createY(int dir, RoomDefinition* d) { d->claimed = true; d->connections[FaceUp]->claimed = true; return new DoubleYRoom(dir, d); }
bool fitsYZ(RoomDefinition* d) {
    if (d->hasOpening[FaceNorth] && !d->connections[FaceNorth]->claimed && d->hasOpening[FaceUp] && !d->connections[FaceUp]->claimed) {
        RoomDefinition* n = d->connections[FaceNorth];
        return n->hasOpening[FaceUp] && !n->connections[FaceUp]->claimed;
    }
    return false;
}
Piece* createYZ(int dir, RoomDefinition* d) {
    d->claimed = true;
    d->connections[FaceNorth]->claimed = true;
    d->connections[FaceUp]->claimed = true;
    d->connections[FaceNorth]->connections[FaceUp]->claimed = true;
    return new DoubleYZRoom(dir, d);
}
bool fitsZ(RoomDefinition* d) { return d->hasOpening[FaceNorth] && !d->connections[FaceNorth]->claimed; }
Piece* createZ(int dir, RoomDefinition* d) {
    RoomDefinition* r = d;
    if (!d->hasOpening[FaceNorth] || d->connections[FaceNorth]->claimed) r = d->connections[FaceSouth];
    r->claimed = true;
    r->connections[FaceNorth]->claimed = true;
    return new DoubleZRoom(dir, r);
}
bool fitsSimpleTop(RoomDefinition* d) {
    return !d->hasOpening[FaceWest] && !d->hasOpening[FaceEast] && !d->hasOpening[FaceNorth] && !d->hasOpening[FaceSouth] && !d->hasOpening[FaceUp];
}

class MonumentBuilding : public Piece {
public:
      RoomDefinition* sourceRoom = nullptr;
      RoomDefinition* coreRoom = nullptr;
      std::vector<std::unique_ptr<RoomDefinition>> rooms_;
      std::vector<std::unique_ptr<Piece>> childPieces;

      void add(Piece* p) { childPieces.emplace_back(p); }

      MonumentBuilding(JavaRandom& rand, int x, int z, int facing) : Piece(0) {
         setCoordBaseMode(facing);
         const int direction = facing;
         box = BoundingBox{x, 39, z, x + 58 - 1, 61, z + 58 - 1};
         std::vector<RoomDefinition*> list = generateRoomGraph(rand);
         sourceRoom->claimed = true;
         add(new EntryRoom(direction, sourceRoom));
         add(new MonumentCoreRoom(direction, coreRoom));
         for (RoomDefinition* def : list) {
            if (def->claimed || def->isSpecial()) continue;
            // the fit helpers in order: XYDouble, YZDouble, ZDouble, XDouble, YDouble, SimpleTop, Simple
            if (fitsXY(def)) add(createXY(direction, def));
            else if (fitsYZ(def)) add(createYZ(direction, def));
            else if (fitsZ(def)) add(createZ(direction, def));
            else if (fitsX(def)) add(createX(direction, def));
            else if (fitsY(def)) add(createY(direction, def));
            else if (fitsSimpleTop(def)) { def->claimed = true; add(new SimpleTopRoom(direction, def)); }
            else { def->claimed = true; add(new SimpleRoom(direction, def, rand)); }
         }
         const int j = box.minY, k = getXWithOffset(9, 22), l = getZWithOffset(9, 22);
         for (auto& p : childPieces) p->box.offset(k, j, l);
         const BoundingBox b1 = BoundingBox::proper(getXWithOffset(1, 1), getYWithOffset(1), getZWithOffset(1, 1), getXWithOffset(23, 21), getYWithOffset(8), getZWithOffset(23, 21));
         const BoundingBox b2 = BoundingBox::proper(getXWithOffset(34, 1), getYWithOffset(1), getZWithOffset(34, 1), getXWithOffset(56, 21), getYWithOffset(8), getZWithOffset(56, 21));
         const BoundingBox b0 = BoundingBox::proper(getXWithOffset(22, 22), getYWithOffset(13), getZWithOffset(22, 22), getXWithOffset(35, 35), getYWithOffset(17), getZWithOffset(35, 35));
         int i = rand.nextInt();
         add(new WingRoom(direction, b1, i++));
         add(new WingRoom(direction, b2, i++));
         add(new Penthouse(direction, b0));
      }

      void offset(int x, int y, int z) override {
         Piece::offset(x, y, z);
         for (auto& p : childPieces) p->offset(x, y, z);
      }

      std::vector<RoomDefinition*> generateRoomGraph(JavaRandom& rand) {
         RoomDefinition* grid[75] = {};
         auto make = [&](int idx) { rooms_.push_back(std::make_unique<RoomDefinition>(idx)); grid[idx] = rooms_.back().get(); };
         for (int i = 0; i < 5; ++i) for (int j = 0; j < 4; ++j) make(getRoomIndex(i, 0, j));
         for (int i = 0; i < 5; ++i) for (int j = 0; j < 4; ++j) make(getRoomIndex(i, 1, j));
         for (int i = 1; i < 4; ++i) for (int j = 0; j < 2; ++j) make(getRoomIndex(i, 2, j));
         sourceRoom = grid[GRIDROOM_SOURCE_INDEX];
         for (int x = 0; x < 5; ++x)
            for (int z = 0; z < 5; ++z)
               for (int y = 0; y < 3; ++y) {
                  const int idx = getRoomIndex(x, y, z);
                  if (!grid[idx]) continue;
                  for (int d = 0; d < 6; ++d) {  // Direction.values()
                     const int i1 = x + kFaceDx[d], j1 = y + kFaceDy[d], k1 = z + kFaceDz[d];
                     if (i1 < 0 || i1 >= 5 || k1 < 0 || k1 >= 5 || j1 < 0 || j1 >= 3) continue;
                     const int l1 = getRoomIndex(i1, j1, k1);
                     if (!grid[l1]) continue;
                     if (k1 == z) grid[idx]->setConnection(d, grid[l1]);
                     else grid[idx]->setConnection(d ^ 1, grid[l1]);
                  }
               }
         rooms_.push_back(std::make_unique<RoomDefinition>(1003));
         RoomDefinition* top = rooms_.back().get();
         rooms_.push_back(std::make_unique<RoomDefinition>(1001));
         RoomDefinition* left = rooms_.back().get();
         rooms_.push_back(std::make_unique<RoomDefinition>(1002));
         RoomDefinition* right = rooms_.back().get();
         grid[GRIDROOM_TOP_CONNECT_INDEX]->setConnection(FaceUp, top);
         grid[GRIDROOM_LEFTWING_CONNECT_INDEX]->setConnection(FaceSouth, left);
         grid[GRIDROOM_RIGHTWING_CONNECT_INDEX]->setConnection(FaceSouth, right);
         top->claimed = left->claimed = right->claimed = true;
         sourceRoom->isSource = true;
         coreRoom = grid[getRoomIndex(rand.nextInt(4), 0, 2)];
         coreRoom->claimed = true;
         coreRoom->connections[FaceEast]->claimed = true;
         coreRoom->connections[FaceNorth]->claimed = true;
         coreRoom->connections[FaceEast]->connections[FaceNorth]->claimed = true;
         coreRoom->connections[FaceUp]->claimed = true;
         coreRoom->connections[FaceEast]->connections[FaceUp]->claimed = true;
         coreRoom->connections[FaceNorth]->connections[FaceUp]->claimed = true;
         coreRoom->connections[FaceEast]->connections[FaceNorth]->connections[FaceUp]->claimed = true;
         std::vector<RoomDefinition*> list;
         for (RoomDefinition* r : grid)
            if (r) { r->updateOpenings(); list.push_back(r); }
         top->updateOpenings();
         for (int i = static_cast<int>(list.size()); i > 1; --i) std::swap(list[i - 1], list[rand.nextInt(i)]);  // Collections.shuffle
         int scan = 1;
         for (RoomDefinition* r : list) {
            int j5 = 0, k5 = 0;
            while (j5 < 2 && k5 < 5) {
               ++k5;
               const int l5 = rand.nextInt(6);
               if (!r->hasOpening[l5]) continue;
               const int i6 = l5 ^ 1;
               r->hasOpening[l5] = false;
               r->connections[l5]->hasOpening[i6] = false;
               if (r->findSource(scan++) && r->connections[l5]->findSource(scan++)) ++j5;
               else { r->hasOpening[l5] = true; r->connections[l5]->hasOpening[i6] = true; }
            }
         }
         list.push_back(top);
         list.push_back(left);
         list.push_back(right);
         return list;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         int i = std::max(kSeaLevel, 64) - box.minY;
         makeOpening(worldIn, structureBoundingBoxIn, 0, 0, 0, 58, i, 58);
         generateWing(false, 0, worldIn, randomIn, structureBoundingBoxIn);
         generateWing(true, 33, worldIn, randomIn, structureBoundingBoxIn);
         generateEntranceArchs(worldIn, randomIn, structureBoundingBoxIn);
         generateEntranceWall(worldIn, randomIn, structureBoundingBoxIn);
         generateRoofPiece(worldIn, randomIn, structureBoundingBoxIn);
         generateLowerWall(worldIn, randomIn, structureBoundingBoxIn);
         generateMiddleWall(worldIn, randomIn, structureBoundingBoxIn);
         generateUpperWall(worldIn, randomIn, structureBoundingBoxIn);

         for(int j = 0; j < 7; ++j) {
            int k = 0;

            while(k < 7) {
               if (k == 0 && j == 3) {
                  k = 6;
               }

               int l = j * 9;
               int i1 = k * 9;

               for(int j1 = 0; j1 < 4; ++j1) {
                  for(int k1 = 0; k1 < 4; ++k1) {
                     setBlockState(worldIn, BRICKS_PRISMARINE(), l + j1, 0, i1 + k1, structureBoundingBoxIn);
                     replaceAirAndLiquidDownwards(worldIn, BRICKS_PRISMARINE(), l + j1, -1, i1 + k1, structureBoundingBoxIn);
                  }
               }

               if (j != 0 && j != 6) {
                  k += 6;
               } else {
                  ++k;
               }
            }
         }

         for(int l1 = 0; l1 < 5; ++l1) {
            makeOpening(worldIn, structureBoundingBoxIn, -1 - l1, 0 + l1 * 2, -1 - l1, -1 - l1, 23, 58 + l1);
            makeOpening(worldIn, structureBoundingBoxIn, 58 + l1, 0 + l1 * 2, -1 - l1, 58 + l1, 23, 58 + l1);
            makeOpening(worldIn, structureBoundingBoxIn, 0 - l1, 0 + l1 * 2, -1 - l1, 57 + l1, 23, -1 - l1);
            makeOpening(worldIn, structureBoundingBoxIn, 0 - l1, 0 + l1 * 2, 58 + l1, 57 + l1, 23, 58 + l1);
         }

         for (auto& piece : childPieces)
            if (piece->box.intersects(structureBoundingBoxIn)) piece->addComponentParts(worldIn, randomIn, structureBoundingBoxIn, p_74875_4_);

         return true;
      }

      void generateWing(bool p_175840_1_, int p_175840_2_, World& worldIn, JavaRandom& p_175840_4_, const BoundingBox& p_175840_5_) {
         int i = 24;
         if (doesChunkIntersect(p_175840_5_, p_175840_2_, 0, p_175840_2_ + 23, 20)) {
            fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 0, 0, 0, p_175840_2_ + 24, 0, 20, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175840_5_, p_175840_2_ + 0, 1, 0, p_175840_2_ + 24, 10, 20);

            for(int j = 0; j < 4; ++j) {
               fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + j, j + 1, j, p_175840_2_ + j, j + 1, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + j + 7, j + 5, j + 7, p_175840_2_ + j + 7, j + 5, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 17 - j, j + 5, j + 7, p_175840_2_ + 17 - j, j + 5, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 24 - j, j + 1, j, p_175840_2_ + 24 - j, j + 1, 20, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + j + 1, j + 1, j, p_175840_2_ + 23 - j, j + 1, j, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + j + 8, j + 5, j + 7, p_175840_2_ + 16 - j, j + 5, j + 7, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 4, 4, 4, p_175840_2_ + 6, 4, 20, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 7, 4, 4, p_175840_2_ + 17, 4, 6, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 18, 4, 4, p_175840_2_ + 20, 4, 20, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 11, 8, 11, p_175840_2_ + 13, 8, 20, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            setBlockState(worldIn, DOT_DECO_DATA(), p_175840_2_ + 12, 9, 12, p_175840_5_);
            setBlockState(worldIn, DOT_DECO_DATA(), p_175840_2_ + 12, 9, 15, p_175840_5_);
            setBlockState(worldIn, DOT_DECO_DATA(), p_175840_2_ + 12, 9, 18, p_175840_5_);
            int j1 = p_175840_2_ + (p_175840_1_ ? 19 : 5);
            int k = p_175840_2_ + (p_175840_1_ ? 5 : 19);

            for(int l = 20; l >= 5; l -= 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), j1, 5, l, p_175840_5_);
            }

            for(int k1 = 19; k1 >= 7; k1 -= 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), k, 5, k1, p_175840_5_);
            }

            for(int l1 = 0; l1 < 4; ++l1) {
               int i1 = p_175840_1_ ? p_175840_2_ + 24 - (17 - l1 * 3) : p_175840_2_ + 17 - l1 * 3;
               setBlockState(worldIn, DOT_DECO_DATA(), i1, 5, 5, p_175840_5_);
            }

            setBlockState(worldIn, DOT_DECO_DATA(), k, 5, 5, p_175840_5_);
            fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 11, 1, 12, p_175840_2_ + 13, 7, 12, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175840_5_, p_175840_2_ + 12, 1, 11, p_175840_2_ + 12, 7, 13, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         }

      }

      void generateEntranceArchs(World& worldIn, JavaRandom& p_175839_2_, const BoundingBox& p_175839_3_) {
         if (doesChunkIntersect(p_175839_3_, 22, 5, 35, 17)) {
            makeOpening(worldIn, p_175839_3_, 25, 0, 0, 32, 8, 20);

            for(int i = 0; i < 4; ++i) {
               fillWithBlocks(worldIn, p_175839_3_, 24, 2, 5 + i * 4, 24, 4, 5 + i * 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175839_3_, 22, 4, 5 + i * 4, 23, 4, 5 + i * 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               setBlockState(worldIn, BRICKS_PRISMARINE(), 25, 5, 5 + i * 4, p_175839_3_);
               setBlockState(worldIn, BRICKS_PRISMARINE(), 26, 6, 5 + i * 4, p_175839_3_);
               setBlockState(worldIn, SEA_LANTERN(), 26, 5, 5 + i * 4, p_175839_3_);
               fillWithBlocks(worldIn, p_175839_3_, 33, 2, 5 + i * 4, 33, 4, 5 + i * 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175839_3_, 34, 4, 5 + i * 4, 35, 4, 5 + i * 4, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               setBlockState(worldIn, BRICKS_PRISMARINE(), 32, 5, 5 + i * 4, p_175839_3_);
               setBlockState(worldIn, BRICKS_PRISMARINE(), 31, 6, 5 + i * 4, p_175839_3_);
               setBlockState(worldIn, SEA_LANTERN(), 31, 5, 5 + i * 4, p_175839_3_);
               fillWithBlocks(worldIn, p_175839_3_, 27, 6, 5 + i * 4, 30, 6, 5 + i * 4, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            }
         }

      }

      void generateEntranceWall(World& worldIn, JavaRandom& p_175837_2_, const BoundingBox& p_175837_3_) {
         if (doesChunkIntersect(p_175837_3_, 15, 20, 42, 21)) {
            fillWithBlocks(worldIn, p_175837_3_, 15, 0, 21, 42, 0, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175837_3_, 26, 1, 21, 31, 3, 21);
            fillWithBlocks(worldIn, p_175837_3_, 21, 12, 21, 36, 12, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 17, 11, 21, 40, 11, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 16, 10, 21, 41, 10, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 15, 7, 21, 42, 9, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 16, 6, 21, 41, 6, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 17, 5, 21, 40, 5, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 21, 4, 21, 36, 4, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 22, 3, 21, 26, 3, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 31, 3, 21, 35, 3, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 23, 2, 21, 25, 2, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 32, 2, 21, 34, 2, 21, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175837_3_, 28, 4, 20, 29, 4, 21, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 27, 3, 21, p_175837_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 30, 3, 21, p_175837_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 26, 2, 21, p_175837_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 31, 2, 21, p_175837_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 25, 1, 21, p_175837_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 32, 1, 21, p_175837_3_);

            for(int i = 0; i < 7; ++i) {
               setBlockState(worldIn, DARK_PRISMARINE(), 28 - i, 6 + i, 21, p_175837_3_);
               setBlockState(worldIn, DARK_PRISMARINE(), 29 + i, 6 + i, 21, p_175837_3_);
            }

            for(int j = 0; j < 4; ++j) {
               setBlockState(worldIn, DARK_PRISMARINE(), 28 - j, 9 + j, 21, p_175837_3_);
               setBlockState(worldIn, DARK_PRISMARINE(), 29 + j, 9 + j, 21, p_175837_3_);
            }

            setBlockState(worldIn, DARK_PRISMARINE(), 28, 12, 21, p_175837_3_);
            setBlockState(worldIn, DARK_PRISMARINE(), 29, 12, 21, p_175837_3_);

            for(int k = 0; k < 3; ++k) {
               setBlockState(worldIn, DARK_PRISMARINE(), 22 - k * 2, 8, 21, p_175837_3_);
               setBlockState(worldIn, DARK_PRISMARINE(), 22 - k * 2, 9, 21, p_175837_3_);
               setBlockState(worldIn, DARK_PRISMARINE(), 35 + k * 2, 8, 21, p_175837_3_);
               setBlockState(worldIn, DARK_PRISMARINE(), 35 + k * 2, 9, 21, p_175837_3_);
            }

            makeOpening(worldIn, p_175837_3_, 15, 13, 21, 42, 15, 21);
            makeOpening(worldIn, p_175837_3_, 15, 1, 21, 15, 6, 21);
            makeOpening(worldIn, p_175837_3_, 16, 1, 21, 16, 5, 21);
            makeOpening(worldIn, p_175837_3_, 17, 1, 21, 20, 4, 21);
            makeOpening(worldIn, p_175837_3_, 21, 1, 21, 21, 3, 21);
            makeOpening(worldIn, p_175837_3_, 22, 1, 21, 22, 2, 21);
            makeOpening(worldIn, p_175837_3_, 23, 1, 21, 24, 1, 21);
            makeOpening(worldIn, p_175837_3_, 42, 1, 21, 42, 6, 21);
            makeOpening(worldIn, p_175837_3_, 41, 1, 21, 41, 5, 21);
            makeOpening(worldIn, p_175837_3_, 37, 1, 21, 40, 4, 21);
            makeOpening(worldIn, p_175837_3_, 36, 1, 21, 36, 3, 21);
            makeOpening(worldIn, p_175837_3_, 33, 1, 21, 34, 1, 21);
            makeOpening(worldIn, p_175837_3_, 35, 1, 21, 35, 2, 21);
         }

      }

      void generateRoofPiece(World& worldIn, JavaRandom& p_175841_2_, const BoundingBox& p_175841_3_) {
         if (doesChunkIntersect(p_175841_3_, 21, 21, 36, 36)) {
            fillWithBlocks(worldIn, p_175841_3_, 21, 0, 22, 36, 0, 36, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175841_3_, 21, 1, 22, 36, 23, 36);

            for(int i = 0; i < 4; ++i) {
               fillWithBlocks(worldIn, p_175841_3_, 21 + i, 13 + i, 21 + i, 36 - i, 13 + i, 21 + i, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175841_3_, 21 + i, 13 + i, 36 - i, 36 - i, 13 + i, 36 - i, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175841_3_, 21 + i, 13 + i, 22 + i, 21 + i, 13 + i, 35 - i, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
               fillWithBlocks(worldIn, p_175841_3_, 36 - i, 13 + i, 22 + i, 36 - i, 13 + i, 35 - i, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            fillWithBlocks(worldIn, p_175841_3_, 25, 16, 25, 32, 16, 32, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175841_3_, 25, 17, 25, 25, 19, 25, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175841_3_, 32, 17, 25, 32, 19, 25, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175841_3_, 25, 17, 32, 25, 19, 32, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175841_3_, 32, 17, 32, 32, 19, 32, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 26, 20, 26, p_175841_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 27, 21, 27, p_175841_3_);
            setBlockState(worldIn, SEA_LANTERN(), 27, 20, 27, p_175841_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 26, 20, 31, p_175841_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 27, 21, 30, p_175841_3_);
            setBlockState(worldIn, SEA_LANTERN(), 27, 20, 30, p_175841_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 31, 20, 31, p_175841_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 30, 21, 30, p_175841_3_);
            setBlockState(worldIn, SEA_LANTERN(), 30, 20, 30, p_175841_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 31, 20, 26, p_175841_3_);
            setBlockState(worldIn, BRICKS_PRISMARINE(), 30, 21, 27, p_175841_3_);
            setBlockState(worldIn, SEA_LANTERN(), 30, 20, 27, p_175841_3_);
            fillWithBlocks(worldIn, p_175841_3_, 28, 21, 27, 29, 21, 27, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175841_3_, 27, 21, 28, 27, 21, 29, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175841_3_, 28, 21, 30, 29, 21, 30, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175841_3_, 30, 21, 28, 30, 21, 29, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         }

      }

      void generateLowerWall(World& worldIn, JavaRandom& p_175835_2_, const BoundingBox& p_175835_3_) {
         if (doesChunkIntersect(p_175835_3_, 0, 21, 6, 58)) {
            fillWithBlocks(worldIn, p_175835_3_, 0, 0, 21, 6, 0, 57, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175835_3_, 0, 1, 21, 6, 7, 57);
            fillWithBlocks(worldIn, p_175835_3_, 4, 4, 21, 6, 4, 53, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);

            for(int i = 0; i < 4; ++i) {
               fillWithBlocks(worldIn, p_175835_3_, i, i + 1, 21, i, i + 1, 57 - i, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            for(int j = 23; j < 53; j += 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), 5, 5, j, p_175835_3_);
            }

            setBlockState(worldIn, DOT_DECO_DATA(), 5, 5, 52, p_175835_3_);

            for(int k = 0; k < 4; ++k) {
               fillWithBlocks(worldIn, p_175835_3_, k, k + 1, 21, k, k + 1, 57 - k, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            fillWithBlocks(worldIn, p_175835_3_, 4, 1, 52, 6, 3, 52, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175835_3_, 5, 1, 51, 5, 3, 53, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         }

         if (doesChunkIntersect(p_175835_3_, 51, 21, 58, 58)) {
            fillWithBlocks(worldIn, p_175835_3_, 51, 0, 21, 57, 0, 57, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175835_3_, 51, 1, 21, 57, 7, 57);
            fillWithBlocks(worldIn, p_175835_3_, 51, 4, 21, 53, 4, 53, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);

            for(int l = 0; l < 4; ++l) {
               fillWithBlocks(worldIn, p_175835_3_, 57 - l, l + 1, 21, 57 - l, l + 1, 57 - l, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            for(int i1 = 23; i1 < 53; i1 += 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), 52, 5, i1, p_175835_3_);
            }

            setBlockState(worldIn, DOT_DECO_DATA(), 52, 5, 52, p_175835_3_);
            fillWithBlocks(worldIn, p_175835_3_, 51, 1, 52, 53, 3, 52, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175835_3_, 52, 1, 51, 52, 3, 53, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         }

         if (doesChunkIntersect(p_175835_3_, 0, 51, 57, 57)) {
            fillWithBlocks(worldIn, p_175835_3_, 7, 0, 51, 50, 0, 57, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175835_3_, 7, 1, 51, 50, 10, 57);

            for(int j1 = 0; j1 < 4; ++j1) {
               fillWithBlocks(worldIn, p_175835_3_, j1 + 1, j1 + 1, 57 - j1, 56 - j1, j1 + 1, 57 - j1, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }
         }

      }

      void generateMiddleWall(World& worldIn, JavaRandom& p_175842_2_, const BoundingBox& p_175842_3_) {
         if (doesChunkIntersect(p_175842_3_, 7, 21, 13, 50)) {
            fillWithBlocks(worldIn, p_175842_3_, 7, 0, 21, 13, 0, 50, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175842_3_, 7, 1, 21, 13, 10, 50);
            fillWithBlocks(worldIn, p_175842_3_, 11, 8, 21, 13, 8, 53, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);

            for(int i = 0; i < 4; ++i) {
               fillWithBlocks(worldIn, p_175842_3_, i + 7, i + 5, 21, i + 7, i + 5, 54, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            for(int j = 21; j <= 45; j += 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), 12, 9, j, p_175842_3_);
            }
         }

         if (doesChunkIntersect(p_175842_3_, 44, 21, 50, 54)) {
            fillWithBlocks(worldIn, p_175842_3_, 44, 0, 21, 50, 0, 50, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175842_3_, 44, 1, 21, 50, 10, 50);
            fillWithBlocks(worldIn, p_175842_3_, 44, 8, 21, 46, 8, 53, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);

            for(int k = 0; k < 4; ++k) {
               fillWithBlocks(worldIn, p_175842_3_, 50 - k, k + 5, 21, 50 - k, k + 5, 54, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            for(int l = 21; l <= 45; l += 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), 45, 9, l, p_175842_3_);
            }
         }

         if (doesChunkIntersect(p_175842_3_, 8, 44, 49, 54)) {
            fillWithBlocks(worldIn, p_175842_3_, 14, 0, 44, 43, 0, 50, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175842_3_, 14, 1, 44, 43, 10, 50);

            for(int i1 = 12; i1 <= 45; i1 += 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), i1, 9, 45, p_175842_3_);
               setBlockState(worldIn, DOT_DECO_DATA(), i1, 9, 52, p_175842_3_);
               if (i1 == 12 || i1 == 18 || i1 == 24 || i1 == 33 || i1 == 39 || i1 == 45) {
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 9, 47, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 9, 50, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 10, 45, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 10, 46, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 10, 51, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 10, 52, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 11, 47, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 11, 50, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 12, 48, p_175842_3_);
                  setBlockState(worldIn, DOT_DECO_DATA(), i1, 12, 49, p_175842_3_);
               }
            }

            for(int j1 = 0; j1 < 3; ++j1) {
               fillWithBlocks(worldIn, p_175842_3_, 8 + j1, 5 + j1, 54, 49 - j1, 5 + j1, 54, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            }

            fillWithBlocks(worldIn, p_175842_3_, 11, 8, 54, 46, 8, 54, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175842_3_, 14, 8, 44, 43, 8, 53, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
         }

      }

      void generateUpperWall(World& worldIn, JavaRandom& p_175838_2_, const BoundingBox& p_175838_3_) {
         if (doesChunkIntersect(p_175838_3_, 14, 21, 20, 43)) {
            fillWithBlocks(worldIn, p_175838_3_, 14, 0, 21, 20, 0, 43, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175838_3_, 14, 1, 22, 20, 14, 43);
            fillWithBlocks(worldIn, p_175838_3_, 18, 12, 22, 20, 12, 39, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175838_3_, 18, 12, 21, 20, 12, 21, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);

            for(int i = 0; i < 4; ++i) {
               fillWithBlocks(worldIn, p_175838_3_, i + 14, i + 9, 21, i + 14, i + 9, 43 - i, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            for(int j = 23; j <= 39; j += 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), 19, 13, j, p_175838_3_);
            }
         }

         if (doesChunkIntersect(p_175838_3_, 37, 21, 43, 43)) {
            fillWithBlocks(worldIn, p_175838_3_, 37, 0, 21, 43, 0, 43, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175838_3_, 37, 1, 22, 43, 14, 43);
            fillWithBlocks(worldIn, p_175838_3_, 37, 12, 22, 39, 12, 39, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            fillWithBlocks(worldIn, p_175838_3_, 37, 12, 21, 39, 12, 21, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);

            for(int k = 0; k < 4; ++k) {
               fillWithBlocks(worldIn, p_175838_3_, 43 - k, k + 9, 21, 43 - k, k + 9, 43 - k, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            for(int l = 23; l <= 39; l += 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), 38, 13, l, p_175838_3_);
            }
         }

         if (doesChunkIntersect(p_175838_3_, 15, 37, 42, 43)) {
            fillWithBlocks(worldIn, p_175838_3_, 21, 0, 37, 36, 0, 43, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);
            makeOpening(worldIn, p_175838_3_, 21, 1, 37, 36, 14, 43);
            fillWithBlocks(worldIn, p_175838_3_, 21, 12, 37, 36, 12, 39, ROUGH_PRISMARINE(), ROUGH_PRISMARINE(), false);

            for(int i1 = 0; i1 < 4; ++i1) {
               fillWithBlocks(worldIn, p_175838_3_, 15 + i1, i1 + 9, 43 - i1, 42 - i1, i1 + 9, 43 - i1, BRICKS_PRISMARINE(), BRICKS_PRISMARINE(), false);
            }

            for(int j1 = 21; j1 <= 36; j1 += 3) {
               setBlockState(worldIn, DOT_DECO_DATA(), j1, 13, 38, p_175838_3_);
            }
         }

      }
   };
}  // namespace

void buildOceanMonument(int cx, int cz, JavaRandom& rand, PieceList& out) {
    const int x = cx * 16 - 29, z = cz * 16 - 29;
    static const int dirs[4] = {FaceNorth, FaceEast, FaceSouth, FaceWest};
    const int facing = dirs[rand.nextInt(4)];
    out.emplace_back(new MonumentBuilding(rand, x, z, facing));
}

}  // namespace mc::gen
