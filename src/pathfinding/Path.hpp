// net.minecraft.pathfinding.Path: a finished route as a list of points (copied out of the finder's node pool)
#pragma once

#include <vector>

#include "pathfinding/PathPoint.hpp"
#include "util/math/Vec3d.hpp"

namespace mc::pathfinding {

using Vec3 = util::Vec3d;

class Path {
public:
    Path(std::vector<PathPoint> points, int tx, int ty, int tz, bool reachesTarget)
        : pts_(std::move(points)), tx_(tx), ty_(ty), tz_(tz), reaches_(reachesTarget),
          distToTarget_(pts_.empty() ? std::numeric_limits<float>::max() : pts_.back().manhattan(tx, ty, tz)) {
        for (PathPoint& p : pts_) p.previous = nullptr;  // pointers into the finder's pool must not outlive it
    }
    void incrementPathIndex() { ++cur_; }
    bool isFinished() const { return cur_ >= static_cast<int>(pts_.size()); }
    const PathPoint* getFinalPathPoint() const { return pts_.empty() ? nullptr : &pts_.back(); }
    const PathPoint& getPathPointFromIndex(int i) const { return pts_[static_cast<size_t>(i)]; }
    const std::vector<PathPoint>& points() const { return pts_; }
    void truncate(int n) { if (static_cast<int>(pts_.size()) > n) pts_.erase(pts_.begin() + n, pts_.end()); }  // func_215747_b
    void setPoint(int i, const PathPoint& p) { pts_[static_cast<size_t>(i)] = p; }
    int getCurrentPathLength() const { return static_cast<int>(pts_.size()); }
    int getCurrentPathIndex() const { return cur_; }
    void setCurrentPathIndex(int i) { cur_ = i; }
    // entity width picks the centre of the node: x + (int)(width + 1) * 0.5
    Vec3 getVectorFromIndex(float entityWidth, int i) const {
        const PathPoint& p = pts_[static_cast<size_t>(i)];
        const double o = static_cast<double>(static_cast<int>(entityWidth + 1.0f)) * 0.5;
        return {p.x + o, static_cast<double>(p.y), p.z + o};
    }
    Vec3 getPosition(float entityWidth) const { return getVectorFromIndex(entityWidth, cur_); }
    Vec3 getCurrentPos() const { const PathPoint& p = pts_[static_cast<size_t>(cur_)]; return {double(p.x), double(p.y), double(p.z)}; }
    bool isSamePath(const Path* o) const {
        if (!o || o->pts_.size() != pts_.size()) return false;
        for (size_t i = 0; i < pts_.size(); ++i)
            if (pts_[i].x != o->pts_[i].x || pts_[i].y != o->pts_[i].y || pts_[i].z != o->pts_[i].z) return false;
        return true;
    }
    bool reachesTarget() const { return reaches_; }                // func_224771_h
    int targetX() const { return tx_; }
    int targetY() const { return ty_; }
    int targetZ() const { return tz_; }
    float distanceToTarget() const { return distToTarget_; }       // func_224769_l

private:
    std::vector<PathPoint> pts_;
    int cur_ = 0, tx_, ty_, tz_;
    bool reaches_;
    float distToTarget_;
};

}  // namespace mc::pathfinding
