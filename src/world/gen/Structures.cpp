#include "world/gen/Structures.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <mutex>
#include <unordered_map>

#include "world/Biome.hpp"
#include "world/World.hpp"
#include "world/gen/Jigsaw.hpp"

namespace mc::gen {

// ============================================================================ block states used by structure code
namespace {

std::vector<const StructState*>& stateList() {
    static std::vector<const StructState*> v;
    return v;
}

void registerStructureStates() {
    for (const StructState* s : stateList()) {
        const BlockId base = blockStateFromString(s->text);
        const StateDesc& d = stateDesc(base);
        if (d.name.empty()) continue;
        const std::string name = d.name;
        const StateProps props = d.props;
        for (int m = 0; m < 3; ++m)
            for (int r = 0; r < 4; ++r) blockState(name, transformProps(props, static_cast<Mirror>(m), static_cast<Rotation>(r)));
    }
}

[[maybe_unused]] const bool kRegistered = (addStateRegistrar(&registerStructureStates), true);

}  // namespace

StructState::StructState(const char* t) : text(t) { stateList().push_back(this); }

std::vector<std::string> unresolvedStructureStates() {
    std::vector<std::string> out;
    for (const StructState* s : stateList())
        if ((*s)() == BlockId::Air && std::string(s->text).rfind("air", 0) != 0) out.push_back(s->text);
    return out;
}

BlockId StructState::operator()() const {
    if (version != blockRegistryVersion()) {
        id = blockStateFromString(text);
        version = blockRegistryVersion();
    }
    return id;
}

namespace {

#define ST(name, text) const StructState name(text)
ST(kAir, "air");
ST(kChest, "chest[facing=north,type=single,waterlogged=false]");
ST(kDispenserN, "dispenser[facing=north,triggered=false]");

bool isLiquid(BlockId id) { return blockInfo(id).shape == RenderShape::Liquid; }

}  // namespace

// ============================================================================ StructurePiece
void StructurePiece::setCoordBaseMode(int face) {
    orientation_ = face;
    switch (face) {
        case FaceSouth: mirror_ = Mirror::LeftRight; rotation_ = Rotation::None; break;
        case FaceWest: mirror_ = Mirror::LeftRight; rotation_ = Rotation::Cw90; break;
        case FaceEast: mirror_ = Mirror::None; rotation_ = Rotation::Cw90; break;
        default: mirror_ = Mirror::None; rotation_ = Rotation::None; break;
    }
}

int StructurePiece::getXWithOffset(int x, int z) const {
    switch (orientation_) {
        case FaceNorth: case FaceSouth: return box.minX + x;
        case FaceWest: return box.maxX - z;
        case FaceEast: return box.minX + z;
        default: return x;
    }
}
int StructurePiece::getYWithOffset(int y) const { return orientation_ < 0 ? y : y + box.minY; }
int StructurePiece::getZWithOffset(int x, int z) const {
    switch (orientation_) {
        case FaceNorth: return box.maxZ - z;
        case FaceSouth: return box.minZ + z;
        case FaceWest: case FaceEast: return box.minZ + x;
        default: return z;
    }
}

namespace {
std::vector<BlockPos> g_postProcess;  // StructurePiece.BLOCKS_NEEDING_POSTPROCESSING positions (fences, bars, panes)

enum class Connect { None, Fence, NetherFence, Pane };
Connect connectKind(const std::string& n) {
    if (n == "nether_brick_fence") return Connect::NetherFence;
    if (n.size() > 6 && n.compare(n.size() - 6, 6, "_fence") == 0) return Connect::Fence;
    if (n == "iron_bars" || n == "glass_pane" || (n.size() > 11 && n.compare(n.size() - 11, 11, "_glass_pane") == 0)) return Connect::Pane;
    return Connect::None;
}
const char* const kFenceBlocks[] = {"oak_fence", "spruce_fence", "birch_fence", "jungle_fence", "acacia_fence", "dark_oak_fence", "nether_brick_fence",
                                    "iron_bars", "glass_pane"};

// every connection combination, so post-processing can pick any of them
void registerConnectionStates() {
    for (const char* name : kFenceBlocks)
        for (int mask = 0; mask < 16; ++mask)
            for (const char* wl : {"false", "true"})
                blockState(name, {{"north", mask & 1 ? "true" : "false"}, {"east", mask & 2 ? "true" : "false"}, {"south", mask & 4 ? "true" : "false"},
                                  {"west", mask & 8 ? "true" : "false"}, {"waterlogged", wl}});
}
[[maybe_unused]] const bool kConnectionsRegistered = (addStateRegistrar(&registerConnectionStates), true);
}  // namespace

void StructurePiece::setBlockState(World& w, BlockId state, int x, int y, int z, const BoundingBox& bb) {
    const BlockPos p{getXWithOffset(x, z), getYWithOffset(y), getZWithOffset(x, z)};
    if (!bb.contains(p)) return;
    const BlockId id = transformState(state, mirror_, rotation_);
    w.setBlock(p.x, p.y, p.z, id);
    if (connectKind(stateDesc(id).name) != Connect::None) g_postProcess.push_back(p);
}

// ChunkPrimer post-processing for code-built structures: fences / bars / panes connect to their neighbours
// (FenceBlock / PaneBlock.getStateForPlacement rules).
void runStructurePostProcessing(World& w) {
    static const int dx[4] = {0, 1, 0, -1}, dz[4] = {-1, 0, 1, 0};
    static const char* sides[4] = {"north", "east", "south", "west"};
    for (const BlockPos& p : g_postProcess) {
        const BlockId id = w.getBlock(p.x, p.y, p.z);
        const StateDesc& d = stateDesc(id);
        const Connect kind = connectKind(d.name);
        if (kind == Connect::None) continue;
        StateProps props = d.props;
        for (int i = 0; i < 4; ++i) {
            const BlockId n = w.getBlock(p.x + dx[i], p.y, p.z + dz[i]);
            const std::string& nn = stateDesc(n).name;
            const Connect nk = connectKind(nn);
            const bool solid = blockInfo(n).opaque;
            bool connect;
            if (kind == Connect::Pane) connect = nk == Connect::Pane || solid || (nn.size() > 5 && nn.compare(nn.size() - 5, 5, "_wall") == 0);
            else connect = nk == kind || solid || (nn.size() > 11 && nn.compare(nn.size() - 11, 11, "_fence_gate") == 0);
            props[sides[i]] = connect ? "true" : "false";
        }
        const BlockId out = blockState(d.name, props);
        if (out != BlockId::Air) w.setBlock(p.x, p.y, p.z, out);
    }
    g_postProcess.clear();
}

BlockId StructurePiece::getBlockStateFromPos(World& w, int x, int y, int z, const BoundingBox& bb) const {
    const BlockPos p{getXWithOffset(x, z), getYWithOffset(y), getZWithOffset(x, z)};
    return bb.contains(p) ? w.getBlock(p.x, p.y, p.z) : BlockId::Air;
}

bool StructurePiece::getSkyBrightness(World& w, int x, int y, int z, const BoundingBox& bb) const {
    const int i = getXWithOffset(x, z), j = getYWithOffset(y + 1), k = getZWithOffset(x, z);
    if (!bb.contains({i, j, k})) return false;
    return j < w.getHeight(Hm::OceanFloorWg, i, k);
}

void StructurePiece::fillWithAir(World& w, const BoundingBox& bb, int x0, int y0, int z0, int x1, int y1, int z1) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (int z = z0; z <= z1; ++z) setBlockState(w, BlockId::Air, x, y, z, bb);
}

void StructurePiece::fillWithBlocks(World& w, const BoundingBox& bb, int x0, int y0, int z0, int x1, int y1, int z1, BlockId boundary, BlockId inside,
                                    bool existingOnly) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (int z = z0; z <= z1; ++z) {
                if (existingOnly && getBlockStateFromPos(w, x, y, z, bb) == BlockId::Air) continue;
                const bool edge = y == y0 || y == y1 || x == x0 || x == x1 || z == z0 || z == z1;
                setBlockState(w, edge ? boundary : inside, x, y, z, bb);
            }
}

void StructurePiece::fillWithRandomizedBlocks(World& w, const BoundingBox& bb, int x0, int y0, int z0, int x1, int y1, int z1, bool alwaysReplace,
                                              JavaRandom& rand, const std::function<BlockId(JavaRandom&, int, int, int, bool)>& selector) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (int z = z0; z <= z1; ++z) {
                if (alwaysReplace && getBlockStateFromPos(w, x, y, z, bb) == BlockId::Air) continue;
                const bool wall = y == y0 || y == y1 || x == x0 || x == x1 || z == z0 || z == z1;
                setBlockState(w, selector(rand, x, y, z, wall), x, y, z, bb);
            }
}

void StructurePiece::generateMaybeBox(World& w, const BoundingBox& bb, JavaRandom& rand, float chance, int x0, int y0, int z0, int x1, int y1, int z1,
                                      BlockId edge, BlockId state, bool requireNonAir, bool requiredSkylight) {
    for (int y = y0; y <= y1; ++y)
        for (int x = x0; x <= x1; ++x)
            for (int z = z0; z <= z1; ++z) {
                if (rand.nextFloat() > chance) continue;
                if (requireNonAir && getBlockStateFromPos(w, x, y, z, bb) == BlockId::Air) continue;
                if (requiredSkylight && !getSkyBrightness(w, x, y, z, bb)) continue;
                const bool e = y == y0 || y == y1 || x == x0 || x == x1 || z == z0 || z == z1;
                setBlockState(w, e ? edge : state, x, y, z, bb);
            }
}

void StructurePiece::randomlyPlaceBlock(World& w, const BoundingBox& bb, JavaRandom& rand, float chance, int x, int y, int z, BlockId state) {
    if (rand.nextFloat() < chance) setBlockState(w, state, x, y, z, bb);
}

void StructurePiece::randomlyRareFillWithBlocks(World& w, const BoundingBox& bb, int x0, int y0, int z0, int x1, int y1, int z1, BlockId state,
                                                bool excludeAir) {
    const float f = static_cast<float>(x1 - x0 + 1), f1 = static_cast<float>(y1 - y0 + 1), f2 = static_cast<float>(z1 - z0 + 1);
    const float f3 = static_cast<float>(x0) + f / 2.0f, f4 = static_cast<float>(z0) + f2 / 2.0f;
    for (int y = y0; y <= y1; ++y) {
        const float f5 = static_cast<float>(y - y0) / f1;
        for (int x = x0; x <= x1; ++x) {
            const float f6 = (static_cast<float>(x) - f3) / (f * 0.5f);
            for (int z = z0; z <= z1; ++z) {
                const float f7 = (static_cast<float>(z) - f4) / (f2 * 0.5f);
                if (excludeAir && getBlockStateFromPos(w, x, y, z, bb) == BlockId::Air) continue;
                if (f6 * f6 + f5 * f5 + f7 * f7 <= 1.05f) setBlockState(w, state, x, y, z, bb);
            }
        }
    }
}

void StructurePiece::replaceAirAndLiquidDownwards(World& w, BlockId state, int x, int y, int z, const BoundingBox& bb) {
    const int i = getXWithOffset(x, z), k = getZWithOffset(x, z);
    int j = getYWithOffset(y);
    if (!bb.contains({i, j, k})) return;
    while ((w.getBlock(i, j, k) == BlockId::Air || isLiquid(w.getBlock(i, j, k))) && j > 1) {
        w.setBlock(i, j, k, state);
        --j;
    }
}

bool StructurePiece::generateChest(World& w, const BoundingBox& bb, JavaRandom& rand, int x, int y, int z) {
    return generateChestAt(w, bb, rand, {getXWithOffset(x, z), getYWithOffset(y), getZWithOffset(x, z)}, kChest());
}

bool StructurePiece::generateChestAt(World& w, const BoundingBox& bb, JavaRandom& rand, BlockPos pos, BlockId state) {
    if (!bb.contains(pos) || stateDesc(w.getBlock(pos.x, pos.y, pos.z)).name == "chest") return false;
    w.setBlock(pos.x, pos.y, pos.z, state);
    rand.nextLong();  // ChestTileEntity.setLootTable: loot seed (chests hold no items yet)
    return true;
}

bool StructurePiece::createDispenser(World& w, const BoundingBox& bb, JavaRandom& rand, int x, int y, int z, int facing) {
    const BlockPos p{getXWithOffset(x, z), getYWithOffset(y), getZWithOffset(x, z)};
    if (!bb.contains(p) || stateDesc(w.getBlock(p.x, p.y, p.z)).name == "dispenser") return false;
    static const char* names[6] = {"down", "up", "north", "south", "west", "east"};
    setBlockState(w, blockState("dispenser", {{"facing", names[facing]}, {"triggered", "false"}}), x, y, z, bb);
    rand.nextLong();
    return true;
}

bool StructurePiece::isLiquidInStructureBoundingBox(World& w, const BoundingBox& bb) const {
    const int i = std::max(box.minX - 1, bb.minX), j = std::max(box.minY - 1, bb.minY), k = std::max(box.minZ - 1, bb.minZ);
    const int l = std::min(box.maxX + 1, bb.maxX), i1 = std::min(box.maxY + 1, bb.maxY), j1 = std::min(box.maxZ + 1, bb.maxZ);
    for (int x = i; x <= l; ++x)
        for (int z = k; z <= j1; ++z)
            if (isLiquid(w.getBlock(x, j, z)) || isLiquid(w.getBlock(x, i1, z))) return true;
    for (int x = i; x <= l; ++x)
        for (int y = j; y <= i1; ++y)
            if (isLiquid(w.getBlock(x, y, k)) || isLiquid(w.getBlock(x, y, j1))) return true;
    for (int z = k; z <= j1; ++z)
        for (int y = j; y <= i1; ++y)
            if (isLiquid(w.getBlock(i, y, z)) || isLiquid(w.getBlock(l, y, z))) return true;
    return false;
}

BoundingBox componentBox(int x, int y, int z, int xMin, int yMin, int zMin, int xMax, int yMax, int zMax, int facing) {
    switch (facing) {
        case FaceNorth: return {x + xMin, y + yMin, z - zMax + 1 + zMin, x + xMax - 1 + xMin, y + yMax - 1 + yMin, z + zMin};
        case FaceSouth: return {x + xMin, y + yMin, z + zMin, x + xMax - 1 + xMin, y + yMax - 1 + yMin, z + zMax - 1 + zMin};
        case FaceWest: return {x - zMax + 1 + zMin, y + yMin, z + xMin, x + zMin, y + yMax - 1 + yMin, z + xMax - 1 + xMin};
        case FaceEast: return {x + zMin, y + yMin, z + xMin, x + zMax - 1 + zMin, y + yMax - 1 + yMin, z + xMax - 1 + xMin};
        default: return {x + xMin, y + yMin, z + zMin, x + xMax - 1 + xMin, y + yMax - 1 + yMin, z + zMax - 1 + zMin};
    }
}

StructurePiece* findIntersecting(const PieceList& list, const BoundingBox& box) {
    for (const auto& p : list)
        if (p->box.intersects(box)) return p.get();
    return nullptr;
}

// ============================================================================ ScatteredStructurePiece
namespace {
int randomHorizontal(JavaRandom& r) {  // Direction.Plane.HORIZONTAL.random: north, east, south, west
    static const int dirs[4] = {FaceNorth, FaceEast, FaceSouth, FaceWest};
    return dirs[r.nextInt(4)];
}
}  // namespace

ScatteredPiece::ScatteredPiece(JavaRandom& rand, int x, int y, int z, int width, int height, int depth) : width_(width), height_(height), depth_(depth) {
    setCoordBaseMode(randomHorizontal(rand));
    if (coordBaseMode() == FaceNorth || coordBaseMode() == FaceSouth) box = {x, y, z, x + width - 1, y + height - 1, z + depth - 1};
    else box = {x, y, z, x + depth - 1, y + height - 1, z + width - 1};
}

bool ScatteredPiece::adjustToAverageHeight(World& w, const BoundingBox& bb, int yOffset) {
    if (hPos_ >= 0) return true;
    int sum = 0, n = 0;
    for (int z = box.minZ; z <= box.maxZ; ++z)
        for (int x = box.minX; x <= box.maxX; ++x)
            if (bb.contains({x, 64, z})) {
                sum += w.getHeight(Hm::MotionBlockingNoLeaves, x, z);
                ++n;
            }
    if (n == 0) return false;
    hPos_ = sum / n;
    box.offset(0, hPos_ - box.minY + yOffset, 0);
    return true;
}

// ============================================================================ TemplateStructurePiece
void TemplatePiece::setup(const Template* t, BlockPos pos, const PlacementSettings& settings) {
    template_ = t;
    setCoordBaseMode(FaceNorth);
    templatePosition_ = pos;
    settings_ = settings;
    box = t ? templateBox(*t, settings_, pos) : BoundingBox{pos.x, pos.y, pos.z, pos.x, pos.y, pos.z};
}

void TemplatePiece::offset(int x, int y, int z) {
    StructurePiece::offset(x, y, z);
    templatePosition_ = {templatePosition_.x + x, templatePosition_.y + y, templatePosition_.z + z};
}

bool TemplatePiece::addComponentParts(World& w, JavaRandom& rand, const BoundingBox& chunkBox, ChunkPos) {
    if (!template_) return true;
    settings_.setBox(chunkBox);
    box = templateBox(*template_, settings_, templatePosition_);
    if (placeTemplate(w, *template_, templatePosition_, settings_)) {
        for (const auto& [pos, meta] : templateDataMarkers(*template_, templatePosition_, settings_)) handleDataMarker(meta, pos, w, rand, chunkBox);
    }
    return true;
}

// ============================================================================ structures
namespace {

// ---- SwampHutPiece
ST(kSprucePlanks, "spruce_planks");
ST(kOakLog, "oak_log[axis=y]");
ST(kOakFence, "oak_fence[east=false,north=false,south=false,waterlogged=false,west=false]");
ST(kPottedRedMushroom, "potted_red_mushroom");
ST(kCraftingTable, "crafting_table");
ST(kCauldron, "cauldron[level=0]");
ST(kSpruceStairsN, "spruce_stairs[facing=north,half=bottom,shape=straight,waterlogged=false]");
ST(kSpruceStairsE, "spruce_stairs[facing=east,half=bottom,shape=straight,waterlogged=false]");
ST(kSpruceStairsW, "spruce_stairs[facing=west,half=bottom,shape=straight,waterlogged=false]");
ST(kSpruceStairsS, "spruce_stairs[facing=south,half=bottom,shape=straight,waterlogged=false]");
ST(kSpruceStairsNOR, "spruce_stairs[facing=north,half=bottom,shape=outer_right,waterlogged=false]");
ST(kSpruceStairsNOL, "spruce_stairs[facing=north,half=bottom,shape=outer_left,waterlogged=false]");
ST(kSpruceStairsSOL, "spruce_stairs[facing=south,half=bottom,shape=outer_left,waterlogged=false]");
ST(kSpruceStairsSOR, "spruce_stairs[facing=south,half=bottom,shape=outer_right,waterlogged=false]");

class SwampHutPiece : public ScatteredPiece {
public:
    SwampHutPiece(JavaRandom& r, int x, int z) : ScatteredPiece(r, x, 64, z, 7, 7, 9) {}
    bool addComponentParts(World& w, JavaRandom&, const BoundingBox& bb, ChunkPos) override {
        if (!adjustToAverageHeight(w, bb, 0)) return false;
        const BlockId planks = kSprucePlanks(), log = kOakLog(), fence = kOakFence();
        fillWithBlocks(w, bb, 1, 1, 1, 5, 1, 7, planks, planks, false);
        fillWithBlocks(w, bb, 1, 4, 2, 5, 4, 7, planks, planks, false);
        fillWithBlocks(w, bb, 2, 1, 0, 4, 1, 0, planks, planks, false);
        fillWithBlocks(w, bb, 2, 2, 2, 3, 3, 2, planks, planks, false);
        fillWithBlocks(w, bb, 1, 2, 3, 1, 3, 6, planks, planks, false);
        fillWithBlocks(w, bb, 5, 2, 3, 5, 3, 6, planks, planks, false);
        fillWithBlocks(w, bb, 2, 2, 7, 4, 3, 7, planks, planks, false);
        fillWithBlocks(w, bb, 1, 0, 2, 1, 3, 2, log, log, false);
        fillWithBlocks(w, bb, 5, 0, 2, 5, 3, 2, log, log, false);
        fillWithBlocks(w, bb, 1, 0, 7, 1, 3, 7, log, log, false);
        fillWithBlocks(w, bb, 5, 0, 7, 5, 3, 7, log, log, false);
        setBlockState(w, fence, 2, 3, 2, bb);
        setBlockState(w, fence, 3, 3, 7, bb);
        setBlockState(w, BlockId::Air, 1, 3, 4, bb);
        setBlockState(w, BlockId::Air, 5, 3, 4, bb);
        setBlockState(w, BlockId::Air, 5, 3, 5, bb);
        setBlockState(w, kPottedRedMushroom(), 1, 3, 5, bb);
        setBlockState(w, kCraftingTable(), 3, 2, 6, bb);
        setBlockState(w, kCauldron(), 4, 2, 6, bb);
        setBlockState(w, fence, 1, 2, 1, bb);
        setBlockState(w, fence, 5, 2, 1, bb);
        fillWithBlocks(w, bb, 0, 4, 1, 6, 4, 1, kSpruceStairsN(), kSpruceStairsN(), false);
        fillWithBlocks(w, bb, 0, 4, 2, 0, 4, 7, kSpruceStairsE(), kSpruceStairsE(), false);
        fillWithBlocks(w, bb, 6, 4, 2, 6, 4, 7, kSpruceStairsW(), kSpruceStairsW(), false);
        fillWithBlocks(w, bb, 0, 4, 8, 6, 4, 8, kSpruceStairsS(), kSpruceStairsS(), false);
        setBlockState(w, kSpruceStairsNOR(), 0, 4, 1, bb);
        setBlockState(w, kSpruceStairsNOL(), 6, 4, 1, bb);
        setBlockState(w, kSpruceStairsSOL(), 0, 4, 8, bb);
        setBlockState(w, kSpruceStairsSOR(), 6, 4, 8, bb);
        for (int i = 2; i <= 7; i += 5)
            for (int j = 1; j <= 5; j += 4) replaceAirAndLiquidDownwards(w, log, j, -1, i, bb);
        return true;  // the witch and her cat need entities
    }
};

// ---- DesertPyramidPiece (translated from the Java with tools/port_piece.py)
ST(kDp0, "sandstone");
ST(kDp1, "air");
ST(kDp2, "sandstone_stairs[facing=north]");
ST(kDp3, "sandstone_stairs[facing=south]");
ST(kDp4, "sandstone_stairs[facing=east]");
ST(kDp5, "sandstone_stairs[facing=west]");
ST(kDp6, "cut_sandstone");
ST(kDp7, "sandstone_slab");
ST(kDp8, "chiseled_sandstone");
ST(kDp9, "orange_terracotta");
ST(kDp10, "blue_terracotta");
ST(kDp11, "stone_pressure_plate");
ST(kDp12, "tnt");

class DesertPyramidPiece : public ScatteredPiece {
public:
    DesertPyramidPiece(JavaRandom& r, int x, int z) : ScatteredPiece(r, x, 64, z, 21, 15, 21) {}
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override {

      fillWithBlocks(w, bb, 0, -4, 0, width_ - 1, 0, depth_ - 1, kDp0(), kDp0(), false);

      for(int i = 1; i <= 9; ++i) {
         fillWithBlocks(w, bb, i, i, i, width_ - 1 - i, i, depth_ - 1 - i, kDp0(), kDp0(), false);
         fillWithBlocks(w, bb, i + 1, i, i + 1, width_ - 2 - i, i, depth_ - 2 - i, kDp1(), kDp1(), false);
      }

      for(int k1 = 0; k1 < width_; ++k1) {
         for(int j = 0; j < depth_; ++j) {
                        replaceAirAndLiquidDownwards(w, kDp0(), k1, -5, j, bb);
         }
      }

      fillWithBlocks(w, bb, 0, 0, 0, 4, 9, 4, kDp0(), kDp1(), false);
      fillWithBlocks(w, bb, 1, 10, 1, 3, 10, 3, kDp0(), kDp0(), false);
      setBlockState(w, kDp2(), 2, 10, 0, bb);
      setBlockState(w, kDp3(), 2, 10, 4, bb);
      setBlockState(w, kDp4(), 0, 10, 2, bb);
      setBlockState(w, kDp5(), 4, 10, 2, bb);
      fillWithBlocks(w, bb, width_ - 5, 0, 0, width_ - 1, 9, 4, kDp0(), kDp1(), false);
      fillWithBlocks(w, bb, width_ - 4, 10, 1, width_ - 2, 10, 3, kDp0(), kDp0(), false);
      setBlockState(w, kDp2(), width_ - 3, 10, 0, bb);
      setBlockState(w, kDp3(), width_ - 3, 10, 4, bb);
      setBlockState(w, kDp4(), width_ - 5, 10, 2, bb);
      setBlockState(w, kDp5(), width_ - 1, 10, 2, bb);
      fillWithBlocks(w, bb, 8, 0, 0, 12, 4, 4, kDp0(), kDp1(), false);
      fillWithBlocks(w, bb, 9, 1, 0, 11, 3, 4, kDp1(), kDp1(), false);
      setBlockState(w, kDp6(), 9, 1, 1, bb);
      setBlockState(w, kDp6(), 9, 2, 1, bb);
      setBlockState(w, kDp6(), 9, 3, 1, bb);
      setBlockState(w, kDp6(), 10, 3, 1, bb);
      setBlockState(w, kDp6(), 11, 3, 1, bb);
      setBlockState(w, kDp6(), 11, 2, 1, bb);
      setBlockState(w, kDp6(), 11, 1, 1, bb);
      fillWithBlocks(w, bb, 4, 1, 1, 8, 3, 3, kDp0(), kDp1(), false);
      fillWithBlocks(w, bb, 4, 1, 2, 8, 2, 2, kDp1(), kDp1(), false);
      fillWithBlocks(w, bb, 12, 1, 1, 16, 3, 3, kDp0(), kDp1(), false);
      fillWithBlocks(w, bb, 12, 1, 2, 16, 2, 2, kDp1(), kDp1(), false);
      fillWithBlocks(w, bb, 5, 4, 5, width_ - 6, 4, depth_ - 6, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, 9, 4, 9, 11, 4, 11, kDp1(), kDp1(), false);
      fillWithBlocks(w, bb, 8, 1, 8, 8, 3, 8, kDp6(), kDp6(), false);
      fillWithBlocks(w, bb, 12, 1, 8, 12, 3, 8, kDp6(), kDp6(), false);
      fillWithBlocks(w, bb, 8, 1, 12, 8, 3, 12, kDp6(), kDp6(), false);
      fillWithBlocks(w, bb, 12, 1, 12, 12, 3, 12, kDp6(), kDp6(), false);
      fillWithBlocks(w, bb, 1, 1, 5, 4, 4, 11, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, width_ - 5, 1, 5, width_ - 2, 4, 11, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, 6, 7, 9, 6, 7, 11, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, width_ - 7, 7, 9, width_ - 7, 7, 11, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, 5, 5, 9, 5, 7, 11, kDp6(), kDp6(), false);
      fillWithBlocks(w, bb, width_ - 6, 5, 9, width_ - 6, 7, 11, kDp6(), kDp6(), false);
      setBlockState(w, kDp1(), 5, 5, 10, bb);
      setBlockState(w, kDp1(), 5, 6, 10, bb);
      setBlockState(w, kDp1(), 6, 6, 10, bb);
      setBlockState(w, kDp1(), width_ - 6, 5, 10, bb);
      setBlockState(w, kDp1(), width_ - 6, 6, 10, bb);
      setBlockState(w, kDp1(), width_ - 7, 6, 10, bb);
      fillWithBlocks(w, bb, 2, 4, 4, 2, 6, 4, kDp1(), kDp1(), false);
      fillWithBlocks(w, bb, width_ - 3, 4, 4, width_ - 3, 6, 4, kDp1(), kDp1(), false);
      setBlockState(w, kDp2(), 2, 4, 5, bb);
      setBlockState(w, kDp2(), 2, 3, 4, bb);
      setBlockState(w, kDp2(), width_ - 3, 4, 5, bb);
      setBlockState(w, kDp2(), width_ - 3, 3, 4, bb);
      fillWithBlocks(w, bb, 1, 1, 3, 2, 2, 3, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, width_ - 3, 1, 3, width_ - 2, 2, 3, kDp0(), kDp0(), false);
      setBlockState(w, kDp0(), 1, 1, 2, bb);
      setBlockState(w, kDp0(), width_ - 2, 1, 2, bb);
      setBlockState(w, kDp7(), 1, 2, 2, bb);
      setBlockState(w, kDp7(), width_ - 2, 2, 2, bb);
      setBlockState(w, kDp5(), 2, 1, 2, bb);
      setBlockState(w, kDp4(), width_ - 3, 1, 2, bb);
      fillWithBlocks(w, bb, 4, 3, 5, 4, 3, 17, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, width_ - 5, 3, 5, width_ - 5, 3, 17, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, 3, 1, 5, 4, 2, 16, kDp1(), kDp1(), false);
      fillWithBlocks(w, bb, width_ - 6, 1, 5, width_ - 5, 2, 16, kDp1(), kDp1(), false);

      for(int l = 5; l <= 17; l += 2) {
         setBlockState(w, kDp6(), 4, 1, l, bb);
         setBlockState(w, kDp8(), 4, 2, l, bb);
         setBlockState(w, kDp6(), width_ - 5, 1, l, bb);
         setBlockState(w, kDp8(), width_ - 5, 2, l, bb);
      }

      setBlockState(w, kDp9(), 10, 0, 7, bb);
      setBlockState(w, kDp9(), 10, 0, 8, bb);
      setBlockState(w, kDp9(), 9, 0, 9, bb);
      setBlockState(w, kDp9(), 11, 0, 9, bb);
      setBlockState(w, kDp9(), 8, 0, 10, bb);
      setBlockState(w, kDp9(), 12, 0, 10, bb);
      setBlockState(w, kDp9(), 7, 0, 10, bb);
      setBlockState(w, kDp9(), 13, 0, 10, bb);
      setBlockState(w, kDp9(), 9, 0, 11, bb);
      setBlockState(w, kDp9(), 11, 0, 11, bb);
      setBlockState(w, kDp9(), 10, 0, 12, bb);
      setBlockState(w, kDp9(), 10, 0, 13, bb);
      setBlockState(w, kDp10(), 10, 0, 10, bb);

      for(int l1 = 0; l1 <= width_ - 1; l1 += width_ - 1) {
         setBlockState(w, kDp6(), l1, 2, 1, bb);
         setBlockState(w, kDp9(), l1, 2, 2, bb);
         setBlockState(w, kDp6(), l1, 2, 3, bb);
         setBlockState(w, kDp6(), l1, 3, 1, bb);
         setBlockState(w, kDp9(), l1, 3, 2, bb);
         setBlockState(w, kDp6(), l1, 3, 3, bb);
         setBlockState(w, kDp9(), l1, 4, 1, bb);
         setBlockState(w, kDp8(), l1, 4, 2, bb);
         setBlockState(w, kDp9(), l1, 4, 3, bb);
         setBlockState(w, kDp6(), l1, 5, 1, bb);
         setBlockState(w, kDp9(), l1, 5, 2, bb);
         setBlockState(w, kDp6(), l1, 5, 3, bb);
         setBlockState(w, kDp9(), l1, 6, 1, bb);
         setBlockState(w, kDp8(), l1, 6, 2, bb);
         setBlockState(w, kDp9(), l1, 6, 3, bb);
         setBlockState(w, kDp9(), l1, 7, 1, bb);
         setBlockState(w, kDp9(), l1, 7, 2, bb);
         setBlockState(w, kDp9(), l1, 7, 3, bb);
         setBlockState(w, kDp6(), l1, 8, 1, bb);
         setBlockState(w, kDp6(), l1, 8, 2, bb);
         setBlockState(w, kDp6(), l1, 8, 3, bb);
      }

      for(int i2 = 2; i2 <= width_ - 3; i2 += width_ - 3 - 2) {
         setBlockState(w, kDp6(), i2 - 1, 2, 0, bb);
         setBlockState(w, kDp9(), i2, 2, 0, bb);
         setBlockState(w, kDp6(), i2 + 1, 2, 0, bb);
         setBlockState(w, kDp6(), i2 - 1, 3, 0, bb);
         setBlockState(w, kDp9(), i2, 3, 0, bb);
         setBlockState(w, kDp6(), i2 + 1, 3, 0, bb);
         setBlockState(w, kDp9(), i2 - 1, 4, 0, bb);
         setBlockState(w, kDp8(), i2, 4, 0, bb);
         setBlockState(w, kDp9(), i2 + 1, 4, 0, bb);
         setBlockState(w, kDp6(), i2 - 1, 5, 0, bb);
         setBlockState(w, kDp9(), i2, 5, 0, bb);
         setBlockState(w, kDp6(), i2 + 1, 5, 0, bb);
         setBlockState(w, kDp9(), i2 - 1, 6, 0, bb);
         setBlockState(w, kDp8(), i2, 6, 0, bb);
         setBlockState(w, kDp9(), i2 + 1, 6, 0, bb);
         setBlockState(w, kDp9(), i2 - 1, 7, 0, bb);
         setBlockState(w, kDp9(), i2, 7, 0, bb);
         setBlockState(w, kDp9(), i2 + 1, 7, 0, bb);
         setBlockState(w, kDp6(), i2 - 1, 8, 0, bb);
         setBlockState(w, kDp6(), i2, 8, 0, bb);
         setBlockState(w, kDp6(), i2 + 1, 8, 0, bb);
      }

      fillWithBlocks(w, bb, 8, 4, 0, 12, 6, 0, kDp6(), kDp6(), false);
      setBlockState(w, kDp1(), 8, 6, 0, bb);
      setBlockState(w, kDp1(), 12, 6, 0, bb);
      setBlockState(w, kDp9(), 9, 5, 0, bb);
      setBlockState(w, kDp8(), 10, 5, 0, bb);
      setBlockState(w, kDp9(), 11, 5, 0, bb);
      fillWithBlocks(w, bb, 8, -14, 8, 12, -11, 12, kDp6(), kDp6(), false);
      fillWithBlocks(w, bb, 8, -10, 8, 12, -10, 12, kDp8(), kDp8(), false);
      fillWithBlocks(w, bb, 8, -9, 8, 12, -9, 12, kDp6(), kDp6(), false);
      fillWithBlocks(w, bb, 8, -8, 8, 12, -1, 12, kDp0(), kDp0(), false);
      fillWithBlocks(w, bb, 9, -11, 9, 11, -1, 11, kDp1(), kDp1(), false);
      setBlockState(w, kDp11(), 10, -11, 10, bb);
      fillWithBlocks(w, bb, 9, -13, 9, 11, -13, 11, kDp12(), kDp1(), false);
      setBlockState(w, kDp1(), 8, -11, 10, bb);
      setBlockState(w, kDp1(), 8, -10, 10, bb);
      setBlockState(w, kDp8(), 7, -10, 10, bb);
      setBlockState(w, kDp6(), 7, -11, 10, bb);
      setBlockState(w, kDp1(), 12, -11, 10, bb);
      setBlockState(w, kDp1(), 12, -10, 10, bb);
      setBlockState(w, kDp8(), 13, -10, 10, bb);
      setBlockState(w, kDp6(), 13, -11, 10, bb);
      setBlockState(w, kDp1(), 10, -11, 8, bb);
      setBlockState(w, kDp1(), 10, -10, 8, bb);
      setBlockState(w, kDp8(), 10, -10, 7, bb);
      setBlockState(w, kDp6(), 10, -11, 7, bb);
      setBlockState(w, kDp1(), 10, -11, 12, bb);
      setBlockState(w, kDp1(), 10, -10, 12, bb);
      setBlockState(w, kDp8(), 10, -10, 13, bb);
      setBlockState(w, kDp6(), 10, -11, 13, bb);

      static const int kDx[4] = {0, 1, 0, -1}, kDz[4] = {-1, 0, 1, 0}, kHIndex[4] = {2, 3, 0, 1};  // N, E, S, W
      for (int d = 0; d < 4; ++d) {
         if (!hasPlacedChest[kHIndex[d]]) {
            hasPlacedChest[kHIndex[d]] = generateChest(w, bb, rand, 10 + kDx[d] * 2, -11, 10 + kDz[d] * 2);
         }
      }

      return true;
   

    }

private:
    bool hasPlacedChest[4] = {false, false, false, false};
};

// ---- JunglePyramidPiece (translated from the Java with tools/port_piece.py)
ST(kJp0, "air");
ST(kJp1, "cobblestone_stairs[facing=north]");
ST(kJp2, "cobblestone_stairs[facing=south]");
ST(kJp3, "cobblestone_stairs[facing=east]");
ST(kJp4, "cobblestone_stairs[facing=west]");
ST(kJp5, "tripwire_hook[attached=true,facing=east]");
ST(kJp6, "tripwire_hook[attached=true,facing=west]");
ST(kJp7, "tripwire[attached=true,east=true,west=true]");
ST(kJp8, "redstone_wire[south=side]");
ST(kJp9, "redstone_wire[north=side,south=side]");
ST(kJp10, "redstone_wire[north=side,west=side]");
ST(kJp11, "redstone_wire[east=side]");
ST(kJp12, "mossy_cobblestone");
ST(kJp13, "vine[south=true]");
ST(kJp14, "tripwire_hook[attached=true,facing=north]");
ST(kJp15, "tripwire_hook[attached=true,facing=south]");
ST(kJp16, "tripwire[attached=true,north=true,south=true]");
ST(kJp17, "redstone_wire[south=side,west=side]");
ST(kJp18, "redstone_wire[north=side,south=up]");
ST(kJp19, "redstone_wire[north=side]");
ST(kJp20, "vine[east=true]");
ST(kJp21, "chiseled_stone_bricks");
ST(kJp22, "lever[face=wall,facing=north]");
ST(kJp23, "redstone_wire");
ST(kJp24, "sticky_piston[facing=up]");
ST(kJp25, "sticky_piston[facing=west]");
ST(kJp26, "repeater[facing=north]");
ST(kJpCobble, "cobblestone");
ST(kJpMossy, "mossy_cobblestone");

class JunglePyramidPiece : public ScatteredPiece {
public:
    JunglePyramidPiece(JavaRandom& r, int x, int z) : ScatteredPiece(r, x, 64, z, 12, 10, 15) {}
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override {
        // JunglePyramidPiece.Selector
        const auto mossStone = [](JavaRandom& r, int, int, int, bool) { return r.nextFloat() < 0.4f ? kJpCobble() : kJpMossy(); };

      if (!adjustToAverageHeight(w, bb, 0)) {
         return false;
      } else {
         fillWithRandomizedBlocks(w, bb, 0, -4, 0, width_ - 1, 0, depth_ - 1, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 2, 1, 2, 9, 2, 2, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 2, 1, 12, 9, 2, 12, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 2, 1, 3, 2, 2, 11, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 9, 1, 3, 9, 2, 11, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 1, 3, 1, 10, 6, 1, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 1, 3, 13, 10, 6, 13, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 1, 3, 2, 1, 6, 12, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 10, 3, 2, 10, 6, 12, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 2, 3, 2, 9, 3, 12, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 2, 6, 2, 9, 6, 12, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 3, 7, 3, 8, 7, 11, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 4, 8, 4, 7, 8, 10, false, rand, mossStone);
         fillWithAir(w, bb, 3, 1, 3, 8, 2, 11);
         fillWithAir(w, bb, 4, 3, 6, 7, 3, 9);
         fillWithAir(w, bb, 2, 4, 2, 9, 5, 12);
         fillWithAir(w, bb, 4, 6, 5, 7, 6, 9);
         fillWithAir(w, bb, 5, 7, 6, 6, 7, 8);
         fillWithAir(w, bb, 5, 1, 2, 6, 2, 2);
         fillWithAir(w, bb, 5, 2, 12, 6, 2, 12);
         fillWithAir(w, bb, 5, 5, 1, 6, 5, 1);
         fillWithAir(w, bb, 5, 5, 13, 6, 5, 13);
         setBlockState(w, kJp0(), 1, 5, 5, bb);
         setBlockState(w, kJp0(), 10, 5, 5, bb);
         setBlockState(w, kJp0(), 1, 5, 9, bb);
         setBlockState(w, kJp0(), 10, 5, 9, bb);

         for(int i = 0; i <= 14; i += 14) {
            fillWithRandomizedBlocks(w, bb, 2, 4, i, 2, 5, i, false, rand, mossStone);
            fillWithRandomizedBlocks(w, bb, 4, 4, i, 4, 5, i, false, rand, mossStone);
            fillWithRandomizedBlocks(w, bb, 7, 4, i, 7, 5, i, false, rand, mossStone);
            fillWithRandomizedBlocks(w, bb, 9, 4, i, 9, 5, i, false, rand, mossStone);
         }

         fillWithRandomizedBlocks(w, bb, 5, 6, 0, 6, 6, 0, false, rand, mossStone);

         for(int l = 0; l <= 11; l += 11) {
            for(int j = 2; j <= 12; j += 2) {
               fillWithRandomizedBlocks(w, bb, l, 4, j, l, 5, j, false, rand, mossStone);
            }

            fillWithRandomizedBlocks(w, bb, l, 6, 5, l, 6, 5, false, rand, mossStone);
            fillWithRandomizedBlocks(w, bb, l, 6, 9, l, 6, 9, false, rand, mossStone);
         }

         fillWithRandomizedBlocks(w, bb, 2, 7, 2, 2, 9, 2, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 9, 7, 2, 9, 9, 2, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 2, 7, 12, 2, 9, 12, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 9, 7, 12, 9, 9, 12, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 4, 9, 4, 4, 9, 4, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 7, 9, 4, 7, 9, 4, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 4, 9, 10, 4, 9, 10, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 7, 9, 10, 7, 9, 10, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 5, 9, 7, 6, 9, 7, false, rand, mossStone);
         setBlockState(w, kJp1(), 5, 9, 6, bb);
         setBlockState(w, kJp1(), 6, 9, 6, bb);
         setBlockState(w, kJp2(), 5, 9, 8, bb);
         setBlockState(w, kJp2(), 6, 9, 8, bb);
         setBlockState(w, kJp1(), 4, 0, 0, bb);
         setBlockState(w, kJp1(), 5, 0, 0, bb);
         setBlockState(w, kJp1(), 6, 0, 0, bb);
         setBlockState(w, kJp1(), 7, 0, 0, bb);
         setBlockState(w, kJp1(), 4, 1, 8, bb);
         setBlockState(w, kJp1(), 4, 2, 9, bb);
         setBlockState(w, kJp1(), 4, 3, 10, bb);
         setBlockState(w, kJp1(), 7, 1, 8, bb);
         setBlockState(w, kJp1(), 7, 2, 9, bb);
         setBlockState(w, kJp1(), 7, 3, 10, bb);
         fillWithRandomizedBlocks(w, bb, 4, 1, 9, 4, 1, 9, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 7, 1, 9, 7, 1, 9, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 4, 1, 10, 7, 2, 10, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 5, 4, 5, 6, 4, 5, false, rand, mossStone);
         setBlockState(w, kJp3(), 4, 4, 5, bb);
         setBlockState(w, kJp4(), 7, 4, 5, bb);

         for(int k = 0; k < 4; ++k) {
            setBlockState(w, kJp2(), 5, 0 - k, 6 + k, bb);
            setBlockState(w, kJp2(), 6, 0 - k, 6 + k, bb);
            fillWithAir(w, bb, 5, 0 - k, 7 + k, 6, 0 - k, 9 + k);
         }

         fillWithAir(w, bb, 1, -3, 12, 10, -1, 13);
         fillWithAir(w, bb, 1, -3, 1, 3, -1, 13);
         fillWithAir(w, bb, 1, -3, 1, 9, -1, 5);

         for(int i1 = 1; i1 <= 13; i1 += 2) {
            fillWithRandomizedBlocks(w, bb, 1, -3, i1, 1, -2, i1, false, rand, mossStone);
         }

         for(int j1 = 2; j1 <= 12; j1 += 2) {
            fillWithRandomizedBlocks(w, bb, 1, -1, j1, 3, -1, j1, false, rand, mossStone);
         }

         fillWithRandomizedBlocks(w, bb, 2, -2, 1, 5, -2, 1, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 7, -2, 1, 9, -2, 1, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 6, -3, 1, 6, -3, 1, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 6, -1, 1, 6, -1, 1, false, rand, mossStone);
         setBlockState(w, kJp5(), 1, -3, 8, bb);
         setBlockState(w, kJp6(), 4, -3, 8, bb);
         setBlockState(w, kJp7(), 2, -3, 8, bb);
         setBlockState(w, kJp7(), 3, -3, 8, bb);
         setBlockState(w, kJp8(), 5, -3, 7, bb);
         setBlockState(w, kJp9(), 5, -3, 6, bb);
         setBlockState(w, kJp9(), 5, -3, 5, bb);
         setBlockState(w, kJp9(), 5, -3, 4, bb);
         setBlockState(w, kJp9(), 5, -3, 3, bb);
         setBlockState(w, kJp9(), 5, -3, 2, bb);
         setBlockState(w, kJp10(), 5, -3, 1, bb);
         setBlockState(w, kJp11(), 4, -3, 1, bb);
         setBlockState(w, kJp12(), 3, -3, 1, bb);
         if (!placedTrap1) {
            placedTrap1 = createDispenser(w, bb, rand, 3, -2, 1, FaceNorth);
         }

         setBlockState(w, kJp13(), 3, -2, 2, bb);
         setBlockState(w, kJp14(), 7, -3, 1, bb);
         setBlockState(w, kJp15(), 7, -3, 5, bb);
         setBlockState(w, kJp16(), 7, -3, 2, bb);
         setBlockState(w, kJp16(), 7, -3, 3, bb);
         setBlockState(w, kJp16(), 7, -3, 4, bb);
         setBlockState(w, kJp11(), 8, -3, 6, bb);
         setBlockState(w, kJp17(), 9, -3, 6, bb);
         setBlockState(w, kJp18(), 9, -3, 5, bb);
         setBlockState(w, kJp12(), 9, -3, 4, bb);
         setBlockState(w, kJp19(), 9, -2, 4, bb);
         if (!placedTrap2) {
            placedTrap2 = createDispenser(w, bb, rand, 9, -2, 3, FaceWest);
         }

         setBlockState(w, kJp20(), 8, -1, 3, bb);
         setBlockState(w, kJp20(), 8, -2, 3, bb);
         if (!placedMainChest) {
            placedMainChest = generateChest(w, bb, rand, 8, -3, 3);
         }

         setBlockState(w, kJp12(), 9, -3, 2, bb);
         setBlockState(w, kJp12(), 8, -3, 1, bb);
         setBlockState(w, kJp12(), 4, -3, 5, bb);
         setBlockState(w, kJp12(), 5, -2, 5, bb);
         setBlockState(w, kJp12(), 5, -1, 5, bb);
         setBlockState(w, kJp12(), 6, -3, 5, bb);
         setBlockState(w, kJp12(), 7, -2, 5, bb);
         setBlockState(w, kJp12(), 7, -1, 5, bb);
         setBlockState(w, kJp12(), 8, -3, 5, bb);
         fillWithRandomizedBlocks(w, bb, 9, -1, 1, 9, -1, 5, false, rand, mossStone);
         fillWithAir(w, bb, 8, -3, 8, 10, -1, 10);
         setBlockState(w, kJp21(), 8, -2, 11, bb);
         setBlockState(w, kJp21(), 9, -2, 11, bb);
         setBlockState(w, kJp21(), 10, -2, 11, bb);
         setBlockState(w, kJp22(), 8, -2, 12, bb);
         setBlockState(w, kJp22(), 9, -2, 12, bb);
         setBlockState(w, kJp22(), 10, -2, 12, bb);
         fillWithRandomizedBlocks(w, bb, 8, -3, 8, 8, -3, 10, false, rand, mossStone);
         fillWithRandomizedBlocks(w, bb, 10, -3, 8, 10, -3, 10, false, rand, mossStone);
         setBlockState(w, kJp12(), 10, -2, 9, bb);
         setBlockState(w, kJp19(), 8, -2, 9, bb);
         setBlockState(w, kJp8(), 8, -2, 10, bb);
         setBlockState(w, kJp23(), 10, -1, 9, bb);
         setBlockState(w, kJp24(), 9, -2, 8, bb);
         setBlockState(w, kJp25(), 10, -2, 8, bb);
         setBlockState(w, kJp25(), 10, -1, 8, bb);
         setBlockState(w, kJp26(), 10, -2, 10, bb);
         if (!placedHiddenChest) {
            placedHiddenChest = generateChest(w, bb, rand, 9, -3, 10);
         }

         return true;
      }
   

    }

private:
    bool placedMainChest = false, placedHiddenChest = false, placedTrap1 = false, placedTrap2 = false;
};

// ---- IglooPieces
struct IglooPart { const char* name; BlockPos center; BlockPos offset; };
const IglooPart kIglooTop{"igloo/top", {3, 5, 5}, {0, 0, 0}};
const IglooPart kIglooMiddle{"igloo/middle", {1, 3, 1}, {2, -3, 4}};
const IglooPart kIglooBottom{"igloo/bottom", {3, 6, 7}, {0, -3, -2}};
ST(kSnowBlock, "snow_block");

class IglooPiece : public TemplatePiece {
public:
    IglooPiece(const IglooPart& part, BlockPos pos, Rotation rot, int down) : part_(part), rot_(rot) {
        templatePosition_ = {pos.x + part.offset.x, pos.y + part.offset.y - down, pos.z + part.offset.z};
        setup(loadTemplate(part.name), templatePosition_, makeSettings());
    }
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos cp) override {
        PlacementSettings s = makeSettings();
        const BlockPos t = templateTransformedPos(s, {3 - part_.offset.x, 0, 0 - part_.offset.z});
        const BlockPos p1{templatePosition_.x + t.x, templatePosition_.y + t.y, templatePosition_.z + t.z};
        const int i = w.getHeight(Hm::WorldSurfaceWg, p1.x, p1.z);
        const BlockPos saved = templatePosition_;
        templatePosition_ = {templatePosition_.x, templatePosition_.y + i - 90 - 1, templatePosition_.z};
        const bool ok = TemplatePiece::addComponentParts(w, rand, bb, cp);
        if (&part_ == &kIglooTop) {
            const BlockPos d = templateTransformedPos(s, {3, 0, 5});
            const BlockPos p3{templatePosition_.x + d.x, templatePosition_.y + d.y, templatePosition_.z + d.z};
            const BlockId below = w.getBlock(p3.x, p3.y - 1, p3.z);
            if (below != BlockId::Air && stateDesc(below).name != "ladder") w.setBlock(p3.x, p3.y, p3.z, kSnowBlock());
        }
        templatePosition_ = saved;
        return ok;
    }

protected:
    void handleDataMarker(const std::string& function, BlockPos pos, World& w, JavaRandom& rand, const BoundingBox&) override {
        if (function == "chest") {
            w.setBlock(pos.x, pos.y, pos.z, BlockId::Air);
            if (stateDesc(w.getBlock(pos.x, pos.y - 1, pos.z)).name == "chest") rand.nextLong();
        }
    }

private:
    PlacementSettings makeSettings() const {
        PlacementSettings s;
        s.rotation = rot_;
        s.centerOffset = part_.center;
        s.processors = {StructureProcessor::ignore({"structure_block"})};
        return s;
    }
    const IglooPart& part_;
    Rotation rot_;
};

// ---- ShipwreckPieces
const char* kShipBeached[] = {"with_mast", "sideways_full", "sideways_fronthalf", "sideways_backhalf", "rightsideup_full", "rightsideup_fronthalf",
                              "rightsideup_backhalf", "with_mast_degraded", "rightsideup_full_degraded", "rightsideup_fronthalf_degraded",
                              "rightsideup_backhalf_degraded"};
const char* kShipOcean[] = {"with_mast", "upsidedown_full", "upsidedown_fronthalf", "upsidedown_backhalf", "sideways_full", "sideways_fronthalf",
                            "sideways_backhalf", "rightsideup_full", "rightsideup_fronthalf", "rightsideup_backhalf", "with_mast_degraded",
                            "upsidedown_full_degraded", "upsidedown_fronthalf_degraded", "upsidedown_backhalf_degraded", "sideways_full_degraded",
                            "sideways_fronthalf_degraded", "sideways_backhalf_degraded", "rightsideup_full_degraded", "rightsideup_fronthalf_degraded",
                            "rightsideup_backhalf_degraded"};

class ShipwreckPiece : public TemplatePiece {
public:
    ShipwreckPiece(const std::string& name, BlockPos pos, Rotation rot, bool beached) : beached_(beached) {
        PlacementSettings s;
        s.rotation = rot;
        s.centerOffset = {4, 0, 15};
        s.processors = {StructureProcessor::ignore({"air", "structure_block"})};
        setup(loadTemplate("shipwreck/" + name), pos, s);
    }
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos cp) override {
        if (!template_) return true;
        int lowest = 256, sum = 0;
        const BlockPos sz = template_->size;
        for (int x = templatePosition_.x; x <= templatePosition_.x + sz.x - 1; ++x)
            for (int z = templatePosition_.z; z <= templatePosition_.z + sz.z - 1; ++z) {
                const int k = w.getHeight(beached_ ? Hm::WorldSurfaceWg : Hm::OceanFloorWg, x, z);
                sum += k;
                lowest = std::min(lowest, k);
            }
        sum /= sz.x * sz.z;
        const int y = beached_ ? lowest - sz.y / 2 - rand.nextInt(3) : sum;
        templatePosition_ = {templatePosition_.x, y, templatePosition_.z};
        return TemplatePiece::addComponentParts(w, rand, bb, cp);
    }

protected:
    void handleDataMarker(const std::string& function, BlockPos pos, World& w, JavaRandom& rand, const BoundingBox&) override {
        if (function == "map_chest" || function == "treasure_chest" || function == "supply_chest")
            if (stateDesc(w.getBlock(pos.x, pos.y - 1, pos.z)).name == "chest") rand.nextLong();  // LockableLootTileEntity.setLootTable
    }

private:
    bool beached_;
};

// ---- OceanRuinPieces
const char* kRuinWarm[] = {"warm_1", "warm_2", "warm_3", "warm_4", "warm_5", "warm_6", "warm_7", "warm_8"};
const char* kRuinBrick[] = {"brick_1", "brick_2", "brick_3", "brick_4", "brick_5", "brick_6", "brick_7", "brick_8"};
const char* kRuinCracked[] = {"cracked_1", "cracked_2", "cracked_3", "cracked_4", "cracked_5", "cracked_6", "cracked_7", "cracked_8"};
const char* kRuinMossy[] = {"mossy_1", "mossy_2", "mossy_3", "mossy_4", "mossy_5", "mossy_6", "mossy_7", "mossy_8"};
const char* kRuinBigBrick[] = {"big_brick_1", "big_brick_2", "big_brick_3", "big_brick_8"};
const char* kRuinBigMossy[] = {"big_mossy_1", "big_mossy_2", "big_mossy_3", "big_mossy_8"};
const char* kRuinBigCracked[] = {"big_cracked_1", "big_cracked_2", "big_cracked_3", "big_cracked_8"};
const char* kRuinBigWarm[] = {"big_warm_4", "big_warm_5", "big_warm_6", "big_warm_7"};
ST(kChestWet, "chest[facing=north,type=single,waterlogged=true]");

int nextIntRange(JavaRandom& r, int min, int max) { return min >= max ? min : r.nextInt(max - min + 1) + min; }  // MathHelper.nextInt

class OceanRuinPiece : public TemplatePiece {
public:
    OceanRuinPiece(const std::string& name, BlockPos pos, Rotation rot, float integrity, bool /*large: picks the loot table*/) : rot_(rot), integrity_(integrity) {
        PlacementSettings s;
        s.rotation = rot;
        s.processors = {StructureProcessor::ignore({"air", "structure_block"})};
        setup(loadTemplate("underwater_ruin/" + name), pos, s);
    }
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos cp) override {
        if (!template_) return true;
        settings_.processors = {StructureProcessor::integrityOf(integrity_), StructureProcessor::ignore({"air", "structure_block"})};
        const int i = w.getHeight(Hm::OceanFloorWg, templatePosition_.x, templatePosition_.z);
        templatePosition_ = {templatePosition_.x, i, templatePosition_.z};
        PlacementSettings rs;
        rs.rotation = rot_;
        const BlockPos t = templateTransformedPos(rs, {template_->size.x - 1, 0, template_->size.z - 1});
        const BlockPos corner{t.x + templatePosition_.x, t.y + templatePosition_.y, t.z + templatePosition_.z};
        templatePosition_.y = groundLevel(w, templatePosition_, corner);
        return TemplatePiece::addComponentParts(w, rand, bb, cp);
    }

protected:
    void handleDataMarker(const std::string& function, BlockPos pos, World& w, JavaRandom& rand, const BoundingBox&) override {
        if (function == "chest") {
            const bool wet = w.getBlock(pos.x, pos.y, pos.z) == BlockId::Water || blockInfo(w.getBlock(pos.x, pos.y, pos.z)).waterlogged;
            w.setBlock(pos.x, pos.y, pos.z, wet ? kChestWet() : kChest());
            rand.nextLong();
        } else if (function == "drowned") {  // the drowned itself needs entities
            w.setBlock(pos.x, pos.y, pos.z, pos.y > kSeaLevel ? BlockId::Air : BlockId::Water);
        }
    }

private:
    int groundLevel(World& w, BlockPos p, BlockPos corner) const {  // func_204035_a
        int i = p.y, j = 512;
        const int k = i - 1;
        int l = 0;
        auto sink = [&](BlockId b) {
            const std::string& n = stateDesc(b).name;
            return b == BlockId::Air || b == BlockId::Water || blockInfo(b).waterlogged || n == "ice" || n == "packed_ice" || n == "blue_ice" || n == "frosted_ice";
        };
        for (int x = std::min(p.x, corner.x); x <= std::max(p.x, corner.x); ++x)
            for (int z = std::min(p.z, corner.z); z <= std::max(p.z, corner.z); ++z) {
                int k1 = p.y - 1;
                while (sink(w.getBlock(x, k1, z)) && k1 > 1) --k1;
                j = std::min(j, k1);
                if (k1 < k - 2) ++l;
            }
        const int l1 = std::abs(p.x - corner.x);
        if (k - j > 2 && l > l1 - 2) i = j + 1;
        return i;
    }
    Rotation rot_;
    float integrity_;
};

void addOceanRuin(std::vector<std::unique_ptr<StructurePiece>>& out, BlockPos pos, Rotation rot, JavaRandom& r, bool warm, bool large, float integrity) {
    if (warm) {
        const std::string name = large ? kRuinBigWarm[r.nextInt(4)] : kRuinWarm[r.nextInt(8)];
        out.push_back(std::make_unique<OceanRuinPiece>(name, pos, rot, integrity, large));
    } else {
        const int i = r.nextInt(large ? 4 : 8);
        out.push_back(std::make_unique<OceanRuinPiece>(large ? kRuinBigBrick[i] : kRuinBrick[i], pos, rot, integrity, large));
        out.push_back(std::make_unique<OceanRuinPiece>(large ? kRuinBigCracked[i] : kRuinCracked[i], pos, rot, 0.7f, large));
        out.push_back(std::make_unique<OceanRuinPiece>(large ? kRuinBigMossy[i] : kRuinMossy[i], pos, rot, 0.5f, large));
    }
}

void oceanRuinStart(std::vector<std::unique_ptr<StructurePiece>>& out, BlockPos pos, Rotation rot, JavaRandom& r, bool warm, float largeProb, float clusterProb) {
    const bool large = r.nextFloat() <= largeProb;
    addOceanRuin(out, pos, rot, r, warm, large, large ? 0.9f : 0.8f);
    if (!(large && r.nextFloat() <= clusterProb)) return;
    // func_204047_a: a cluster of small ruins around the big one
    PlacementSettings rs;
    rs.rotation = rot;
    const BlockPos far = templateTransformedPos(rs, {15, 0, 15});
    const BoundingBox main = BoundingBox::proper(pos.x, 0, pos.z, far.x + pos.x, 0, far.z + pos.z);
    const int bx = std::min(pos.x, far.x + pos.x), bz = std::min(pos.z, far.z + pos.z);
    std::vector<BlockPos> spots;
    spots.push_back({bx - 16 + nextIntRange(r, 1, 8), 90, bz + 16 + nextIntRange(r, 1, 7)});
    spots.push_back({bx - 16 + nextIntRange(r, 1, 8), 90, bz + nextIntRange(r, 1, 7)});
    spots.push_back({bx - 16 + nextIntRange(r, 1, 8), 90, bz - 16 + nextIntRange(r, 4, 8)});
    spots.push_back({bx + nextIntRange(r, 1, 7), 90, bz + 16 + nextIntRange(r, 1, 7)});
    spots.push_back({bx + nextIntRange(r, 1, 7), 90, bz - 16 + nextIntRange(r, 4, 6)});
    spots.push_back({bx + 16 + nextIntRange(r, 1, 7), 90, bz + 16 + nextIntRange(r, 3, 8)});
    spots.push_back({bx + 16 + nextIntRange(r, 1, 7), 90, bz + nextIntRange(r, 1, 7)});
    spots.push_back({bx + 16 + nextIntRange(r, 1, 7), 90, bz - 16 + nextIntRange(r, 4, 8)});
    const int k = nextIntRange(r, 4, 8);
    for (int l = 0; l < k; ++l) {
        if (spots.empty()) continue;
        const int idx = r.nextInt(static_cast<int>(spots.size()));
        const BlockPos p = spots[idx];
        spots.erase(spots.begin() + idx);
        const Rotation rr = static_cast<Rotation>(r.nextInt(4));
        PlacementSettings ps;
        ps.rotation = rr;
        const BlockPos e = templateTransformedPos(ps, {5, 0, 6});
        const BoundingBox small = BoundingBox::proper(p.x, 0, p.z, e.x + p.x, 0, e.z + p.z);
        if (!small.intersects(main)) addOceanRuin(out, p, rr, r, warm, false, 0.8f);
    }
}

// ---- BuriedTreasure
class BuriedTreasurePiece : public StructurePiece {
public:
    explicit BuriedTreasurePiece(BlockPos p) { box = {p.x, p.y, p.z, p.x, p.y, p.z}; }
    bool addComponentParts(World& w, JavaRandom& rand, const BoundingBox& bb, ChunkPos) override {
        BlockPos m{box.minX, w.getHeight(Hm::OceanFloorWg, box.minX, box.minZ), box.minZ};
        auto fluid = [](BlockId b) { return b == BlockId::Water || b == BlockId::Lava; };
        while (m.y > 0) {
            const BlockId here = w.getBlock(m.x, m.y, m.z), below = w.getBlock(m.x, m.y - 1, m.z);
            const std::string& bn = stateDesc(below).name;
            if (bn == "sandstone" || bn == "stone" || bn == "andesite" || bn == "granite" || bn == "diorite") {
                const BlockId fill = (here != BlockId::Air && !fluid(here)) ? here : blockState("sand");
                static const int dx[6] = {0, 0, 0, 0, -1, 1}, dy[6] = {-1, 1, 0, 0, 0, 0}, dz[6] = {0, 0, -1, 1, 0, 0};
                for (int d = 0; d < 6; ++d) {
                    const BlockPos q{m.x + dx[d], m.y + dy[d], m.z + dz[d]};
                    const BlockId at = w.getBlock(q.x, q.y, q.z);
                    if (at != BlockId::Air && !fluid(at)) continue;
                    const BlockId under = w.getBlock(q.x, q.y - 1, q.z);
                    w.setBlock(q.x, q.y, q.z, ((under == BlockId::Air || fluid(under)) && d != FaceUp) ? below : fill);
                }
                box = {m.x, m.y, m.z, m.x, m.y, m.z};
                return generateChestAt(w, bb, rand, m, kChest());
            }
            --m.y;
        }
        return false;
    }
};

// ============================================================================ starts
struct Start {
    std::vector<std::unique_ptr<StructurePiece>> pieces;
    BoundingBox bounds;
    BoundingBox refBounds;  // bounds when references were made (StructureStart.getBoundingBox at reference time)
    int margin = 0;         // MarginedStructureStart (villages, outposts) grows the bounds by 12
    void recalc() {
        bounds = {INT32_MAX / 2, INT32_MAX / 2, INT32_MAX / 2, INT32_MIN / 2, INT32_MIN / 2, INT32_MIN / 2};
        for (const auto& p : pieces) bounds.expandTo(p->box);
        bounds = {bounds.minX - margin, bounds.minY - margin, bounds.minZ - margin, bounds.maxX + margin, bounds.maxY + margin, bounds.maxZ + margin};
    }
};

struct BiomeStructure { int biome; const char* name; std::vector<const char*> args; };
const std::vector<BiomeStructure>& biomeStructureRows() {
    static const std::vector<BiomeStructure> v = {
#include "world/gen/BiomeStructures.inc"
    };
    return v;
}

const char* kTypeNames[] = {"MINESHAFT", "PILLAGER_OUTPOST", "STRONGHOLD", "SWAMP_HUT", "DESERT_PYRAMID", "JUNGLE_TEMPLE", "IGLOO", "SHIPWRECK",
                            "OCEAN_MONUMENT", "WOODLAND_MANSION", "OCEAN_RUIN", "BURIED_TREASURE", "VILLAGE"};

// biome id -> config arguments of `type`, or null when the biome cannot hold it (Biome.hasStructure)
const std::vector<const char*>* biomeConfig(int biome, StructureType type) {
    static std::array<std::array<const std::vector<const char*>*, static_cast<int>(StructureType::Count)>, 256> table = [] {
        std::array<std::array<const std::vector<const char*>*, static_cast<int>(StructureType::Count)>, 256> t{};
        for (const BiomeStructure& row : biomeStructureRows())
            for (int k = 0; k < static_cast<int>(StructureType::Count); ++k)
                if (std::string(row.name) == kTypeNames[k]) t[row.biome & 255][k] = &row.args;
        return t;
    }();
    return table[biome & 255][static_cast<int>(type)];
}

int biomeAtChunk(World& w, int cx, int cz) { return static_cast<int>(w.generator().biomes().getBiome(cx * 16 + 9, cz * 16 + 9)); }

// ScatteredStructure.getStartPositionForPosition
ChunkPos scatteredStart(int64_t seed, int x, int z, int distance, int separation, int salt) {
    const int i1 = x < 0 ? x - distance + 1 : x;
    const int j1 = z < 0 ? z - distance + 1 : z;
    int k1 = i1 / distance, l1 = j1 / distance;
    JavaRandom r;
    r.setLargeFeatureSeedWithSalt(seed, k1, l1, salt);
    k1 *= distance;
    l1 *= distance;
    k1 += r.nextInt(distance - separation);
    l1 += r.nextInt(distance - separation);
    return {k1, l1};
}

struct Spacing { int distance, separation, salt; };
bool spacingFor(StructureType t, Spacing& s) {
    switch (t) {
        case StructureType::SwampHut: s = {32, 8, 14357620}; return true;
        case StructureType::DesertPyramid: s = {32, 8, 14357617}; return true;
        case StructureType::JunglePyramid: s = {32, 8, 14357619}; return true;
        case StructureType::Igloo: s = {32, 8, 14357618}; return true;
        case StructureType::Shipwreck: s = {16, 8, 165745295}; return true;
        case StructureType::OceanRuin: s = {16, 8, 14357621}; return true;
        case StructureType::BuriedTreasure: s = {0, 0, 10387320}; return true;  // chance per chunk, not a grid
        case StructureType::Village: s = {32, 8, 10387312}; return true;
        case StructureType::Mineshaft: s = {0, 0, 0}; return true;  // chance per chunk
        case StructureType::Stronghold: s = {0, 0, 0}; return true;  // fixed ring positions
        case StructureType::OceanMonument: s = {32, 5, 10387313}; return true;
        case StructureType::WoodlandMansion: s = {80, 20, 10387319}; return true;
        case StructureType::PillagerOutpost: s = {32, 8, 165745296}; return true;
        default: return false;
    }
}

// StrongholdStructure.reinitializeData: 128 strongholds on rings, each moved to a stronghold biome nearby
const std::vector<ChunkPos>& strongholdPositions(World& w) {
    static std::vector<ChunkPos> coords;
    static int64_t forSeed = 0;
    static bool valid = false;
    if (valid && forSeed == w.seed()) return coords;
    coords.assign(128, ChunkPos{});
    JavaRandom random(w.seed());
    double angle = random.nextDouble() * 3.141592653589793 * 2.0;
    const int distance = 32;
    int spread = 3, l = 0, ring = 0;
    for (int j1 = 0; j1 < 128; ++j1) {
        const double d0 = static_cast<double>(4 * distance + distance * ring * 6) + (random.nextDouble() - 0.5) * static_cast<double>(distance) * 2.5;
        int k1 = static_cast<int>(std::floor(std::cos(angle) * d0 + 0.5));
        int l1 = static_cast<int>(std::floor(std::sin(angle) * d0 + 0.5));
        // BiomeProvider.findBiomePosition((k1 << 4) + 8, (l1 << 4) + 8, 112, strongholdBiomes, random)
        const int x = (k1 << 4) + 8, z = (l1 << 4) + 8, range = 112;
        const int i = (x - range) >> 2, j = (z - range) >> 2, k = (x + range) >> 2, lz = (z + range) >> 2;
        const int sizeX = k - i + 1, sizeZ = lz - j + 1;
        bool found = false;
        int fx = 0, fz = 0, count = 0;
        for (int idx = 0; idx < sizeX * sizeZ; ++idx) {
            const int bx = (i + idx % sizeX) << 2, bz = (j + idx / sizeX) << 2;
            const int biome = static_cast<int>(w.generator().biomes().getNoiseBiome(i + idx % sizeX, j + idx / sizeX));
            if (biomeConfig(biome, StructureType::Stronghold)) {
                if (!found || random.nextInt(count + 1) == 0) { fx = bx; fz = bz; found = true; }
                ++count;
            }
        }
        if (found) { k1 = fx >> 4; l1 = fz >> 4; }
        coords[j1] = {k1, l1};
        angle += 3.141592653589793 * 2.0 / static_cast<double>(spread);
        if (++l == spread) {
            ++ring;
            l = 0;
            spread += 2 * spread / (ring + 1);
            spread = std::min(spread, 128 - j1);
            angle += random.nextDouble() * 3.141592653589793 * 2.0;
        }
    }
    forSeed = w.seed();
    valid = true;
    return coords;
}

std::unique_ptr<Start> createStart(World& w, StructureType type, int cx, int cz) {
    Spacing sp;
    if (!spacingFor(type, sp)) return nullptr;
    const int biome = biomeAtChunk(w, cx, cz);
    const std::vector<const char*>* cfg = nullptr;
    if (type == StructureType::OceanMonument || type == StructureType::WoodlandMansion) {
        // OceanMonumentStructure / WoodlandMansionStructure.hasStartAt: averaged grid offsets, biome squares
        const int i1 = cx < 0 ? cx - sp.distance + 1 : cx, j1 = cz < 0 ? cz - sp.distance + 1 : cz;
        int k1 = i1 / sp.distance, l1 = j1 / sp.distance;
        JavaRandom r;
        r.setLargeFeatureSeedWithSalt(w.seed(), k1, l1, sp.salt);
        const int span = sp.distance - sp.separation;
        k1 = k1 * sp.distance + (r.nextInt(span) + r.nextInt(span)) / 2;
        l1 = l1 * sp.distance + (r.nextInt(span) + r.nextInt(span)) / 2;
        if (k1 != cx || l1 != cz) return nullptr;
        auto square = [&](int side, auto&& ok) {  // BiomeProvider.getBiomesInSquare at the noise-layer resolution
            const int x0 = (cx * 16 + 9 - side) >> 2, z0 = (cz * 16 + 9 - side) >> 2, x1 = (cx * 16 + 9 + side) >> 2, z1 = (cz * 16 + 9 + side) >> 2;
            for (int x = x0; x <= x1; ++x)
                for (int z = z0; z <= z1; ++z)
                    if (!ok(static_cast<int>(w.generator().biomes().getNoiseBiome(x, z)))) return false;
            return true;
        };
        if (!square(type == StructureType::WoodlandMansion ? 32 : 16, [&](int b) { return biomeConfig(b, type) != nullptr; })) return nullptr;
        if (type == StructureType::OceanMonument && !square(29, [&](int b) {
                const BiomeCategory c = biomeInfo(static_cast<BiomeId>(b)).category;
                return c == BiomeCategory::OCEAN || c == BiomeCategory::RIVER;
            }))
            return nullptr;
        cfg = biomeConfig(biome, type);
        static const std::vector<const char*> kNone;
        if (!cfg) cfg = &kNone;
    } else if (type == StructureType::Stronghold) {  // StrongholdStructure.hasStartAt
        bool hit = false;
        for (const ChunkPos& p : strongholdPositions(w)) hit = hit || (p.x == cx && p.z == cz);
        if (!hit) return nullptr;
        static const std::vector<const char*> kNone;
        cfg = &kNone;
    } else if (type == StructureType::Mineshaft) {  // MineshaftStructure.hasStartAt
        JavaRandom r;
        r.setLargeFeatureSeed(w.seed(), cx, cz);
        cfg = biomeConfig(biome, type);
        if (!cfg) return nullptr;
        if (!(r.nextDouble() < (cfg->empty() ? 0.004 : std::atof((*cfg)[0])))) return nullptr;
    } else if (type == StructureType::BuriedTreasure) {  // BuriedTreasureStructure.hasStartAt
        cfg = biomeConfig(biome, type);
        if (!cfg) return nullptr;
        JavaRandom r;
        r.setLargeFeatureSeedWithSalt(w.seed(), cx, cz, sp.salt);
        if (!(r.nextFloat() < static_cast<float>(std::atof(cfg->empty() ? "0.01" : (*cfg)[0])))) return nullptr;
    } else {
        const ChunkPos at = scatteredStart(w.seed(), cx, cz, sp.distance, sp.separation, sp.salt);
        if (at.x != cx || at.z != cz) return nullptr;
        if (type == StructureType::PillagerOutpost) {  // PillagerOutpostStructure.hasStartAt
            const int i = cx >> 4, j = cz >> 4;
            JavaRandom r(static_cast<int64_t>(i ^ (j << 4)) ^ w.seed());
            r.nextInt();
            if (r.nextInt(5) != 0) return nullptr;
        }
        cfg = biomeConfig(biome, type);
        if (!cfg) return nullptr;
        if (type == StructureType::PillagerOutpost) {
            Spacing vs;
            spacingFor(StructureType::Village, vs);
            for (int k = cx - 10; k <= cx + 10; ++k)
                for (int l = cz - 10; l <= cz + 10; ++l) {
                    const ChunkPos v = scatteredStart(w.seed(), k, l, vs.distance, vs.separation, vs.salt);
                    if (v.x == k && v.z == l && biomeConfig(biomeAtChunk(w, k, l), StructureType::Village)) return nullptr;
                }
        }
    }

    auto start = std::make_unique<Start>();
    JavaRandom rand;
    rand.setLargeFeatureSeed(w.seed(), cx, cz);  // StructureStart.rand
    switch (type) {
        case StructureType::SwampHut: start->pieces.push_back(std::make_unique<SwampHutPiece>(rand, cx * 16, cz * 16)); break;
        case StructureType::DesertPyramid: start->pieces.push_back(std::make_unique<DesertPyramidPiece>(rand, cx * 16, cz * 16)); break;
        case StructureType::JunglePyramid: start->pieces.push_back(std::make_unique<JunglePyramidPiece>(rand, cx * 16, cz * 16)); break;
        case StructureType::Igloo: {
            const BlockPos pos{cx * 16, 90, cz * 16};
            const Rotation rot = static_cast<Rotation>(rand.nextInt(4));
            if (rand.nextDouble() < 0.5) {
                const int i = rand.nextInt(8) + 4;
                start->pieces.push_back(std::make_unique<IglooPiece>(kIglooBottom, pos, rot, i * 3));
                for (int j = 0; j < i - 1; ++j) start->pieces.push_back(std::make_unique<IglooPiece>(kIglooMiddle, pos, rot, j * 3));
            }
            start->pieces.push_back(std::make_unique<IglooPiece>(kIglooTop, pos, rot, 0));
            break;
        }
        case StructureType::Shipwreck: {
            const bool beached = !cfg->empty() && std::string((*cfg)[0]) == "true";
            const Rotation rot = static_cast<Rotation>(rand.nextInt(4));
            const std::string name = beached ? kShipBeached[rand.nextInt(11)] : kShipOcean[rand.nextInt(20)];
            start->pieces.push_back(std::make_unique<ShipwreckPiece>(name, BlockPos{cx * 16, 90, cz * 16}, rot, beached));
            break;
        }
        case StructureType::OceanRuin: {
            const Rotation rot = static_cast<Rotation>(rand.nextInt(4));
            const bool warm = !cfg->empty() && std::string((*cfg)[0]) == "WARM";
            const float largeProb = cfg->size() > 1 ? static_cast<float>(std::atof((*cfg)[1])) : 0.3f;
            const float clusterProb = cfg->size() > 2 ? static_cast<float>(std::atof((*cfg)[2])) : 0.9f;
            oceanRuinStart(start->pieces, {cx * 16, 90, cz * 16}, rot, rand, warm, largeProb, clusterProb);
            break;
        }
        case StructureType::BuriedTreasure: start->pieces.push_back(std::make_unique<BuriedTreasurePiece>(BlockPos{cx * 16 + 9, 90, cz * 16 + 9})); break;
        case StructureType::OceanMonument: buildOceanMonument(cx, cz, rand, start->pieces); break;
        case StructureType::WoodlandMansion: buildWoodlandMansion(w, cx, cz, rand, start->pieces); break;
        case StructureType::Stronghold:
            if (!buildStronghold(w, w.seed(), cx, cz, rand, start->pieces)) return nullptr;
            break;
        case StructureType::Mineshaft: {
            const bool mesa = cfg->size() > 1 && std::string((*cfg)[1]) == "MESA";
            buildMineshaft(w, cx, cz, mesa, rand, start->pieces);
            start->recalc();
            int k;
            if (mesa) {
                k = kSeaLevel - start->bounds.maxY + start->bounds.ySize() / 2 + 5;
            } else {  // StructureStart.func_214628_a(seaLevel, rand, 10)
                const int i = kSeaLevel - 10;
                int j = start->bounds.ySize() + 1;
                if (j < i) j += rand.nextInt(i - j);
                k = j - start->bounds.maxY;
            }
            for (auto& p : start->pieces) p->offset(0, k, 0);
            break;
        }
        case StructureType::Village: {
            const std::string pool = cfg->empty() ? "village/plains/town_centers" : (*cfg)[0];
            const int size = cfg->size() > 1 ? std::atoi((*cfg)[1]) : 6;
            assembleJigsaw(w, pool, size, {cx * 16, 0, cz * 16}, start->pieces, rand);
            start->margin = 12;  // MarginedStructureStart
            break;
        }
        case StructureType::PillagerOutpost:
            assembleJigsaw(w, "pillager_outpost/base_plates", 7, {cx * 16, 90, cz * 16}, start->pieces, rand);
            start->margin = 12;
            break;
        default: return nullptr;
    }
    if (start->pieces.empty()) return nullptr;
    start->recalc();
    start->refBounds = start->bounds;
    return start;
}

// ---- start cache (per world seed)
struct Cache {
    int64_t seed = 0;
    bool valid = false;
    std::unordered_map<uint64_t, std::unique_ptr<Start>> starts;
};
std::mutex g_cacheMutex;
Cache g_cache;

uint64_t cacheKey(StructureType t, int cx, int cz) {
    return (static_cast<uint64_t>(static_cast<uint32_t>(cx)) << 32 | static_cast<uint32_t>(cz)) * 31 + static_cast<uint64_t>(t) * 0x9E3779B97F4A7C15ULL;
}

Start* getStart(World& w, StructureType type, int cx, int cz) {
    if (!g_cache.valid || g_cache.seed != w.seed()) {
        g_cache.starts.clear();
        g_cache.seed = w.seed();
        g_cache.valid = true;
    }
    const uint64_t key = cacheKey(type, cx, cz);
    auto it = g_cache.starts.find(key);
    if (it == g_cache.starts.end()) it = g_cache.starts.emplace(key, createStart(w, type, cx, cz)).first;
    return it->second.get();
}

}  // namespace

const char* structureName(StructureType type) { return kTypeNames[static_cast<int>(type)]; }

bool structureStartAt(World& world, StructureType type, int cx, int cz, BoundingBox* out) {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    Start* s = getStart(world, type, cx, cz);
    if (s && out) *out = s->refBounds;
    return s != nullptr;
}

void collectTerrainAdaptation(World& world, int cx, int cz, TerrainAdaptation& out) {
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    const int l = cx << 4, i1 = cz << 4;
    for (StructureType type : {StructureType::Village, StructureType::PillagerOutpost}) {  // Feature.field_214488_aQ
        for (int sx = cx - 8; sx <= cx + 8; ++sx)
            for (int sz = cz - 8; sz <= cz + 8; ++sz) {
                Start* s = getStart(world, type, sx, sz);
                if (!s || !s->refBounds.intersectsXZ(l, i1, l + 15, i1 + 15)) continue;
                for (const auto& p : s->pieces) {
                    if (!p->box.intersectsXZ(l - 12, i1 - 12, l + 15 + 12, i1 + 15 + 12)) continue;  // func_214810_a(chunk, 12)
                    const auto* vp = dynamic_cast<const JigsawStructurePiece*>(p.get());
                    if (!vp) continue;
                    if (vp->rigid()) out.rigid.push_back({vp->box.minX, vp->box.minY, vp->box.minZ, vp->box.maxX, vp->box.maxZ, vp->groundLevelDelta()});
                    for (const JigsawJunction& j : vp->junctions())
                        if (j.sourceX > l - 12 && j.sourceZ > i1 - 12 && j.sourceX < l + 15 + 12 && j.sourceZ < i1 + 15 + 12)
                            out.junctions.push_back({j.sourceX, j.sourceGroundY, j.sourceZ});
                }
            }
    }
}

bool placeStructures(World& world, StructureType type, int cx, int cz, JavaRandom& rand) {
    Spacing sp;
    if (!spacingFor(type, sp)) return false;
    std::lock_guard<std::mutex> lock(g_cacheMutex);
    const int k = cx << 4, l = cz << 4;
    const BoundingBox chunkBox{k, 1, l, k + 15, 512, l + 15};
    bool any = false;
    for (int sx = cx - 8; sx <= cx + 8; ++sx)
        for (int sz = cz - 8; sz <= cz + 8; ++sz) {
            Start* s = getStart(world, type, sx, sz);
            if (!s || !s->refBounds.intersectsXZ(k, l, k + 15, l + 15)) continue;
            // StructureStart.generateStructure
            for (size_t i = 0; i < s->pieces.size();) {
                StructurePiece& p = *s->pieces[i];
                if (p.box.intersects(chunkBox) && !p.addComponentParts(world, rand, chunkBox, {cx, cz})) s->pieces.erase(s->pieces.begin() + static_cast<long>(i));
                else ++i;
            }
            s->recalc();
            any = true;
        }
    return any;
}

}  // namespace mc::gen
