// Port of StrongholdPieces / StrongholdStructure. The piece classes were translated from the Java with
// tools/port_java.py and fixed up by hand; the generation core (piece weights, door choice) is hand-written.
#include <cmath>
#include <optional>
#include <vector>

#include "world/World.hpp"
#include "world/gen/Structures.hpp"

#pragma clang diagnostic ignored "-Wunused-variable"  // translated code keeps vanilla's unused locals

namespace mc::gen {

namespace {

const StructState kSh0("stone_bricks");
const StructState kSh1("stone_brick_slab");
const StructState kSh2("smooth_stone_slab");
const StructState kSh3("smooth_stone_slab[type=double]");
const StructState kSh4("wall_torch[facing=south]");
const StructState kSh5("cobweb");
const StructState kSh6("oak_planks");
const StructState kSh7("wall_torch[facing=east]");
const StructState kSh8("wall_torch[facing=west]");
const StructState kSh9("bookshelf");
const StructState kSh10("oak_fence[east=true,west=true]");
const StructState kSh11("oak_fence[north=true,south=true]");
const StructState kSh12("oak_fence[east=true,north=true]");
const StructState kSh13("oak_fence[east=true,south=true]");
const StructState kSh14("oak_fence[north=true,west=true]");
const StructState kSh15("oak_fence[south=true,west=true]");
const StructState kSh16("ladder[facing=south]");
const StructState kSh17("oak_fence[east=true]");
const StructState kSh18("oak_fence[west=true]");
const StructState kSh19("torch");
const StructState kSh20("lava");
const StructState kSh21("iron_bars[north=true,south=true]");
const StructState kSh22("iron_bars[east=true,west=true]");
const StructState kSh23("stone_brick_stairs[facing=north]");
const StructState kSh24("end_portal_frame[facing=north]");
const StructState kSh25("end_portal_frame[facing=south]");
const StructState kSh26("end_portal_frame[facing=east]");
const StructState kSh27("end_portal_frame[facing=west]");
const StructState kSh28("end_portal");
const StructState kSh29("spawner");
const StructState kSh30("iron_bars[east=true,north=true,south=true]");
const StructState kSh31("iron_door[facing=west]");
const StructState kSh32("iron_door[facing=west,half=upper]");
const StructState kSh33("wall_torch[facing=north]");
const StructState kSh34("water");
const StructState kSh35("cobblestone");
const StructState kSh36("ladder[facing=west]");
const StructState kSh37("cobblestone_stairs[facing=south]");
const StructState kSh38("cracked_stone_bricks");
const StructState kSh39("mossy_stone_bricks");
const StructState kSh40("infested_stone_bricks");
const StructState kSh41("oak_door");
const StructState kSh42("oak_door[half=upper]");
const StructState kSh43("iron_bars[west=true]");
const StructState kSh44("iron_bars[east=true]");
const StructState kSh45("iron_door");
const StructState kSh46("iron_door[half=upper]");
const StructState kSh47("stone_button[facing=north]");
const StructState kSh48("stone_button[facing=south]");

// states produced with .with(...) at runtime
const StructState kShFenceAll("oak_fence[east=true,north=true,south=true,west=true]");
const StructState kShFenceEN("oak_fence[east=true,north=true]");
const StructState kShFenceES("oak_fence[east=true,south=true]");
const StructState kShFenceWN("oak_fence[north=true,west=true]");
const StructState kShFenceWS("oak_fence[south=true,west=true]");
const StructState kShFrameNEye("end_portal_frame[eye=true,facing=north]");
const StructState kShFrameSEye("end_portal_frame[eye=true,facing=south]");
const StructState kShFrameEEye("end_portal_frame[eye=true,facing=east]");
const StructState kShFrameWEye("end_portal_frame[eye=true,facing=west]");

BlockId withEye(BlockId frame, bool eye) {
    if (!eye) return frame;
    const StateDesc& d = stateDesc(frame);
    StateProps p = d.props;
    p["eye"] = "true";
    const BlockId out = blockState(d.name, p);
    return out == BlockId::Air ? frame : out;
}

enum class Door { OPENING, WOOD_DOOR, GRATES, IRON_DOOR };
enum class Kind { None, Straight, Prison, LeftTurn, RightTurn, RoomCrossing, StairsStraight, Stairs, Crossing, ChestCorridor, Library, PortalRoom };

// StrongholdPieces.Stones
BlockId strongholdStones(JavaRandom& rand, int, int, int, bool wall) {
    if (!wall) return BlockId::Air;
    const float f = rand.nextFloat();
    if (f < 0.2f) return kSh38();
    if (f < 0.5f) return kSh39();
    if (f < 0.55f) return kSh40();
    return kSh0();
}

class Stairs2;
class PortalRoom;
struct PieceWeight;
StructurePiece* generateAndAddPiece(Stairs2* start, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int type);
Stairs2* asStart(StructurePiece* p);
void setPortalRoom(StructurePiece* start, PortalRoom* room);
Kind g_strongComponentType = Kind::None;

class Stronghold : public StructurePiece {
public:
      Door entryDoor = Door::OPENING;

      explicit Stronghold(int type) { componentType = type; }



      void placeDoor(World& worldIn, JavaRandom& p_74990_2_, const BoundingBox& p_74990_3_, Door p_74990_4_, int p_74990_5_, int p_74990_6_, int p_74990_7_) {
         switch(p_74990_4_) {
         case Door::OPENING:
            fillWithBlocks(worldIn, p_74990_3_, p_74990_5_, p_74990_6_, p_74990_7_, p_74990_5_ + 3 - 1, p_74990_6_ + 3 - 1, p_74990_7_, BlockId::Air, BlockId::Air, false);
            break;
         case Door::WOOD_DOOR:
            setBlockState(worldIn, kSh0(), p_74990_5_, p_74990_6_, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_ + 1, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_ + 2, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_ + 2, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_ + 2, p_74990_6_, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh41(), p_74990_5_ + 1, p_74990_6_, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh42(), p_74990_5_ + 1, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            break;
         case Door::GRATES:
            setBlockState(worldIn, BlockId::Air, p_74990_5_ + 1, p_74990_6_, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, BlockId::Air, p_74990_5_ + 1, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh43(), p_74990_5_, p_74990_6_, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh43(), p_74990_5_, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh22(), p_74990_5_, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh22(), p_74990_5_ + 1, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh22(), p_74990_5_ + 2, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh44(), p_74990_5_ + 2, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh44(), p_74990_5_ + 2, p_74990_6_, p_74990_7_, p_74990_3_);
            break;
         case Door::IRON_DOOR:
            setBlockState(worldIn, kSh0(), p_74990_5_, p_74990_6_, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_ + 1, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_ + 2, p_74990_6_ + 2, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_ + 2, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh0(), p_74990_5_ + 2, p_74990_6_, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh45(), p_74990_5_ + 1, p_74990_6_, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh46(), p_74990_5_ + 1, p_74990_6_ + 1, p_74990_7_, p_74990_3_);
            setBlockState(worldIn, kSh47(), p_74990_5_ + 2, p_74990_6_ + 1, p_74990_7_ + 1, p_74990_3_);
            setBlockState(worldIn, kSh48(), p_74990_5_ + 2, p_74990_6_ + 1, p_74990_7_ - 1, p_74990_3_);
         }

      }

      Door getRandomDoor(JavaRandom& p_74988_1_) {
         int i = p_74988_1_.nextInt(5);
         switch(i) {
         case 0:
         case 1:
         default:
            return Door::OPENING;
         case 2:
            return Door::WOOD_DOOR;
         case 3:
            return Door::GRATES;
         case 4:
            return Door::IRON_DOOR;
         }
      }

      StructurePiece* getNextComponentNormal(Stairs2* p_74986_1_, PieceList& p_74986_2_, JavaRandom& p_74986_3_, int p_74986_4_, int p_74986_5_) {
         int direction = coordBaseMode();
         if (direction >= 0) {
            switch(direction) {
            case FaceNorth:
               return generateAndAddPiece(p_74986_1_, p_74986_2_, p_74986_3_, box.minX + p_74986_4_, box.minY + p_74986_5_, box.minZ - 1, direction, componentType);
            case FaceSouth:
               return generateAndAddPiece(p_74986_1_, p_74986_2_, p_74986_3_, box.minX + p_74986_4_, box.minY + p_74986_5_, box.maxZ + 1, direction, componentType);
            case FaceWest:
               return generateAndAddPiece(p_74986_1_, p_74986_2_, p_74986_3_, box.minX - 1, box.minY + p_74986_5_, box.minZ + p_74986_4_, direction, componentType);
            case FaceEast:
               return generateAndAddPiece(p_74986_1_, p_74986_2_, p_74986_3_, box.maxX + 1, box.minY + p_74986_5_, box.minZ + p_74986_4_, direction, componentType);
            }
         }

         return nullptr;
      }

      StructurePiece* getNextComponentX(Stairs2* p_74989_1_, PieceList& p_74989_2_, JavaRandom& p_74989_3_, int p_74989_4_, int p_74989_5_) {
         int direction = coordBaseMode();
         if (direction >= 0) {
            switch(direction) {
            case FaceNorth:
               return generateAndAddPiece(p_74989_1_, p_74989_2_, p_74989_3_, box.minX - 1, box.minY + p_74989_4_, box.minZ + p_74989_5_, FaceWest, componentType);
            case FaceSouth:
               return generateAndAddPiece(p_74989_1_, p_74989_2_, p_74989_3_, box.minX - 1, box.minY + p_74989_4_, box.minZ + p_74989_5_, FaceWest, componentType);
            case FaceWest:
               return generateAndAddPiece(p_74989_1_, p_74989_2_, p_74989_3_, box.minX + p_74989_5_, box.minY + p_74989_4_, box.minZ - 1, FaceNorth, componentType);
            case FaceEast:
               return generateAndAddPiece(p_74989_1_, p_74989_2_, p_74989_3_, box.minX + p_74989_5_, box.minY + p_74989_4_, box.minZ - 1, FaceNorth, componentType);
            }
         }

         return nullptr;
      }

      StructurePiece* getNextComponentZ(Stairs2* p_74987_1_, PieceList& p_74987_2_, JavaRandom& p_74987_3_, int p_74987_4_, int p_74987_5_) {
         int direction = coordBaseMode();
         if (direction >= 0) {
            switch(direction) {
            case FaceNorth:
               return generateAndAddPiece(p_74987_1_, p_74987_2_, p_74987_3_, box.maxX + 1, box.minY + p_74987_4_, box.minZ + p_74987_5_, FaceEast, componentType);
            case FaceSouth:
               return generateAndAddPiece(p_74987_1_, p_74987_2_, p_74987_3_, box.maxX + 1, box.minY + p_74987_4_, box.minZ + p_74987_5_, FaceEast, componentType);
            case FaceWest:
               return generateAndAddPiece(p_74987_1_, p_74987_2_, p_74987_3_, box.minX + p_74987_5_, box.minY + p_74987_4_, box.maxZ + 1, FaceSouth, componentType);
            case FaceEast:
               return generateAndAddPiece(p_74987_1_, p_74987_2_, p_74987_3_, box.minX + p_74987_5_, box.minY + p_74987_4_, box.maxZ + 1, FaceSouth, componentType);
            }
         }

         return nullptr;
      }

      static bool canStrongholdGoDeeper(const BoundingBox& p_74991_0_) {
         return p_74991_0_.minY > 10;
      }
   };

class Turn : public Stronghold {
public:
      explicit Turn(int type) : Stronghold(type) {}

   };

class ChestCorridor : public Stronghold {
public:
      bool hasMadeChest = false;

      ChestCorridor(int p_i45582_1_, JavaRandom& p_i45582_2_, const BoundingBox& p_i45582_3_, int p_i45582_4_) : Stronghold(p_i45582_1_) {
         setCoordBaseMode(p_i45582_4_);
         entryDoor = getRandomDoor(p_i45582_2_);
         box = p_i45582_3_;
      }



      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         getNextComponentNormal(asStart(componentIn), listIn, rand, 1, 1);
      }

      static ChestCorridor* createPiece(PieceList& p_175868_0_, JavaRandom& p_175868_1_, int p_175868_2_, int p_175868_3_, int p_175868_4_, int p_175868_5_, int p_175868_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175868_2_, p_175868_3_, p_175868_4_, -1, -1, 0, 5, 5, 7, p_175868_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175868_0_, mutableboundingbox) == nullptr ? new ChestCorridor(p_175868_6_, p_175868_1_, mutableboundingbox, p_175868_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 4, 4, 6, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 1, 1, 0);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, Door::OPENING, 1, 1, 6);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, 2, 3, 1, 4, kSh0(), kSh0(), false);
         setBlockState(worldIn, kSh1(), 3, 1, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh1(), 3, 1, 5, structureBoundingBoxIn);
         setBlockState(worldIn, kSh1(), 3, 2, 2, structureBoundingBoxIn);
         setBlockState(worldIn, kSh1(), 3, 2, 4, structureBoundingBoxIn);

         for(int i = 2; i <= 4; ++i) {
            setBlockState(worldIn, kSh1(), 2, 1, i, structureBoundingBoxIn);
         }

         if (!hasMadeChest && structureBoundingBoxIn.contains(BlockPos{getXWithOffset(3, 3), getYWithOffset(2), getZWithOffset(3, 3)})) {
            hasMadeChest = true;
            generateChest(worldIn, structureBoundingBoxIn, randomIn, 3, 2, 3);
         }

         return true;
      }
   };

class Corridor : public Stronghold {
public:
      int steps;

      Corridor(int p_i50137_1_, const BoundingBox& p_i50137_2_, int p_i50137_3_) : Stronghold(p_i50137_1_) {
         setCoordBaseMode(p_i50137_3_);
         box = p_i50137_2_;
         steps = p_i50137_3_ != FaceNorth && p_i50137_3_ != FaceSouth ? p_i50137_2_.xSize() : p_i50137_2_.zSize();
      }



      static std::optional<BoundingBox> findPieceBox(PieceList& p_175869_0_, JavaRandom& p_175869_1_, int p_175869_2_, int p_175869_3_, int p_175869_4_, int p_175869_5_) {
         int i = 3;
         BoundingBox mutableboundingbox = componentBox(p_175869_2_, p_175869_3_, p_175869_4_, -1, -1, 0, 5, 5, 4, p_175869_5_);
         StructurePiece* structurepiece = findIntersecting(p_175869_0_, mutableboundingbox);
         if (structurepiece == nullptr) {
            return std::nullopt;
         } else {
            if (structurepiece->box.minY == mutableboundingbox.minY) {
               for(int j = 3; j >= 1; --j) {
                  mutableboundingbox = componentBox(p_175869_2_, p_175869_3_, p_175869_4_, -1, -1, 0, 5, 5, j - 1, p_175869_5_);
                  if (!structurepiece->box.intersects(mutableboundingbox)) {
                     return componentBox(p_175869_2_, p_175869_3_, p_175869_4_, -1, -1, 0, 5, 5, j, p_175869_5_);
                  }
               }
            }

            return std::nullopt;
         }
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         for(int i = 0; i < steps; ++i) {
            setBlockState(worldIn, kSh0(), 0, 0, i, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 1, 0, i, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 2, 0, i, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 3, 0, i, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 4, 0, i, structureBoundingBoxIn);

            for(int j = 1; j <= 3; ++j) {
               setBlockState(worldIn, kSh0(), 0, j, i, structureBoundingBoxIn);
               setBlockState(worldIn, BlockId::Air, 1, j, i, structureBoundingBoxIn);
               setBlockState(worldIn, BlockId::Air, 2, j, i, structureBoundingBoxIn);
               setBlockState(worldIn, BlockId::Air, 3, j, i, structureBoundingBoxIn);
               setBlockState(worldIn, kSh0(), 4, j, i, structureBoundingBoxIn);
            }

            setBlockState(worldIn, kSh0(), 0, 4, i, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 1, 4, i, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 2, 4, i, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 3, 4, i, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 4, 4, i, structureBoundingBoxIn);
         }

         return true;
      }
   };

class Crossing : public Stronghold {
public:
      bool leftLow;
      bool leftHigh;
      bool rightLow;
      bool rightHigh;

      Crossing(int p_i45580_1_, JavaRandom& p_i45580_2_, const BoundingBox& p_i45580_3_, int p_i45580_4_) : Stronghold(p_i45580_1_) {
         setCoordBaseMode(p_i45580_4_);
         entryDoor = getRandomDoor(p_i45580_2_);
         box = p_i45580_3_;
         leftLow = p_i45580_2_.nextBoolean();
         leftHigh = p_i45580_2_.nextBoolean();
         rightLow = p_i45580_2_.nextBoolean();
         rightHigh = p_i45580_2_.nextInt(3) > 0;
      }



      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         int i = 3;
         int j = 5;
         int direction = coordBaseMode();
         if (direction == FaceWest || direction == FaceNorth) {
            i = 8 - i;
            j = 8 - j;
         }

         getNextComponentNormal(asStart(componentIn), listIn, rand, 5, 1);
         if (leftLow) {
            getNextComponentX(asStart(componentIn), listIn, rand, i, 1);
         }

         if (leftHigh) {
            getNextComponentX(asStart(componentIn), listIn, rand, j, 7);
         }

         if (rightLow) {
            getNextComponentZ(asStart(componentIn), listIn, rand, i, 1);
         }

         if (rightHigh) {
            getNextComponentZ(asStart(componentIn), listIn, rand, j, 7);
         }

      }

      static Crossing* createPiece(PieceList& p_175866_0_, JavaRandom& p_175866_1_, int p_175866_2_, int p_175866_3_, int p_175866_4_, int p_175866_5_, int p_175866_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175866_2_, p_175866_3_, p_175866_4_, -4, -3, 0, 10, 9, 11, p_175866_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175866_0_, mutableboundingbox) == nullptr ? new Crossing(p_175866_6_, p_175866_1_, mutableboundingbox, p_175866_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 9, 8, 10, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 4, 3, 0);
         if (leftLow) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, 1, 0, 5, 3, BlockId::Air, BlockId::Air, false);
         }

         if (rightLow) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 3, 1, 9, 5, 3, BlockId::Air, BlockId::Air, false);
         }

         if (leftHigh) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 5, 7, 0, 7, 9, BlockId::Air, BlockId::Air, false);
         }

         if (rightHigh) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 5, 7, 9, 7, 9, BlockId::Air, BlockId::Air, false);
         }

         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 10, 7, 3, 10, BlockId::Air, BlockId::Air, false);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 1, 2, 1, 8, 2, 6, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 4, 1, 5, 4, 4, 9, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 8, 1, 5, 8, 4, 9, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 1, 4, 7, 3, 4, 9, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 1, 3, 5, 3, 3, 6, false, randomIn, strongholdStones);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 3, 4, 3, 3, 4, kSh2(), kSh2(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 4, 6, 3, 4, 6, kSh2(), kSh2(), false);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 5, 1, 7, 7, 1, 8, false, randomIn, strongholdStones);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 1, 9, 7, 1, 9, kSh2(), kSh2(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 2, 7, 7, 2, 7, kSh2(), kSh2(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 5, 7, 4, 5, 9, kSh2(), kSh2(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 8, 5, 7, 8, 5, 9, kSh2(), kSh2(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 5, 5, 7, 7, 5, 9, kSh3(), kSh3(), false);
         setBlockState(worldIn, kSh4(), 6, 5, 6, structureBoundingBoxIn);
         return true;
      }
   };

class LeftTurn : public Turn {
public:
      LeftTurn(int p_i45579_1_, JavaRandom& p_i45579_2_, const BoundingBox& p_i45579_3_, int p_i45579_4_) : Turn(p_i45579_1_) {
         setCoordBaseMode(p_i45579_4_);
         entryDoor = getRandomDoor(p_i45579_2_);
         box = p_i45579_3_;
      }


      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         int direction = coordBaseMode();
         if (direction != FaceNorth && direction != FaceEast) {
            getNextComponentZ(asStart(componentIn), listIn, rand, 1, 1);
         } else {
            getNextComponentX(asStart(componentIn), listIn, rand, 1, 1);
         }

      }

      static LeftTurn* createPiece(PieceList& p_175867_0_, JavaRandom& p_175867_1_, int p_175867_2_, int p_175867_3_, int p_175867_4_, int p_175867_5_, int p_175867_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175867_2_, p_175867_3_, p_175867_4_, -1, -1, 0, 5, 5, 5, p_175867_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175867_0_, mutableboundingbox) == nullptr ? new LeftTurn(p_175867_6_, p_175867_1_, mutableboundingbox, p_175867_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 4, 4, 4, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 1, 1, 0);
         int direction = coordBaseMode();
         if (direction != FaceNorth && direction != FaceEast) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 1, 1, 4, 3, 3, BlockId::Air, BlockId::Air, false);
         } else {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 1, 0, 3, 3, BlockId::Air, BlockId::Air, false);
         }

         return true;
      }
   };

class Library : public Stronghold {
public:
      bool isLargeRoom;

      Library(int p_i45578_1_, JavaRandom& p_i45578_2_, const BoundingBox& p_i45578_3_, int p_i45578_4_) : Stronghold(p_i45578_1_) {
         setCoordBaseMode(p_i45578_4_);
         entryDoor = getRandomDoor(p_i45578_2_);
         box = p_i45578_3_;
         isLargeRoom = p_i45578_3_.ySize() > 6;
      }



      static Library* createPiece(PieceList& p_175864_0_, JavaRandom& p_175864_1_, int p_175864_2_, int p_175864_3_, int p_175864_4_, int p_175864_5_, int p_175864_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175864_2_, p_175864_3_, p_175864_4_, -4, -1, 0, 14, 11, 15, p_175864_5_);
         if (!canStrongholdGoDeeper(mutableboundingbox) || findIntersecting(p_175864_0_, mutableboundingbox) != nullptr) {
            mutableboundingbox = componentBox(p_175864_2_, p_175864_3_, p_175864_4_, -4, -1, 0, 14, 6, 15, p_175864_5_);
            if (!canStrongholdGoDeeper(mutableboundingbox) || findIntersecting(p_175864_0_, mutableboundingbox) != nullptr) {
               return nullptr;
            }
         }

         return new Library(p_175864_6_, p_175864_1_, mutableboundingbox, p_175864_5_);
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         int i = 11;
         if (!isLargeRoom) {
            i = 6;
         }

         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 13, i - 1, 14, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 4, 1, 0);
         generateMaybeBox(worldIn, structureBoundingBoxIn, randomIn, 0.07f, 2, 1, 1, 11, 4, 13, kSh5(), kSh5(), false, false);
         int j = 1;
         int k = 12;

         for(int l = 1; l <= 13; ++l) {
            if ((l - 1) % 4 == 0) {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, l, 1, 4, l, kSh6(), kSh6(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 12, 1, l, 12, 4, l, kSh6(), kSh6(), false);
               setBlockState(worldIn, kSh7(), 2, 3, l, structureBoundingBoxIn);
               setBlockState(worldIn, kSh8(), 11, 3, l, structureBoundingBoxIn);
               if (isLargeRoom) {
                  fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 6, l, 1, 9, l, kSh6(), kSh6(), false);
                  fillWithBlocks(worldIn, structureBoundingBoxIn, 12, 6, l, 12, 9, l, kSh6(), kSh6(), false);
               }
            } else {
               fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, l, 1, 4, l, kSh9(), kSh9(), false);
               fillWithBlocks(worldIn, structureBoundingBoxIn, 12, 1, l, 12, 4, l, kSh9(), kSh9(), false);
               if (isLargeRoom) {
                  fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 6, l, 1, 9, l, kSh9(), kSh9(), false);
                  fillWithBlocks(worldIn, structureBoundingBoxIn, 12, 6, l, 12, 9, l, kSh9(), kSh9(), false);
               }
            }
         }

         for(int l1 = 3; l1 < 12; l1 += 2) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 1, l1, 4, 3, l1, kSh9(), kSh9(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 6, 1, l1, 7, 3, l1, kSh9(), kSh9(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 1, l1, 10, 3, l1, kSh9(), kSh9(), false);
         }

         if (isLargeRoom) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 5, 1, 3, 5, 13, kSh6(), kSh6(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 5, 1, 12, 5, 13, kSh6(), kSh6(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 5, 1, 9, 5, 2, kSh6(), kSh6(), false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 5, 12, 9, 5, 13, kSh6(), kSh6(), false);
            setBlockState(worldIn, kSh6(), 9, 5, 11, structureBoundingBoxIn);
            setBlockState(worldIn, kSh6(), 8, 5, 11, structureBoundingBoxIn);
            setBlockState(worldIn, kSh6(), 9, 5, 10, structureBoundingBoxIn);
            BlockId blockstate5 = kSh10();
            BlockId blockstate = kSh11();
            fillWithBlocks(worldIn, structureBoundingBoxIn, 3, 6, 3, 3, 6, 11, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 6, 3, 10, 6, 9, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 6, 2, 9, 6, 2, blockstate5, blockstate5, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 6, 12, 7, 6, 12, blockstate5, blockstate5, false);
            setBlockState(worldIn, kSh12(), 3, 6, 2, structureBoundingBoxIn);
            setBlockState(worldIn, kSh13(), 3, 6, 12, structureBoundingBoxIn);
            setBlockState(worldIn, kSh14(), 10, 6, 2, structureBoundingBoxIn);

            for(int i1 = 0; i1 <= 2; ++i1) {
               setBlockState(worldIn, kSh15(), 8 + i1, 6, 12 - i1, structureBoundingBoxIn);
               if (i1 != 2) {
                  setBlockState(worldIn, kSh12(), 8 + i1, 6, 11 - i1, structureBoundingBoxIn);
               }
            }

            BlockId blockstate6 = kSh16();
            setBlockState(worldIn, blockstate6, 10, 1, 13, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate6, 10, 2, 13, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate6, 10, 3, 13, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate6, 10, 4, 13, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate6, 10, 5, 13, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate6, 10, 6, 13, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate6, 10, 7, 13, structureBoundingBoxIn);
            int j1 = 7;
            int k1 = 7;
            BlockId blockstate1 = kSh17();
            setBlockState(worldIn, blockstate1, 6, 9, 7, structureBoundingBoxIn);
            BlockId blockstate2 = kSh18();
            setBlockState(worldIn, blockstate2, 7, 9, 7, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate1, 6, 8, 7, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate2, 7, 8, 7, structureBoundingBoxIn);
            BlockId blockstate3 = kShFenceAll();
            setBlockState(worldIn, blockstate3, 6, 7, 7, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate3, 7, 7, 7, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate1, 5, 7, 7, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate2, 8, 7, 7, structureBoundingBoxIn);
            setBlockState(worldIn, kShFenceEN(), 6, 7, 6, structureBoundingBoxIn);
            setBlockState(worldIn, kShFenceES(), 6, 7, 8, structureBoundingBoxIn);
            setBlockState(worldIn, kShFenceWN(), 7, 7, 6, structureBoundingBoxIn);
            setBlockState(worldIn, kShFenceWS(), 7, 7, 8, structureBoundingBoxIn);
            BlockId blockstate4 = kSh19();
            setBlockState(worldIn, blockstate4, 5, 8, 7, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate4, 8, 8, 7, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate4, 6, 8, 6, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate4, 6, 8, 8, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate4, 7, 8, 6, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate4, 7, 8, 8, structureBoundingBoxIn);
         }

         generateChest(worldIn, structureBoundingBoxIn, randomIn, 3, 3, 5);
         if (isLargeRoom) {
            setBlockState(worldIn, BlockId::Air, 12, 9, 1, structureBoundingBoxIn);
            generateChest(worldIn, structureBoundingBoxIn, randomIn, 12, 8, 1);
         }

         return true;
      }
   };

class PortalRoom : public Stronghold {
public:
      bool hasSpawner = false;

      PortalRoom(int p_i50131_1_, const BoundingBox& p_i50131_2_, int p_i50131_3_) : Stronghold(p_i50131_1_) {
         setCoordBaseMode(p_i50131_3_);
         box = p_i50131_2_;
      }



      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         if (componentIn != nullptr) {
            setPortalRoom(componentIn, this);
         }

      }

      static PortalRoom* createPiece(PieceList& p_175865_0_, int p_175865_1_, int p_175865_2_, int p_175865_3_, int p_175865_4_, int p_175865_5_) {
         BoundingBox mutableboundingbox = componentBox(p_175865_1_, p_175865_2_, p_175865_3_, -4, -1, 0, 11, 8, 16, p_175865_4_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175865_0_, mutableboundingbox) == nullptr ? new PortalRoom(p_175865_5_, mutableboundingbox, p_175865_4_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 10, 7, 15, false, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, Door::GRATES, 4, 1, 0);
         int i = 6;
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 1, i, 1, 1, i, 14, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 9, i, 1, 9, i, 14, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 2, i, 1, 8, i, 2, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 2, i, 14, 8, i, 14, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 1, 1, 1, 2, 1, 4, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 8, 1, 1, 9, 1, 4, false, randomIn, strongholdStones);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 1, 1, 1, 3, kSh20(), kSh20(), false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 9, 1, 1, 9, 1, 3, kSh20(), kSh20(), false);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 3, 1, 8, 7, 1, 12, false, randomIn, strongholdStones);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 1, 9, 6, 1, 11, kSh20(), kSh20(), false);
         BlockId blockstate = kSh21();
         BlockId blockstate1 = kSh22();

         for(int j = 3; j < 14; j += 2) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 3, j, 0, 4, j, blockstate, blockstate, false);
            fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 3, j, 10, 4, j, blockstate, blockstate, false);
         }

         for(int i1 = 2; i1 < 9; i1 += 2) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, i1, 3, 15, i1, 4, 15, blockstate1, blockstate1, false);
         }

         BlockId blockstate5 = kSh23();
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 4, 1, 5, 6, 1, 7, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 4, 2, 6, 6, 2, 7, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 4, 3, 7, 6, 3, 7, false, randomIn, strongholdStones);

         for(int k = 4; k <= 6; ++k) {
            setBlockState(worldIn, blockstate5, k, 1, 4, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate5, k, 2, 5, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate5, k, 3, 6, structureBoundingBoxIn);
         }

         BlockId blockstate6 = kSh24();
         BlockId blockstate2 = kSh25();
         BlockId blockstate3 = kSh26();
         BlockId blockstate4 = kSh27();
         bool flag = true;
         bool aboolean[12];

         for(int l = 0; l < 12; ++l) {
            aboolean[l] = randomIn.nextFloat() > 0.9f;
            flag &= aboolean[l];
         }

         setBlockState(worldIn, withEye(blockstate6, aboolean[0]), 4, 3, 8, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate6, aboolean[1]), 5, 3, 8, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate6, aboolean[2]), 6, 3, 8, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate2, aboolean[3]), 4, 3, 12, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate2, aboolean[4]), 5, 3, 12, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate2, aboolean[5]), 6, 3, 12, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate3, aboolean[6]), 3, 3, 9, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate3, aboolean[7]), 3, 3, 10, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate3, aboolean[8]), 3, 3, 11, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate4, aboolean[9]), 7, 3, 9, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate4, aboolean[10]), 7, 3, 10, structureBoundingBoxIn);
         setBlockState(worldIn, withEye(blockstate4, aboolean[11]), 7, 3, 11, structureBoundingBoxIn);
         if (flag) {
            BlockId blockstate7 = kSh28();
            setBlockState(worldIn, blockstate7, 4, 3, 9, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate7, 5, 3, 9, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate7, 6, 3, 9, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate7, 4, 3, 10, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate7, 5, 3, 10, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate7, 6, 3, 10, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate7, 4, 3, 11, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate7, 5, 3, 11, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate7, 6, 3, 11, structureBoundingBoxIn);
         }

         if (!hasSpawner) {
            i = getYWithOffset(3);
            BlockPos blockpos = BlockPos{getXWithOffset(5, 6), i, getZWithOffset(5, 6)};
            if (structureBoundingBoxIn.contains(blockpos)) {
               hasSpawner = true;
               worldIn.setBlock(blockpos.x, blockpos.y, blockpos.z, kSh29());  // silverfish spawner
            }
         }

         return true;
      }
   };

class Prison : public Stronghold {
public:
      Prison(int p_i45576_1_, JavaRandom& p_i45576_2_, const BoundingBox& p_i45576_3_, int p_i45576_4_) : Stronghold(p_i45576_1_) {
         setCoordBaseMode(p_i45576_4_);
         entryDoor = getRandomDoor(p_i45576_2_);
         box = p_i45576_3_;
      }


      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         getNextComponentNormal(asStart(componentIn), listIn, rand, 1, 1);
      }

      static Prison* createPiece(PieceList& p_175860_0_, JavaRandom& p_175860_1_, int p_175860_2_, int p_175860_3_, int p_175860_4_, int p_175860_5_, int p_175860_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175860_2_, p_175860_3_, p_175860_4_, -1, -1, 0, 9, 5, 11, p_175860_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175860_0_, mutableboundingbox) == nullptr ? new Prison(p_175860_6_, p_175860_1_, mutableboundingbox, p_175860_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 8, 4, 10, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 1, 1, 0);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 1, 1, 10, 3, 3, 10, BlockId::Air, BlockId::Air, false);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 4, 1, 1, 4, 3, 1, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 4, 1, 3, 4, 3, 3, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 4, 1, 7, 4, 3, 7, false, randomIn, strongholdStones);
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 4, 1, 9, 4, 3, 9, false, randomIn, strongholdStones);

         for(int i = 1; i <= 3; ++i) {
            setBlockState(worldIn, kSh21(), 4, i, 4, structureBoundingBoxIn);
            setBlockState(worldIn, kSh30(), 4, i, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh21(), 4, i, 6, structureBoundingBoxIn);
            setBlockState(worldIn, kSh22(), 5, i, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh22(), 6, i, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh22(), 7, i, 5, structureBoundingBoxIn);
         }

         setBlockState(worldIn, kSh21(), 4, 3, 2, structureBoundingBoxIn);
         setBlockState(worldIn, kSh21(), 4, 3, 8, structureBoundingBoxIn);
         BlockId blockstate1 = kSh31();
         BlockId blockstate = kSh32();
         setBlockState(worldIn, blockstate1, 4, 1, 2, structureBoundingBoxIn);
         setBlockState(worldIn, blockstate, 4, 2, 2, structureBoundingBoxIn);
         setBlockState(worldIn, blockstate1, 4, 1, 8, structureBoundingBoxIn);
         setBlockState(worldIn, blockstate, 4, 2, 8, structureBoundingBoxIn);
         return true;
      }
   };

class RightTurn : public Turn {
public:
      RightTurn(int p_i50127_1_, JavaRandom& p_i50127_2_, const BoundingBox& p_i50127_3_, int p_i50127_4_) : Turn(p_i50127_1_) {
         setCoordBaseMode(p_i50127_4_);
         entryDoor = getRandomDoor(p_i50127_2_);
         box = p_i50127_3_;
      }


      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         int direction = coordBaseMode();
         if (direction != FaceNorth && direction != FaceEast) {
            getNextComponentX(asStart(componentIn), listIn, rand, 1, 1);
         } else {
            getNextComponentZ(asStart(componentIn), listIn, rand, 1, 1);
         }

      }

      static RightTurn* func_214824_a(PieceList& p_214824_0_, JavaRandom& p_214824_1_, int p_214824_2_, int p_214824_3_, int p_214824_4_, int p_214824_5_, int p_214824_6_) {
         BoundingBox mutableboundingbox = componentBox(p_214824_2_, p_214824_3_, p_214824_4_, -1, -1, 0, 5, 5, 5, p_214824_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_214824_0_, mutableboundingbox) == nullptr ? new RightTurn(p_214824_6_, p_214824_1_, mutableboundingbox, p_214824_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 4, 4, 4, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 1, 1, 0);
         int direction = coordBaseMode();
         if (direction != FaceNorth && direction != FaceEast) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 1, 0, 3, 3, BlockId::Air, BlockId::Air, false);
         } else {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 1, 1, 4, 3, 3, BlockId::Air, BlockId::Air, false);
         }

         return true;
      }
   };

class RoomCrossing : public Stronghold {
public:
      int roomType;

      RoomCrossing(int p_i45575_1_, JavaRandom& p_i45575_2_, const BoundingBox& p_i45575_3_, int p_i45575_4_) : Stronghold(p_i45575_1_) {
         setCoordBaseMode(p_i45575_4_);
         entryDoor = getRandomDoor(p_i45575_2_);
         box = p_i45575_3_;
         roomType = p_i45575_2_.nextInt(5);
      }



      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         getNextComponentNormal(asStart(componentIn), listIn, rand, 4, 1);
         getNextComponentX(asStart(componentIn), listIn, rand, 1, 4);
         getNextComponentZ(asStart(componentIn), listIn, rand, 1, 4);
      }

      static RoomCrossing* createPiece(PieceList& p_175859_0_, JavaRandom& p_175859_1_, int p_175859_2_, int p_175859_3_, int p_175859_4_, int p_175859_5_, int p_175859_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175859_2_, p_175859_3_, p_175859_4_, -4, -1, 0, 11, 7, 11, p_175859_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175859_0_, mutableboundingbox) == nullptr ? new RoomCrossing(p_175859_6_, p_175859_1_, mutableboundingbox, p_175859_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 10, 6, 10, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 4, 1, 0);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 1, 10, 6, 3, 10, BlockId::Air, BlockId::Air, false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 4, 0, 3, 6, BlockId::Air, BlockId::Air, false);
         fillWithBlocks(worldIn, structureBoundingBoxIn, 10, 1, 4, 10, 3, 6, BlockId::Air, BlockId::Air, false);
         switch(roomType) {
         case 0:
            setBlockState(worldIn, kSh0(), 5, 1, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 5, 2, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 5, 3, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh8(), 4, 3, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh7(), 6, 3, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh4(), 5, 3, 4, structureBoundingBoxIn);
            setBlockState(worldIn, kSh33(), 5, 3, 6, structureBoundingBoxIn);
            setBlockState(worldIn, kSh2(), 4, 1, 4, structureBoundingBoxIn);
            setBlockState(worldIn, kSh2(), 4, 1, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh2(), 4, 1, 6, structureBoundingBoxIn);
            setBlockState(worldIn, kSh2(), 6, 1, 4, structureBoundingBoxIn);
            setBlockState(worldIn, kSh2(), 6, 1, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh2(), 6, 1, 6, structureBoundingBoxIn);
            setBlockState(worldIn, kSh2(), 5, 1, 4, structureBoundingBoxIn);
            setBlockState(worldIn, kSh2(), 5, 1, 6, structureBoundingBoxIn);
            break;
         case 1:
            for(int i1 = 0; i1 < 5; ++i1) {
               setBlockState(worldIn, kSh0(), 3, 1, 3 + i1, structureBoundingBoxIn);
               setBlockState(worldIn, kSh0(), 7, 1, 3 + i1, structureBoundingBoxIn);
               setBlockState(worldIn, kSh0(), 3 + i1, 1, 3, structureBoundingBoxIn);
               setBlockState(worldIn, kSh0(), 3 + i1, 1, 7, structureBoundingBoxIn);
            }

            setBlockState(worldIn, kSh0(), 5, 1, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 5, 2, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh0(), 5, 3, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh34(), 5, 4, 5, structureBoundingBoxIn);
            break;
         case 2:
            for(int i = 1; i <= 9; ++i) {
               setBlockState(worldIn, kSh35(), 1, 3, i, structureBoundingBoxIn);
               setBlockState(worldIn, kSh35(), 9, 3, i, structureBoundingBoxIn);
            }

            for(int j = 1; j <= 9; ++j) {
               setBlockState(worldIn, kSh35(), j, 3, 1, structureBoundingBoxIn);
               setBlockState(worldIn, kSh35(), j, 3, 9, structureBoundingBoxIn);
            }

            setBlockState(worldIn, kSh35(), 5, 1, 4, structureBoundingBoxIn);
            setBlockState(worldIn, kSh35(), 5, 1, 6, structureBoundingBoxIn);
            setBlockState(worldIn, kSh35(), 5, 3, 4, structureBoundingBoxIn);
            setBlockState(worldIn, kSh35(), 5, 3, 6, structureBoundingBoxIn);
            setBlockState(worldIn, kSh35(), 4, 1, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh35(), 6, 1, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh35(), 4, 3, 5, structureBoundingBoxIn);
            setBlockState(worldIn, kSh35(), 6, 3, 5, structureBoundingBoxIn);

            for(int k = 1; k <= 3; ++k) {
               setBlockState(worldIn, kSh35(), 4, k, 4, structureBoundingBoxIn);
               setBlockState(worldIn, kSh35(), 6, k, 4, structureBoundingBoxIn);
               setBlockState(worldIn, kSh35(), 4, k, 6, structureBoundingBoxIn);
               setBlockState(worldIn, kSh35(), 6, k, 6, structureBoundingBoxIn);
            }

            setBlockState(worldIn, kSh19(), 5, 3, 5, structureBoundingBoxIn);

            for(int l = 2; l <= 8; ++l) {
               setBlockState(worldIn, kSh6(), 2, 3, l, structureBoundingBoxIn);
               setBlockState(worldIn, kSh6(), 3, 3, l, structureBoundingBoxIn);
               if (l <= 3 || l >= 7) {
                  setBlockState(worldIn, kSh6(), 4, 3, l, structureBoundingBoxIn);
                  setBlockState(worldIn, kSh6(), 5, 3, l, structureBoundingBoxIn);
                  setBlockState(worldIn, kSh6(), 6, 3, l, structureBoundingBoxIn);
               }

               setBlockState(worldIn, kSh6(), 7, 3, l, structureBoundingBoxIn);
               setBlockState(worldIn, kSh6(), 8, 3, l, structureBoundingBoxIn);
            }

            BlockId blockstate = kSh36();
            setBlockState(worldIn, blockstate, 9, 1, 3, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate, 9, 2, 3, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate, 9, 3, 3, structureBoundingBoxIn);
            generateChest(worldIn, structureBoundingBoxIn, randomIn, 3, 4, 8);
         }

         return true;
      }
   };

class Stairs : public Stronghold {
public:
      bool source = false;

      Stairs(int type, JavaRandom& rand, int x, int z) : Stronghold(type) {  // the start piece (Stairs2)
         source = true;
         static const int dirs[4] = {FaceNorth, FaceEast, FaceSouth, FaceWest};
         setCoordBaseMode(dirs[rand.nextInt(4)]);
         entryDoor = Door::OPENING;
         box = BoundingBox{x, 64, z, x + 5 - 1, 74, z + 5 - 1};
      }
      Stairs(int p_i45574_1_, JavaRandom& p_i45574_2_, const BoundingBox& p_i45574_3_, int p_i45574_4_) : Stronghold(p_i45574_1_) {
         source = false;
         setCoordBaseMode(p_i45574_4_);
         entryDoor = getRandomDoor(p_i45574_2_);
         box = p_i45574_3_;
      }




      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         if (source) {
            g_strongComponentType = Kind::Crossing;
         }

         getNextComponentNormal(asStart(componentIn), listIn, rand, 1, 1);
      }

      static Stairs* createPiece(PieceList& p_175863_0_, JavaRandom& p_175863_1_, int p_175863_2_, int p_175863_3_, int p_175863_4_, int p_175863_5_, int p_175863_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175863_2_, p_175863_3_, p_175863_4_, -1, -7, 0, 5, 11, 5, p_175863_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175863_0_, mutableboundingbox) == nullptr ? new Stairs(p_175863_6_, p_175863_1_, mutableboundingbox, p_175863_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 4, 10, 4, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 1, 7, 0);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, Door::OPENING, 1, 1, 4);
         setBlockState(worldIn, kSh0(), 2, 6, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 1, 5, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh2(), 1, 6, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 1, 5, 2, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 1, 4, 3, structureBoundingBoxIn);
         setBlockState(worldIn, kSh2(), 1, 5, 3, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 2, 4, 3, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 3, 3, 3, structureBoundingBoxIn);
         setBlockState(worldIn, kSh2(), 3, 4, 3, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 3, 3, 2, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 3, 2, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh2(), 3, 3, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 2, 2, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 1, 1, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh2(), 1, 2, 1, structureBoundingBoxIn);
         setBlockState(worldIn, kSh0(), 1, 1, 2, structureBoundingBoxIn);
         setBlockState(worldIn, kSh2(), 1, 1, 3, structureBoundingBoxIn);
         return true;
      }
   };

class Stairs2 : public Stairs {
public:
      PieceWeight* lastPlaced = nullptr;
      PortalRoom* strongholdPortalRoom = nullptr;
      std::vector<StructurePiece*> pendingChildren;
      Stairs2(JavaRandom& rand, int x, int z) : Stairs(0, rand, x, z) {}
};


class StairsStraight : public Stronghold {
public:
      StairsStraight(int p_i45572_1_, JavaRandom& p_i45572_2_, const BoundingBox& p_i45572_3_, int p_i45572_4_) : Stronghold(p_i45572_1_) {
         setCoordBaseMode(p_i45572_4_);
         entryDoor = getRandomDoor(p_i45572_2_);
         box = p_i45572_3_;
      }


      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         getNextComponentNormal(asStart(componentIn), listIn, rand, 1, 1);
      }

      static StairsStraight* createPiece(PieceList& p_175861_0_, JavaRandom& p_175861_1_, int p_175861_2_, int p_175861_3_, int p_175861_4_, int p_175861_5_, int p_175861_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175861_2_, p_175861_3_, p_175861_4_, -1, -7, 0, 5, 11, 8, p_175861_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175861_0_, mutableboundingbox) == nullptr ? new StairsStraight(p_175861_6_, p_175861_1_, mutableboundingbox, p_175861_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 4, 10, 7, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 1, 7, 0);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, Door::OPENING, 1, 1, 7);
         BlockId blockstate = kSh37();

         for(int i = 0; i < 6; ++i) {
            setBlockState(worldIn, blockstate, 1, 6 - i, 1 + i, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate, 2, 6 - i, 1 + i, structureBoundingBoxIn);
            setBlockState(worldIn, blockstate, 3, 6 - i, 1 + i, structureBoundingBoxIn);
            if (i < 5) {
               setBlockState(worldIn, kSh0(), 1, 5 - i, 1 + i, structureBoundingBoxIn);
               setBlockState(worldIn, kSh0(), 2, 5 - i, 1 + i, structureBoundingBoxIn);
               setBlockState(worldIn, kSh0(), 3, 5 - i, 1 + i, structureBoundingBoxIn);
            }
         }

         return true;
      }
   };

class Straight : public Stronghold {
public:
      bool expandsX;
      bool expandsZ;

      Straight(int p_i45573_1_, JavaRandom& p_i45573_2_, const BoundingBox& p_i45573_3_, int p_i45573_4_) : Stronghold(p_i45573_1_) {
         setCoordBaseMode(p_i45573_4_);
         entryDoor = getRandomDoor(p_i45573_2_);
         box = p_i45573_3_;
         expandsX = p_i45573_2_.nextInt(2) == 0;
         expandsZ = p_i45573_2_.nextInt(2) == 0;
      }



      void buildComponent(StructurePiece* componentIn, PieceList& listIn, JavaRandom& rand) override {
         getNextComponentNormal(asStart(componentIn), listIn, rand, 1, 1);
         if (expandsX) {
            getNextComponentX(asStart(componentIn), listIn, rand, 1, 2);
         }

         if (expandsZ) {
            getNextComponentZ(asStart(componentIn), listIn, rand, 1, 2);
         }

      }

      static Straight* createPiece(PieceList& p_175862_0_, JavaRandom& p_175862_1_, int p_175862_2_, int p_175862_3_, int p_175862_4_, int p_175862_5_, int p_175862_6_) {
         BoundingBox mutableboundingbox = componentBox(p_175862_2_, p_175862_3_, p_175862_4_, -1, -1, 0, 5, 5, 7, p_175862_5_);
         return canStrongholdGoDeeper(mutableboundingbox) && findIntersecting(p_175862_0_, mutableboundingbox) == nullptr ? new Straight(p_175862_6_, p_175862_1_, mutableboundingbox, p_175862_5_) : nullptr;
      }

      bool addComponentParts(World& worldIn, JavaRandom& randomIn, const BoundingBox& structureBoundingBoxIn, ChunkPos p_74875_4_) override {
         fillWithRandomizedBlocks(worldIn, structureBoundingBoxIn, 0, 0, 0, 4, 4, 6, true, randomIn, strongholdStones);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, entryDoor, 1, 1, 0);
         placeDoor(worldIn, randomIn, structureBoundingBoxIn, Door::OPENING, 1, 1, 6);
         BlockId blockstate = kSh7();
         BlockId blockstate1 = kSh8();
         randomlyPlaceBlock(worldIn, structureBoundingBoxIn, randomIn, 0.1f, 1, 2, 1, blockstate);
         randomlyPlaceBlock(worldIn, structureBoundingBoxIn, randomIn, 0.1f, 3, 2, 1, blockstate1);
         randomlyPlaceBlock(worldIn, structureBoundingBoxIn, randomIn, 0.1f, 1, 2, 5, blockstate);
         randomlyPlaceBlock(worldIn, structureBoundingBoxIn, randomIn, 0.1f, 3, 2, 5, blockstate1);
         if (expandsX) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 0, 1, 2, 0, 3, 4, BlockId::Air, BlockId::Air, false);
         }

         if (expandsZ) {
            fillWithBlocks(worldIn, structureBoundingBoxIn, 4, 1, 2, 4, 3, 4, BlockId::Air, BlockId::Air, false);
         }

         return true;
      }
   };

Stairs2* asStart(StructurePiece* p) { return static_cast<Stairs2*>(p); }
void setPortalRoom(StructurePiece* start, PortalRoom* room) { static_cast<Stairs2*>(start)->strongholdPortalRoom = room; }

// ---- StrongholdPieces static generation state (prepareStructurePieces / canAddStructurePieces)
struct PieceWeight {
    Kind kind;
    int pieceWeight, instancesLimit, instancesSpawned = 0;
    bool canSpawnMoreStructuresOfType(int depth) const {
        const bool base = instancesLimit == 0 || instancesSpawned < instancesLimit;
        if (kind == Kind::Library) return base && depth > 4;
        if (kind == Kind::PortalRoom) return base && depth > 5;
        return base;
    }
    bool canSpawnMoreStructures() const { return instancesLimit == 0 || instancesSpawned < instancesLimit; }
};
PieceWeight g_weights[] = {{Kind::Straight, 40, 0}, {Kind::Prison, 5, 5}, {Kind::LeftTurn, 20, 0}, {Kind::RightTurn, 20, 0}, {Kind::RoomCrossing, 10, 6},
                           {Kind::StairsStraight, 5, 5}, {Kind::Stairs, 5, 5}, {Kind::Crossing, 5, 4}, {Kind::ChestCorridor, 5, 4}, {Kind::Library, 10, 2},
                           {Kind::PortalRoom, 20, 1}};
std::vector<PieceWeight*> g_list;
int g_totalWeight = 0;

void prepareStructurePieces() {
    g_list.clear();
    for (PieceWeight& w : g_weights) {
        w.instancesSpawned = 0;
        g_list.push_back(&w);
    }
    g_strongComponentType = Kind::None;
}

bool canAddStructurePieces() {
    bool flag = false;
    g_totalWeight = 0;
    for (PieceWeight* w : g_list) {
        if (w->instancesLimit > 0 && w->instancesSpawned < w->instancesLimit) flag = true;
        g_totalWeight += w->pieceWeight;
    }
    return flag;
}

Stronghold* findAndCreatePieceFactory(Kind k, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int type) {
    switch (k) {
        case Kind::Straight: return Straight::createPiece(list, rand, x, y, z, facing, type);
        case Kind::Prison: return Prison::createPiece(list, rand, x, y, z, facing, type);
        case Kind::LeftTurn: return LeftTurn::createPiece(list, rand, x, y, z, facing, type);
        case Kind::RightTurn: return RightTurn::func_214824_a(list, rand, x, y, z, facing, type);
        case Kind::RoomCrossing: return RoomCrossing::createPiece(list, rand, x, y, z, facing, type);
        case Kind::StairsStraight: return StairsStraight::createPiece(list, rand, x, y, z, facing, type);
        case Kind::Stairs: return Stairs::createPiece(list, rand, x, y, z, facing, type);
        case Kind::Crossing: return Crossing::createPiece(list, rand, x, y, z, facing, type);
        case Kind::ChestCorridor: return ChestCorridor::createPiece(list, rand, x, y, z, facing, type);
        case Kind::Library: return Library::createPiece(list, rand, x, y, z, facing, type);
        case Kind::PortalRoom: return PortalRoom::createPiece(list, x, y, z, facing, type);
        default: return nullptr;
    }
}

Stronghold* generatePieceFromSmallDoor(Stairs2* start, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int type) {
    if (!canAddStructurePieces()) return nullptr;
    if (g_strongComponentType != Kind::None) {
        Stronghold* p = findAndCreatePieceFactory(g_strongComponentType, list, rand, x, y, z, facing, type);
        g_strongComponentType = Kind::None;
        if (p) return p;
    }
    for (int j = 0; j < 5;) {
        ++j;
        int i = rand.nextInt(g_totalWeight);
        for (size_t idx = 0; idx < g_list.size(); ++idx) {
            PieceWeight* w = g_list[idx];
            i -= w->pieceWeight;
            if (i < 0) {
                if (!w->canSpawnMoreStructuresOfType(type) || w == start->lastPlaced) break;
                Stronghold* p = findAndCreatePieceFactory(w->kind, list, rand, x, y, z, facing, type);
                if (p) {
                    ++w->instancesSpawned;
                    start->lastPlaced = w;
                    if (!w->canSpawnMoreStructures()) g_list.erase(g_list.begin() + static_cast<long>(idx));
                    return p;
                }
            }
        }
    }
    auto box = Corridor::findPieceBox(list, rand, x, y, z, facing);
    if (box && box->minY > 1) return new Corridor(type, *box, facing);
    return nullptr;
}

StructurePiece* generateAndAddPiece(Stairs2* start, PieceList& list, JavaRandom& rand, int x, int y, int z, int facing, int type) {
    if (type > 50) return nullptr;
    if (std::abs(x - start->box.minX) > 112 || std::abs(z - start->box.minZ) > 112) return nullptr;
    StructurePiece* p = generatePieceFromSmallDoor(start, list, rand, x, y, z, facing, type + 1);
    if (p) {
        list.emplace_back(p);
        start->pendingChildren.push_back(p);
    }
    return p;
}

}  // namespace

bool buildStronghold(World&, int64_t seed, int cx, int cz, JavaRandom& rand, PieceList& out) {
    // StrongholdStructure.Start.init: retry with seed + i until the layout contains a portal room
    for (int i = 0; i < 64; ++i) {
        out.clear();
        rand.setLargeFeatureSeed(seed + i, cx, cz);
        prepareStructurePieces();
        auto* start = new Stairs2(rand, (cx << 4) + 2, (cz << 4) + 2);
        out.emplace_back(start);
        start->buildComponent(start, out, rand);
        std::vector<StructurePiece*>& pending = start->pendingChildren;
        while (!pending.empty()) {
            const int k = rand.nextInt(static_cast<int>(pending.size()));
            StructurePiece* p = pending[k];
            pending.erase(pending.begin() + k);
            p->buildComponent(start, out, rand);
        }
        // StructureStart.func_214628_a(seaLevel, rand, 10)
        BoundingBox b{INT32_MAX / 2, INT32_MAX / 2, INT32_MAX / 2, INT32_MIN / 2, INT32_MIN / 2, INT32_MIN / 2};
        for (const auto& p : out) b.expandTo(p->box);
        const int lim = kSeaLevel - 10;
        int j = b.ySize() + 1;
        if (j < lim) j += rand.nextInt(lim - j);
        const int dy = j - b.maxY;
        for (auto& p : out) p->offset(0, dy, 0);
        if (!out.empty() && start->strongholdPortalRoom) return true;
    }
    return false;
}

}  // namespace mc::gen
