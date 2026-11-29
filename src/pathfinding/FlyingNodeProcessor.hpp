// net.minecraft.pathfinding.FlyingNodeProcessor: bats, bees, parrots, ghasts, phantoms
#pragma once

#include "pathfinding/WalkNodeProcessor.hpp"

namespace mc::pathfinding {

class FlyingNodeProcessor : public WalkNodeProcessor {
public:
    void init(const World& world, PathMob& mob) override;
    void postProcess() override;
    PathPoint* getStart() override;
    FlaggedPathPoint makeTarget(double x, double y, double z) override;
    int findNeighbours(PathPoint** out, PathPoint& from) override;
    PathNodeType nodeTypeAt(int x, int y, int z) override;

private:
    PathPoint* typedOpen(int x, int y, int z);
};

}  // namespace mc::pathfinding
