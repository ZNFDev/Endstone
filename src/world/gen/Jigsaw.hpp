#pragma once
// Port of the 1.14 jigsaw system (JigsawManager, JigsawPattern pools, Single/List/Feature/Empty jigsaw pieces,
// AbstractVillagePiece, JigsawJunction) used by villages and pillager outposts. The pools come from
// JigsawPools.inc (generated from the Java pool registrations by tools/gen_jigsaw_pools.py).
#include <memory>
#include <string>
#include <vector>

#include "world/gen/Structures.hpp"

namespace mc::gen {

struct JigsawElement;  // a pool element (JigsawPiece)

struct JigsawJunction {
    int sourceX, sourceGroundY, sourceZ, deltaY;
    bool rigidDestination;
};

// AbstractVillagePiece (VillagePieces.Village / PillagerOutpostPieces.PillageOutpost)
class JigsawStructurePiece : public StructurePiece {
public:
    JigsawStructurePiece(const JigsawElement* element, BlockPos pos, int groundLevelDelta, Rotation rotation, const BoundingBox& box);
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& chunkBox, ChunkPos chunk) override;
    void offset(int x, int y, int z) override;

    const JigsawElement* element() const { return element_; }
    BlockPos position() const { return pos_; }
    Rotation rotation() const { return rotation__; }
    int groundLevelDelta() const { return groundLevelDelta_; }
    bool rigid() const;
    void addJunction(const JigsawJunction& j) { junctions_.push_back(j); }
    const std::vector<JigsawJunction>& junctions() const { return junctions_; }

private:
    const JigsawElement* element_;
    BlockPos pos_;
    int groundLevelDelta_;
    Rotation rotation__;
    std::vector<JigsawJunction> junctions_;
};

// JigsawManager.func_214889_a: assembles a jigsaw structure from `startPool` up to `depth` levels deep.
void assembleJigsaw(World& world, const std::string& startPool, int depth, BlockPos pos, std::vector<std::unique_ptr<StructurePiece>>& out,
                    JavaRandom& rand);

}  // namespace mc::gen
