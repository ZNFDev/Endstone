#include "pathfinding/PathFinder.hpp"

#include <algorithm>

namespace mc::pathfinding {

std::unique_ptr<Path> PathFinder::findPath(const World& world, PathMob& mob, const std::vector<BlockPos>& targets, float maxRange, int accuracy) {
    open_.clearPath();
    proc_->init(world, mob);
    PathPoint* start = proc_->getStart();
    std::vector<Target> ts;
    ts.reserve(targets.size());
    for (const BlockPos& p : targets) ts.push_back({proc_->makeTarget(p.x, p.y, p.z), p});
    std::unique_ptr<Path> path = start ? search(start, ts, maxRange, accuracy) : nullptr;
    proc_->postProcess();
    return path;
}

float PathFinder::updateTargets(const PathPoint& from, std::vector<Target>& targets) {  // func_224776_a
    float best = std::numeric_limits<float>::max();
    for (Target& t : targets) {
        const float d = from.distanceTo(t.node);
        t.node.update(d, const_cast<PathPoint*>(&from));
        best = std::min(best, d);
    }
    return best;
}

std::unique_ptr<Path> PathFinder::search(PathPoint* start, std::vector<Target>& targets, float maxRange, int accuracy) {
    start->totalPathDistance = 0.0f;
    start->distanceToNext = updateTargets(*start, targets);
    start->distanceToTarget = start->distanceToNext;
    open_.clearPath();
    closed_.clear();
    open_.addPoint(start);
    int iterations = 0;
    auto anyReached = [&] { return std::any_of(targets.begin(), targets.end(), [](const Target& t) { return t.node.reached; }); };
    while (!open_.isPathEmpty()) {
        if (++iterations >= maxNodes_) break;
        PathPoint* cur = open_.dequeue();
        cur->visited = true;
        for (Target& t : targets)
            if (cur->manhattan(t.node) <= static_cast<float>(accuracy)) t.node.reached = true;
        if (anyReached()) break;
        if (cur->distanceTo(*start) >= maxRange) continue;
        const int n = proc_->findNeighbours(options_, *cur);
        for (int k = 0; k < n; ++k) {
            PathPoint* nb = options_[k];
            const float f = cur->distanceTo(*nb);
            nb->field_222861_j = cur->field_222861_j + f;
            const float cost = cur->totalPathDistance + f + nb->costMalus;
            if (nb->field_222861_j < maxRange && (!nb->isAssigned() || cost < nb->totalPathDistance)) {
                nb->previous = cur;
                nb->totalPathDistance = cost;
                nb->distanceToNext = updateTargets(*nb, targets) * 1.5f;
                if (nb->isAssigned()) {
                    open_.changeDistance(nb, nb->totalPathDistance + nb->distanceToNext);
                } else {
                    nb->distanceToTarget = nb->totalPathDistance + nb->distanceToNext;
                    open_.addPoint(nb);
                }
            }
        }
    }
    std::vector<std::unique_ptr<Path>> candidates;
    if (anyReached()) {
        for (Target& t : targets)
            if (t.node.reached && t.node.bestNode) candidates.push_back(buildPath(t.node.bestNode, t.pos, true));
        std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) { return a->getCurrentPathLength() < b->getCurrentPathLength(); });
    } else {
        for (Target& t : targets)
            if (t.node.bestNode) candidates.push_back(buildPath(t.node.bestNode, t.pos, false));
        std::stable_sort(candidates.begin(), candidates.end(), [](const auto& a, const auto& b) {
            if (a->distanceToTarget() != b->distanceToTarget()) return a->distanceToTarget() < b->distanceToTarget();
            return a->getCurrentPathLength() < b->getCurrentPathLength();
        });
    }
    return candidates.empty() ? nullptr : std::move(candidates.front());
}

std::unique_ptr<Path> PathFinder::buildPath(PathPoint* end, const BlockPos& target, bool reached) {  // func_224780_a
    std::vector<PathPoint> pts;
    for (PathPoint* p = end; p; p = p->previous) pts.push_back(*p);
    std::reverse(pts.begin(), pts.end());
    return std::make_unique<Path>(std::move(pts), target.x, target.y, target.z, reached);
}

}  // namespace mc::pathfinding
