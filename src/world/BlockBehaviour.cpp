#include "world/BlockBehaviour.hpp"
#include "world/Redstone.hpp"
#include "world/TileEntities.hpp"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>

#include "world/World.hpp"
#include "entity/Entity.hpp"

namespace mc {

namespace {

const char* const kFaceNames[6] = {"down", "up", "north", "south", "west", "east"};
// horizontal index order (Direction.byHorizontalIndex): south, west, north, east
const int kHorizontalByIndex[4] = {FaceSouth, FaceWest, FaceNorth, FaceEast};

int faceFromName(const std::string& n) {
    for (int i = 0; i < 6; ++i)
        if (n == kFaceNames[i]) return i;
    return -1;
}
int opposite(int f) { return f ^ 1; }
int rotateY(int d) {
    switch (d) { case FaceNorth: return FaceEast; case FaceEast: return FaceSouth; case FaceSouth: return FaceWest; case FaceWest: return FaceNorth; default: return d; }
}
int rotateYCcw(int d) {
    switch (d) { case FaceNorth: return FaceWest; case FaceWest: return FaceSouth; case FaceSouth: return FaceEast; case FaceEast: return FaceNorth; default: return d; }
}
bool horizontal(int f) { return f >= FaceNorth; }
int axisOf(int f) { return f < 2 ? 1 : (f < 4 ? 2 : 0); }  // 0 x, 1 y, 2 z
BlockPos offset(BlockPos p, int f, int n = 1) { return {p.x + kFaceDx[f] * n, p.y + kFaceDy[f] * n, p.z + kFaceDz[f] * n}; }

// Entity.getHorizontalFacing (BlockItemUseContext.getPlacementHorizontalFacing)
int playerFacing(float yaw) {
    const int i = static_cast<int>(std::floor(static_cast<double>(yaw) * 4.0 / 360.0 + 0.5)) & 3;
    return kHorizontalByIndex[i];
}
// Direction.getFacingDirections(entity)[0]: the axis the look vector points along most
int nearestLooking(float yaw, float pitch) {
    const float ry = yaw * 3.14159265f / 180.0f, rp = pitch * 3.14159265f / 180.0f;
    const float x = -std::sin(ry) * std::cos(rp), y = -std::sin(rp), z = std::cos(ry) * std::cos(rp);
    const float ax = std::fabs(x), ay = std::fabs(y), az = std::fabs(z);
    if (ay >= ax && ay >= az) return y > 0 ? FaceUp : FaceDown;
    if (ax >= az) return x > 0 ? FaceEast : FaceWest;
    return z > 0 ? FaceSouth : FaceNorth;
}

const std::string& nameOf(BlockId s) { return stateDesc(s).name; }
bool endsWith(const std::string& n, const char* suf) {
    const size_t l = std::strlen(suf);
    return n.size() >= l && n.compare(n.size() - l, l, suf) == 0;
}
bool isAirState(BlockId s) { return s == BlockId::Air || nameOf(s) == "cave_air" || nameOf(s) == "void_air"; }
bool isWaterSource(BlockId s) { return nameOf(s) == "water" && stateDesc(s).props.at("level") == "0"; }
bool replaceable(BlockId s) { return isAirState(s) || blockInfo(s).replaceable; }
// Block.hasSolidSide / func_220055_a approximations: a full opaque cube (or a full collidable model cube)
bool solidSide(const World& w, BlockPos p) {
    const BlockInfo& b = blockInfo(w.getBlock(p.x, p.y, p.z));
    return b.opaque || (b.collidable && b.shape == RenderShape::Cube);
}
bool solidTopForPost(const World& w, BlockPos p) {  // torches, signs can also stand on fences / walls
    const BlockId s = w.getBlock(p.x, p.y, p.z);
    const BlockInfo& b = blockInfo(s);
    return solidSide(w, p) || isA(b, "FenceBlock") || isA(b, "WallBlock") || (isA(b, "SlabBlock") && propertyOf(s, "type") != "bottom") ||
           (isA(b, "StairsBlock") && propertyOf(s, "half") == "top");
}

BlockId get(const World& w, BlockPos p) { return w.getBlock(p.x, p.y, p.z); }

}  // namespace

std::string propertyOf(BlockId state, const char* key) {
    const StateProps& p = stateDesc(state).props;
    auto it = p.find(key);
    return it == p.end() ? std::string() : it->second;
}

BlockId withProperty(BlockId state, const char* key, const std::string& value) {
    const StateDesc& d = stateDesc(state);
    if (!d.props.count(key)) return state;
    StateProps p = d.props;
    p[key] = value;
    const BlockId out = blockState(d.name, p);
    return out == BlockId::Air ? state : out;
}

// ============================================================================ survival (isValidPosition)
bool canSurvive(const World& w, BlockId state, BlockPos pos) {
    const BlockInfo& b = blockInfo(state);
    const std::string& n = nameOf(state);
    const BlockPos below{pos.x, pos.y - 1, pos.z};
    const BlockId under = get(w, below);
    const std::string& un = nameOf(under);
    auto dirtLike = [&](const std::string& s) { return s == "grass_block" || s == "dirt" || s == "coarse_dirt" || s == "podzol" || s == "farmland"; };
    auto attachedTo = [&](int facing) {  // wall-mounted: the block behind
        return facing >= 0 && solidSide(w, offset(pos, opposite(facing)));
    };
    const int facing = faceFromName(propertyOf(state, "facing"));

    if (isA(b, "AbstractRailBlock")) {
        if (!solidSide(w, below)) return false;
        const auto shape = propertyOf(state,"shape");
        for (int face : {FaceNorth,FaceSouth,FaceWest,FaceEast})
            if (shape == std::string("ascending_")+kFaceNames[face]) return solidSide(w,offset(pos,face));
        return true;
    }
    if (isA(b, "DoublePlantBlock") || isA(b, "TallSeaGrassBlock")) {
        if (propertyOf(state, "half") == "upper") return nameOf(under) == n && propertyOf(under, "half") == "lower";
    }
    if (isA(b, "DoorBlock")) {
        if (propertyOf(state, "half") == "upper") return nameOf(under) == n && propertyOf(under, "half") == "lower";
        return solidSide(w, below);
    }
    if (isA(b, "CropsBlock") || isA(b, "StemBlock") || isA(b, "AttachedStemBlock")) return un == "farmland";
    if (isA(b, "NetherWartBlock")) return un == "soul_sand";
    if (isA(b, "LilyPadBlock")) return isWaterSource(under) || un == "ice";
    if (isA(b, "DeadBushBlock"))
        return un == "sand" || un == "red_sand" || endsWith(un, "terracotta") || un == "dirt" || un == "coarse_dirt" || un == "podzol";
    if (isA(b, "MushroomBlock")) return un == "mycelium" || un == "podzol" || solidSide(w, below);
    if (isA(b, "SeaGrassBlock") || isA(b, "TallSeaGrassBlock") || isA(b, "KelpTopBlock") || isA(b, "KelpBlock"))
        return solidSide(w, below) || un == "kelp" || un == "kelp_plant" || un == "magma_block";
    if (isA(b, "SweetBerryBushBlock") || isA(b, "SaplingBlock") || isA(b, "FlowerBlock") || isA(b, "TallGrassBlock") ||
        isA(b, "DoublePlantBlock") || isA(b, "BambooSaplingBlock"))
        return dirtLike(un) || (isA(b, "BambooSaplingBlock") && (un == "sand" || un == "red_sand" || un == "gravel"));
    if (isA(b, "BushBlock")) return dirtLike(un);
    if (isA(b, "CactusBlock")) {
        for (int f = FaceNorth; f <= FaceEast; ++f) {
            const BlockInfo& nb = blockInfo(get(w, offset(pos, f)));
            if (nb.materialSolid || nb.liquid) return false;
        }
        return un == "cactus" || un == "sand" || un == "red_sand";
    }
    if (isA(b, "SugarCaneBlock")) {
        if (un == "sugar_cane") return true;
        if (!(dirtLike(un) || un == "sand" || un == "red_sand")) return false;
        for (int f = FaceNorth; f <= FaceEast; ++f) {
            const BlockId s = get(w, offset(below, f));
            if (nameOf(s) == "water" || nameOf(s) == "frosted_ice" || blockInfo(s).waterlogged) return true;
        }
        return false;
    }
    if (isA(b, "BambooBlock")) return un == "bamboo" || un == "bamboo_sapling" || dirtLike(un) || un == "sand" || un == "red_sand" || un == "gravel" || un == "mycelium";
    if (isA(b, "WallTorchBlock") || isA(b, "RedstoneWallTorchBlock") || isA(b, "LadderBlock") || isA(b, "WallSignBlock") ||
        isA(b, "WallBannerBlock") || isA(b, "TripWireHookBlock") || isA(b, "DeadCoralWallFanBlock"))
        return attachedTo(facing);
    if (isA(b, "CocoaBlock")) {  // facing points at the jungle log
        const std::string& log = nameOf(get(w, offset(pos, facing)));
        return log == "jungle_log" || log == "stripped_jungle_log" || log == "jungle_wood" || log == "stripped_jungle_wood";
    }
    if (isA(b, "TorchBlock") || isA(b, "RedstoneTorchBlock")) return solidTopForPost(w, below);
    if (isA(b, "HorizontalFaceBlock")) {  // levers, buttons, grindstone
        const std::string face = propertyOf(state, "face");
        if (face == "floor") return solidSide(w, below);
        if (face == "ceiling") return solidSide(w, {pos.x, pos.y + 1, pos.z});
        return attachedTo(facing);
    }
    if (isA(b, "StandingSignBlock") || isA(b, "BannerBlock")) return blockInfo(under).materialSolid;
    if (isA(b, "CarpetBlock")) return !isAirState(under);
    if (isA(b, "AbstractPressurePlateBlock") || isA(b, "AbstractRailBlock") || isA(b, "RedstoneWireBlock") || isA(b, "RedstoneDiodeBlock"))
        return solidSide(w, below) || (isA(b, "AbstractPressurePlateBlock") && solidTopForPost(w, below));
    if (isA(b, "SnowBlock")) return !isAirState(under) && un != "ice" && un != "packed_ice" && (solidSide(w, below) || un == "snow");
    if (isA(b, "AbstractCoralPlantBlock") || isA(b, "SeaPickleBlock")) return solidSide(w, below);
    if (isA(b, "LanternBlock")) return propertyOf(state, "hanging") == "true" ? !isAirState(get(w, {pos.x, pos.y + 1, pos.z})) : !isAirState(under);
    if (n == "bed" || isA(b, "BedBlock")) return true;
    return true;
}

namespace {

// ============================================================================ shape updates (updatePostPlacement)
bool fenceConnects(BlockId self, BlockId other, int dirFromSelf) {
    const BlockInfo& a = blockInfo(self);
    const BlockInfo& o = blockInfo(other);
    if (o.opaque && !isA(o, "LeavesBlock")) return true;
    if (isA(a, "WallBlock")) return isA(o, "WallBlock") || isA(o, "FenceGateBlock") || isA(o, "PaneBlock");
    if (isA(a, "PaneBlock")) return isA(o, "PaneBlock") || isA(o, "WallBlock");
    if (isA(a, "FenceBlock")) {
        if (isA(o, "FenceGateBlock")) return axisOf(faceFromName(propertyOf(other, "facing"))) != axisOf(dirFromSelf);
        if (!isA(o, "FenceBlock")) return false;
        const bool netherA = nameOf(self) == "nether_brick_fence", netherB = nameOf(other) == "nether_brick_fence";
        return netherA == netherB;
    }
    return false;
}

// StairsBlock.getShapeProperty
std::string stairsShape(const World& w, BlockId s, BlockPos pos) {
    const int facing = faceFromName(propertyOf(s, "facing"));
    const std::string half = propertyOf(s, "half");
    auto isStairs = [](BlockId x) { return isA(blockInfo(x), "StairsBlock"); };
    auto different = [&](int face) {
        const BlockId x = get(w, offset(pos, face));
        return !isStairs(x) || faceFromName(propertyOf(x, "facing")) != facing || propertyOf(x, "half") != half;
    };
    const BlockId front = get(w, offset(pos, facing));
    if (isStairs(front) && propertyOf(front, "half") == half) {
        const int d1 = faceFromName(propertyOf(front, "facing"));
        if (axisOf(d1) != axisOf(facing) && different(opposite(d1))) return d1 == rotateYCcw(facing) ? "outer_left" : "outer_right";
    }
    const BlockId back = get(w, offset(pos, opposite(facing)));
    if (isStairs(back) && propertyOf(back, "half") == half) {
        const int d2 = faceFromName(propertyOf(back, "facing"));
        if (axisOf(d2) != axisOf(facing) && different(d2)) return d2 == rotateYCcw(facing) ? "inner_left" : "inner_right";
    }
    return "straight";
}

// the state a block takes given its current neighbours
BlockId updatedShape(const World& w, BlockId s, BlockPos pos) {
    const BlockInfo& b = blockInfo(s);
    if (isA(b,"AbstractRailBlock")) {
        auto neighbor = [&](int face, int dy) {
            BlockPos q=offset(pos,face); q.y+=dy;
            return isA(blockInfo(get(w,q)),"AbstractRailBlock");
        };
        auto connected = [&](int face) { return neighbor(face,0) || neighbor(face,-1) || neighbor(face,1); };
        bool n=connected(FaceNorth), e=connected(FaceEast), south=connected(FaceSouth), west=connected(FaceWest);
        std::string shape=propertyOf(s,"shape")=="east_west" ? "east_west" : "north_south";
        if (n || south) shape="north_south";
        if ((e || west) && !n && !south) shape="east_west";
        if (stateDesc(s).name=="rail" && n!=south && e!=west)
            shape=std::string(n?"north_":"south_")+(e?"east":"west");
        if (shape=="north_south" || shape=="east_west") {
            const bool ns=shape=="north_south";
            for (int face : {ns?FaceNorth:FaceWest,ns?FaceSouth:FaceEast})
                if (neighbor(face,1) && solidSide(w,offset(pos,face))) shape=std::string("ascending_")+kFaceNames[face];
        }
        return withProperty(s,"shape",shape);
    }
    if (isA(b, "FourWayBlock") || isA(b, "WallBlock")) {
        BlockId out = s;
        static const int dirs[4] = {FaceNorth, FaceEast, FaceSouth, FaceWest};
        bool conn[4];
        for (int i = 0; i < 4; ++i) {
            conn[i] = fenceConnects(s, get(w, offset(pos, dirs[i])), dirs[i]);
            out = withProperty(out, kFaceNames[dirs[i]], conn[i] ? "true" : "false");
        }
        if (isA(b, "WallBlock")) {  // WallBlock: the post shows unless the wall is a straight line
            const bool straightNS = conn[0] && conn[2] && !conn[1] && !conn[3];
            const bool straightEW = conn[1] && conn[3] && !conn[0] && !conn[2];
            const bool above = !isAirState(get(w, {pos.x, pos.y + 1, pos.z}));
            out = withProperty(out, "up", (!(straightNS || straightEW) || above) ? "true" : "false");
        }
        return out;
    }
    if (isA(b, "StairsBlock")) return withProperty(s, "shape", stairsShape(w, s, pos));
    if (isA(b, "SnowyDirtBlock")) {
        const std::string& above = nameOf(get(w, {pos.x, pos.y + 1, pos.z}));
        return withProperty(s, "snowy", (above == "snow" || above == "snow_block") ? "true" : "false");
    }
    return s;
}

// FallingBlock: sand, gravel, concrete powder, anvils, dragon egg
bool canFallThrough(BlockId s) { return isAirState(s) || blockInfo(s).liquid || nameOf(s) == "fire" || blockInfo(s).replaceable; }

void removeWithOtherHalf(World& w, BlockPos pos) {
    const BlockId s = get(w, pos);
    const BlockInfo& b = blockInfo(s);
    const std::string half = propertyOf(s, "half");
    if ((isA(b, "DoorBlock") || isA(b, "DoublePlantBlock") || isA(b, "TallSeaGrassBlock")) && (half == "upper" || half == "lower")) {
        const BlockPos other = half == "upper" ? BlockPos{pos.x, pos.y - 1, pos.z} : BlockPos{pos.x, pos.y + 1, pos.z};
        if (nameOf(get(w, other)) == nameOf(s)) w.setBlock(other.x, other.y, other.z, b.waterlogged ? BlockId::Water : BlockId::Air);
    }
    if (isA(b, "BedBlock")) {
        const int facing = faceFromName(propertyOf(s, "facing"));
        const BlockPos other = propertyOf(s, "part") == "foot" ? offset(pos, facing) : offset(pos, opposite(facing));
        if (nameOf(get(w, other)) == nameOf(s)) w.setBlock(other.x, other.y, other.z, BlockId::Air);
    }
    w.setBlock(pos.x, pos.y, pos.z, b.waterlogged && !b.liquid ? BlockId::Water : BlockId::Air);
}

}  // namespace

void updateAround(World& w, BlockPos start) {
    std::deque<BlockPos> queue;
    auto push = [&](BlockPos p) {
        queue.push_back(p);
        for (int f = 0; f < 6; ++f) {
            BlockPos q=offset(p,f);
            queue.push_back(q);
            if (f>=FaceNorth) for (int dy : {-1,1}) {
                BlockPos diagonal{q.x,q.y+dy,q.z};
                if (isA(blockInfo(get(w,diagonal)),"AbstractRailBlock")) queue.push_back(diagonal);
            }
        }
    };
    push(start);
    int budget = 4096;  // cascades (a sugar cane stack, a sand pillar) stay bounded
    while (!queue.empty() && budget-- > 0) {
        const BlockPos p = queue.front();
        queue.pop_front();
        if (p.y < 0 || p.y >= kChunkHeight) continue;
        const BlockId s = get(w, p);
        if (isAirState(s) || blockInfo(s).liquid) continue;
        if (!canSurvive(w, s, p)) {
            removeWithOtherHalf(w, p);
            push(p);
            continue;
        }
        if (isA(blockInfo(s), "FallingBlock") && p.y > 0 && canFallThrough(get(w, {p.x, p.y - 1, p.z}))) {
            int y = p.y - 1;
            while (y > 0 && canFallThrough(get(w, {p.x, y - 1, p.z}))) --y;
            w.setBlock(p.x, p.y, p.z, BlockId::Air);
            w.setBlock(p.x, y, p.z, s);
            push(p);
            push({p.x, y, p.z});
            continue;
        }
        const BlockId shaped = updatedShape(w, s, p);
        if (shaped != s) {
            w.setBlock(p.x, p.y, p.z, shaped);
            push(p);
        }
    }
}

void breakBlock(World& w, BlockPos pos) {
    if (pos.y < 0 || pos.y >= kChunkHeight) return;
    const BlockId s = get(w, pos);
    if (isAirState(s)) return;
    removeWithOtherHalf(w, pos);
    tile::onChestChanged(w, pos);
    updateAround(w, pos);
}

// ============================================================================ placement (getStateForPlacement)
namespace {

struct Placement {
    BlockPos pos;
    const UseContext* c;
    BlockId replaced;
};

BlockId stateForPlacement(const World& w, int blockIndex, const Placement& pl) {
    const UseContext& c = *pl.c;
    BlockId s = vanillaDefaultState(blockIndex);
    const BlockInfo& b = blockInfo(s);
    const StateProps& props = stateDesc(s).props;
    const int face = c.face;
    const int player = playerFacing(c.yaw);
    const bool upperHalfClick = face == FaceDown || (face != FaceUp && c.hitY > 0.5f);

    if (isA(b,"AbstractRailBlock") && (player==FaceEast || player==FaceWest)) s=withProperty(s,"shape","east_west");
    if (props.count("axis") && propertyOf(s, "axis") != "" && stateDesc(s).name != "nether_portal")
        s = withProperty(s, "axis", axisOf(face) == 0 ? "x" : axisOf(face) == 1 ? "y" : "z");
    if (props.count("facing")) {
        int f = -1;
        if (isA(b, "StairsBlock") || isA(b, "DoorBlock") || isA(b, "FenceGateBlock") || isA(b, "BedBlock") || isA(b, "CampfireBlock"))
            f = player;
        else if (isA(b, "AnvilBlock")) f = rotateY(player);
        else if (isA(b, "PistonBlock") || isA(b, "DispenserBlock") || isA(b, "ObserverBlock") || isA(b, "BarrelBlock") || isA(b, "CommandBlockBlock"))
            f = opposite(nearestLooking(c.yaw, c.pitch));
        else if (isA(b, "EndRodBlock") || isA(b, "ShulkerBoxBlock") || isA(b, "JigsawBlock")) f = face;
        else if (isA(b, "HopperBlock")) f = axisOf(face) == 1 ? FaceDown : opposite(face);
        else if (isA(b, "WallTorchBlock") || isA(b, "RedstoneWallTorchBlock") || isA(b, "LadderBlock") || isA(b, "WallSignBlock") ||
                 isA(b, "WallBannerBlock") || isA(b, "TripWireHookBlock") || isA(b, "DeadCoralWallFanBlock") || isA(b, "WallSkullBlock")) {
            if (!horizontal(face)) return BlockId::Air;
            f = face;
        } else if (isA(b, "CocoaBlock")) {
            if (!horizontal(face)) return BlockId::Air;
            f = opposite(face);
        } else if (isA(b, "TrapDoorBlock")) {
            f = horizontal(face) ? face : opposite(player);
        } else if (isA(b, "HorizontalFaceBlock")) {
            f = axisOf(face) == 1 ? player : face;
        } else if (isA(b, "BellBlock")) {
            f = horizontal(face) ? face : player;
        } else {
            f = opposite(player);  // HorizontalBlock default: the front faces the player
        }
        const std::string& allowed = propertyOf(s, "facing");
        (void)allowed;
        s = withProperty(s, "facing", kFaceNames[f]);
    }
    if (isA(b, "StairsBlock")) s = withProperty(s, "half", upperHalfClick ? "top" : "bottom");
    if (isA(b, "TrapDoorBlock")) s = withProperty(s, "half", horizontal(face) ? (c.hitY > 0.5f ? "top" : "bottom") : (face == FaceUp ? "bottom" : "top"));
    if (isA(b, "SlabBlock")) s = withProperty(s, "type", upperHalfClick ? "top" : "bottom");
    if (isA(b, "HorizontalFaceBlock")) s = withProperty(s, "face", face == FaceUp ? "floor" : face == FaceDown ? "ceiling" : "wall");
    if (isA(b, "BellBlock")) s = withProperty(s, "attachment", face == FaceUp ? "floor" : face == FaceDown ? "ceiling" : "single_wall");
    if (isA(b, "LanternBlock")) s = withProperty(s, "hanging", face == FaceDown ? "true" : "false");
    if (props.count("rotation"))  // signs, banners, skulls: 16 directions from the player's yaw
        s = withProperty(s, "rotation", std::to_string(static_cast<int>(std::floor((180.0 + c.yaw) * 16.0 / 360.0 + 0.5)) & 15));
    if (isA(b, "LeavesBlock")) s = withProperty(s, "persistent", "true");  // player-placed leaves never decay
    if (props.count("waterlogged")) s = withProperty(s, "waterlogged", isWaterSource(pl.replaced) ? "true" : "false");
    if (isA(b, "DoorBlock")) {  // hinge on the side with a door / solid block, like DoorBlock.getHingeSide (simplified)
        const int left = rotateYCcw(player);
        const bool solidLeft = solidSide(w, offset(pl.pos, left));
        const bool solidRight = solidSide(w, offset(pl.pos, rotateY(player)));
        s = withProperty(s, "hinge", (solidRight && !solidLeft) ? "right" : "left");
    }
    return updatedShape(w, s, pl.pos);
}

}  // namespace

bool placeItem(World& w, ItemId item, const UseContext& c, const std::function<bool(const BlockPos&)>& blocked) {
    const ItemInfo& it = itemInfo(item);
    if (it.block < 0) return false;
    const BlockId clicked = get(w, c.clicked);
    int blockIndex = it.block;

    // slabs and snow layers merge with the block they are placed into
    if (isA(blockInfo(clicked), "SlabBlock") && blockInfo(clicked).block == it.block) {
        const std::string type = propertyOf(clicked, "type");
        if ((type == "bottom" && c.face == FaceUp) || (type == "top" && c.face == FaceDown)) {
            w.setBlock(c.clicked.x, c.clicked.y, c.clicked.z, withProperty(withProperty(clicked, "type", "double"), "waterlogged", "false"));
            updateAround(w, c.clicked);
            return true;
        }
    }
    if (nameOf(clicked) == "snow" && it.block == blockInfo(clicked).block) {
        const int layers = std::atoi(propertyOf(clicked, "layers").c_str());
        if (layers < 8) {
            w.setBlock(c.clicked.x, c.clicked.y, c.clicked.z, withProperty(clicked, "layers", std::to_string(layers + 1)));
            return true;
        }
    }
    const bool replacingClicked = replaceable(clicked) && !(nameOf(clicked) == "snow" && propertyOf(clicked, "layers") != "1");
    const BlockPos pos = replacingClicked ? c.clicked : offset(c.clicked, c.face);
    if (pos.y < 0 || pos.y >= kChunkHeight) return false;
    const BlockId replaced = get(w, pos);
    if (!replaceable(replaced)) {
        // a slab placed against another slab's free half
        if (!(isA(blockInfo(replaced), "SlabBlock") && blockInfo(replaced).block == it.block && propertyOf(replaced, "type") != "double")) return false;
        w.setBlock(pos.x, pos.y, pos.z, withProperty(withProperty(replaced, "type", "double"), "waterlogged", "false"));
        updateAround(w, pos);
        return true;
    }
    UseContext ctx = c;
    if (replacingClicked) ctx.face = FaceUp;  // vanilla treats the replaced block as clicked from above
    const Placement pl{pos, &ctx, replaced};

    BlockId state = BlockId::Air;
    // WallOrFloorItem / SignItem: the wall variant when clicking a side
    if (it.wallBlock >= 0 && horizontal(c.face) && !replacingClicked) {
        const BlockId wall = stateForPlacement(w, it.wallBlock, pl);
        if (wall != BlockId::Air && canSurvive(w, wall, pos)) state = wall;
    }
    if (state == BlockId::Air) {
        if (it.wallBlock >= 0 && c.face == FaceDown && !replacingClicked) return false;
        state = stateForPlacement(w, blockIndex, pl);
        if (state == BlockId::Air || !canSurvive(w, state, pos)) return false;
    }
    const BlockInfo& info = blockInfo(state);
    if (info.collidable && blocked && blocked(pos)) return false;

    // two-block placements: doors, tall flowers, beds
    const bool tall = isA(info, "DoorBlock") || isA(info, "DoublePlantBlock") || isA(info, "TallSeaGrassBlock");
    BlockPos second = pos;
    BlockId secondState = BlockId::Air;
    if (tall) {
        second = {pos.x, pos.y + 1, pos.z};
        if (second.y >= kChunkHeight || !replaceable(get(w, second))) return false;
        secondState = withProperty(state, "half", "upper");
        if (propertyOf(secondState, "waterlogged") != "") secondState = withProperty(secondState, "waterlogged", isWaterSource(get(w, second)) ? "true" : "false");
    } else if (isA(info, "BedBlock")) {
        const int facing = faceFromName(propertyOf(state, "facing"));
        second = offset(pos, facing);
        if (!replaceable(get(w, second)) || (blocked && blocked(second))) return false;
        state = withProperty(state, "part", "foot");
        secondState = withProperty(state, "part", "head");
    }
    w.setBlock(pos.x, pos.y, pos.z, state);
    if (secondState != BlockId::Air) w.setBlock(second.x, second.y, second.z, secondState);
    tile::onChestChanged(w, pos);
    updateAround(w, pos);
    if (secondState != BlockId::Air) updateAround(w, second);
    return true;
}

// ============================================================================ interactions (onBlockActivated)
bool useBlock(World& w, const UseContext& c) {
    const BlockPos pos = c.clicked;
    const BlockId s = get(w, pos);
    const BlockInfo& b = blockInfo(s);
    const std::string& n = nameOf(s);
    auto set = [&](BlockPos p, BlockId v) { w.setBlock(p.x, p.y, p.z, v); };
    auto toggle = [&](BlockId v, const char* key) { return withProperty(v, key, propertyOf(v, key) == "true" ? "false" : "true"); };

    if (isA(b, "DoorBlock") && n != "iron_door") {
        const BlockId t = toggle(s, "open");
        set(pos, t);
        const BlockPos other = propertyOf(s, "half") == "lower" ? BlockPos{pos.x, pos.y + 1, pos.z} : BlockPos{pos.x, pos.y - 1, pos.z};
        if (nameOf(get(w, other)) == n) set(other, toggle(get(w, other), "open"));
        return true;
    }
    if (isA(b, "TrapDoorBlock") && n != "iron_trapdoor") { set(pos, toggle(s, "open")); return true; }
    if (isA(b, "FenceGateBlock")) {
        BlockId t = toggle(s, "open");
        if (propertyOf(t, "open") == "true") {  // swings away from the player
            const int player = playerFacing(c.yaw);
            if (faceFromName(propertyOf(t, "facing")) == opposite(player)) t = withProperty(t, "facing", kFaceNames[player]);
        }
        set(pos, t);
        return true;
    }
    if (isA(b, "LeverBlock")) { set(pos, toggle(s, "powered")); return true; }
    if (isA(b, "AbstractButtonBlock")) { redstone::press(w, pos.x, pos.y, pos.z); return true; }
    if (isA(b, "RepeaterBlock")) { set(pos, withProperty(s, "delay", std::to_string(std::atoi(propertyOf(s, "delay").c_str()) % 4 + 1))); return true; }
    if (isA(b, "ComparatorBlock")) { set(pos, withProperty(s, "mode", propertyOf(s, "mode") == "compare" ? "subtract" : "compare")); return true; }
    if (isA(b, "NoteBlock")) { set(pos, withProperty(s, "note", std::to_string((std::atoi(propertyOf(s, "note").c_str()) + 1) % 25))); return true; }
    if (isA(b, "DaylightDetectorBlock")) { set(pos, toggle(s, "inverted")); return true; }
    if (isA(b, "RedstoneOreBlock")) { set(pos, withProperty(s, "lit", "true")); return false; }
    if (isA(b, "CakeBlock")) {
        const int bites = std::atoi(propertyOf(s, "bites").c_str());
        if (bites >= 6) set(pos, BlockId::Air);
        else set(pos, withProperty(s, "bites", std::to_string(bites + 1)));
        return true;
    }
    if (isA(b, "BedBlock")) {  // BedBlock.onUse: a bed used outside the overworld explodes (power 5, causes fire)
        if (w.dimension() != Dimension::Overworld) {
            const int facing = faceFromName(propertyOf(s, "facing"));
            const BlockPos other = offset(pos, opposite(facing));
            set(pos, BlockId::Air);
            if (nameOf(get(w, other)) == n) set(other, BlockId::Air);
            if (entity::WorldHooks::explode) entity::WorldHooks::explode(nullptr, pos.x + 0.5, pos.y + 0.5, pos.z + 0.5, 5.0f);
            return true;
        }
        return false;  // sleeping itself arrives with the bed use port
    }
    return false;
}

}  // namespace mc
