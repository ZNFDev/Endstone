#include "world/Fluids.hpp"

#include <algorithm>
#include <map>
#include <mutex>
#include <vector>

#include "world/BlockBehaviour.hpp"
#include "world/World.hpp"

namespace mc {

namespace {

// Per block state: its fluid and how fluids treat it
struct StateFluidInfo {
    FluidState fs;
    uint8_t container = 0;    // 0 none, 1 waterloggable (dry), 2 waterloggable (wet), 3 ILiquidContainer that never takes fluid
    bool blocksFluid = false; // FlowingFluid.isBlocked == false (doors, signs, ladders, solid materials...)
    bool air = false;
    bool solidMaterial = false;
    uint8_t fullFaces = 0;    // bit per Face: the collision shape covers that whole side
    BlockId wet = BlockId::Air;  // waterloggable: the waterlogged=true state
    bool isFluidBlock = false;   // FlowingFluidBlock (water / lava)
};

std::vector<StateFluidInfo> g_info;
int g_infoVersion = -1;
std::mutex g_infoMutex;
BlockId g_waterLevels[16], g_lavaLevels[16];

int faceFromName(const std::string& n) {
    static const char* names[6] = {"down", "up", "north", "south", "west", "east"};
    for (int i = 0; i < 6; ++i)
        if (n == names[i]) return i;
    return -1;
}

void buildInfo() {
    const int n = blockCount();
    g_info.assign(static_cast<size_t>(n), {});
    for (int i = 0; i < 16; ++i) {
        g_waterLevels[i] = blockState("water", {{"level", std::to_string(i)}});
        g_lavaLevels[i] = blockState("lava", {{"level", std::to_string(i)}});
    }
    for (int id = 0; id < n; ++id) {
        const BlockId s = static_cast<BlockId>(id);
        const BlockInfo& b = blockInfo(s);
        const StateDesc& d = stateDesc(s);
        StateFluidInfo& f = g_info[static_cast<size_t>(id)];
        const std::string& name = d.name;
        f.air = s == BlockId::Air || name == "cave_air" || name == "void_air";
        f.solidMaterial = b.materialSolid;
        if (name == "water" || name == "lava") {
            f.isFluidBlock = true;
            const int level = d.props.count("level") ? std::atoi(d.props.at("level").c_str()) : 0;
            f.fs.type = name == "water" ? FluidType::Water : FluidType::Lava;
            if (level == 0) { f.fs.level = 8; f.fs.source = true; }
            else if (level >= 8) { f.fs.level = 8; f.fs.falling = true; }
            else f.fs.level = static_cast<uint8_t>(8 - level);
        }
        auto wl = d.props.find("waterlogged");
        if (wl != d.props.end()) {
            f.container = wl->second == "true" ? 2 : 1;
            if (wl->second == "true") f.fs = {FluidType::Water, 8, false, true};
            else f.wet = withProperty(s, "waterlogged", "true");
        }
        if (name == "kelp" || name == "kelp_plant" || name == "seagrass" || name == "tall_seagrass" || name == "bubble_column") {
            f.container = 3;
            f.fs = {FluidType::Water, 8, false, true};
        }
        // isBlocked
        if (f.container == 1) f.blocksFluid = false;  // decided per fluid (only still water)
        else if (f.container >= 2 || isA(b, "DoorBlock") || isA(b, "AbstractSignBlock") || name == "ladder" || name == "sugar_cane" ||
                 name == "nether_portal" || name == "end_portal" || name == "structure_void")
            f.blocksFluid = true;
        else
            f.blocksFluid = b.materialBlocksMovement;
        // faces of the collision shape (full cubes, slabs, stairs)
        if (b.collidable && (b.opaque || isA(b, "LeavesBlock") || isA(b, "AbstractGlassBlock") || isA(b, "GlassBlock") || name == "ice" ||
                             name == "packed_ice" || name == "blue_ice" || isA(b, "SlimeBlock") || name == "spawner"))
            f.fullFaces = 0x3F;
        if (isA(b, "SlabBlock")) {
            const std::string t = d.props.count("type") ? d.props.at("type") : "";
            f.fullFaces = t == "double" ? 0x3F : t == "top" ? (1 << FaceUp) : (1 << FaceDown);
        }
        if (isA(b, "StairsBlock")) {
            const bool top = d.props.count("half") && d.props.at("half") == "top";
            f.fullFaces = static_cast<uint8_t>(1 << (top ? FaceUp : FaceDown));
            const int facing = d.props.count("facing") ? faceFromName(d.props.at("facing")) : -1;
            if (facing >= 0 && (!d.props.count("shape") || d.props.at("shape") == "straight")) f.fullFaces |= static_cast<uint8_t>(1 << facing);
        }
    }
}

const StateFluidInfo& info(BlockId s) {
    if (g_infoVersion != blockRegistryVersion()) {
        std::lock_guard<std::mutex> lock(g_infoMutex);
        if (g_infoVersion != blockRegistryVersion()) {
            buildInfo();
            g_infoVersion = blockRegistryVersion();
        }
    }
    static const StateFluidInfo kNone;
    const size_t i = static_cast<size_t>(s);
    return i < g_info.size() ? g_info[i] : kNone;
}

BlockId get(const World& w, BlockPos p) { return w.getBlock(p.x, p.y, p.z); }
BlockPos off(BlockPos p, int f) { return {p.x + kFaceDx[f], p.y + kFaceDy[f], p.z + kFaceDz[f]}; }
int opp(int f) { return f ^ 1; }
constexpr int kHorizontal[4] = {FaceNorth, FaceEast, FaceSouth, FaceWest};  // Direction.Plane.HORIZONTAL order

FluidState still(FluidType t) { return {t, 8, false, true}; }
FluidState flowing(FluidType t, int level, bool falling) { return {t, static_cast<uint8_t>(level), falling, false}; }
int levelDecrease(FluidType t) { return t == FluidType::Lava ? 2 : 1; }
int slopeFindDistance(FluidType t) { return t == FluidType::Lava ? 2 : 4; }

// func_212751_a: the two collision shapes do not close the shared side
bool sideOpen(int dir, BlockId from, BlockId to) {
    return !((info(from).fullFaces >> dir) & 1) && !((info(to).fullFaces >> opp(dir)) & 1);
}

// isBlocked (true = the fluid may enter)
bool canHold(BlockId s, const FluidState& fluid) {
    const StateFluidInfo& i = info(s);
    if (i.container == 1) return fluid.type == FluidType::Water && fluid.source;  // IWaterLoggable.canContainFluid
    return !i.blocksFluid;
}

bool isSameSource(FluidType t, const FluidState& f) { return f.type == t && f.source; }

float actualHeight(const World& w, BlockPos p, const FluidState& f) {
    const FluidState above = fluidState(get(w, off(p, FaceUp)));
    return !above.empty() && above.type == f.type ? 1.0f : f.height();
}

// IFluidState.func_215677_a (canDisplace)
bool canBeDisplaced(const World& w, BlockPos p, const FluidState& here, FluidType by, int dir) {
    if (here.empty()) return true;
    if (here.type == FluidType::Water) return dir == FaceDown && by != FluidType::Water;
    return actualHeight(w, p, here) >= 0.44444445f && by == FluidType::Water;
}

bool canFlow(const World& w, BlockId fromState, int dir, BlockPos to, BlockId toState, const FluidState& fluid) {
    return canBeDisplaced(w, to, fluidState(toState), fluid.type, dir) && sideOpen(dir, fromState, toState) && canHold(toState, fluid);
}

FluidState correctFlowing(const World& w, BlockPos pos, BlockId bs, FluidType t) {
    int i = 0, j = 0;
    for (int d : kHorizontal) {
        const BlockId b1 = get(w, off(pos, d));
        const FluidState f1 = fluidState(b1);
        if (f1.type == t && sideOpen(d, bs, b1)) {
            if (f1.source) ++j;
            i = std::max<int>(i, f1.level);
        }
    }
    if (t == FluidType::Water && j >= 2) {  // canSourcesMultiply
        const BlockId below = get(w, off(pos, FaceDown));
        if (info(below).solidMaterial || isSameSource(t, fluidState(below))) return still(t);
    }
    const BlockId above = get(w, off(pos, FaceUp));
    const FluidState fa = fluidState(above);
    if (!fa.empty() && fa.type == t && sideOpen(FaceUp, bs, above)) return flowing(t, 8, true);
    const int k = i - levelDecrease(t);
    return k <= 0 ? FluidState{} : flowing(t, k, false);
}

// func_211759_a: can the fluid fall from `pos` into the cell below
bool isHole(const World& w, FluidType t, BlockId bs, BlockId below) {
    if (!sideOpen(FaceDown, bs, below)) return false;
    return fluidState(below).type == t ? true : canHold(below, flowing(t, 1, false));
}

// func_211760_a
bool canPassThrough(FluidType t, BlockId from, int dir, BlockId to, const FluidState& toFluid, const FluidState& fluid) {
    return !isSameSource(t, toFluid) && sideOpen(dir, from, to) && canHold(to, fluid);
}

// func_205571_a: distance to the nearest drop, searching up to slopeFindDistance
int slopeDistance(const World& w, FluidType t, BlockPos pos, int distance, int fromDir, BlockId state) {
    int best = 1000;
    for (int d : kHorizontal) {
        if (d == fromDir) continue;
        const BlockPos p1 = off(pos, d);
        const BlockId b1 = get(w, p1);
        if (!canPassThrough(t, state, d, b1, fluidState(b1), flowing(t, 1, false))) continue;
        if (isHole(w, t, b1, get(w, off(p1, FaceDown)))) return distance;
        if (distance < slopeFindDistance(t)) best = std::min(best, slopeDistance(w, t, p1, distance + 1, opp(d), b1));
    }
    return best;
}

// func_205572_b: the directions with the shortest way down, and the state to put there
std::vector<std::pair<int, FluidState>> spreadTargets(const World& w, FluidType t, BlockPos pos, BlockId bs) {
    int best = 1000;
    std::vector<std::pair<int, FluidState>> out;
    for (int d : kHorizontal) {
        const BlockPos p1 = off(pos, d);
        const BlockId b1 = get(w, p1);
        const FluidState f1 = fluidState(b1);
        const FluidState nf = correctFlowing(w, p1, b1, t);
        if (!canPassThrough(t, bs, d, b1, f1, nf)) continue;
        const int j = isHole(w, t, b1, get(w, off(p1, FaceDown))) ? 0 : slopeDistance(w, t, p1, 1, opp(d), b1);
        if (j < best) out.clear();
        if (j <= best) { out.emplace_back(d, nf); best = j; }
    }
    return out;
}

void flowInto(World& w, BlockPos pos, BlockId state, int dir, const FluidState& fs) {
    const StateFluidInfo& i = info(state);
    if (fs.type == FluidType::Lava && dir == FaceDown && fluidState(state).type == FluidType::Water) {  // LavaFluid.flowInto
        if (i.isFluidBlock) w.setBlock(pos.x, pos.y, pos.z, BlockId::Stone);
        return;
    }
    if (i.container) {  // ILiquidContainer.receiveFluid
        if (i.container == 1 && fs.type == FluidType::Water && fs.source) w.setBlock(pos.x, pos.y, pos.z, i.wet);
        return;
    }
    const bool replaced = !i.air && !i.isFluidBlock;
    w.setBlock(pos.x, pos.y, pos.z, fluidBlock(fs));
    if (replaced) updateAround(w, pos);  // the other half of a washed-away tall plant, things it supported
}

void spreadSideways(World& w, BlockPos pos, const FluidState& fs, BlockId bs) {
    int i = fs.level - levelDecrease(fs.type);
    if (fs.falling) i = 7;
    if (i <= 0) return;
    for (const auto& [d, nf] : spreadTargets(w, fs.type, pos, bs)) {
        const BlockPos p1 = off(pos, d);
        const BlockId b1 = get(w, p1);
        if (canFlow(w, bs, d, p1, b1, nf)) flowInto(w, p1, b1, d, nf);
    }
}

int adjacentSources(const World& w, BlockPos pos, FluidType t) {
    int n = 0;
    for (int d : kHorizontal) n += isSameSource(t, fluidState(get(w, off(pos, d)))) ? 1 : 0;
    return n;
}

void flowAround(World& w, BlockPos pos, const FluidState& fs) {
    if (fs.empty()) return;
    const BlockId bs = get(w, pos);
    const BlockPos down = off(pos, FaceDown);
    const BlockId bd = get(w, down);
    const FluidState nf = correctFlowing(w, down, bd, fs.type);
    if (pos.y > 0 && canFlow(w, bs, FaceDown, down, bd, nf)) {
        flowInto(w, down, bd, FaceDown, nf);
        if (adjacentSources(w, pos, fs.type) >= 3) spreadSideways(w, pos, fs, bs);
    } else if (fs.source || !isHole(w, nf.empty() ? fs.type : nf.type, bs, bd)) {
        spreadSideways(w, pos, fs, bs);
    }
}

}  // namespace

FluidState fluidState(BlockId state) { return info(state).fs; }

BlockId fluidBlock(const FluidState& f) {
    if (f.empty()) return BlockId::Air;
    info(BlockId::Air);  // tables ready
    const int level = f.source ? 0 : 8 - std::min<int>(f.level, 8) + (f.falling ? 8 : 0);
    return f.type == FluidType::Water ? g_waterLevels[level] : g_lavaLevels[level];
}

int fluidTickRate(FluidType t) { return t == FluidType::Lava ? 30 : 5; }

void fluidTick(World& w, BlockPos pos, JavaRandom& rng) {
    const BlockId bs = get(w, pos);
    FluidState fs = fluidState(bs);
    if (fs.empty()) return;
    if (!fs.source) {
        const FluidState nf = correctFlowing(w, pos, bs, fs.type);
        int delay = fluidTickRate(fs.type);
        if (fs.type == FluidType::Lava && !nf.empty() && !fs.falling && !nf.falling && nf.height() > fs.height() && rng.nextInt(4) != 0) delay *= 4;
        if (nf.empty()) {
            fs = nf;
            w.setBlock(pos.x, pos.y, pos.z, BlockId::Air);
        } else if (nf != fs) {
            fs = nf;
            w.setBlock(pos.x, pos.y, pos.z, fluidBlock(nf));
            w.scheduleFluidTick(pos, delay);
        }
    }
    flowAround(w, pos, fs);
}

bool fluidReact(World& w, BlockPos pos) {
    const FluidState fs = fluidState(get(w, pos));
    if (fs.type != FluidType::Lava) return true;
    for (int d = 0; d < 6; ++d) {
        if (d == FaceDown) continue;
        if (fluidState(get(w, off(pos, d))).type == FluidType::Water) {
            w.setBlock(pos.x, pos.y, pos.z, fs.source ? blockState("obsidian") : BlockId::Cobblestone);
            return false;
        }
    }
    return true;
}

float fluidActualHeight(BlockId self, BlockId above) {
    const FluidState f = fluidState(self), a = fluidState(above);
    if (f.empty()) return 0.0f;
    return !a.empty() && a.type == f.type ? 1.0f : f.height();
}

}  // namespace mc
