// Port of WoodlandMansionPieces / WoodlandMansionStructure: the floor-plan grids (Grid / SimpleGrid), the Placer that
// turns them into template pieces (walls, roofs, corridors, rooms on three floors) and the MansionTemplate piece.
#include <memory>
#include <string>
#include <vector>

#include "world/World.hpp"
#include "world/gen/Structures.hpp"

namespace mc::gen {

namespace {

// ---- Direction / Rotation helpers (Face values; horizontal index order is S, W, N, E)
int rotateY(int d) {  // clockwise seen from above
    switch (d) { case FaceNorth: return FaceEast; case FaceEast: return FaceSouth; case FaceSouth: return FaceWest; case FaceWest: return FaceNorth; default: return d; }
}
int rotateYCcw(int d) {
    switch (d) { case FaceNorth: return FaceWest; case FaceWest: return FaceSouth; case FaceSouth: return FaceEast; case FaceEast: return FaceNorth; default: return d; }
}
int byHorizontalIndex(int i) {
    static const int k[4] = {FaceSouth, FaceWest, FaceNorth, FaceEast};
    return k[((i % 4) + 4) % 4];
}
int rotate(Rotation r, int d) {  // Rotation.rotate(Direction)
    for (int i = 0; i < static_cast<int>(r); ++i) d = rotateY(d);
    return d;
}
Rotation addRot(Rotation a, Rotation b) { return static_cast<Rotation>((static_cast<int>(a) + static_cast<int>(b)) & 3); }
BlockPos offset(BlockPos p, int dir, int n) { return {p.x + kFaceDx[dir] * n, p.y + kFaceDy[dir] * n, p.z + kFaceDz[dir] * n}; }
BlockPos up(BlockPos p, int n = 1) { return {p.x, p.y + n, p.z}; }
BlockPos rotatePos(BlockPos p, Rotation r) {  // BlockPos.rotate
    switch (r) {
        case Rotation::Cw90: return {-p.z, p.y, p.x};
        case Rotation::Cw180: return {-p.x, p.y, -p.z};
        case Rotation::Ccw90: return {p.z, p.y, -p.x};
        default: return p;
    }
}
const int kHorizontal[4] = {FaceNorth, FaceEast, FaceSouth, FaceWest};  // Direction.Plane.HORIZONTAL

// ---- SimpleGrid
struct SimpleGrid {
    int width, height, valueIfOutside;
    std::vector<int> grid;
    SimpleGrid(int w, int h, int outside) : width(w), height(h), valueIfOutside(outside), grid(static_cast<size_t>(w * h), 0) {}
    void set(int x, int y, int v) {
        if (x >= 0 && x < width && y >= 0 && y < height) grid[x * height + y] = v;
    }
    void set(int x0, int y0, int x1, int y1, int v) {
        for (int i = y0; i <= y1; ++i)
            for (int j = x0; j <= x1; ++j) set(j, i, v);
    }
    int get(int x, int y) const { return x >= 0 && x < width && y >= 0 && y < height ? grid[x * height + y] : valueIfOutside; }
    void setIf(int x, int y, int expect, int v) {
        if (get(x, y) == expect) set(x, y, v);
    }
    bool edgesTo(int x, int y, int v) const { return get(x - 1, y) == v || get(x + 1, y) == v || get(x, y + 1) == v || get(x, y - 1) == v; }
};

bool isHouse(const SimpleGrid& g, int x, int y) {
    const int i = g.get(x, y);
    return i == 1 || i == 2 || i == 3 || i == 4;
}

// ---- Grid (floor plans)
struct Grid {
    JavaRandom& random;
    SimpleGrid baseGrid{11, 11, 5};
    SimpleGrid thirdFloorGrid{11, 11, 5};
    std::vector<SimpleGrid> floorRooms;
    int entranceX = 7, entranceY = 4;

    explicit Grid(JavaRandom& r) : random(r) {
        baseGrid.set(entranceX, entranceY, entranceX + 1, entranceY + 1, 3);
        baseGrid.set(entranceX - 1, entranceY, entranceX - 1, entranceY + 1, 2);
        baseGrid.set(entranceX + 2, entranceY - 2, entranceX + 3, entranceY + 3, 5);
        baseGrid.set(entranceX + 1, entranceY - 2, entranceX + 1, entranceY - 1, 1);
        baseGrid.set(entranceX + 1, entranceY + 2, entranceX + 1, entranceY + 3, 1);
        baseGrid.set(entranceX - 1, entranceY - 1, 1);
        baseGrid.set(entranceX - 1, entranceY + 2, 1);
        baseGrid.set(0, 0, 11, 1, 5);
        baseGrid.set(0, 9, 11, 11, 5);
        recursiveCorridor(baseGrid, entranceX, entranceY - 2, FaceWest, 6);
        recursiveCorridor(baseGrid, entranceX, entranceY + 3, FaceWest, 6);
        recursiveCorridor(baseGrid, entranceX - 2, entranceY - 1, FaceWest, 3);
        recursiveCorridor(baseGrid, entranceX - 2, entranceY + 2, FaceWest, 3);
        while (cleanEdges(baseGrid)) {}
        floorRooms.assign(3, SimpleGrid(11, 11, 5));
        identifyRooms(baseGrid, floorRooms[0]);
        identifyRooms(baseGrid, floorRooms[1]);
        floorRooms[0].set(entranceX + 1, entranceY, entranceX + 1, entranceY + 1, 8388608);
        floorRooms[1].set(entranceX + 1, entranceY, entranceX + 1, entranceY + 1, 8388608);
        thirdFloorGrid = SimpleGrid(baseGrid.width, baseGrid.height, 5);
        setupThirdFloor();
        identifyRooms(thirdFloorGrid, floorRooms[2]);
    }

    bool isRoomId(const SimpleGrid&, int x, int y, int floor, int id) const { return (floorRooms[floor].get(x, y) & 0xFFFF) == id; }

    int get1x2RoomDirection(const SimpleGrid& g, int x, int y, int floor, int id) const {
        for (int d : kHorizontal)
            if (isRoomId(g, x + kFaceDx[d], y + kFaceDz[d], floor, id)) return d;
        return -1;
    }

    void recursiveCorridor(SimpleGrid& g, int x, int y, int dir, int length) {
        if (length <= 0) return;
        g.set(x, y, 1);
        g.setIf(x + kFaceDx[dir], y + kFaceDz[dir], 0, 1);
        for (int i = 0; i < 8; ++i) {
            const int d = byHorizontalIndex(random.nextInt(4));
            if (d != (dir ^ 1) && (d != FaceEast || !random.nextBoolean())) {
                const int j = x + kFaceDx[dir], k = y + kFaceDz[dir];
                if (g.get(j + kFaceDx[d], k + kFaceDz[d]) == 0 && g.get(j + kFaceDx[d] * 2, k + kFaceDz[d] * 2) == 0) {
                    recursiveCorridor(g, x + kFaceDx[dir] + kFaceDx[d], y + kFaceDz[dir] + kFaceDz[d], d, length - 1);
                    break;
                }
            }
        }
        const int d1 = rotateY(dir), d2 = rotateYCcw(dir);
        g.setIf(x + kFaceDx[d1], y + kFaceDz[d1], 0, 2);
        g.setIf(x + kFaceDx[d2], y + kFaceDz[d2], 0, 2);
        g.setIf(x + kFaceDx[dir] + kFaceDx[d1], y + kFaceDz[dir] + kFaceDz[d1], 0, 2);
        g.setIf(x + kFaceDx[dir] + kFaceDx[d2], y + kFaceDz[dir] + kFaceDz[d2], 0, 2);
        g.setIf(x + kFaceDx[dir] * 2, y + kFaceDz[dir] * 2, 0, 2);
        g.setIf(x + kFaceDx[d1] * 2, y + kFaceDz[d1] * 2, 0, 2);
        g.setIf(x + kFaceDx[d2] * 2, y + kFaceDz[d2] * 2, 0, 2);
    }

    bool cleanEdges(SimpleGrid& g) {
        bool flag = false;
        for (int i = 0; i < g.height; ++i)
            for (int j = 0; j < g.width; ++j) {
                if (g.get(j, i) != 0) continue;
                int k = 0;
                k += isHouse(g, j + 1, i) ? 1 : 0;
                k += isHouse(g, j - 1, i) ? 1 : 0;
                k += isHouse(g, j, i + 1) ? 1 : 0;
                k += isHouse(g, j, i - 1) ? 1 : 0;
                if (k >= 3) {
                    g.set(j, i, 2);
                    flag = true;
                } else if (k == 2) {
                    int l = 0;
                    l += isHouse(g, j + 1, i + 1) ? 1 : 0;
                    l += isHouse(g, j - 1, i + 1) ? 1 : 0;
                    l += isHouse(g, j + 1, i - 1) ? 1 : 0;
                    l += isHouse(g, j - 1, i - 1) ? 1 : 0;
                    if (l <= 1) {
                        g.set(j, i, 2);
                        flag = true;
                    }
                }
            }
        return flag;
    }

    void setupThirdFloor() {
        std::vector<std::pair<int, int>> list;
        SimpleGrid& second = floorRooms[1];
        for (int i = 0; i < thirdFloorGrid.height; ++i)
            for (int j = 0; j < thirdFloorGrid.width; ++j) {
                const int k = second.get(j, i);
                if ((k & 983040) == 131072 && (k & 2097152) == 2097152) list.push_back({j, i});
            }
        if (list.empty()) {
            thirdFloorGrid.set(0, 0, thirdFloorGrid.width, thirdFloorGrid.height, 5);
            return;
        }
        const auto [ax, ay] = list[random.nextInt(static_cast<int>(list.size()))];
        const int l1 = second.get(ax, ay);
        second.set(ax, ay, l1 | 4194304);
        const int d1 = get1x2RoomDirection(baseGrid, ax, ay, 1, l1 & 0xFFFF);
        const int i2 = ax + (d1 >= 0 ? kFaceDx[d1] : 0), i1 = ay + (d1 >= 0 ? kFaceDz[d1] : 0);
        for (int j1 = 0; j1 < thirdFloorGrid.height; ++j1)
            for (int k1 = 0; k1 < thirdFloorGrid.width; ++k1) {
                if (!isHouse(baseGrid, k1, j1)) thirdFloorGrid.set(k1, j1, 5);
                else if (k1 == ax && j1 == ay) thirdFloorGrid.set(k1, j1, 3);
                else if (k1 == i2 && j1 == i1) {
                    thirdFloorGrid.set(k1, j1, 3);
                    floorRooms[2].set(k1, j1, 8388608);
                }
            }
        std::vector<int> dirsFree;
        for (int d : kHorizontal)
            if (thirdFloorGrid.get(i2 + kFaceDx[d], i1 + kFaceDz[d]) == 0) dirsFree.push_back(d);
        if (dirsFree.empty()) {
            thirdFloorGrid.set(0, 0, thirdFloorGrid.width, thirdFloorGrid.height, 5);
            second.set(ax, ay, l1);
        } else {
            const int d2 = dirsFree[random.nextInt(static_cast<int>(dirsFree.size()))];
            recursiveCorridor(thirdFloorGrid, i2 + kFaceDx[d2], i1 + kFaceDz[d2], d2, 4);
            while (cleanEdges(thirdFloorGrid)) {}
        }
    }

    void identifyRooms(const SimpleGrid& base, SimpleGrid& rooms) {
        std::vector<std::pair<int, int>> list;
        for (int i = 0; i < base.height; ++i)
            for (int j = 0; j < base.width; ++j)
                if (base.get(j, i) == 2) list.push_back({j, i});
        for (int i = static_cast<int>(list.size()); i > 1; --i) std::swap(list[i - 1], list[random.nextInt(i)]);  // Collections.shuffle
        int k3 = 10;
        for (const auto& [k, l] : list) {
            if (rooms.get(k, l) != 0) continue;
            int i1 = k, j1 = k, k1 = l, l1 = l, i2 = 65536;
            if (rooms.get(k + 1, l) == 0 && rooms.get(k, l + 1) == 0 && rooms.get(k + 1, l + 1) == 0 && base.get(k + 1, l) == 2 && base.get(k, l + 1) == 2 &&
                base.get(k + 1, l + 1) == 2) {
                j1 = k + 1; l1 = l + 1; i2 = 262144;
            } else if (rooms.get(k - 1, l) == 0 && rooms.get(k, l + 1) == 0 && rooms.get(k - 1, l + 1) == 0 && base.get(k - 1, l) == 2 && base.get(k, l + 1) == 2 &&
                       base.get(k - 1, l + 1) == 2) {
                i1 = k - 1; l1 = l + 1; i2 = 262144;
            } else if (rooms.get(k - 1, l) == 0 && rooms.get(k, l - 1) == 0 && rooms.get(k - 1, l - 1) == 0 && base.get(k - 1, l) == 2 && base.get(k, l - 1) == 2 &&
                       base.get(k - 1, l - 1) == 2) {
                i1 = k - 1; k1 = l - 1; i2 = 262144;
            } else if (rooms.get(k + 1, l) == 0 && base.get(k + 1, l) == 2) {
                j1 = k + 1; i2 = 131072;
            } else if (rooms.get(k, l + 1) == 0 && base.get(k, l + 1) == 2) {
                l1 = l + 1; i2 = 131072;
            } else if (rooms.get(k - 1, l) == 0 && base.get(k - 1, l) == 2) {
                i1 = k - 1; i2 = 131072;
            } else if (rooms.get(k, l - 1) == 0 && base.get(k, l - 1) == 2) {
                k1 = l - 1; i2 = 131072;
            }
            int j2 = random.nextBoolean() ? i1 : j1;
            int k2 = random.nextBoolean() ? k1 : l1;
            int l2 = 2097152;
            if (!base.edgesTo(j2, k2, 1)) {
                j2 = j2 == i1 ? j1 : i1;
                k2 = k2 == k1 ? l1 : k1;
                if (!base.edgesTo(j2, k2, 1)) {
                    k2 = k2 == k1 ? l1 : k1;
                    if (!base.edgesTo(j2, k2, 1)) {
                        j2 = j2 == i1 ? j1 : i1;
                        k2 = k2 == k1 ? l1 : k1;
                        if (!base.edgesTo(j2, k2, 1)) {
                            l2 = 0;
                            j2 = i1;
                            k2 = k1;
                        }
                    }
                }
            }
            for (int i3 = k1; i3 <= l1; ++i3)
                for (int j3 = i1; j3 <= j1; ++j3) rooms.set(j3, i3, (j3 == j2 && i3 == k2) ? (1048576 | l2 | i2 | k3) : (i2 | k3));
            ++k3;
        }
    }
};

// ---- RoomCollection (FirstFloor / SecondFloor / ThirdFloor)
struct RoomCollection {
    bool first;
    std::string n(const char* base, int v) const { return std::string(base) + std::to_string(v); }
    std::string get1x1(JavaRandom& r) const { return first ? n("1x1_a", r.nextInt(5) + 1) : n("1x1_b", r.nextInt(4) + 1); }
    std::string get1x1Secret(JavaRandom& r) const { return n("1x1_as", r.nextInt(4) + 1); }
    std::string get1x2SideEntrance(JavaRandom& r, bool stairs) const {
        if (first) return n("1x2_a", r.nextInt(9) + 1);
        return stairs ? "1x2_c_stairs" : n("1x2_c", r.nextInt(4) + 1);
    }
    std::string get1x2FrontEntrance(JavaRandom& r, bool stairs) const {
        if (first) return n("1x2_b", r.nextInt(5) + 1);
        return stairs ? "1x2_d_stairs" : n("1x2_d", r.nextInt(5) + 1);
    }
    std::string get1x2Secret(JavaRandom& r) const { return first ? n("1x2_s", r.nextInt(2) + 1) : n("1x2_se", r.nextInt(1) + 1); }
    std::string get2x2(JavaRandom& r) const { return first ? n("2x2_a", r.nextInt(4) + 1) : n("2x2_b", r.nextInt(5) + 1); }
    std::string get2x2Secret(JavaRandom&) const { return "2x2_s1"; }
};

// ---- MansionTemplate
const StructState kMansionChest("chest[facing=north,type=single,waterlogged=false]");

class MansionTemplate : public TemplatePiece {
public:
    MansionTemplate(const std::string& name, BlockPos pos, Rotation rot, Mirror mirror = Mirror::None) {
        PlacementSettings s;
        s.ignoreEntities = true;
        s.rotation = rot;
        s.mirror = mirror;
        s.processors = {StructureProcessor::ignore({"structure_block"})};
        setup(loadTemplate("woodland_mansion/" + name), pos, s);
    }

protected:
    void handleDataMarker(const std::string& function, BlockPos pos, World& w, JavaRandom& rand, const BoundingBox& bb) override {
        if (function.rfind("Chest", 0) == 0) {
            generateChestAt(w, bb, rand, pos, kMansionChest());  // facing is irrelevant for the stand-in chest
        } else if (function == "Mage" || function == "Warrior") {
            w.setBlock(pos.x, pos.y, pos.z, BlockId::Air);  // evoker / vindicator need entities
        }
    }
};

struct PlacementData {
    Rotation rotation = Rotation::None;
    BlockPos position;
    std::string wallType;
};

// ---- Placer
struct Placer {
    JavaRandom& random;
    PieceList& out;
    int startX = 0, startY = 0;

    void add(const std::string& name, BlockPos pos, Rotation rot, Mirror m = Mirror::None) { out.emplace_back(new MansionTemplate(name, pos, rot, m)); }

    void createMansion(BlockPos pos, Rotation rot, Grid& grid) {
        PlacementData d0;
        d0.position = pos;
        d0.rotation = rot;
        d0.wallType = "wall_flat";
        PlacementData d1;
        entrance(d0);
        d1.position = up(d0.position, 8);
        d1.rotation = d0.rotation;
        d1.wallType = "wall_window";
        SimpleGrid& base = grid.baseGrid;
        SimpleGrid& third = grid.thirdFloorGrid;
        startX = grid.entranceX + 1;
        startY = grid.entranceY + 1;
        const int i = grid.entranceX + 1, j = grid.entranceY;
        traverseOuterWalls(d0, base, FaceSouth, startX, startY, i, j);
        traverseOuterWalls(d1, base, FaceSouth, startX, startY, i, j);
        PlacementData d2;
        d2.position = up(d0.position, 19);
        d2.rotation = d0.rotation;
        d2.wallType = "wall_window";
        bool flag = false;
        for (int k = 0; k < third.height && !flag; ++k)
            for (int l = third.width - 1; l >= 0 && !flag; --l)
                if (isHouse(third, l, k)) {
                    d2.position = offset(d2.position, rotate(rot, FaceSouth), 8 + (k - startY) * 8);
                    d2.position = offset(d2.position, rotate(rot, FaceEast), (l - startX) * 8);
                    traverseWallPiece(d2);
                    traverseOuterWalls(d2, third, FaceSouth, l, k, l, k);
                    flag = true;
                }
        createRoof(up(pos, 16), rot, base, &third);
        createRoof(up(pos, 27), rot, third, nullptr);

        const RoomCollection collections[3] = {{true}, {false}, {false}};
        for (int l2 = 0; l2 < 3; ++l2) {
            const BlockPos floorPos = up(pos, 8 * l2 + (l2 == 2 ? 3 : 0));
            SimpleGrid& rooms = grid.floorRooms[l2];
            SimpleGrid& plan = l2 == 2 ? third : base;
            const std::string s = l2 == 0 ? "carpet_south_1" : "carpet_south_2";
            const std::string s1 = l2 == 0 ? "carpet_west_1" : "carpet_west_2";
            for (int i1 = 0; i1 < plan.height; ++i1)
                for (int j1 = 0; j1 < plan.width; ++j1) {
                    if (plan.get(j1, i1) != 1) continue;
                    BlockPos p1 = offset(floorPos, rotate(rot, FaceSouth), 8 + (i1 - startY) * 8);
                    p1 = offset(p1, rotate(rot, FaceEast), (j1 - startX) * 8);
                    add("corridor_floor", p1, rot);
                    if (plan.get(j1, i1 - 1) == 1 || (rooms.get(j1, i1 - 1) & 8388608) == 8388608) add("carpet_north", up(offset(p1, rotate(rot, FaceEast), 1)), rot);
                    if (plan.get(j1 + 1, i1) == 1 || (rooms.get(j1 + 1, i1) & 8388608) == 8388608)
                        add("carpet_east", up(offset(offset(p1, rotate(rot, FaceSouth), 1), rotate(rot, FaceEast), 5)), rot);
                    if (plan.get(j1, i1 + 1) == 1 || (rooms.get(j1, i1 + 1) & 8388608) == 8388608)
                        add(s, offset(offset(p1, rotate(rot, FaceSouth), 5), rotate(rot, FaceWest), 1), rot);
                    if (plan.get(j1 - 1, i1) == 1 || (rooms.get(j1 - 1, i1) & 8388608) == 8388608)
                        add(s1, offset(offset(p1, rotate(rot, FaceWest), 1), rotate(rot, FaceNorth), 1), rot);
                }
            const std::string s2 = l2 == 0 ? "indoors_wall_1" : "indoors_wall_2";
            const std::string s3 = l2 == 0 ? "indoors_door_1" : "indoors_door_2";
            std::vector<int> list;
            for (int k1 = 0; k1 < plan.height; ++k1)
                for (int l1 = 0; l1 < plan.width; ++l1) {
                    bool flag1 = l2 == 2 && plan.get(l1, k1) == 3;
                    if (!(plan.get(l1, k1) == 2 || flag1)) continue;
                    const int i2 = rooms.get(l1, k1);
                    const int j2 = i2 & 983040, k2 = i2 & 0xFFFF;
                    flag1 = flag1 && (i2 & 8388608) == 8388608;
                    list.clear();
                    if ((i2 & 2097152) == 2097152)
                        for (int d : kHorizontal)
                            if (plan.get(l1 + kFaceDx[d], k1 + kFaceDz[d]) == 1) list.push_back(d);
                    int d1 = -1;
                    if (!list.empty()) d1 = list[random.nextInt(static_cast<int>(list.size()))];
                    else if ((i2 & 1048576) == 1048576) d1 = FaceUp;
                    BlockPos p3 = offset(floorPos, rotate(rot, FaceSouth), 8 + (k1 - startY) * 8);
                    p3 = offset(p3, rotate(rot, FaceEast), -1 + (l1 - startX) * 8);
                    if (isHouse(plan, l1 - 1, k1) && !grid.isRoomId(plan, l1 - 1, k1, l2, k2)) add(d1 == FaceWest ? s3 : s2, p3, rot);
                    if (plan.get(l1 + 1, k1) == 1 && !flag1) add(d1 == FaceEast ? s3 : s2, offset(p3, rotate(rot, FaceEast), 8), rot);
                    if (isHouse(plan, l1, k1 + 1) && !grid.isRoomId(plan, l1, k1 + 1, l2, k2))
                        add(d1 == FaceSouth ? s3 : s2, offset(offset(p3, rotate(rot, FaceSouth), 7), rotate(rot, FaceEast), 7), addRot(rot, Rotation::Cw90));
                    if (plan.get(l1, k1 - 1) == 1 && !flag1)
                        add(d1 == FaceNorth ? s3 : s2, offset(offset(p3, rotate(rot, FaceNorth), 1), rotate(rot, FaceEast), 7), addRot(rot, Rotation::Cw90));
                    if (j2 == 65536) {
                        addRoom1x1(p3, rot, d1, collections[l2]);
                    } else if (j2 == 131072 && d1 >= 0) {
                        const int d3 = grid.get1x2RoomDirection(plan, l1, k1, l2, k2);
                        addRoom1x2(p3, rot, d3, d1, collections[l2], (i2 & 4194304) == 4194304);
                    } else if (j2 == 262144 && d1 >= 0 && d1 != FaceUp) {
                        int dd = rotateY(d1);
                        if (!grid.isRoomId(plan, l1 + kFaceDx[dd], k1 + kFaceDz[dd], l2, k2)) dd ^= 1;
                        addRoom2x2(p3, rot, dd, d1, collections[l2]);
                    } else if (j2 == 262144 && d1 == FaceUp) {
                        add(collections[l2].get2x2Secret(random), offset(p3, rotate(rot, FaceEast), 1), rot, Mirror::None);
                    }
                }
        }
    }

    void traverseOuterWalls(PlacementData& d, const SimpleGrid& g, int dir, int x0, int y0, int x1, int y1) {
        int i = x0, j = y0;
        const int start = dir;
        for (;;) {
            if (!isHouse(g, i + kFaceDx[dir], j + kFaceDz[dir])) {
                traverseTurn(d);
                dir = rotateY(dir);
                if (i != x1 || j != y1 || start != dir) traverseWallPiece(d);
            } else if (isHouse(g, i + kFaceDx[dir], j + kFaceDz[dir]) &&
                       isHouse(g, i + kFaceDx[dir] + kFaceDx[rotateYCcw(dir)], j + kFaceDz[dir] + kFaceDz[rotateYCcw(dir)])) {
                traverseInnerTurn(d);
                i += kFaceDx[dir];
                j += kFaceDz[dir];
                dir = rotateYCcw(dir);
            } else {
                i += kFaceDx[dir];
                j += kFaceDz[dir];
                if (i != x1 || j != y1 || start != dir) traverseWallPiece(d);
            }
            if (i == x1 && j == y1 && start == dir) break;
        }
    }

    void createRoof(BlockPos pos, Rotation rot, const SimpleGrid& g, const SimpleGrid* above) {
        for (int i = 0; i < g.height; ++i)
            for (int j = 0; j < g.width; ++j) {
                BlockPos p = offset(pos, rotate(rot, FaceSouth), 8 + (i - startY) * 8);
                p = offset(p, rotate(rot, FaceEast), (j - startX) * 8);
                const bool covered = above && isHouse(*above, j, i);
                if (!isHouse(g, j, i) || covered) continue;
                add("roof", up(p, 3), rot);
                if (!isHouse(g, j + 1, i)) add("roof_front", offset(p, rotate(rot, FaceEast), 6), rot);
                if (!isHouse(g, j - 1, i)) add("roof_front", offset(offset(p, rotate(rot, FaceEast), 0), rotate(rot, FaceSouth), 7), addRot(rot, Rotation::Cw180));
                if (!isHouse(g, j, i - 1)) add("roof_front", offset(p, rotate(rot, FaceWest), 1), addRot(rot, Rotation::Ccw90));
                if (!isHouse(g, j, i + 1)) add("roof_front", offset(offset(p, rotate(rot, FaceEast), 6), rotate(rot, FaceSouth), 6), addRot(rot, Rotation::Cw90));
            }
        if (above) {
            for (int k = 0; k < g.height; ++k)
                for (int i1 = 0; i1 < g.width; ++i1) {
                    BlockPos p = offset(pos, rotate(rot, FaceSouth), 8 + (k - startY) * 8);
                    p = offset(p, rotate(rot, FaceEast), (i1 - startX) * 8);
                    if (!(isHouse(g, i1, k) && isHouse(*above, i1, k))) continue;
                    if (!isHouse(g, i1 + 1, k)) add("small_wall", offset(p, rotate(rot, FaceEast), 7), rot);
                    if (!isHouse(g, i1 - 1, k)) add("small_wall", offset(offset(p, rotate(rot, FaceWest), 1), rotate(rot, FaceSouth), 6), addRot(rot, Rotation::Cw180));
                    if (!isHouse(g, i1, k - 1)) add("small_wall", offset(offset(p, rotate(rot, FaceWest), 0), rotate(rot, FaceNorth), 1), addRot(rot, Rotation::Ccw90));
                    if (!isHouse(g, i1, k + 1)) add("small_wall", offset(offset(p, rotate(rot, FaceEast), 6), rotate(rot, FaceSouth), 7), addRot(rot, Rotation::Cw90));
                    if (!isHouse(g, i1 + 1, k)) {
                        if (!isHouse(g, i1, k - 1)) add("small_wall_corner", offset(offset(p, rotate(rot, FaceEast), 7), rotate(rot, FaceNorth), 2), rot);
                        if (!isHouse(g, i1, k + 1))
                            add("small_wall_corner", offset(offset(p, rotate(rot, FaceEast), 8), rotate(rot, FaceSouth), 7), addRot(rot, Rotation::Cw90));
                    }
                    if (!isHouse(g, i1 - 1, k)) {
                        if (!isHouse(g, i1, k - 1))
                            add("small_wall_corner", offset(offset(p, rotate(rot, FaceWest), 2), rotate(rot, FaceNorth), 1), addRot(rot, Rotation::Ccw90));
                        if (!isHouse(g, i1, k + 1))
                            add("small_wall_corner", offset(offset(p, rotate(rot, FaceWest), 1), rotate(rot, FaceSouth), 8), addRot(rot, Rotation::Cw180));
                    }
                }
        }
        for (int l = 0; l < g.height; ++l)
            for (int j1 = 0; j1 < g.width; ++j1) {
                BlockPos p = offset(pos, rotate(rot, FaceSouth), 8 + (l - startY) * 8);
                p = offset(p, rotate(rot, FaceEast), (j1 - startX) * 8);
                const bool covered = above && isHouse(*above, j1, l);
                if (!isHouse(g, j1, l) || covered) continue;
                if (!isHouse(g, j1 + 1, l)) {
                    const BlockPos p16 = offset(p, rotate(rot, FaceEast), 6);
                    if (!isHouse(g, j1, l + 1)) add("roof_corner", offset(p16, rotate(rot, FaceSouth), 6), rot);
                    else if (isHouse(g, j1 + 1, l + 1)) add("roof_inner_corner", offset(p16, rotate(rot, FaceSouth), 5), rot);
                    if (!isHouse(g, j1, l - 1)) add("roof_corner", p16, addRot(rot, Rotation::Ccw90));
                    else if (isHouse(g, j1 + 1, l - 1))
                        add("roof_inner_corner", offset(offset(p, rotate(rot, FaceEast), 9), rotate(rot, FaceNorth), 2), addRot(rot, Rotation::Cw90));
                }
                if (!isHouse(g, j1 - 1, l)) {
                    const BlockPos p17 = offset(offset(p, rotate(rot, FaceEast), 0), rotate(rot, FaceSouth), 0);
                    if (!isHouse(g, j1, l + 1)) add("roof_corner", offset(p17, rotate(rot, FaceSouth), 6), addRot(rot, Rotation::Cw90));
                    else if (isHouse(g, j1 - 1, l + 1))
                        add("roof_inner_corner", offset(offset(p17, rotate(rot, FaceSouth), 8), rotate(rot, FaceWest), 3), addRot(rot, Rotation::Ccw90));
                    if (!isHouse(g, j1, l - 1)) add("roof_corner", p17, addRot(rot, Rotation::Cw180));
                    else if (isHouse(g, j1 - 1, l - 1)) add("roof_inner_corner", offset(p17, rotate(rot, FaceSouth), 1), addRot(rot, Rotation::Cw180));
                }
            }
    }

    void entrance(PlacementData& d) {
        add("entrance", offset(d.position, rotate(d.rotation, FaceWest), 9), d.rotation);
        d.position = offset(d.position, rotate(d.rotation, FaceSouth), 16);
    }
    void traverseWallPiece(PlacementData& d) {
        add(d.wallType, offset(d.position, rotate(d.rotation, FaceEast), 7), d.rotation);
        d.position = offset(d.position, rotate(d.rotation, FaceSouth), 8);
    }
    void traverseTurn(PlacementData& d) {
        d.position = offset(d.position, rotate(d.rotation, FaceSouth), -1);
        add("wall_corner", d.position, d.rotation);
        d.position = offset(d.position, rotate(d.rotation, FaceSouth), -7);
        d.position = offset(d.position, rotate(d.rotation, FaceWest), -6);
        d.rotation = addRot(d.rotation, Rotation::Cw90);
    }
    void traverseInnerTurn(PlacementData& d) {
        d.position = offset(d.position, rotate(d.rotation, FaceSouth), 6);
        d.position = offset(d.position, rotate(d.rotation, FaceEast), 8);
        d.rotation = addRot(d.rotation, Rotation::Ccw90);
    }

    void addRoom1x1(BlockPos pos, Rotation rot, int dir, const RoomCollection& rc) {
        Rotation r = Rotation::None;
        std::string s = rc.get1x1(random);
        if (dir != FaceEast) {
            if (dir == FaceNorth) r = addRot(r, Rotation::Ccw90);
            else if (dir == FaceWest) r = addRot(r, Rotation::Cw180);
            else if (dir == FaceSouth) r = addRot(r, Rotation::Cw90);
            else s = rc.get1x1Secret(random);
        }
        BlockPos p = templateZeroPosition({1, 0, 0}, Mirror::None, r, 7, 7);
        r = addRot(r, rot);
        p = rotatePos(p, rot);
        add(s, {pos.x + p.x, pos.y, pos.z + p.z}, r);
    }

    void addRoom1x2(BlockPos pos, Rotation rot, int d4, int d5, const RoomCollection& rc, bool stairs) {
        auto at = [&](int e, int sn, int nOff) {  // pos offset by east e and south sn (or north)
            BlockPos p = offset(pos, rotate(rot, FaceEast), e);
            return nOff ? offset(p, rotate(rot, FaceNorth), sn) : offset(p, rotate(rot, FaceSouth), sn);
        };
        if (d5 == FaceEast && d4 == FaceSouth) add(rc.get1x2SideEntrance(random, stairs), at(1, 0, 0), rot);
        else if (d5 == FaceEast && d4 == FaceNorth) add(rc.get1x2SideEntrance(random, stairs), at(1, 6, 0), rot, Mirror::LeftRight);
        else if (d5 == FaceWest && d4 == FaceNorth) add(rc.get1x2SideEntrance(random, stairs), at(7, 6, 0), addRot(rot, Rotation::Cw180));
        else if (d5 == FaceWest && d4 == FaceSouth) add(rc.get1x2SideEntrance(random, stairs), at(7, 0, 0), rot, Mirror::FrontBack);
        else if (d5 == FaceSouth && d4 == FaceEast) add(rc.get1x2SideEntrance(random, stairs), at(1, 0, 0), addRot(rot, Rotation::Cw90), Mirror::LeftRight);
        else if (d5 == FaceSouth && d4 == FaceWest) add(rc.get1x2SideEntrance(random, stairs), at(7, 0, 0), addRot(rot, Rotation::Cw90));
        else if (d5 == FaceNorth && d4 == FaceWest) add(rc.get1x2SideEntrance(random, stairs), at(7, 6, 0), addRot(rot, Rotation::Cw90), Mirror::FrontBack);
        else if (d5 == FaceNorth && d4 == FaceEast) add(rc.get1x2SideEntrance(random, stairs), at(1, 6, 0), addRot(rot, Rotation::Ccw90));
        else if (d5 == FaceSouth && d4 == FaceNorth) add(rc.get1x2FrontEntrance(random, stairs), at(1, 8, 1), rot);
        else if (d5 == FaceNorth && d4 == FaceSouth) add(rc.get1x2FrontEntrance(random, stairs), at(7, 14, 0), addRot(rot, Rotation::Cw180));
        else if (d5 == FaceWest && d4 == FaceEast) add(rc.get1x2FrontEntrance(random, stairs), at(15, 0, 0), addRot(rot, Rotation::Cw90));
        else if (d5 == FaceEast && d4 == FaceWest) add(rc.get1x2FrontEntrance(random, stairs), offset(offset(pos, rotate(rot, FaceWest), 7), rotate(rot, FaceSouth), 6), addRot(rot, Rotation::Ccw90));
        else if (d5 == FaceUp && d4 == FaceEast) add(rc.get1x2Secret(random), at(15, 0, 0), addRot(rot, Rotation::Cw90));
        else if (d5 == FaceUp && d4 == FaceSouth) add(rc.get1x2Secret(random), at(1, 0, 1), rot);
    }

    void addRoom2x2(BlockPos pos, Rotation rot, int d4, int d5, const RoomCollection& rc) {
        int i = 0, j = 0;
        Rotation r = rot;
        Mirror m = Mirror::None;
        if (d5 == FaceEast && d4 == FaceSouth) i = -7;
        else if (d5 == FaceEast && d4 == FaceNorth) { i = -7; j = 6; m = Mirror::LeftRight; }
        else if (d5 == FaceNorth && d4 == FaceEast) { i = 1; j = 14; r = addRot(rot, Rotation::Ccw90); }
        else if (d5 == FaceNorth && d4 == FaceWest) { i = 7; j = 14; r = addRot(rot, Rotation::Ccw90); m = Mirror::LeftRight; }
        else if (d5 == FaceSouth && d4 == FaceWest) { i = 7; j = -8; r = addRot(rot, Rotation::Cw90); }
        else if (d5 == FaceSouth && d4 == FaceEast) { i = 1; j = -8; r = addRot(rot, Rotation::Cw90); m = Mirror::LeftRight; }
        else if (d5 == FaceWest && d4 == FaceNorth) { i = 15; j = 6; r = addRot(rot, Rotation::Cw180); }
        else if (d5 == FaceWest && d4 == FaceSouth) { i = 15; m = Mirror::FrontBack; }
        BlockPos p = offset(pos, rotate(rot, FaceEast), i);
        p = offset(p, rotate(rot, FaceSouth), j);
        add(rc.get2x2(random), p, r, m);
    }
};

}  // namespace

// WoodlandMansionStructure.Start.init
void buildWoodlandMansion(World& w, int cx, int cz, JavaRandom& rand, PieceList& out) {
    const Rotation rotation = static_cast<Rotation>(rand.nextInt(4));
    int i = 5, j = 5;
    if (rotation == Rotation::Cw90) i = -5;
    else if (rotation == Rotation::Cw180) { i = -5; j = -5; }
    else if (rotation == Rotation::Ccw90) j = -5;
    const int k = (cx << 4) + 7, l = (cz << 4) + 7;
    auto h = [&](int x, int z) { return w.generator().terrainHeight(x, z, true); };
    const int i2 = std::min(std::min(h(k, l), h(k, l + j)), std::min(h(k + i, l), h(k + i, l + j)));
    if (i2 < 60) return;
    Grid grid(rand);
    Placer placer{rand, out};
    placer.createMansion({cx * 16 + 8, i2 + 1, cz * 16 + 8}, rotation, grid);
}

}  // namespace mc::gen
