// Mobs in the Game: world-gen spawning per new chunk, ticking, crosshair picking, attacks, shearing / milking,
// death loot and drawing.
#include <algorithm>
#include <array>
#include <cmath>
#include <set>

#include "client/Game.hpp"
#include "client/Sound.hpp"
#include "client/Particles.hpp"
#include "entity/GenericMobEntity.hpp"
#include "client/MobRenderer.hpp"
#include "world/BlockBehaviour.hpp"
#include "core/MathHelper.hpp"

namespace mc::client {

using entity::AxisAlignedBB;
using entity::DamageSource;
using entity::Entity;

namespace {
constexpr size_t kMaxMobs = 400;
}

void Game::tickMobs() {
    if (dimension_ == Dimension::End) {
        tickEntities();
        tickArrows();
        syncDragonFight();  // arrows can change fight health after the entity tick
        return;
    }
    tickSpawners();
    if (world_->dimension() != Dimension::Overworld) {  // the Nether: its own spawn tables, no per-chunk worldgen spawning
        JavaRandom& rn = world_->random();
        int netherMonsters = 0;
        for (const auto& up : entities_) {
            if (!up || up->removed) continue;
            const auto* gm = dynamic_cast<const entity::GenericMobEntity*>(up.get());
            const std::string n = up->getType().name;
            if (n == "zombie_pigman" || n == "ghast" || n == "blaze" || n == "magma_cube" || (gm && entity::isMonster(gm->mobType()))) ++netherMonsters;
        }
        if (mobs_.size() + entities_.size() < kMaxMobs) {
            const size_t before = mobs_.size();
            entity::spawnNetherMonsters(*world_, math::floorInt(player_.x) >> 4, math::floorInt(player_.z) >> 4, player_.x, player_.z, rn, mobs_, netherMonsters);
            convertMobs(before);
        }
        for (entity::Mob& m : mobs_) {  // same despawn rules as the overworld
            if (!entity::isMonster(m.type) || m.dead()) continue;
            const double d2 = (m.x - player_.x) * (m.x - player_.x) + (m.y - player_.y) * (m.y - player_.y) + (m.z - player_.z) * (m.z - player_.z);
            if (d2 > 128.0 * 128.0) m.deathTime = 21;
            else if (d2 > 32.0 * 32.0 && m.idle > 600 && rn.nextInt(800) == 0) m.deathTime = 21;
        }
        for (entity::Mob& m : mobs_) {
            if (!world_->getChunk(math::floorInt(m.x) >> 4, math::floorInt(m.z) >> 4)) continue;
            entity::MobEvents ev;
            ev.playerTargetable = !creative_ && !dead_;
            entity::tickMob(m, *world_, rn, player_.x, player_.y + player_.eyeHeight(), player_.z, ev);
            for (const ItemStack& st : ev.drops) spawnDrop(st, m.x, m.y + 0.3, m.z, 0, 0.2, 0);
            if (ev.playerDamage > 0) { hurt(ev.playerDamage); knockbackPlayer(m.x, m.z, 0.4); }
            if (m.deathTime == 20 && m.health <= 0) {
                for (const ItemStack& st : lootDrops("entities/" + std::string(entity::mobInfo(m.type).name), BlockId::Air, kNoItem, true, rn))
                    spawnDrop(st, m.x, m.y + 0.5, m.z, rn.nextDouble() * 0.2 - 0.1, 0.2, rn.nextDouble() * 0.2 - 0.1);
            }
        }
        tickEntities();
        tickArrows();
        mobs_.erase(std::remove_if(mobs_.begin(), mobs_.end(), [](const entity::Mob& m) { return m.deathTime >= 20; }), mobs_.end());
        if (targetMob_ >= static_cast<int>(mobs_.size())) targetMob_ = -1;
        return;
    }
    // WorldEntitySpawner.performWorldGenSpawning for chunks generated since the last check
    if (time_ % 20 == 0) {
        for (const auto& [cp, chunk] : world_->chunks()) {
            if (chunk->status != Chunk::Status::Decorated) continue;
            const int64_t key = (static_cast<int64_t>(cp.x) << 32) ^ static_cast<uint32_t>(cp.z);
            if (!mobChunks_.insert(key).second || mobs_.size() + entities_.size() >= kMaxMobs) continue;
            JavaRandom r(cfg_.seed ^ (cp.x * 341873128712LL + cp.z * 132897987541LL));
            const size_t before = mobs_.size();
            entity::spawnChunkMobs(*world_, cp.x, cp.z, r, mobs_);
            convertMobs(before);
        }
    }
    JavaRandom& r = world_->random();
    int waterCount = 0, batCount = 0, monsterCount = 0;
    for (const auto& up : entities_) {
        if (!up || up->removed) continue;
        const auto* gm = dynamic_cast<const entity::GenericMobEntity*>(up.get());
        if (!gm) continue;
        if (entity::isWaterMob(gm->mobType())) ++waterCount;
        if (gm->mobType() == entity::MobType::Bat) ++batCount;
        if (entity::isMonster(gm->mobType())) ++monsterCount;
    }
    if (mobs_.size() + entities_.size() < kMaxMobs)
        { const size_t before = mobs_.size();
          entity::spawnNaturalMobs(*world_, math::floorInt(player_.x) >> 4, math::floorInt(player_.z) >> 4, r, mobs_, waterCount, batCount);
          convertMobs(before); }
    for (entity::Mob& m : mobs_)  // water creatures and bats despawn far from the player
        if ((entity::isWaterMob(m.type) || m.type == entity::MobType::Bat) &&
            (m.x - player_.x) * (m.x - player_.x) + (m.z - player_.z) * (m.z - player_.z) > 128.0 * 128.0) m.deathTime = 21;
    if (!dead_ && mobs_.size() + entities_.size() < kMaxMobs) {
        const size_t before = mobs_.size();
        entity::spawnMonsters(*world_, math::floorInt(player_.x) >> 4, math::floorInt(player_.z) >> 4, player_.x, player_.z, r, mobs_, monsterCount);
        convertMobs(before);  // the position / pack logic stays in Mob.cpp; the mobs themselves are ported entities
    }
    for (entity::Mob& m : mobs_) {  // MobEntity.checkDespawn: gone beyond 128 blocks, a 1 in 800 chance per tick beyond 32 once idle
        if (!entity::isMonster(m.type) || m.dead()) continue;
        const double d2 = (m.x - player_.x) * (m.x - player_.x) + (m.y - player_.y) * (m.y - player_.y) + (m.z - player_.z) * (m.z - player_.z);
        if (d2 > 128.0 * 128.0) m.deathTime = 21;
        else if (d2 > 32.0 * 32.0 && m.idle > 600 && r.nextInt(800) == 0) m.deathTime = 21;
    }
    for (entity::Mob& m : mobs_) {
        if (!world_->getChunk(math::floorInt(m.x) >> 4, math::floorInt(m.z) >> 4)) continue;  // frozen while unloaded
        entity::MobEvents ev;
        ev.playerTargetable = !creative_ && !dead_;  // monsters only hunt a living survival player
        entity::tickMob(m, *world_, r, player_.x, player_.y + player_.eyeHeight(), player_.z, ev);
        for (const ItemStack& s : ev.drops) spawnDrop(s, m.x, m.y + 0.3, m.z, 0, 0.2, 0);
        if (ev.playerDamage > 0) {  // MeleeAttackGoal: damage and knockback (0.4 for a plain attack)
            hurt(ev.playerDamage);
            knockbackPlayer(m.x, m.z, 0.4);
        }
        for (const entity::MobEvents::Arrow& a : ev.arrows) {
            Arrow ar{a.x, a.y, a.z, a.x, a.y, a.z, a.vx, a.vy, a.vz};
            const double hd = std::sqrt(a.vx * a.vx + a.vz * a.vz);
            ar.yaw = static_cast<float>(std::atan2(a.vx, a.vz) * 180.0 / math::kPi);
            ar.pitch = static_cast<float>(std::atan2(a.vy, hd) * 180.0 / math::kPi);
            arrows_.push_back(ar);
        }
        if (ev.explode) explode(m.x, m.y + entity::mobInfo(m.type).height / 2, m.z, 3.0f);  // CreeperEntity.explode: power 3
        if (m.deathTime == 20 && m.health <= 0) {  // LivingEntity.onDeathUpdate: loot, then gone
            const std::string table = m.type == entity::MobType::Sheep && !m.sheared ? "entities/sheep/" + m.color
                                                                                       : std::string("entities/") + entity::mobInfo(m.type).name;
            for (const ItemStack& s : lootDrops(table, BlockId::Air, kNoItem, true, r))
                spawnDrop(s, m.x, m.y + 0.5, m.z, r.nextDouble() * 0.2 - 0.1, 0.2, r.nextDouble() * 0.2 - 0.1);
        }
    }
    tickEntities();
    tickArrows();
    mobs_.erase(std::remove_if(mobs_.begin(), mobs_.end(), [](const entity::Mob& m) { return m.deathTime >= 20; }), mobs_.end());
    if (targetMob_ >= static_cast<int>(mobs_.size())) targetMob_ = -1;
}

// MonsterSpawnerLogic.tick: one mob of the stored type every 20-80 ticks, four attempts of up to six nearby
// same-kind mobs within 9.5 blocks; idle (delay reset) while no player is within 16 blocks.
void Game::tickSpawners() {
    if (!world_) return;
    JavaRandom& r = world_->random();
    std::vector<std::pair<BlockPos, Container>> active;
    for (const auto& [key, entry] : world_->containers())
        if (!entry.second.spawnType.empty()) active.push_back(entry);
    for (auto& [pos, c] : active) {
        const double dx = pos.x + 0.5 - player_.x, dz = pos.z + 0.5 - player_.z, dy = pos.y - player_.y;
        if (dx * dx + dy * dy + dz * dz > 16.0 * 16.0) { c.spawnDelay = 20; world_->setContainer(pos, c); continue; }  // checkFriendlyMobs
        if (c.spawnDelay > 0) { --c.spawnDelay; world_->setContainer(pos, c); continue; }
        entity::MobType type;
        if (!mobTypeByName(c.spawnType, type)) { c.spawnType.clear(); world_->setContainer(pos, c); continue; }
        const entity::MobInfo& info = entity::mobInfo(type);
        int spawned = 0;
        for (int attempt = 0; attempt < 4; ++attempt) {
            int nearby = 0;
            const double bx = pos.x + 0.5, by = pos.y + 0.5, bz = pos.z + 0.5;
            for (const auto& up : entities_) {
                if (!up || up->removed) continue;
                if (std::string(up->getType().name) != c.spawnType) continue;
                const double d2 = (up->posX - bx) * (up->posX - bx) + (up->posY - by) * (up->posY - by) + (up->posZ - bz) * (up->posZ - bz);
                if (d2 < 9.5 * 9.5) ++nearby;
            }
            if (nearby >= 6) break;  // maxNearbyEntities
            const double sx = pos.x + 0.5 + r.nextDouble() * 4.0 - r.nextDouble() * 4.0;
            const double sy = pos.y + r.nextDouble() * 3.0 - r.nextDouble() * 3.0;
            const double sz = pos.z + 0.5 + r.nextDouble() * 4.0 - r.nextDouble() * 4.0;
            const entity::AxisAlignedBB box(sx, sy, sz, sx + info.width, sy + info.height, sz + info.width);
            if (!entity::Entity::entitiesWithinBox(box.grow(0.2)).empty()) continue;  // entity.notColliding
            if (spawnHostile(type, sx, sy, sz, r.nextFloat() * 360.0f)) ++spawned;
        }
        c.spawnDelay = 20 + r.nextInt(61);  // minSpawnDelay 20, maxSpawnDelay 80
        world_->setContainer(pos, c);
    }
}

// LivingEntity.knockBack: halve the old motion, push away from the attacker
void Game::knockbackPlayer(double fromX, double fromZ, double strength) {
    if (creative_ || dead_) return;
    double dx = player_.x - fromX, dz = player_.z - fromZ;
    const double l = std::sqrt(dx * dx + dz * dz);
    if (l < 1e-4) return;
    dx /= l; dz /= l;
    player_.vx = player_.vx / 2 + dx * strength;
    player_.vz = player_.vz / 2 + dz * strength;
    if (player_.onGround) player_.vy = std::min(0.4, player_.vy / 2 + strength);
}

// ArrowEntity.tick: gravity 0.05, drag 0.99 (0.6 in water); sticks into blocks, hurts the player for ceil(speed * 2)
void Game::tickArrows() {
    for (Arrow& a : arrows_) {
        ++a.age;
        a.prevX = a.x; a.prevY = a.y; a.prevZ = a.z;
        if (a.inGround) {
            if (!blockInfo(world_->getBlock(math::floorInt(a.x), math::floorInt(a.y), math::floorInt(a.z))).collidable) a.inGround = false;  // block mined away
            else continue;
        }
        const double speed = std::sqrt(a.vx * a.vx + a.vy * a.vy + a.vz * a.vz);
        // swept test against blocks, in small steps along the segment
        const int steps = std::max(1, static_cast<int>(std::ceil(speed / 0.25)));
        bool stuck = false;
        for (int i = 1; i <= steps && !stuck; ++i) {
            const double t = static_cast<double>(i) / steps;
            const double sx = a.prevX + a.vx * t, sy = a.prevY + a.vy * t, sz = a.prevZ + a.vz * t;
            if (blockInfo(world_->getBlock(math::floorInt(sx), math::floorInt(sy), math::floorInt(sz))).collidable) {
                const double tb = static_cast<double>(i - 1) / steps;  // stop just before the block face
                a.x = a.prevX + a.vx * tb; a.y = a.prevY + a.vy * tb; a.z = a.prevZ + a.vz * tb;
                a.vx = a.vy = a.vz = 0;
                a.inGround = true;
                stuck = true;
            }
            if (!stuck && a.playerShot) {
                for (auto& entity : entities_) {
                    if (!entity->isAlive() || !entity->canBeCollidedWith() ||
                        !entity->getBoundingBox().grow(0.25).contains(sx, sy, sz)) continue;
                    auto source = DamageSource::causeArrowDamage(nullptr, playerProxy_.get());
                    entity->killedByPlayer = true;
                    entity->attackEntityFrom(*source, static_cast<float>(std::ceil(speed * 2)));
                    a.age = 100000;
                    stuck = true;
                    break;
                }
            }
            // player hit: the arrow's box (0.5 wide) against the player's
            if (!stuck && !a.playerShot && !creative_ && !dead_) {
                const double hw = (entity::Player::kWidth / 2) + 0.25;
                if (sx > player_.x - hw && sx < player_.x + hw && sz > player_.z - hw && sz < player_.z + hw && sy > player_.y - 0.25 &&
                    sy < player_.y + entity::Player::kHeight + 0.25) {
                    hurt(static_cast<float>(std::ceil(speed * 2.0)));
                    knockbackPlayer(a.prevX, a.prevZ, 0.1);
                    a.age = 100000;  // consumed
                    stuck = true;
                }
            }
        }
        if (stuck) continue;
        a.x += a.vx; a.y += a.vy; a.z += a.vz;
        const bool water = world_->getBlock(math::floorInt(a.x), math::floorInt(a.y), math::floorInt(a.z)) == BlockId::Water;
        const double drag = water ? 0.6 : 0.99;
        a.vx *= drag; a.vy *= drag; a.vz *= drag;
        a.vy -= 0.05;
        const double hd = std::sqrt(a.vx * a.vx + a.vz * a.vz);
        a.yaw = static_cast<float>(std::atan2(a.vx, a.vz) * 180.0 / math::kPi);
        a.pitch = static_cast<float>(std::atan2(a.vy, hd) * 180.0 / math::kPi);
    }
    // despawn after a minute stuck (1200 ticks), or when far away / out of the world
    arrows_.erase(std::remove_if(arrows_.begin(), arrows_.end(), [&](const Arrow& a) {
        return a.age > 1200 || a.y < -64 || (a.x - player_.x) * (a.x - player_.x) + (a.z - player_.z) * (a.z - player_.z) > 160.0 * 160.0;
    }), arrows_.end());
}

void Game::drawArrows(float alpha) {
    for (const Arrow& a : arrows_) {
        const double x = a.prevX + (a.x - a.prevX) * alpha, y = a.prevY + (a.y - a.prevY) * alpha, z = a.prevZ + (a.z - a.prevZ) * alpha;
        const int bx = math::floorInt(x), bz = math::floorInt(z), by = math::floorInt(y);
        const bool sky = by >= world_->surfaceHeight(bx, bz) - 1;
        drawArrow(x, y, z, a.yaw, a.pitch, sky ? 0.25f + 0.75f * sky_.daylight : 0.35f);
    }
}

// Explosion.doExplosionA / doExplosionB: 16x16x16 rays that lose strength to block resistance, then damage and knockback
void Game::explode(double x, double y, double z, float power) {
    JavaRandom& r = world_->random();
    std::set<std::array<int, 3>> hit;
    for (int j = 0; j < 16; ++j)
        for (int k = 0; k < 16; ++k)
            for (int l = 0; l < 16; ++l) {
                if (j != 0 && j != 15 && k != 0 && k != 15 && l != 0 && l != 15) continue;
                double dx = j / 15.0 * 2.0 - 1.0, dy = k / 15.0 * 2.0 - 1.0, dz = l / 15.0 * 2.0 - 1.0;
                const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
                dx /= len; dy /= len; dz /= len;
                float intensity = power * (0.7f + r.nextFloat() * 0.6f);
                double px = x, py = y, pz = z;
                for (; intensity > 0.0f; intensity -= 0.225f) {
                    const int bx = math::floorInt(px), by = math::floorInt(py), bz = math::floorInt(pz);
                    const BlockId id = world_->getBlock(bx, by, bz);
                    if (id != BlockId::Air) {
                        const BlockInfo& bi = blockInfo(id);
                        intensity -= (bi.resistance + 0.3f) * 0.3f;
                        if (intensity > 0.0f && by > 0) hit.insert({bx, by, bz});
                    }
                    px += dx * 0.3; py += dy * 0.3; pz += dz * 0.3;
                }
            }
    // entities within twice the power: damage (int)((i*i + i) / 2 * 7 * power * 2 + 1) scaled by exposure and distance
    const double radius = power * 2.0;
    auto exposure = [&](double ex0, double ey0, double ez0, double ex1, double ey1, double ez1) {
        // Explosion.getBlockDensity: a grid of sample points across the box, each tested for a clear line to the centre
        const double sx = 1.0 / ((ex1 - ex0) * 2.0 + 1.0), sy = 1.0 / ((ey1 - ey0) * 2.0 + 1.0), sz = 1.0 / ((ez1 - ez0) * 2.0 + 1.0);
        int clear = 0, total = 0;
        for (double fx = 0; fx <= 1.0; fx += sx)
            for (double fy = 0; fy <= 1.0; fy += sy)
                for (double fz = 0; fz <= 1.0; fz += sz) {
                    const double tx = ex0 + (ex1 - ex0) * fx, ty = ey0 + (ey1 - ey0) * fy, tz = ez0 + (ez1 - ez0) * fz;
                    const double ddx = x - tx, ddy = y - ty, ddz = z - tz, dl = std::sqrt(ddx * ddx + ddy * ddy + ddz * ddz);
                    bool blocked = false;
                    for (double t = 0.2; t < dl && !blocked; t += 0.4)
                        blocked = blockInfo(world_->getBlock(math::floorInt(tx + ddx / dl * t), math::floorInt(ty + ddy / dl * t), math::floorInt(tz + ddz / dl * t))).collidable;
                    clear += !blocked;
                    ++total;
                }
        return total ? static_cast<double>(clear) / total : 0.0;
    };
    auto impactAt = [&](double ex, double ey, double ez, double w, double h, double& ux, double& uy, double& uz, double& impact) {
        const double dist = std::sqrt((ex - x) * (ex - x) + (ey - y) * (ey - y) + (ez - z) * (ez - z)) / radius;
        if (dist > 1.0) return false;
        ux = ex - x; uy = ey + h * 0.5 - y; uz = ez - z;
        const double ul = std::sqrt(ux * ux + uy * uy + uz * uz);
        if (ul < 1e-6) return false;
        ux /= ul; uy /= ul; uz /= ul;
        impact = (1.0 - dist) * exposure(ex - w / 2, ey, ez - w / 2, ex + w / 2, ey + h, ez + w / 2);
        return true;
    };
    double ux, uy, uz, impact;
    if (!creative_ && !dead_ && impactAt(player_.x, player_.y, player_.z, entity::Player::kWidth, entity::Player::kHeight, ux, uy, uz, impact)) {
        hurt(static_cast<float>(static_cast<int>((impact * impact + impact) / 2.0 * 7.0 * radius + 1.0)));
        player_.vx += ux * impact; player_.vy += uy * impact; player_.vz += uz * impact;
    }
    for (entity::Mob& m : mobs_) {
        if (m.dead()) continue;
        const entity::MobInfo& info = entity::mobInfo(m.type);
        if (!impactAt(m.x, m.y, m.z, info.width, info.height, ux, uy, uz, impact)) continue;
        entity::hurtMob(m, static_cast<float>(static_cast<int>((impact * impact + impact) / 2.0 * 7.0 * radius + 1.0)), x, z, r);
        m.vx += ux * impact; m.vy += uy * impact; m.vz += uz * impact;
    }
    for (auto& up : entities_) {
        Entity& e = *up;
        if (e.removed || !e.canBeCollidedWith() || !e.isAlive()) continue;
        const AxisAlignedBB& bb = e.getBoundingBox();
        if (!impactAt(e.posX, e.posY, e.posZ, bb.getXSize(), bb.getYSize(), ux, uy, uz, impact)) continue;
        auto src = DamageSource::causeExplosionDamage(nullptr);
        e.attackEntityFrom(*src, static_cast<float>(static_cast<int>((impact * impact + impact) / 2.0 * 7.0 * radius + 1.0)));
        e.setMotion(e.getMotion().add(ux * impact, uy * impact, uz * impact));
    }
    // doExplosionB: destroyed blocks drop their loot with probability 1 / power
    for (const auto& b : hit) {
        const BlockPos pos{b[0], b[1], b[2]};
        const BlockId state = world_->getBlock(pos.x, pos.y, pos.z);
        if (state == BlockId::Air) continue;
        if (r.nextFloat() < 1.0f / power) dropBlockLoot(state, pos, kNoItem);
        dropContainer(pos);
        mc::breakBlock(*world_, pos);
    }
}

// EntityRayTraceResult: the nearest mob box the look ray hits before the targeted block
void Game::pickMob(double ex, double ey, double ez, const double look[3]) {
    targetMob_ = -1;
    targetEntity_ = -1;
    double best = target_.hit ? std::sqrt((target_.hx - ex) * (target_.hx - ex) + (target_.hy - ey) * (target_.hy - ey) + (target_.hz - ez) * (target_.hz - ez))
                              : (creative_ ? 5.0 : 3.0);
    best = std::min(best, creative_ ? 5.0 : 3.0);
    for (size_t i = 0; i < mobs_.size(); ++i) {
        const entity::Mob& m = mobs_[i];
        if (m.dead()) continue;
        const entity::MobInfo& info = entity::mobInfo(m.type);
        const double lo[3] = {m.x - info.width / 2, m.y, m.z - info.width / 2}, hi[3] = {m.x + info.width / 2, m.y + info.height, m.z + info.width / 2};
        const double o[3] = {ex, ey, ez};
        double t0 = 0, t1 = best;
        bool hit = true;
        for (int a = 0; a < 3 && hit; ++a) {
            if (std::fabs(look[a]) < 1e-9) { hit = o[a] >= lo[a] && o[a] <= hi[a]; continue; }
            double ta = (lo[a] - o[a]) / look[a], tb = (hi[a] - o[a]) / look[a];
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta);
            t1 = std::min(t1, tb);
            hit = t0 <= t1;
        }
        if (hit && t0 < best) { best = t0; targetMob_ = static_cast<int>(i); targetEntity_ = -1; }
    }
    for (size_t i = 0; i < entities_.size(); ++i) {  // ported entities (arrows are not attackable)
        const Entity& e = *entities_[i];
        if (e.removed || !e.canBeCollidedWith() || !e.isAlive()) continue;
        const AxisAlignedBB& bb = e.getBoundingBox();
        const double lo[3] = {bb.minX, bb.minY, bb.minZ}, hi[3] = {bb.maxX, bb.maxY, bb.maxZ};
        const double o[3] = {ex, ey, ez};
        double t0 = 0, t1 = best;
        bool hit = true;
        for (int a = 0; a < 3 && hit; ++a) {
            if (std::fabs(look[a]) < 1e-9) { hit = o[a] >= lo[a] && o[a] <= hi[a]; continue; }
            double ta = (lo[a] - o[a]) / look[a], tb = (hi[a] - o[a]) / look[a];
            if (ta > tb) std::swap(ta, tb);
            t0 = std::max(t0, ta);
            t1 = std::min(t1, tb);
            hit = t0 <= t1;
        }
        if (hit && t0 < best) { best = t0; targetEntity_ = static_cast<int>(i); targetMob_ = -1; }
    }
}

void Game::attackMob() {
    if (targetEntity_ >= 0 && targetEntity_ < static_cast<int>(entities_.size()) && playerProxy_) {
        Entity& e = *entities_[static_cast<size_t>(targetEntity_)];
        const float dmg = creative_ ? 1000.0f : entity::attackDamage(inv_[selected_].id);
        auto src = DamageSource::causePlayerDamage(playerProxy_.get());
        sound::play("hit", 0.8f, 0.9f + static_cast<float>(std::rand() % 10) / 50.0f);
        particles::crit(e.posX, e.posY + 1.0, e.posZ);
        e.killedByPlayer = true;
        if (e.attackEntityFrom(*src, dmg)) {
            food_.addExhaustion(0.1f);
            if (!creative_) damageItem(inv_[selected_], std::string(itemInfo(inv_[selected_].id).cls) == "SwordItem" ? 1 : 2);
        }
        return;
    }
    if (targetMob_ < 0) return;
    entity::Mob& m = mobs_[static_cast<size_t>(targetMob_)];
    const float dmg = creative_ ? 1000.0f : entity::attackDamage(inv_[selected_].id);
    sound::play("hit", 0.8f, 0.9f + static_cast<float>(std::rand() % 10) / 50.0f);
    particles::crit(m.x, m.y + 1.0, m.z);
    if (entity::hurtMob(m, dmg, player_.x, player_.z, world_->random())) {
        food_.addExhaustion(0.1f);
        if (!creative_) damageItem(inv_[selected_], std::string(itemInfo(inv_[selected_].id).cls) == "SwordItem" ? 1 : 2);
    }
}

// Right click on a mob: shears on a sheep, a bucket on a cow
bool Game::interactMob() {
    if (interactEntity()) return true;
    if (targetMob_ < 0) return false;
    entity::Mob& m = mobs_[static_cast<size_t>(targetMob_)];
    ItemStack& held = inv_[selected_];
    const std::string item = itemInfo(held.id).name;
    JavaRandom& r = world_->random();
    if (m.type == entity::MobType::Sheep && !m.sheared && item == "shears") {  // SheepEntity.processInteract: 1-3 wool
        m.sheared = true;
        const int n = 1 + r.nextInt(3);
        for (int i = 0; i < n; ++i)
            spawnDrop({findItem(m.color + "_wool"), 1}, m.x, m.y + 1, m.z, (r.nextFloat() - r.nextFloat()) * 0.1, r.nextFloat() * 0.05 + 0.2,
                      (r.nextFloat() - r.nextFloat()) * 0.1);
        return true;
    }
    if (m.type == entity::MobType::Mooshroom && item == "shears") {  // MooshroomEntity: becomes a cow, drops 5 mushrooms
        m.type = entity::MobType::Cow;
        spawnDrop({findItem(m.color + "_mushroom"), 5}, m.x, m.y + m.vy + 1, m.z, 0, 0.2, 0);
        return true;
    }
    if (m.type == entity::MobType::Mooshroom && item == "bowl") {
        if (--held.count <= 0) held = {findItem("mushroom_stew"), 1};
        else if (!giveItem({findItem("mushroom_stew"), 1})) throwItem({findItem("mushroom_stew"), 1});
        return true;
    }
    if ((m.type == entity::MobType::Cow || m.type == entity::MobType::Mooshroom) && item == "bucket") {  // CowEntity.processInteract: milk
        if (--held.count <= 0) held = {findItem("milk_bucket"), 1};
        else if (!giveItem({findItem("milk_bucket"), 1})) throwItem({findItem("milk_bucket"), 1});
        return true;
    }
    return true;  // clicking a mob never places a block through it
}

void Game::drawMobs(float alpha) {
    if (dimension_ == Dimension::End) {
        for (const auto& pair : endGateways_) for (const auto& p : {pair.first, pair.second}) {
            if (std::hypot(p.x - player_.x, p.z - player_.z) <= cfg_.renderDistance * 16 &&
                world_->getBlock(p.x, p.y, p.z) == blockState("end_gateway"))
                drawEndGatewayFaces({p.x + 0.5f, p.y + 0.5f, p.z + 0.5f});
        }
    }
    drawArrows(alpha);
    drawEntities(alpha);
    for (const entity::Mob& m : mobs_) {
        const double dx = m.x - player_.x, dz = m.z - player_.z;
        const double maxD = cfg_.renderDistance * 16.0;
        if (dx * dx + dz * dz > maxD * maxD) continue;
        // light where it stands: open sky follows the daylight, covered places are dim
        const int bx = math::floorInt(m.x), bz = math::floorInt(m.z), by = math::floorInt(m.y + 0.5);
        const bool sky = by >= world_->surfaceHeight(bx, bz) - 1;
        const float bright = sky ? 0.25f + 0.75f * sky_.daylight : 0.35f;
        drawMob(m, alpha, bright);
    }
}

}  // namespace mc::client
