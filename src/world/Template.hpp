#pragma once
// Data-pack structure templates (structures/*.nbt) and their placement: port of Template, PlacementSettings and the
// structure processors used by world generation.
#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/JavaRandom.hpp"
#include "core/Nbt.hpp"
#include "core/Types.hpp"
#include "world/Block.hpp"

namespace mc {

class World;

// MutableBoundingBox (inclusive bounds)
struct BoundingBox {
    int minX = 0, minY = 0, minZ = 0, maxX = 0, maxY = 0, maxZ = 0;
    static BoundingBox infinite() { return {INT32_MIN / 2, INT32_MIN / 2, INT32_MIN / 2, INT32_MAX / 2, INT32_MAX / 2, INT32_MAX / 2}; }
    static BoundingBox proper(int x1, int y1, int z1, int x2, int y2, int z2) {
        return {std::min(x1, x2), std::min(y1, y2), std::min(z1, z2), std::max(x1, x2), std::max(y1, y2), std::max(z1, z2)};
    }
    bool intersects(const BoundingBox& o) const {
        return maxX >= o.minX && minX <= o.maxX && maxZ >= o.minZ && minZ <= o.maxZ && maxY >= o.minY && minY <= o.maxY;
    }
    bool intersectsXZ(int x0, int z0, int x1, int z1) const { return maxX >= x0 && minX <= x1 && maxZ >= z0 && minZ <= z1; }
    bool contains(const BlockPos& p) const {
        return p.x >= minX && p.x <= maxX && p.z >= minZ && p.z <= maxZ && p.y >= minY && p.y <= maxY;
    }
    void expandTo(const BoundingBox& o) {
        minX = std::min(minX, o.minX); minY = std::min(minY, o.minY); minZ = std::min(minZ, o.minZ);
        maxX = std::max(maxX, o.maxX); maxY = std::max(maxY, o.maxY); maxZ = std::max(maxZ, o.maxZ);
    }
    void offset(int x, int y, int z) { minX += x; minY += y; minZ += z; maxX += x; maxY += y; maxZ += z; }
    int xSize() const { return maxX - minX + 1; }
    int ySize() const { return maxY - minY + 1; }
    int zSize() const { return maxZ - minZ + 1; }
};

// MathHelper.getCoordinateRandom
int64_t coordinateRandom(int x, int y, int z);

struct Template {
    struct Block {
        BlockPos pos;
        int state;        // index into the palette's states
        const Nbt* nbt;   // tile entity data (chests, structure blocks...) or null
    };
    std::string name;
    BlockPos size;
    std::vector<std::vector<std::pair<std::string, StateProps>>> palettes;  // vanilla states per palette
    std::vector<std::vector<Block>> blocks;                                // per palette, sorted by y (stable)
    Nbt root;                                                              // owns the nbt the blocks point into
    mutable std::vector<std::vector<BlockId>> resolved;                    // palette ids, resolved on first use

    BlockId stateId(int palette, int state) const;
    BlockPos transformedSize(int rotation) const;  // Rotation as int: 1/3 swap x and z
};

// structures/<name>.nbt under the data pack (e.g. "fossil/spine_1", "igloo/top"); cached. Null when missing.
const Template* loadTemplate(const std::string& name);
// Every (block, properties) used by any template's palettes; loads all templates (used to register states).
std::vector<std::pair<std::string, StateProps>> templatePaletteStates();

// RuleStructureProcessor building blocks (RuleTest subclasses + RuleEntry)
struct RuleTest {
    enum class Type { Always, Block, RandomBlock, Tag, State, RandomState } type = Type::Always;
    std::string block;  // Block / RandomBlock: vanilla name; Tag: block tag name
    float probability = 1.0f;
    BlockId state = BlockId::Air;  // State / RandomState
};
struct StructureRule {
    RuleTest input, location;
    BlockId output = BlockId::Air;
};

// Data-pack block tags (tags/blocks/<name>.json, nested #tags resolved).
bool blockInTag(const std::string& tag, const std::string& blockName);

struct StructureProcessor {
    // JigsawReplace: jigsaw blocks become their final_state (JigsawReplacementStructureProcessor)
    enum class Kind { IgnoreBlocks, Integrity, Gravity, Rule, JigsawReplace } kind = Kind::IgnoreBlocks;
    std::shared_ptr<const std::vector<StructureRule>> rules;
    std::vector<std::string> blocks;  // IgnoreBlocks: vanilla names
    float integrity = 1.0f;
    Hm heightmap = Hm::WorldSurfaceWg;
    int offset = 0;
    static StructureProcessor ignore(std::vector<std::string> names) { StructureProcessor p; p.blocks = std::move(names); return p; }
    static StructureProcessor integrityOf(float v) { StructureProcessor p; p.kind = Kind::Integrity; p.integrity = v; return p; }
    static StructureProcessor gravity(Hm hm, int off) { StructureProcessor p; p.kind = Kind::Gravity; p.heightmap = hm; p.offset = off; return p; }
    static StructureProcessor jigsawReplace() { StructureProcessor p; p.kind = Kind::JigsawReplace; return p; }
    static StructureProcessor rule(std::shared_ptr<const std::vector<StructureRule>> r) { StructureProcessor p; p.kind = Kind::Rule; p.rules = std::move(r); return p; }
};

struct PlacementSettings {
    Mirror mirror = Mirror::None;
    Rotation rotation = Rotation::None;
    BlockPos centerOffset{0, 0, 0};
    bool hasBox = false;
    BoundingBox box;
    JavaRandom* random = nullptr;  // null: Random(coordinateRandom(pos)) per query, like vanilla
    bool ignoreEntities = false;
    bool keepLiquids = true;       // func_204763_l: waterlog blocks placed into water
    std::vector<StructureProcessor> processors;
    int paletteIndex = -1;
    PlacementSettings& setBox(const BoundingBox& b) { box = b; hasBox = true; return *this; }
};

BlockPos templateTransformedPos(const PlacementSettings& s, BlockPos p);  // Template.transformedBlockPos
// Template.getZeroPositionWithTransform
BlockPos templateZeroPosition(BlockPos p, Mirror m, Rotation r, int sizeX, int sizeZ);

// Template.addBlocksToWorld. Returns false when nothing was placed.
bool placeTemplate(World& world, const Template& t, BlockPos pos, PlacementSettings& s);

// Blocks of one kind with transformed positions and rotated states (Template.func_215386_a): used for jigsaw blocks.
struct TemplateBlockInfo {
    BlockPos pos;
    StateProps props;  // rotated vanilla properties
    const Nbt* nbt;
};
std::vector<TemplateBlockInfo> templateBlocksOf(const Template& t, BlockPos pos, Rotation rotation, const std::string& blockName);

// Data markers: STRUCTURE_BLOCK entries in DATA mode, as (world position, metadata) - Template.func_215381_a.
std::vector<std::pair<BlockPos, std::string>> templateDataMarkers(const Template& t, BlockPos pos, PlacementSettings& s);
// The world-space bounding box of a placed template (Template.getMutableBoundingBox).
BoundingBox templateBox(const Template& t, const PlacementSettings& s, BlockPos pos);

}  // namespace mc
