// net.minecraft.pathfinding.PathFinder: A* over nodes supplied by a NodeProcessor
#pragma once

#include <memory>
#include <set>
#include <vector>

#include "pathfinding/NodeProcessor.hpp"
#include "pathfinding/Path.hpp"

namespace mc::pathfinding {

class PathFinder {
public:
    PathFinder(std::unique_ptr<NodeProcessor> processor, int maxVisitedNodes) : proc_(std::move(processor)), maxNodes_(maxVisitedNodes) {}
    NodeProcessor& processor() { return *proc_; }

    // func_224775_a: route from the mob to the nearest of `targets`; nullptr when nothing is found.
    // maxRange bounds how far from the start nodes may be, accuracy is the Manhattan distance at which a target counts as reached.
    std::unique_ptr<Path> findPath(const World& world, PathMob& mob, const std::vector<BlockPos>& targets, float maxRange, int accuracy);

private:
    struct Target { FlaggedPathPoint node; BlockPos pos; };
    std::unique_ptr<Path> search(PathPoint* start, std::vector<Target>& targets, float maxRange, int accuracy);
    static float updateTargets(const PathPoint& from, std::vector<Target>& targets);
    static std::unique_ptr<Path> buildPath(PathPoint* end, const BlockPos& target, bool reached);

    PathHeap open_;
    std::set<PathPoint*> closed_;
    PathPoint* options_[32] = {};
    std::unique_ptr<NodeProcessor> proc_;
    int maxNodes_;
};

}  // namespace mc::pathfinding
