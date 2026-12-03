// Nether dimension plumbing: dimension swap, portal frame detection, portal ignition and travel.
// Terrain itself lives in world/gen/NetherGenerator.cpp; this file only owns the player-facing rules.
#include "client/Game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <thread>

#include "core/MathHelper.hpp"
#include "world/BlockBehaviour.hpp"

namespace mc::client {

namespace {

bool isPortalBlock(BlockId s) { return stateDesc(s).name == "nether_portal"; }
bool isAirBlock(BlockId s) { return s == BlockId::Air || stateDesc(s).name == "cave_air"; }

}  // namespace

void Game::capturePlayerState(DimensionPlayerState& out) const {
    out.x = player_.x; out.y = player_.y; out.z = player_.z;
    out.vx = player_.vx; out.vy = player_.vy; out.vz = player_.vz;
    out.yaw = player_.yaw; out.pitch = player_.pitch;
    out.onGround = player_.onGround; out.flying = player_.flying;
    out.sprinting = player_.sprinting; out.sneaking = player_.sneaking;
}

void Game::applyPlayerState(const DimensionPlayerState& in) {
    player_.x = in.x; player_.y = in.y; player_.z = in.z;
    player_.vx = in.vx; player_.vy = in.vy; player_.vz = in.vz;
    player_.prevX = in.x; player_.prevY = in.y; player_.prevZ = in.z;
    player_.yaw = in.yaw; player_.pitch = in.pitch;
    player_.onGround = in.onGround; player_.flying = in.flying;
    player_.sprinting = in.sprinting; player_.sneaking = in.sneaking;
}

World* Game::worldFor(Dimension d, bool create) {
    const int i = static_cast<int>(d);
    if (!dimensionWorlds_[i] && create) dimensionWorlds_[i] = std::make_unique<World>(cfg_.seed, d);
    return dimensionWorlds_[i].get();
}

void Game::buildEndSpawnPlatform() {
    World* w = worldFor(Dimension::End, true);
    w->ensureArea((100 - 2) >> 4, (0 - 2) >> 4, (100 + 2) >> 4, (0 + 2) >> 4);
    const BlockId obsidian = blockState("obsidian");
    for (int dx = -2; dx <= 2; ++dx) {
        for (int dz = -2; dz <= 2; ++dz) {
            w->setBlock(100 + dx, 49, dz, obsidian);  // vanilla obsidian landing platform, y=50 arrival
            for (int y = 50; y <= 53; ++y) w->setBlock(100 + dx, y, dz, BlockId::Air);
        }
    }
}

void Game::switchDimension(Dimension target) {
    if (target == dimension_) return;
    syncDragonFight();
    dimensionInitialized_[static_cast<int>(dimension_)] = true;
    capturePlayerState(dimensionPlayers_[static_cast<int>(dimension_)]);

    world_ = worldFor(target, true);
    dimension_ = target;

    entities_.clear();  // entity lists are per-world in vanilla; ours are not saved for the inactive dimension
    mobs_.clear();
    drops_.clear();
    arrows_.clear();
    renderer_.reset();
    const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4);
    renderer_ = std::make_unique<WorldRenderer>(*world_, atlas_->texture(), threads);
    if (playerProxy_) playerProxy_->world = world_;

    const int di = static_cast<int>(target);
    if (dimensionInitialized_[di]) {
        applyPlayerState(dimensionPlayers_[di]);
    } else if (target == Dimension::End) {
        buildEndSpawnPlatform();
        DimensionPlayerState st;
        st.x = 100.5; st.y = 50.0; st.z = 0.5;
        st.yaw = 90.0f;  // overworld arrival faces the central island (-X)
        st.pitch = 0.0f;
        st.onGround = true;
        applyPlayerState(st);
    } else {
        // First visit: arrive at the matching portal, or make one near the scaled coordinates.
        const int cx = static_cast<int>(std::floor(player_.x)) >> 4;
        const int cz = static_cast<int>(std::floor(player_.z)) >> 4;
        world_->ensureArea(cx - 1, cz - 1, cx + 1, cz + 1);
        BlockPos portal{};
        if (findPortal(*world_, static_cast<int>(std::floor(player_.x)), static_cast<int>(std::floor(player_.z)), portal)) {
            DimensionPlayerState st;
            st.x = portal.x + 0.5; st.y = portal.y + 1.0; st.z = portal.z + 0.5;
            st.yaw = player_.yaw; st.pitch = player_.pitch;
            applyPlayerState(st);
        } else {
            const int y = target == Dimension::Nether ? 40 : 70;
            portal = ensurePortal(*world_, static_cast<int>(std::floor(player_.x)), y, static_cast<int>(std::floor(player_.z)), true);
            DimensionPlayerState st;
            st.x = portal.x + 0.5; st.y = portal.y + 1.0; st.z = portal.z + 0.5;
            st.yaw = target == Dimension::Nether ? 0.0f : 180.0f;
            applyPlayerState(st);
        }
        if (target == Dimension::Nether) { netherPortal_ = portal; netherPortalValid_ = true; }
        else { overworldPortal_ = portal; overworldPortalValid_ = true; }
    }
    dimensionInitialized_[di] = true;
    if (target == Dimension::End) ensureDragonFight();
    if (cfg_.fly) player_.flying = true;

    // Dev screenshot scene (--test-nether): a lit slice of the Nether around the arrival portal. The generator
    // itself is checked by selftest; this only gives the camera a readable foreground.
    if (cfg_.testNether && target == Dimension::Nether) {
        const int bx = math::floorInt(player_.x), by = math::floorInt(player_.y), bz = math::floorInt(player_.z);
        const BlockId netherrack = blockState("netherrack"), lava = BlockId::Lava, glow = blockState("glowstone");
        const BlockId fire = blockState("fire");
        for (int dx = -14; dx <= 14; ++dx)
            for (int dz = -3; dz <= 30; ++dz)
                for (int dy = -1; dy <= 12; ++dy)
                    if (!(dz >= -1 && dz <= 2 && std::abs(dx) <= 3)) world_->setBlock(bx + dx, by + dy, bz + dz, BlockId::Air);
        for (int dx = -14; dx <= 14; ++dx)
            for (int dz = -3; dz <= 30; ++dz) {
                world_->setBlock(bx + dx, by - 1, bz + dz, netherrack);
                world_->setBlock(bx + dx, by + 12, bz + dz, netherrack);
            }
        for (int dz = -3; dz <= 30; ++dz) {
            for (int dy = -1; dy <= 12; ++dy) {
                world_->setBlock(bx - 14, by + dy, bz + dz, netherrack);
                world_->setBlock(bx + 14, by + dy, bz + dz, netherrack);
            }
        }
        for (int dx = -14; dx <= 14; ++dx)
            for (int dy = -1; dy <= 12; ++dy) world_->setBlock(bx + dx, by + dy, bz + 30, netherrack);
        for (int dx = -7; dx <= 7; ++dx)
            for (int dz = 9; dz <= 24; ++dz) {
                world_->setBlock(bx + dx, by - 1, bz + dz, lava);
                world_->setBlock(bx + dx, by - 2, bz + dz, lava);
            }
        for (int dx = -13; dx <= 13; dx += 4)
            for (int dz = -2; dz <= 29; dz += 6)
                for (int dy = 10; dy <= 11; ++dy)
                    if ((dx + dz) % 3 != 0) world_->setBlock(bx + dx, by + dy, bz + dz, glow);
        for (int dz = 4; dz <= 27; dz += 7) {
            world_->setBlock(bx - 9, by, bz + dz, fire);
            world_->setBlock(bx + 9, by, bz + dz, fire);
        }
        player_.yaw = 0.0f;
        player_.pitch = -8.0f;
        player_.flying = false;
    }

    portalTicks_ = 0;
    portalCooldown_ = 80;
    dimensionSwitched_ = true;
    fallDistance_ = 0;  // Entity.changeDimension resets fall distance
    targetEntity_ = -1;
    sky_.nether = target == Dimension::Nether;
    sky_.end = target == Dimension::End;

    const int pcx = math::floorInt(player_.x) >> 4, pcz = math::floorInt(player_.z) >> 4;
    world_->ensureArea(pcx - 1, pcz - 1, pcx + 1, pcz + 1);
}

bool Game::findPortal(World& w, int originX, int originZ, BlockPos& out) const {
    const int radius = w.dimension() == Dimension::Nether ? 24 : 160;
    const int minCx = (originX - radius) >> 4, maxCx = (originX + radius) >> 4;
    const int minCz = (originZ - radius) >> 4, maxCz = (originZ + radius) >> 4;
    w.ensureArea(minCx, minCz, maxCx, maxCz);
    long long best = -1;
    for (int x = originX - radius; x <= originX + radius; ++x) {
        for (int z = originZ - radius; z <= originZ + radius; ++z) {
            for (int y = 1; y < 127; ++y) {
                if (!isPortalBlock(w.getBlock(x, y, z))) continue;
                const long long dx = x - originX, dz = z - originZ;
                const long long d = dx * dx + dz * dz;
                if (best < 0 || d < best) { best = d; out = {x, y, z}; }
            }
        }
    }
    return best >= 0;
}

BlockPos Game::ensurePortal(World& w, int x, int y, int z, bool axisX) {
    // Find a floor and clear a 5x7x4 pocket; the Nether is mostly solid so this also carves a landing shelf.
    int ground = std::min(126, std::max(4, y));
    while (ground > 2 && !blockInfo(w.getBlock(x, ground, z)).collidable) --ground;
    int baseY = blockInfo(w.getBlock(x, ground, z)).collidable ? ground + 1 : std::max(4, y);
    const bool nether = w.dimension() == Dimension::Nether;
    if (nether && baseY < 34) baseY = 34;  // never plant an arrival portal in the lava sea
    const BlockId obsidian = blockState("obsidian");
    const BlockId netherrack = blockState("netherrack");
    // A safe shelf: when the chosen floor is lava/air, build a platform under the frame.
    const BlockId floorState = w.getBlock(x, baseY - 1, z);
    if (!blockInfo(floorState).collidable || stateDesc(floorState).name == "lava") {
        for (int dx = -3; dx <= 3; ++dx)
            for (int dz = -3; dz <= 3; ++dz) w.setBlock(x + dx, baseY - 1, z + dz, netherrack);
    }
    const BlockId portal = blockState("nether_portal");
    auto set = [&](int px, int py, int pz, BlockId s) { if (py >= 1 && py <= 126) w.setBlock(px, py, pz, s); };

    if (axisX) {
        for (int dx = -2; dx <= 3; ++dx)
            for (int dz = -2; dz <= 2; ++dz)
                for (int dy = 0; dy <= 4; ++dy) set(x + dx, baseY + dy, z + dz, BlockId::Air);
        for (int dx = -1; dx <= 2; ++dx) {
            set(x + dx, baseY - 1, z, obsidian);
            set(x + dx, baseY + 3, z, obsidian);
        }
        for (int dy = -1; dy <= 3; ++dy) {
            set(x - 1, baseY + dy, z, obsidian);
            set(x + 2, baseY + dy, z, obsidian);
        }
        for (int dx = 0; dx <= 1; ++dx)
            for (int dy = 0; dy <= 2; ++dy) set(x + dx, baseY + dy, z, withProperty(portal, "axis", "x"));
    } else {
        for (int dz = -2; dz <= 3; ++dz)
            for (int dx = -2; dx <= 2; ++dx)
                for (int dy = 0; dy <= 4; ++dy) set(x + dx, baseY + dy, z + dz, BlockId::Air);
        for (int dz = -1; dz <= 2; ++dz) {
            set(x, baseY - 1, z + dz, obsidian);
            set(x, baseY + 3, z + dz, obsidian);
        }
        for (int dy = -1; dy <= 3; ++dy) {
            set(x, baseY + dy, z - 1, obsidian);
            set(x, baseY + dy, z + 2, obsidian);
        }
        for (int dz = 0; dz <= 1; ++dz)
            for (int dy = 0; dy <= 2; ++dy) set(x, baseY + dy, z + dz, withProperty(portal, "axis", "z"));
    }
    return {x, baseY, z};
}

bool Game::lightPortal(BlockPos clicked) {
    const BlockId obsidian = blockState("obsidian");
    const BlockId portal = blockState("nether_portal");
    auto set = [&](int x, int y, int z, BlockId s) { if (y >= 1 && y < kChunkHeight) world_->setBlock(x, y, z, s); };
    auto valid = [&](bool axisX, int bx, int by, int bz) {
        auto solidFrame = [&](int x, int y, int z) {
            const BlockId s = world_->getBlock(x, y, z);
            return s == obsidian || s == BlockId::Bedrock || stateDesc(s).name == "crying_obsidian";
        };
        auto freeInside = [&](int x, int y, int z) {
            const BlockId s = world_->getBlock(x, y, z);
            return isAirBlock(s) || isPortalBlock(s);
        };
        if (axisX) {
            for (int dx = -1; dx <= 2; ++dx) {
                if (!solidFrame(bx + dx, by - 1, bz) || !solidFrame(bx + dx, by + 3, bz)) return false;
            }
            for (int dy = -1; dy <= 3; ++dy) {
                if (!solidFrame(bx - 1, by + dy, bz) || !solidFrame(bx + 2, by + dy, bz)) return false;
            }
            for (int dx = 0; dx <= 1; ++dx)
                for (int dy = 0; dy <= 2; ++dy) if (!freeInside(bx + dx, by + dy, bz)) return false;
        } else {
            for (int dz = -1; dz <= 2; ++dz) {
                if (!solidFrame(bx, by - 1, bz + dz) || !solidFrame(bx, by + 3, bz + dz)) return false;
            }
            for (int dy = -1; dy <= 3; ++dy) {
                if (!solidFrame(bx, by + dy, bz - 1) || !solidFrame(bx, by + dy, bz + 2)) return false;
            }
            for (int dz = 0; dz <= 1; ++dz)
                for (int dy = 0; dy <= 2; ++dy) if (!freeInside(bx, by + dy, bz + dz)) return false;
        }
        return true;
    };
    for (int axis = 0; axis < 2; ++axis) {
        const bool axisX = axis == 0;
        for (int dy = -2; dy <= 2; ++dy) {
            const int by = clicked.y + dy;
            if (axisX) {
                for (int dx = -2; dx <= 2; ++dx) {
                    const int bx = clicked.x + dx, bz = clicked.z;
                    if (!valid(true, bx, by, bz)) continue;
                    for (int ix = 0; ix <= 1; ++ix)
                        for (int iy = 0; iy <= 2; ++iy) set(bx + ix, by + iy, bz, withProperty(portal, "axis", "x"));
                    return true;
                }
            } else {
                for (int dz = -2; dz <= 2; ++dz) {
                    const int bx = clicked.x, bz = clicked.z + dz;
                    if (!valid(false, bx, by, bz)) continue;
                    for (int iz = 0; iz <= 1; ++iz)
                        for (int iy = 0; iy <= 2; ++iy) set(bx, by + iy, bz + iz, withProperty(portal, "axis", "z"));
                    return true;
                }
            }
        }
    }
    return false;
}

bool Game::activateEndPortal(BlockPos clicked) {
    // EndPortalFrameBlock.getOrCreatePortalShape: 5x5 aisle, 12 eyed frames around a 3x3 hole.
    auto frameAt = [&](int x, int y, int z) -> BlockId {
        const BlockId s = world_->getBlock(x, y, z);
        return stateDesc(s).name == "end_portal_frame" ? s : BlockId::Air;
    };
    auto eyed = [&](BlockId s) { return propertyOf(s, "eye") == "true"; };
    auto facing = [&](BlockId s) { return propertyOf(s, "facing"); };
    for (int cz = clicked.z - 2; cz <= clicked.z + 2; ++cz) {
        for (int cx = clicked.x - 2; cx <= clicked.x + 2; ++cx) {
            const int y = clicked.y;
            bool ok = true;
            for (int dx = -2; dx <= 2 && ok; ++dx) {
                for (int dz = -2; dz <= 2 && ok; ++dz) {
                    const bool perimeter = std::abs(dx) == 2 || std::abs(dz) == 2;
                    if (!perimeter) {
                        if (stateDesc(world_->getBlock(cx + dx, y, cz + dz)).name == "end_portal") return false;  // already lit
                        continue;
                    }
                    if (std::abs(dx) == 2 && std::abs(dz) == 2) continue;  // corners are never frames
                    const BlockId f = frameAt(cx + dx, y, cz + dz);
                    const char* want = nullptr;
                    if (dz == -2) want = "south";
                    else if (dz == 2) want = "north";
                    else if (dx == -2) want = "west";
                    else want = "east";
                    if (f == BlockId::Air || !eyed(f) || facing(f) != want) { ok = false; break; }
                }
            }
            if (!ok) continue;
            const BlockId portal = blockState("end_portal");
            for (int dx = -1; dx <= 1; ++dx)
                for (int dz = -1; dz <= 1; ++dz) world_->setBlock(cx + dx, y, cz + dz, portal);
            return true;
        }
    }
    return false;
}

void Game::tickPortal() {
    if (portalCooldown_ > 0) --portalCooldown_;
    if (dimension_ == Dimension::End && portalCooldown_ == 0 && travelEndGateway()) return;
    const int x = math::floorInt(player_.x);
    const int z = math::floorInt(player_.z);
    const int y = math::floorInt(player_.y + 0.1);
    const BlockId feet = world_->getBlock(x, y, z);
    const BlockId head = world_->getBlock(x, math::floorInt(player_.y + 1.2), z);
    const bool netherPortal = isPortalBlock(feet) || isPortalBlock(head);
    const bool endPortal = stateDesc(feet).name == "end_portal" || stateDesc(head).name == "end_portal";
    if ((!netherPortal && !endPortal) || portalCooldown_ > 0) {
        if (!netherPortal && !endPortal) portalTicks_ = 0;
        return;
    }
    ++portalTicks_;

    if (endPortal) {
        if (portalTicks_ < 1) return;
        if (dimension_ == Dimension::End) {
            switchDimension(Dimension::Overworld);
            World* ow = worldFor(Dimension::Overworld, true);
            ow->ensureArea(spawnPos_.x >> 4, spawnPos_.z >> 4, spawnPos_.x >> 4, spawnPos_.z >> 4);
            player_.x = spawnPos_.x + 0.5;
            player_.y = spawnPos_.y > 0 ? spawnPos_.y + 0.0 : ow->surfaceHeight(spawnPos_.x, spawnPos_.z) + 1.0;
            player_.z = spawnPos_.z + 0.5;
            player_.prevX = player_.x; player_.prevY = player_.y; player_.prevZ = player_.z;
            player_.vx = player_.vy = player_.vz = 0;
        } else if (dimension_ == Dimension::Overworld) {
            switchDimension(Dimension::End);  // first visit builds the obsidian platform; later visits keep the state
            buildEndSpawnPlatform();
            player_.x = 100.5; player_.y = 50.0; player_.z = 0.5;
            player_.prevX = player_.x; player_.prevY = player_.y; player_.prevZ = player_.z;
            player_.vx = player_.vy = player_.vz = 0;
            player_.yaw = 90.0f;
            player_.pitch = 0.0f;
        } else {
            return;  // no end portals in the Nether
        }
        portalTicks_ = 0;
        portalCooldown_ = 80;
        fallDistance_ = 0;
        return;
    }

    if (portalTicks_ < (creative_ ? 1 : 80)) return;

    // Nether coordinates scale by 8: x/z / 8 going in, * 8 coming back.
    const Dimension target = dimension_ == Dimension::Overworld ? Dimension::Nether : Dimension::Overworld;
    const double scale = dimension_ == Dimension::Overworld ? 1.0 / 8.0 : 8.0;
    const int tx = static_cast<int>(std::floor(player_.x * scale));
    const int tz = static_cast<int>(std::floor(player_.z * scale));
    const int ty = static_cast<int>(std::floor(player_.y));
    World* destWorldPtr = worldFor(target, true);
    BlockPos dest{};
    if (!findPortal(*destWorldPtr, tx, tz, dest))
        dest = ensurePortal(*destWorldPtr, tx, std::clamp(ty, 8, target == Dimension::Nether ? 120 : 200), tz, true);

    switchDimension(target);
    player_.x = dest.x + 0.5; player_.y = dest.y + 1.0; player_.z = dest.z + 0.5;
    player_.prevX = player_.x; player_.prevY = player_.y; player_.prevZ = player_.z;
    player_.vx = player_.vy = player_.vz = 0;
    portalTicks_ = 0;
    portalCooldown_ = 80;
    fallDistance_ = 0;
    if (cfg_.testTravel && target == Dimension::Nether) paused_ = true;  // QA: hold on the arrival view
    if (target == Dimension::Nether) { netherPortal_ = dest; netherPortalValid_ = true; }
    else { overworldPortal_ = dest; overworldPortalValid_ = true; }
}

void Game::buildDevEndPortal() {
    // QA: a complete 5x5 eyed end frame around a 3x3 hole, lit through activateEndPortal, with the player
    // standing in it so the portal tick proves the Overworld -> End route (and the platform arrival).
    const int cx = math::floorInt(player_.x) + 3;
    const int cz = math::floorInt(player_.z);
    const int cy = math::floorInt(player_.y);
    world_->ensureArea((cx >> 4) - 1, (cz >> 4) - 1, (cx >> 4) + 1, (cz >> 4) + 1);
    for (int dx = -3; dx <= 3; ++dx)
        for (int dz = -3; dz <= 3; ++dz) {
            world_->setBlock(cx + dx, cy - 1, cz + dz, blockState("end_stone"));
            for (int dy = 0; dy <= 3; ++dy) world_->setBlock(cx + dx, cy + dy, cz + dz, BlockId::Air);
        }
    const BlockId frame = blockState("end_portal_frame");
    auto put = [&](int dx, int dz, const char* facingName) {
        world_->setBlock(cx + dx, cy, cz + dz, withProperty(withProperty(frame, "facing", facingName), "eye", "false"));
    };
    for (int dx = -1; dx <= 1; ++dx) { put(dx, -2, "south"); put(dx, 2, "north"); }
    for (int dz = -1; dz <= 1; ++dz) { put(-2, dz, "west"); put(2, dz, "east"); }
    // Simulate the player filling all twelve frames with eyes, then the completion check.
    for (int dx = -2; dx <= 2; ++dx)
        for (int dz = -2; dz <= 2; ++dz)
            if ((std::abs(dx) == 2) != (std::abs(dz) == 2)) {
                const BlockId f = world_->getBlock(cx + dx, cy, cz + dz);
                world_->setBlock(cx + dx, cy, cz + dz, withProperty(f, "eye", "true"));
            }
    activateEndPortal({cx - 2, cy, cz});
    player_.teleport(cx + 0.5, cy + 0.0, cz + 0.5);
    player_.prevX = cx + 0.5; player_.prevY = cy + 0.0; player_.prevZ = cz + 0.5;
    portalCooldown_ = 0;
    portalTicks_ = 0;
}

bool Game::buildDevPortal() {
    if (!world_) return false;
    const double yr = player_.yaw * math::kDegToRad;
    const double fx = -std::sin(yr), fz = std::cos(yr);
    const bool axisX = std::fabs(fx) < std::fabs(fz);
    const BlockPos centre = ensurePortal(*world_, math::floorInt(player_.x + fx * 5.0), math::floorInt(player_.y) + 1,
                                         math::floorInt(player_.z + fz * 5.0), axisX);
    if (dimension_ == Dimension::Nether) { netherPortal_ = centre; netherPortalValid_ = true; }
    else { overworldPortal_ = centre; overworldPortalValid_ = true; }
    return true;
}

}  // namespace mc::client
