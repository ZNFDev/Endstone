#pragma once
// Port of the 1.14 structure system: Structure.hasStartAt (spacing grid / chance), StructureStart, StructurePiece and
// the per-chunk generation driven from the decoration step (Structure.place -> StructureStart.generateStructure).
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/JavaRandom.hpp"
#include "core/Types.hpp"
#include "world/Block.hpp"
#include "world/Template.hpp"
#include "world/gen/OverworldGenerator.hpp"

namespace mc {
class World;
}

namespace mc::gen {

// Same order as DefaultBiomeFeatures.addStructures (the feature slots in every biome's list).
enum class StructureType : uint8_t {
    Mineshaft, PillagerOutpost, Stronghold, SwampHut, DesertPyramid, JunglePyramid, Igloo, Shipwreck, OceanMonument,
    WoodlandMansion, OceanRuin, BuriedTreasure, Village, Count
};

// Structure.place for chunk (cx, cz): generates the parts of every start that references this chunk.
bool placeStructures(World& world, StructureType type, int cx, int cz, JavaRandom& rand);

// Connects fences / iron bars / panes placed by structure code to their neighbours (vanilla post-processing).
void runStructurePostProcessing(World& world);

// NoiseChunkGenerator.makeBase: rigid village/outpost pieces and jigsaw junctions near chunk (cx, cz) shape the terrain.
void collectTerrainAdaptation(World& world, int cx, int cz, TerrainAdaptation& out);

// For tools/tests: the start (if any) of `type` whose origin chunk is (cx, cz); bounding box in out.
bool structureStartAt(World& world, StructureType type, int cx, int cz, BoundingBox* out);
const char* structureName(StructureType type);
// Block states used by structure code that do not resolve (missing model / defaults): for tests.
std::vector<std::string> unresolvedStructureStates();

// ---------------------------------------------------------------------------------------------------- pieces
// A block state written by structure code, resolved lazily; every instance is registered with all mirror / rotation
// variants so pieces can transform it.
struct StructState {
    explicit StructState(const char* text);
    BlockId operator()() const;
    const char* text;
    mutable int version = -1;
    mutable BlockId id = BlockId::Air;
};

class StructurePiece;
using PieceList = std::vector<std::unique_ptr<StructurePiece>>;

class StructurePiece {
public:
    virtual ~StructurePiece() = default;
    virtual bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& chunkBox, ChunkPos chunk) = 0;
    // StructurePiece.buildComponent: recursive layout of code-built structures (mineshafts, strongholds...)
    virtual void buildComponent(StructurePiece* start, PieceList& list, JavaRandom& rand) {}
    virtual void offset(int x, int y, int z) { box.offset(x, y, z); }

    BoundingBox box;
    int componentType = 0;
    void setCoordBaseMode(int face);  // Face value (FaceNorth...), or -1
    int coordBaseMode() const { return orientation_; }

protected:
    int getXWithOffset(int x, int z) const;
    int getYWithOffset(int y) const;
    int getZWithOffset(int x, int z) const;
    void setBlockState(World& w, BlockId state, int x, int y, int z, const BoundingBox& bb);
    BlockId getBlockStateFromPos(World& w, int x, int y, int z, const BoundingBox& bb) const;
    bool getSkyBrightness(World& w, int x, int y, int z, const BoundingBox& bb) const;
    void fillWithAir(World& w, const BoundingBox& bb, int x0, int y0, int z0, int x1, int y1, int z1);
    void fillWithBlocks(World& w, const BoundingBox& bb, int x0, int y0, int z0, int x1, int y1, int z1, BlockId boundary, BlockId inside, bool existingOnly);
    // selector(rand, x, y, z, wall) -> state (StructurePiece.BlockSelector)
    void fillWithRandomizedBlocks(World& w, const BoundingBox& bb, int x0, int y0, int z0, int x1, int y1, int z1, bool alwaysReplace, JavaRandom& rand,
                                  const std::function<BlockId(JavaRandom&, int, int, int, bool)>& selector);
    void generateMaybeBox(World& w, const BoundingBox& bb, JavaRandom& rand, float chance, int x0, int y0, int z0, int x1, int y1, int z1, BlockId edge,
                          BlockId state, bool requireNonAir, bool requiredSkylight);
    void randomlyPlaceBlock(World& w, const BoundingBox& bb, JavaRandom& rand, float chance, int x, int y, int z, BlockId state);
    void randomlyRareFillWithBlocks(World& w, const BoundingBox& bb, int x0, int y0, int z0, int x1, int y1, int z1, BlockId state, bool excludeAir);
    void replaceAirAndLiquidDownwards(World& w, BlockId state, int x, int y, int z, const BoundingBox& bb);
    bool generateChest(World& w, const BoundingBox& bb, JavaRandom& rand, int x, int y, int z);
    bool generateChestAt(World& w, const BoundingBox& bb, JavaRandom& rand, BlockPos pos, BlockId state);
    bool createDispenser(World& w, const BoundingBox& bb, JavaRandom& rand, int x, int y, int z, int facing);
    bool isLiquidInStructureBoundingBox(World& w, const BoundingBox& bb) const;

    Mirror mirror_ = Mirror::None;
    Rotation rotation_ = Rotation::None;

private:
    int orientation_ = -1;
};

// StructurePiece.findIntersecting
StructurePiece* findIntersecting(const PieceList& list, const BoundingBox& box);
// Direction helpers on Face values
inline bool isZAxis(int face) { return face == FaceNorth || face == FaceSouth; }

// ---- per-structure start builders (each in its own file)
void buildMineshaft(World& w, int cx, int cz, bool mesa, JavaRandom& rand, PieceList& out);
bool buildStronghold(World& w, int64_t seed, int cx, int cz, JavaRandom& rand, PieceList& out);
void buildOceanMonument(int cx, int cz, JavaRandom& rand, PieceList& out);
void buildWoodlandMansion(World& w, int cx, int cz, JavaRandom& rand, PieceList& out);

// MutableBoundingBox.getComponentToAddBoundingBox
BoundingBox componentBox(int x, int y, int z, int xMin, int yMin, int zMin, int xMax, int yMax, int zMax, int facing);

// ScatteredStructurePiece: random horizontal facing, ground level averaged once (func_202580_a).
class ScatteredPiece : public StructurePiece {
protected:
    ScatteredPiece(JavaRandom& rand, int x, int y, int z, int width, int height, int depth);
    bool adjustToAverageHeight(World& w, const BoundingBox& bb, int yOffset);
    int width_, height_, depth_;
    int hPos_ = -1;
};

// TemplateStructurePiece
class TemplatePiece : public StructurePiece {
public:
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& chunkBox, ChunkPos chunk) override;
    void offset(int x, int y, int z) override;

protected:
    void setup(const Template* t, BlockPos pos, const PlacementSettings& settings);
    virtual void handleDataMarker(const std::string& function, BlockPos pos, World& w, JavaRandom& rand, const BoundingBox& bb) = 0;
    const Template* template_ = nullptr;
    PlacementSettings settings_;
    BlockPos templatePosition_;
};

}  // namespace mc::gen
