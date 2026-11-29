// net.minecraft.pathfinding.WalkNodeProcessor: nodes for mobs that walk (zombies, pigs, villagers...).
// Block queries go through the project's BlockInfo table; collision shapes are full cubes in this port, so ground height
// is y + 1 for any collidable block (vanilla uses the exact VoxelShape).
#pragma once

#include <set>

#include "pathfinding/NodeProcessor.hpp"

namespace mc::pathfinding {

class WalkNodeProcessor : public NodeProcessor {
public:
    void init(const World& world, PathMob& mob) override;
    void postProcess() override;
    PathPoint* getStart() override;
    FlaggedPathPoint makeTarget(double x, double y, double z) override;
    int findNeighbours(PathPoint** out, PathPoint& from) override;
    PathNodeType nodeTypeAt(int x, int y, int z) override;  // getPathNodeType(IBlockReader, x, y, z)

    // getPathNodeType(blockaccess, x, y, z, mob, xSize, ySize, zSize, canBreakDoors, canEnterDoors): the worst type in the mob's footprint
    PathNodeType nodeTypeFor(int x, int y, int z, int xSize, int ySize, int zSize, bool canOpenDoors, bool canEnterDoors);
    double groundY(int x, int y, int z) const;  // getGroundY: top of the block below
    static double groundY(const World& world, int x, int y, int z);

protected:
    virtual PathNodeType rawNodeType(int x, int y, int z) const;                          // getPathNodeTypeRaw
    PathNodeType neighbourAdjusted(int x, int y, int z, PathNodeType t) const;            // checkNeighborBlocks
    PathNodeType doorAdjusted(bool canOpen, bool canEnter, int mx, int my, int mz, PathNodeType t) const;  // func_215744_a
    PathNodeType nodeTypeForMob(int x, int y, int z);                                     // getPathNodeType(entity, x, y, z)
    PathPoint* openRaw(int x, int y, int z) { return openPoint(x, y, z); }
    bool isWaterAt(int x, int y, int z) const;
    PathPoint* safePoint(int x, int y, int z, int stepHeight, double groundYIn, int fx, int fz);
    bool diagonalOk(const PathPoint& from, const PathPoint* a, const PathPoint* b, const PathPoint* diag) const;  // func_222860_a
    bool boxesEmpty(double x0, double y0, double z0, double x1, double y1, double z1) const;  // isCollisionBoxesEmpty
    bool allowsLandMovement(int x, int y, int z) const;

    float avoidsWater_ = 0;
};

}  // namespace mc::pathfinding
