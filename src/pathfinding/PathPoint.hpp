// net.minecraft.pathfinding.PathPoint + FlaggedPathPoint + PathHeap (the A* open set)
#pragma once

#include <cmath>
#include <cstdlib>
#include <limits>
#include <vector>

#include "pathfinding/PathNodeType.hpp"

namespace mc::pathfinding {

struct PathPoint {
    int x, y, z;
    int hash;
    int index = -1;  // position in the PathHeap, -1 when not queued
    float totalPathDistance = 0, distanceToNext = 0, distanceToTarget = 0;
    PathPoint* previous = nullptr;
    bool visited = false;
    float field_222861_j = 0, costMalus = 0;
    PathNodeType nodeType = PathNodeType::Blocked;

    PathPoint(int x_, int y_, int z_) : x(x_), y(y_), z(z_), hash(makeHash(x_, y_, z_)) {}
    static int makeHash(int x, int y, int z) {
        return static_cast<int>((y & 255) | ((x & 32767) << 8) | (static_cast<unsigned>(z & 32767) << 24) |
                                (x < 0 ? static_cast<int>(0x80000000u) : 0) | (z < 0 ? 0x8000 : 0));
    }
    PathPoint cloneMove(int nx, int ny, int nz) const {
        PathPoint p = *this;
        p.x = nx; p.y = ny; p.z = nz; p.hash = makeHash(nx, ny, nz);
        return p;
    }
    float distanceTo(const PathPoint& o) const { return std::sqrt(distanceToSquared(o)); }
    float distanceToSquared(const PathPoint& o) const {
        const float f = float(o.x - x), f1 = float(o.y - y), f2 = float(o.z - z);
        return f * f + f1 * f1 + f2 * f2;
    }
    float manhattan(const PathPoint& o) const { return float(std::abs(o.x - x)) + float(std::abs(o.y - y)) + float(std::abs(o.z - z)); }
    float manhattan(int bx, int by, int bz) const { return float(std::abs(bx - x)) + float(std::abs(by - y)) + float(std::abs(bz - z)); }
    bool isAssigned() const { return index >= 0; }
    bool operator==(const PathPoint& o) const { return hash == o.hash && x == o.x && y == o.y && z == o.z; }
};

// FlaggedPathPoint: a path target that remembers the best node found next to it
struct FlaggedPathPoint : PathPoint {
    float bestDistance = std::numeric_limits<float>::max();
    PathPoint* bestNode = nullptr;
    bool reached = false;
    using PathPoint::PathPoint;
    explicit FlaggedPathPoint(const PathPoint& p) : PathPoint(p.x, p.y, p.z) {}
    void update(float d, PathPoint* node) {
        if (d < bestDistance) { bestDistance = d; bestNode = node; }
    }
};

// PathHeap: binary min-heap on distanceToTarget with decrease-key via PathPoint::index
class PathHeap {
public:
    PathPoint* addPoint(PathPoint* p) {
        if (p->index >= 0) abort();  // vanilla: IllegalStateException("OW KNOWS!")
        if (count_ == static_cast<int>(pts_.size())) pts_.resize(pts_.empty() ? 128 : pts_.size() * 2, nullptr);
        pts_[count_] = p;
        p->index = count_;
        sortBack(count_++);
        return p;
    }
    void clearPath() { count_ = 0; }
    PathPoint* dequeue() {
        PathPoint* p = pts_[0];
        pts_[0] = pts_[--count_];
        pts_[count_] = nullptr;
        if (count_ > 0) sortForward(0);
        p->index = -1;
        return p;
    }
    void changeDistance(PathPoint* p, float d) {
        const float old = p->distanceToTarget;
        p->distanceToTarget = d;
        if (d < old) sortBack(p->index); else sortForward(p->index);
    }
    bool isPathEmpty() const { return count_ == 0; }

private:
    void sortBack(int i) {
        PathPoint* p = pts_[i];
        const float f = p->distanceToTarget;
        while (i > 0) {
            const int parent = (i - 1) >> 1;
            PathPoint* pp = pts_[parent];
            if (!(f < pp->distanceToTarget)) break;
            pts_[i] = pp; pp->index = i;
            i = parent;
        }
        pts_[i] = p; p->index = i;
    }
    void sortForward(int i) {
        PathPoint* p = pts_[i];
        const float f = p->distanceToTarget;
        for (;;) {
            const int l = 1 + (i << 1), r = l + 1;
            if (l >= count_) break;
            PathPoint* lp = pts_[l];
            const float lf = lp->distanceToTarget;
            PathPoint* rp = nullptr;
            float rf = std::numeric_limits<float>::infinity();
            if (r < count_) { rp = pts_[r]; rf = rp->distanceToTarget; }
            if (lf < rf) {
                if (!(lf < f)) break;
                pts_[i] = lp; lp->index = i; i = l;
            } else {
                if (!(rf < f)) break;
                pts_[i] = rp; rp->index = i; i = r;
            }
        }
        pts_[i] = p; p->index = i;
    }
    std::vector<PathPoint*> pts_ = std::vector<PathPoint*>(128, nullptr);
    int count_ = 0;
};

}  // namespace mc::pathfinding
