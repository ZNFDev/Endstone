// net.minecraft.pathfinding.SwimNodeProcessor: fish, dolphins, squid, guardians
#pragma once

#include "pathfinding/WalkNodeProcessor.hpp"

namespace mc::pathfinding {

class SwimNodeProcessor : public WalkNodeProcessor {
public:
    explicit SwimNodeProcessor(bool allowBreach) : allowBreach_(allowBreach) {}
    PathPoint* getStart() override;
    FlaggedPathPoint makeTarget(double x, double y, double z) override;
    int findNeighbours(PathPoint** out, PathPoint& from) override;
    PathNodeType nodeTypeAt(int x, int y, int z) override;

private:
    PathPoint* waterNode(int x, int y, int z);
    PathPoint* typedOpen(int x, int y, int z);  // SwimNodeProcessor.openPoint
    PathNodeType isFree(int x, int y, int z);
    bool allowBreach_;
};

}  // namespace mc::pathfinding
