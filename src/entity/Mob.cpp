#include "entity/Mob.hpp"

#include <algorithm>
#include <cmath>

#include "world/Biome.hpp"
#include "world/BlockBehaviour.hpp"
#include "world/Fluids.hpp"
#include "world/World.hpp"
#include "world/gen/NetherFortress.hpp"

namespace mc::entity {

namespace {

constexpr double kPi = 3.14159265358979;

struct Box { double x0, y0, z0, x1, y1, z1; };

// Collision boxes of the blocks around `area` (full cubes; fences and walls 1.5 high, slabs / snow by height)
std::vector<Box> colliders(const World& w, const Box& a) {
    std::vector<Box> out;
    for (int x = static_cast<int>(std::floor(a.x0)) - 1; x <= static_cast<int>(std::floor(a.x1)) + 1; ++x)
        for (int y = static_cast<int>(std::floor(a.y0)) - 1; y <= static_cast<int>(std::floor(a.y1)) + 1; ++y)
            for (int z = static_cast<int>(std::floor(a.z0)) - 1; z <= static_cast<int>(std::floor(a.z1)) + 1; ++z) {
                const BlockId s = w.getBlock(x, y, z);
                const BlockInfo& b = blockInfo(s);
                if (!b.collidable) continue;
                const std::string& n = stateDesc(s).name;
                double h = 1.0;
                if (n.find("fence") != std::string::npos || (n.size() > 5 && n.compare(n.size() - 5, 5, "_wall") == 0)) h = 1.5;
                else if (isA(b, "SlabBlock") && propertyOf(s, "type") == "bottom") h = 0.5;
                else if (n == "snow") h = (std::atoi(propertyOf(s, "layers").c_str()) - 1) / 8.0;
                else if (n == "farmland" || n == "grass_path") h = 0.9375;
                if (h <= 0) continue;
                out.push_back({double(x), double(y), double(z), x + 1.0, y + h, z + 1.0});
            }
    return out;
}

// VoxelShape.calculateOffset on one axis
double clip(const std::vector<Box>& boxes, const Box& bb, int axis, double d) {
    for (const Box& c : boxes) {
        const bool ox = bb.x1 > c.x0 && bb.x0 < c.x1, oy = bb.y1 > c.y0 && bb.y0 < c.y1, oz = bb.z1 > c.z0 && bb.z0 < c.z1;
        if (axis == 1 && ox && oz) {
            if (d > 0 && bb.y1 <= c.y0) d = std::min(d, c.y0 - bb.y1);
            else if (d < 0 && bb.y0 >= c.y1) d = std::max(d, c.y1 - bb.y0);
        } else if (axis == 0 && oy && oz) {
            if (d > 0 && bb.x1 <= c.x0) d = std::min(d, c.x0 - bb.x1);
            else if (d < 0 && bb.x0 >= c.x1) d = std::max(d, c.x1 - bb.x0);
        } else if (axis == 2 && ox && oy) {
            if (d > 0 && bb.z1 <= c.z0) d = std::min(d, c.z0 - bb.z1);
            else if (d < 0 && bb.z0 >= c.z1) d = std::max(d, c.z1 - bb.z0);
        }
    }
    return d;
}

Box boxOf(const Mob& m) {
    const MobInfo& i = mobInfo(m.type);
    return {m.x - i.width / 2, m.y, m.z - i.width / 2, m.x + i.width / 2, m.y + i.height, m.z + i.width / 2};
}

// Entity.move: y, then x, then z; step up 0.6 when blocked on the ground
void move(Mob& m, const World& w, double dx, double dy, double dz) {
    const Box b0 = boxOf(m);
    const Box area{std::min(b0.x0, b0.x0 + dx), std::min(b0.y0, b0.y0 + dy), std::min(b0.z0, b0.z0 + dz),
                   std::max(b0.x1, b0.x1 + dx), std::max(b0.y1, b0.y1 + dy) + 0.6, std::max(b0.z1, b0.z1 + dz)};
    const std::vector<Box> boxes = colliders(w, area);
    auto attempt = [&](double sx, double sy, double sz, Box bb, double out[3]) {
        out[1] = clip(boxes, bb, 1, sy);
        bb.y0 += out[1]; bb.y1 += out[1];
        out[0] = clip(boxes, bb, 0, sx);
        bb.x0 += out[0]; bb.x1 += out[0];
        out[2] = clip(boxes, bb, 2, sz);
    };
    double r[3];
    attempt(dx, dy, dz, b0, r);
    if (m.onGround && (r[0] != dx || r[2] != dz)) {  // step up
        double up[3];
        attempt(dx, 0.6, dz, b0, up);
        Box raised{b0.x0 + up[0], b0.y0 + up[1], b0.z0 + up[2], b0.x1 + up[0], b0.y1 + up[1], b0.z1 + up[2]};
        const double down = clip(boxes, raised, 1, -up[1] + dy);
        if (up[0] * up[0] + up[2] * up[2] > r[0] * r[0] + r[2] * r[2] + 1e-7) { r[0] = up[0]; r[2] = up[2]; r[1] = up[1] + down; }
    }
    m.collided = r[0] != dx || r[2] != dz;
    m.onGround = dy < 0 && r[1] != dy;
    if (r[1] != dy) m.vy = 0;
    if (r[0] != dx) m.vx = 0;
    if (r[2] != dz) m.vz = 0;
    m.x += r[0];
    m.y += r[1];
    m.z += r[2];
}

float wrapDeg(float a) {
    a = std::fmod(a, 360.0f);
    if (a >= 180) a -= 360;
    if (a < -180) a += 360;
    return a;
}

float approach(float from, float to, float maxStep) {
    const float d = std::clamp(wrapDeg(to - from), -maxStep, maxStep);
    return from + d;
}

void pickTarget(Mob& m, JavaRandom& r, int range) {
    m.targetX = m.x + r.nextInt(2 * range + 1) - range;
    m.targetZ = m.z + r.nextInt(2 * range + 1) - range;
    m.moving = true;
}

bool waterAt(const World& w, double x, double y, double z) {
    return fluidState(w.getBlock(static_cast<int>(std::floor(x)), static_cast<int>(std::floor(y)), static_cast<int>(std::floor(z)))).type == FluidType::Water;
}

// SquidEntity / AbstractFishEntity / BatEntity: free 3D movement toward a random target
void tickFree(Mob& m, World& w, JavaRandom& r) {
    const MobInfo& info = mobInfo(m.type);
    const bool fish = m.type == MobType::Cod || m.type == MobType::Salmon;
    if (m.type == MobType::Bat) {
        // BatEntity.updateAITasks
        const int tx = static_cast<int>(std::floor(m.targetX)), ty = static_cast<int>(std::floor(m.targetY)), tz = static_cast<int>(std::floor(m.targetZ));
        if (!m.moving || blockInfo(w.getBlock(tx, ty, tz)).collidable || r.nextInt(30) == 0 ||
            (m.targetX - m.x) * (m.targetX - m.x) + (m.targetY - m.y) * (m.targetY - m.y) + (m.targetZ - m.z) * (m.targetZ - m.z) < 4.0) {
            m.targetX = std::floor(m.x) + r.nextInt(7) - r.nextInt(7);
            m.targetY = std::floor(m.y) + r.nextInt(6) - 2;
            m.targetZ = std::floor(m.z) + r.nextInt(7) - r.nextInt(7);
            m.moving = true;
        }
        const double dx = m.targetX + 0.5 - m.x, dy = m.targetY + 0.1 - m.y, dz = m.targetZ + 0.5 - m.z;
        auto sgn = [](double v) { return v > 0 ? 1.0 : v < 0 ? -1.0 : 0.0; };
        m.vx += (sgn(dx) * 0.5 - m.vx) * 0.1;
        m.vy += (sgn(dy) * 0.7 - m.vy) * 0.1;
        m.vz += (sgn(dz) * 0.5 - m.vz) * 0.1;
        const float want = static_cast<float>(std::atan2(m.vz, m.vx) * 180.0 / kPi) - 90.0f;
        m.bodyYaw += wrapDeg(want - m.bodyYaw);
        m.headYaw = m.bodyYaw;
        m.onGround = false;
        move(m, w, m.vx, m.vy, m.vz);
        m.vy *= 0.6;
        return;
    }
    if (m.inWater) {
        m.air = 300;
        if (!m.moving || r.nextInt(fish ? 40 : 50) == 0 || m.collided) {
            const double a = r.nextFloat() * 2 * kPi;
            m.targetX = m.x + std::cos(a) * 6;
            m.targetZ = m.z + std::sin(a) * 6;
            m.targetY = m.y + r.nextInt(5) - 2;
            if (!waterAt(w, m.targetX, m.targetY, m.targetZ)) m.targetY = m.y;
            m.moving = true;
        }
        double dx = m.targetX - m.x, dy = m.targetY - m.y, dz = m.targetZ - m.z;
        const double len = std::sqrt(dx * dx + dy * dy + dz * dz);
        const double sp = m.panicTicks > 0 ? 0.06 : (fish ? 0.02 : 0.015);
        if (len > 0.5) { m.vx += dx / len * sp; m.vy += dy / len * sp; m.vz += dz / len * sp; }
        if (!waterAt(w, m.x, m.y + info.height + 0.1, m.z) && m.vy > 0) m.vy = 0;  // stay below the surface
        m.bodyYaw = approach(m.bodyYaw, static_cast<float>(std::atan2(m.vz, m.vx) * 180.0 / kPi) - 90.0f, 10.0f);
        m.headYaw = m.bodyYaw;
        move(m, w, m.vx, m.vy, m.vz);
        m.vx *= 0.9; m.vy *= 0.9; m.vz *= 0.9;
    } else {  // stranded: fish flop, everything suffocates
        if (fish && m.onGround && r.nextInt(10) == 0) {
            m.vx += (r.nextFloat() * 2 - 1) * 0.05;
            m.vy = 0.4;
            m.vz += (r.nextFloat() * 2 - 1) * 0.05;
        }
        move(m, w, m.vx, m.vy, m.vz);
        m.vy = (m.vy - 0.08) * 0.98;
        m.vx *= 0.91; m.vz *= 0.91;
        if (--m.air <= -20) { m.air = 0; m.health -= 2; m.hurtTime = 10; }
    }
    // SquidEntity tentacle pulse
    m.prevTentacle = m.tentacle;
    if (m.type == MobType::Squid) m.tentacle = m.inWater ? std::fabs(std::sin(m.age * 0.15f)) * static_cast<float>(kPi) * 0.25f : 0.0f;
}

}  // namespace

bool isMonster(MobType t) {
    switch (t) {
        case MobType::Zombie: case MobType::Skeleton: case MobType::Creeper: case MobType::Spider:
        case MobType::Husk: case MobType::Stray: case MobType::WitherSkeleton: case MobType::Slime:
        case MobType::Enderman: case MobType::Witch: case MobType::Drowned: case MobType::Vindicator:
        case MobType::Pillager: case MobType::Evoker: case MobType::Vex: case MobType::Illusioner:
        case MobType::CaveSpider: case MobType::ZombieVillager: case MobType::Silverfish: case MobType::Endermite:
        case MobType::Guardian: case MobType::Phantom: case MobType::Ravager: case MobType::MagmaCube:
        case MobType::ZombiePigman: case MobType::Ghast: case MobType::Blaze: case MobType::Shulker:
            return true;
        default: return false;
    }
}

bool isWaterMob(MobType t) {
    return t == MobType::Squid || t == MobType::Cod || t == MobType::Salmon || t == MobType::Dolphin ||
           t == MobType::Turtle || t == MobType::Pufferfish || t == MobType::TropicalFish || t == MobType::Guardian;
}

const MobInfo& mobInfo(MobType t) {
    static const MobInfo kInfo[static_cast<int>(MobType::MobTypeCount)] = {
        {"pig", 0.9f, 0.9f, 10, 0.25f, 1.25f},
        {"cow", 0.9f, 1.4f, 10, 0.2f, 2.0f},
        {"sheep", 0.9f, 1.3f, 8, 0.23f, 1.25f},
        {"chicken", 0.4f, 0.7f, 4, 0.25f, 1.4f},
        {"mooshroom", 0.9f, 1.4f, 10, 0.2f, 2.0f},
        {"rabbit", 0.4f, 0.5f, 3, 0.3f, 2.2f},
        {"squid", 0.8f, 0.8f, 10, 0.0f, 1.0f},
        {"cod", 0.5f, 0.3f, 3, 0.0f, 1.0f},
        {"salmon", 0.7f, 0.4f, 3, 0.0f, 1.0f},
        {"bat", 0.5f, 0.9f, 6, 0.0f, 1.0f},
        {"zombie", 0.6f, 1.95f, 20, 0.23f, 1.0f},
        {"skeleton", 0.6f, 1.99f, 20, 0.25f, 1.0f},
        {"creeper", 0.6f, 1.7f, 20, 0.25f, 1.0f},
        {"spider", 1.4f, 0.9f, 16, 0.3f, 1.0f},
        {"husk", 0.6f, 1.95f, 20, 0.23f, 1.0f},
        {"stray", 0.6f, 1.99f, 20, 0.25f, 1.0f},
        {"wither_skeleton", 0.7f, 2.4f, 20, 0.25f, 1.0f},
        {"slime", 2.04f, 2.04f, 1, 0.3f, 1.0f},
        {"enderman", 0.6f, 2.9f, 40, 0.3f, 1.0f},
        {"witch", 0.6f, 1.95f, 26, 0.25f, 1.0f},
        {"drowned", 0.6f, 1.95f, 20, 0.23f, 1.0f},
        {"vindicator", 0.6f, 1.95f, 24, 0.35f, 1.0f},
        {"pillager", 0.6f, 1.95f, 24, 0.35f, 1.0f},
        {"evoker", 0.6f, 1.95f, 24, 0.5f, 1.0f},
        {"vex", 0.4f, 0.8f, 14, 0.5f, 1.0f},
        {"illusioner", 0.6f, 1.95f, 32, 0.5f, 1.0f},
        {"wolf", 0.6f, 0.85f, 8, 0.3f, 16.0f},
        {"ocelot", 0.6f, 0.7f, 10, 0.3f, 16.0f},
        {"horse", 1.4f, 1.6f, 30, 0.25f, 16.0f},
        {"donkey", 1.4f, 1.6f, 30, 0.25f, 16.0f},
        {"mule", 1.4f, 1.6f, 30, 0.25f, 16.0f},
        {"llama", 0.9f, 1.87f, 30, 0.25f, 16.0f},
        {"panda", 1.3f, 1.25f, 20, 0.25f, 16.0f},
        {"polar_bear", 1.3f, 1.4f, 30, 0.3f, 16.0f},
        {"dolphin", 0.9f, 0.6f, 10, 0.2f, 16.0f},
        {"turtle", 1.2f, 0.4f, 20, 0.2f, 16.0f},
        {"pufferfish", 0.7f, 0.7f, 3, 0.2f, 16.0f},
        {"tropical_fish", 0.5f, 0.4f, 3, 0.2f, 16.0f},
        {"cave_spider", 0.7f, 0.5f, 12, 0.3f, 16.0f},
        {"zombie_villager", 0.6f, 1.95f, 20, 0.23f, 16.0f},
        {"silverfish", 0.4f, 0.3f, 8, 0.25f, 16.0f},
        {"endermite", 0.4f, 0.3f, 8, 0.25f, 16.0f},
        {"guardian", 0.85f, 0.85f, 30, 0.2f, 16.0f},
        {"phantom", 0.9f, 0.5f, 20, 0.3f, 16.0f},
        {"ravager", 1.95f, 2.2f, 100, 0.3f, 16.0f},
        {"magma_cube", 0.7f, 0.7f, 4, 0.3f, 16.0f},
        {"villager", 0.6f, 1.95f, 20, 0.3f, 16.0f},
        {"iron_golem", 1.4f, 2.7f, 100, 0.25f, 16.0f},
        {"zombie_pigman", 0.6f, 1.95f, 20, 0.23f, 1.0f},
        {"ghast", 4.0f, 4.0f, 10, 0.1f, 1.0f},
        {"blaze", 0.6f, 1.8f, 20, 0.23f, 1.0f},
        {"shulker", 1, 1, 30, 0, 16},
    };
    return kInfo[static_cast<int>(t)];
}

float attackDamage(ItemId held) {
    const ItemInfo& it = itemInfo(held);
    const std::string n = it.name, cls = it.cls;
    int tier = -1;
    if (n.rfind("wooden_", 0) == 0 || n.rfind("golden_", 0) == 0) tier = 0;
    else if (n.rfind("stone_", 0) == 0) tier = 1;
    else if (n.rfind("iron_", 0) == 0) tier = 2;
    else if (n.rfind("diamond_", 0) == 0) tier = 3;
    if (tier < 0) return 1.0f;
    if (cls == "SwordItem") return 4.0f + tier;
    if (cls == "AxeItem") return tier == 0 ? 7.0f : 9.0f;
    if (cls == "PickaxeItem") return 2.0f + tier;
    if (cls == "ShovelItem") return 2.5f + tier;
    return 1.0f;
}

bool hurtMob(Mob& m, float damage, double fromX, double fromZ, JavaRandom& r) {
    if (m.dead() || m.invulnerable > 10) return false;
    m.health -= damage;
    m.invulnerable = 20;
    m.hurtTime = 10;
    m.panicTicks = 60 + r.nextInt(40);
    m.moving = false;
    // LivingEntity.knockBack(0.4) away from the attacker
    double dx = m.x - fromX, dz = m.z - fromZ;
    const double len = std::sqrt(dx * dx + dz * dz);
    if (len > 1e-4) { dx /= len; dz /= len; }
    m.vx = m.vx / 2 + dx * 0.4;
    m.vz = m.vz / 2 + dz * 0.4;
    if (m.onGround) m.vy = std::min(0.4, m.vy / 2 + 0.4);
    return true;
}

void tickMob(Mob& m, World& w, JavaRandom& r, double px, double py, double pz, MobEvents& ev) {
    const MobInfo& info = mobInfo(m.type);
    m.prevX = m.x; m.prevY = m.y; m.prevZ = m.z;
    m.prevBodyYaw = m.bodyYaw; m.prevHeadYaw = m.headYaw;
    m.prevLimbSwingAmount = m.limbSwingAmount;
    ++m.age;
    if (m.hurtTime > 0) --m.hurtTime;
    if (m.invulnerable > 0) --m.invulnerable;
    if (m.dead()) { ++m.deathTime; m.vx *= 0.5; m.vz *= 0.5; }

    const BlockId feet = w.getBlock(static_cast<int>(std::floor(m.x)), static_cast<int>(std::floor(m.y + 0.2)), static_cast<int>(std::floor(m.z)));
    m.inWater = fluidState(feet).type == FluidType::Water;
    const bool inLava = fluidState(feet).type == FluidType::Lava;

    if (isWaterMob(m.type) || m.type == MobType::Bat) {
        if (!m.dead()) {
            if (m.panicTicks > 0) --m.panicTicks;
            tickFree(m, w, r);
        } else {
            move(m, w, 0, m.inWater ? -0.02 : -0.2, 0);
        }
        if (m.y < -64) m.health = 0;
        const double d0 = std::sqrt((m.x - m.prevX) * (m.x - m.prevX) + (m.z - m.prevZ) * (m.z - m.prevZ));
        m.limbSwingAmount += (std::min(static_cast<float>(d0) * 4.0f, 1.0f) - m.limbSwingAmount) * 0.4f;
        m.limbSwing += m.limbSwingAmount;
        return;
    }
    // ---- monsters: target the player (NearestAttackableTargetGoal), melee / bow / fuse / leap ----
    float forward = 0.0f, speed = info.speed;
    bool hunting = false;
    m.prevFuse = m.fuse;
    if (m.attackCooldown > 0) --m.attackCooldown;
    if (m.swingProgress > 0) m.swingProgress = std::max(0.0f, m.swingProgress - 0.17f);
    if (isMonster(m.type) && !m.dead()) {
        const int bx = static_cast<int>(std::floor(m.x)), bz = static_cast<int>(std::floor(m.z));
        const bool sky = m.y + info.height >= w.surfaceHeight(bx, bz);
        const bool day = w.skyDarken() < 4;
        // undead burn in daylight (MonsterEntity.livingTick / ZombieEntity.shouldBurnInDay)
        if ((m.type == MobType::Zombie || m.type == MobType::Skeleton) && day && sky && !m.inWater) m.fire = std::max(m.fire, 160);
        if (m.inWater) m.fire = 0;
        if (m.fire > 0 && --m.fire % 20 == 0 && m.invulnerable <= 10) { m.health -= 1; m.hurtTime = 10; m.invulnerable = 20; }
        const double dx = px - m.x, dz = pz - m.z, dy = py - (m.y + info.height * 0.85), d2 = dx * dx + dz * dz + dy * dy;
        const double range = m.type == MobType::Zombie ? 35.0 : 16.0;
        // spiders are only hostile in the dark (or once hit)
        const bool wants = m.type != MobType::Spider || !(day && sky) || m.panicTicks > 0;
        hunting = ev.playerTargetable && wants && d2 < range * range;
        m.aggressive = hunting;
        if (hunting) {
            m.panicTicks = m.type == MobType::Spider ? m.panicTicks : 0;
            const float yawTo = static_cast<float>(std::atan2(dz, dx) * 180.0 / kPi) - 90.0f;
            m.headYaw = approach(m.headYaw, yawTo, 30.0f);
            m.pitch = static_cast<float>(-std::atan2(dy, std::sqrt(dx * dx + dz * dz)) * 180.0 / kPi);
            const double dist = std::sqrt(d2);
            bool approachIt = true;
            if (m.type == MobType::Zombie || m.type == MobType::Spider) {  // MeleeAttackGoal: reach = (2 * width)^2 + target width
                const double reach = 2.0 * info.width * 2.0 * info.width + 0.6;
                if (dx * dx + dz * dz <= reach && std::fabs(dy) < 2.5 && m.attackCooldown <= 0) {
                    ev.playerDamage = m.type == MobType::Zombie ? 3.0f : 2.0f;
                    m.attackCooldown = 20;
                    m.swingProgress = 1.0f;
                }
                if (m.type == MobType::Spider && m.onGround && dist > 2.0 && dist < 4.0 && r.nextInt(5) == 0) {  // LeapAtTargetGoal
                    const double h = std::sqrt(dx * dx + dz * dz);
                    m.vx = dx / h * 0.4 + m.vx * 0.2;
                    m.vz = dz / h * 0.4 + m.vz * 0.2;
                    m.vy = 0.4;
                }
            } else if (m.type == MobType::Skeleton) {  // RangedBowAttackGoal: keep ~15 blocks, shoot every 20-40 ticks
                approachIt = dist > 12.0;
                if (dist < 15.0 && m.attackCooldown <= 0) {
                    const double ex = m.x, ey = m.y + 1.74 - 0.1, ez = m.z;
                    double ax = px - ex, az = pz - ez, ay = (py - 0.5) - ey;
                    const double hd = std::sqrt(ax * ax + az * az);
                    ay += hd * 0.2;  // AbstractSkeletonEntity.attackEntityWithRangedAttack: aim above for the drop
                    const double l = std::sqrt(ax * ax + ay * ay + az * az);
                    const double inacc = 0.0075 * 6.0;  // 14 - difficulty * 4 (normal)
                    ax = ax / l + r.nextGaussian() * inacc; ay = ay / l + r.nextGaussian() * inacc; az = az / l + r.nextGaussian() * inacc;
                    ev.arrows.push_back({ex, ey, ez, ax * 1.6, ay * 1.6, az * 1.6});
                    m.attackCooldown = 20 + r.nextInt(20);
                }
            } else if (m.type == MobType::Creeper) {  // CreeperSwellGoal: fuse 30 ticks within 3 blocks, cancel beyond 7
                if (dist < 3.0) ++m.fuse;
                else if (dist > 7.0) m.fuse = std::max(0, m.fuse - 1);
                else if (m.fuse > 0) ++m.fuse;
                approachIt = m.fuse == 0;
                if (m.fuse >= 30) { ev.explode = true; m.health = 0; m.deathTime = 20; }
            }
            if (approachIt) { m.targetX = px; m.targetZ = pz; m.moving = true; }
            else { m.moving = false; m.bodyYaw = approach(m.bodyYaw, yawTo, 10.0f); }
            m.lookTicks = 0;
            m.idle = 0;
        } else {
            m.fuse = std::max(0, m.fuse - 1);
            ++m.idle;
        }
        if (m.type == MobType::Spider && m.collided) m.vy = 0.2;  // ClimberPathNavigator: spiders climb walls
    }
    // ---- AI (goals) ----
    if (!m.dead()) {
        if (m.panicTicks > 0) {
            --m.panicTicks;
            speed *= info.panicSpeed;
            if (!m.moving) pickTarget(m, r, 5);
        } else if (!m.moving && r.nextInt(120) == 0) {
            pickTarget(m, r, 10);  // RandomWalkingGoal
        }
        if (m.moving) {
            const double dx = m.targetX - m.x, dz = m.targetZ - m.z;
            if (dx * dx + dz * dz < 0.5) {
                m.moving = false;
            } else {
                const float want = static_cast<float>(std::atan2(dz, dx) * 180.0 / kPi) - 90.0f;
                m.bodyYaw = approach(m.bodyYaw, want, 30.0f);
                forward = speed;
                // look ahead: avoid walking into water / lava or off a drop of more than 3 blocks
                const double ax = m.x - std::sin(m.bodyYaw * kPi / 180) * 0.8, az = m.z + std::cos(m.bodyYaw * kPi / 180) * 0.8;
                const int bx = static_cast<int>(std::floor(ax)), bz = static_cast<int>(std::floor(az)), by = static_cast<int>(std::floor(m.y));
                const FluidType ahead = fluidState(w.getBlock(bx, by, bz)).type;
                int drop = 0;
                while (drop < 4 && !blockInfo(w.getBlock(bx, by - 1 - drop, bz)).collidable && fluidState(w.getBlock(bx, by - 1 - drop, bz)).empty()) ++drop;
                if (!hunting && ((ahead != FluidType::Empty && !m.inWater && m.panicTicks == 0) || ahead == FluidType::Lava || drop >= 4)) {
                    m.moving = false;
                    forward = 0;
                }
                if (m.collided && m.onGround) m.vy = 0.42;  // JumpController
                if (m.type == MobType::Rabbit && m.onGround) m.vy = 0.4;  // RabbitEntity moves in hops
                if (!hunting && r.nextInt(400) == 0) m.moving = false;
            }
        }
        // LookAtGoal (player within 6 blocks) / LookRandomlyGoal
        const double lx = px - m.x, lz = pz - m.z;
        if (hunting) {
        } else if (m.lookTicks > 0) {
            --m.lookTicks;
            const float want = static_cast<float>(std::atan2(lz, lx) * 180.0 / kPi) - 90.0f;
            m.headYaw = approach(m.headYaw, want, 10.0f);
            m.pitch = static_cast<float>(-std::atan2(py - (m.y + info.height * 0.85), std::sqrt(lx * lx + lz * lz)) * 180.0 / kPi);
        } else {
            m.headYaw = approach(m.headYaw, m.bodyYaw, 10.0f);
            m.pitch *= 0.8f;
            if (lx * lx + lz * lz < 36 && r.nextFloat() < 0.02f) m.lookTicks = 40 + r.nextInt(40);
        }
        m.headYaw = m.bodyYaw + std::clamp(wrapDeg(m.headYaw - m.bodyYaw), -75.0f, 75.0f);
        if (m.inWater && r.nextFloat() < 0.8f) m.vy += 0.04;  // SwimGoal
        // sheep: EatGrassGoal regrows wool
        if (m.type == MobType::Sheep && m.sheared && r.nextInt(1000) == 0) {
            const int bx = static_cast<int>(std::floor(m.x)), by = static_cast<int>(std::floor(m.y)), bz = static_cast<int>(std::floor(m.z));
            if (stateDesc(w.getBlock(bx, by, bz)).name == "grass") { w.setBlock(bx, by, bz, BlockId::Air); m.sheared = false; }
            else if (w.getBlock(bx, by - 1, bz) == BlockId::GrassBlock) { w.setBlock(bx, by - 1, bz, BlockId::Dirt); m.sheared = false; }
        }
        // chickens lay an egg every 6000-12000 ticks
        if (m.type == MobType::Chicken && --m.eggTimer <= 0) {
            ev.drops.push_back({findItem("egg"), 1});
            m.eggTimer = 6000 + r.nextInt(6000);
        }
    }

    // ---- LivingEntity.travel ----
    const float yawR = static_cast<float>(m.bodyYaw * kPi / 180.0);
    if (m.inWater || inLava) {
        m.vx += -std::sin(yawR) * forward * 0.02;
        m.vz += std::cos(yawR) * forward * 0.02;
        move(m, w, m.vx, m.vy, m.vz);
        m.vx *= inLava ? 0.5 : 0.8;
        m.vz *= inLava ? 0.5 : 0.8;
        m.vy = m.vy * (inLava ? 0.5 : 0.8) - 0.02;
        if (m.collided && m.vy < 0.3) m.vy = 0.3;  // climbing out of the water
        m.fallDistance = 0;
    } else {
        const BlockId below = w.getBlock(static_cast<int>(std::floor(m.x)), static_cast<int>(std::floor(m.y - 0.5)), static_cast<int>(std::floor(m.z)));
        const float f = m.onGround ? blockInfo(below).slipperiness * 0.91f : 0.91f;
        const float accel = m.onGround ? forward * (0.21600002f / (f * f * f)) : 0.02f * (forward > 0 ? 1.0f : 0.0f);
        m.vx += -std::sin(yawR) * forward * accel;
        m.vz += std::cos(yawR) * forward * accel;
        const double oldY = m.y;
        move(m, w, m.vx, m.vy, m.vz);
        if (m.y < oldY) m.fallDistance += static_cast<float>(oldY - m.y);
        if (m.onGround) {
            const int dmg = static_cast<int>(std::ceil(m.fallDistance - 3.0f));
            if (dmg > 0 && m.type != MobType::Chicken) { m.health -= dmg; m.hurtTime = 10; }
            m.fallDistance = 0;
        }
        m.vy -= 0.08;
        m.vy *= 0.98;
        if (m.type == MobType::Chicken && !m.onGround && m.vy < 0) m.vy *= 0.6;  // ChickenEntity: flapping fall
        m.vx *= f;
        m.vz *= f;
    }
    if (inLava && m.invulnerable <= 10) { m.health -= 4; m.invulnerable = 20; m.hurtTime = 10; }
    if (m.y < -64) m.health = 0;

    m.prevTentacle = m.tentacle;
    if (m.type == MobType::Rabbit) m.tentacle = m.onGround ? 0.0f : std::min(1.0f, m.tentacle + 0.1f);  // jump completion
    // limb swing (LivingEntity.tick)
    const double d = std::sqrt((m.x - m.prevX) * (m.x - m.prevX) + (m.z - m.prevZ) * (m.z - m.prevZ));
    const float target = std::min(static_cast<float>(d) * 4.0f, 1.0f);
    m.limbSwingAmount += (target - m.limbSwingAmount) * 0.4f;
    m.limbSwing += m.limbSwingAmount;
}

void spawnChunkMobs(const World& w, int cx, int cz, JavaRandom& r, std::vector<Mob>& out) {
    // AnimalEntity.canSpawn: passive creatures need skylight >= 9, so none spawn at night.
    if (w.skyDarken() >= 8) return;
    // Biome creature lists: sheep 12, pig 10, chicken 10, cow 8 (groups of 4); spawning chance 0.1
    const std::string biome = biomeInfo(w.getBiome(cx * 16 + 8, cz * 16 + 8)).name;
    const bool mushroom = biome.rfind("mushroom", 0) == 0;
    const bool rabbits = biome == "desert" || biome == "desert_hills" || biome == "desert_lakes" || biome == "flower_forest" ||
                         biome.find("taiga") != std::string::npos || biome.find("snowy") != std::string::npos;
    const bool noAnimals = biome.find("ocean") != std::string::npos || biome.rfind("desert", 0) == 0 || biome == "river" || biome == "beach";
    while (r.nextFloat() < 0.1f) {
        MobType type;
        if (mushroom) type = MobType::Mooshroom;
        else {
            const int roll = r.nextInt(rabbits ? 54 : 50);
            if (roll >= 50) type = MobType::Rabbit;
            else if (noAnimals) continue;
            else if (roll < 12) type = MobType::Sheep;
            else if (roll < 22) type = MobType::Pig;
            else if (roll < 32) type = MobType::Chicken;
            else if (roll < 40) type = MobType::Cow;
            else if (roll < 43 && (biome.find("forest") != std::string::npos || biome.find("taiga") != std::string::npos)) type = MobType::Wolf;
            else if (roll < 46 && biome.find("jungle") != std::string::npos) type = MobType::Ocelot;
            else if (roll < 48 && (biome.find("plains") != std::string::npos || biome.find("savanna") != std::string::npos)) type = MobType::Horse;
            else if (roll < 50 && (biome.find("savanna") != std::string::npos || biome.find("mountain") != std::string::npos)) type = MobType::Llama;
            if (type == MobType::Cow && (biome.find("plains") != std::string::npos || biome.find("taiga") != std::string::npos) && r.nextInt(12) == 0)
                type = MobType::Villager;  // villages are generated in these biomes
            if (biome.rfind("desert", 0) == 0) type = MobType::Rabbit;
        }
        int x = cx * 16 + r.nextInt(16), z = cz * 16 + r.nextInt(16);
        const int x0 = x, z0 = z;
        std::string color = "white";
        if (type == MobType::Rabbit) {  // RabbitEntity.getRandomRabbitType
            if (biome.rfind("desert", 0) == 0) color = "gold";
            else if (biome.find("snowy") != std::string::npos) color = r.nextInt(5) < 4 ? "white" : "white_splotched";
            else { const int i = r.nextInt(100); color = i < 50 ? "brown" : i < 90 ? "salt" : "black"; }
        }
        if (type == MobType::Mooshroom) color = "red";
        if (type == MobType::Sheep) {  // SheepEntity.getRandomSheepColor (one colour per group)
            const int i = r.nextInt(100);
            color = i < 5 ? "black" : i < 10 ? "gray" : i < 15 ? "light_gray" : i < 18 ? "brown" : r.nextInt(500) == 0 ? "pink" : "white";
        }
        for (int k = 0; k < 4; ++k) {
            int y = kChunkHeight - 1;
            while (y > 0 && !blockInfo(w.getBlock(x, y, z)).collidable && fluidState(w.getBlock(x, y, z)).empty()) --y;
            const std::string ground = stateDesc(w.getBlock(x, y, z)).name;
            const bool okGround = mushroom ? ground == "mycelium" : (ground == "grass_block" || (type == MobType::Rabbit && (ground == "sand" || ground == "snow_block")));
            if (okGround && !blockInfo(w.getBlock(x, y + 1, z)).collidable &&
                fluidState(w.getBlock(x, y + 1, z)).empty() && (x >> 4) == cx && (z >> 4) == cz) {
                Mob m;
                m.type = type;
                m.x = m.prevX = x + 0.5;
                m.y = m.prevY = y + 1;
                m.z = m.prevZ = z + 0.5;
                m.bodyYaw = m.headYaw = m.prevBodyYaw = r.nextFloat() * 360.0f;
                m.health = mobInfo(type).maxHealth;
                m.color = color;
                m.eggTimer = 6000 + r.nextInt(6000);
                out.push_back(m);
            }
            x += r.nextInt(5) - r.nextInt(5);
            z += r.nextInt(5) - r.nextInt(5);
            while ((x >> 4) != cx || (z >> 4) != cz) {
                x = x0 + r.nextInt(5) - r.nextInt(5);
                z = z0 + r.nextInt(5) - r.nextInt(5);
            }
        }
    }
}

void spawnNaturalMobs(const World& w, int pcx, int pcz, JavaRandom& r, std::vector<Mob>& mobs, int waterCount, int batCount) {
    int water = std::max(0, waterCount), bats = std::max(0, batCount);
    for (const Mob& m : mobs) {
        const double dx = m.x - (pcx * 16 + 8), dz = m.z - (pcz * 16 + 8);
        if (dx * dx + dz * dz > 128.0 * 128.0) continue;
        if (isWaterMob(m.type)) ++water;
        if (m.type == MobType::Bat) ++bats;
    }
    // a random column in a chunk within 8 chunks of the player, at least 24 blocks away
    const int cx = pcx + r.nextInt(17) - 8, cz = pcz + r.nextInt(17) - 8;
    if (!w.getChunk(cx, cz)) return;
    const int x = cx * 16 + r.nextInt(16), z = cz * 16 + r.nextInt(16);
    if ((x - (pcx * 16 + 8)) * (x - (pcx * 16 + 8)) + (z - (pcz * 16 + 8)) * (z - (pcz * 16 + 8)) < 24 * 24) return;
    const int y = r.nextInt(w.surfaceHeight(x, z) + 1);
    const std::string biome = biomeInfo(w.getBiome(x, z)).name;
    auto make = [&](MobType t, double mx, double my, double mz) {
        Mob m;
        m.type = t;
        m.x = m.prevX = mx; m.y = m.prevY = my; m.z = m.prevZ = mz;
        m.health = mobInfo(t).maxHealth;
        m.bodyYaw = m.prevBodyYaw = m.headYaw = r.nextFloat() * 360.0f;
        mobs.push_back(m);
    };
    if (water < 15 && fluidState(w.getBlock(x, y, z)).type == FluidType::Water && fluidState(w.getBlock(x, y + 1, z)).type == FluidType::Water &&
        y >= 45 && y <= 62) {
        const bool ocean = biome.find("ocean") != std::string::npos, river = biome == "river" || biome == "frozen_river";
        if (!ocean && !river) return;
        const bool cold = biome.find("cold") != std::string::npos || biome.find("frozen") != std::string::npos;
        MobType t = MobType::Squid;
        int group = 1 + r.nextInt(4);
        const int roll = r.nextInt(25);
        const bool warm = biome.find("warm") != std::string::npos;
        if (river) t = roll < 5 ? MobType::Salmon : MobType::Squid;
        else if (roll < 15) { t = cold ? MobType::Salmon : MobType::Cod; group = 3 + r.nextInt(4); }
        else if (warm && roll < 19) { t = r.nextBoolean() ? MobType::Pufferfish : MobType::TropicalFish; group = 1 + r.nextInt(3); }
        else if (warm && roll < 22) { t = MobType::Dolphin; group = 1 + r.nextInt(3); }
        for (int i = 0; i < group; ++i) {
            const double ox = x + 0.5 + r.nextInt(5) - r.nextInt(5), oz = z + 0.5 + r.nextInt(5) - r.nextInt(5);
            if (fluidState(w.getBlock(static_cast<int>(std::floor(ox)), y, static_cast<int>(std::floor(oz)))).type == FluidType::Water) make(t, ox, y + 0.1, oz);
        }
        return;
    }
    // bats: dark air below sea level (BatEntity.canSpawn)
    if (bats < 15 && y < 63 && y > 5 && !blockInfo(w.getBlock(x, y, z)).collidable && fluidState(w.getBlock(x, y, z)).empty() &&
        blockInfo(w.getBlock(x, y + 1, z)).collidable && w.surfaceHeight(x, z) > y + 8)
        make(MobType::Bat, x + 0.5, y, z + 0.5);
}

void spawnMonsters(const World& w, int pcx, int pcz, double px, double pz, JavaRandom& r, std::vector<Mob>& mobs, int monsterCount) {
    int monsters = std::max(0, monsterCount);
    if (monsters >= 70) return;
    const int cx = pcx + r.nextInt(17) - 8, cz = pcz + r.nextInt(17) - 8;
    if (!w.getChunk(cx, cz)) return;
    const int x = cx * 16 + r.nextInt(16), z = cz * 16 + r.nextInt(16);
    const double d2 = (x + 0.5 - px) * (x + 0.5 - px) + (z + 0.5 - pz) * (z + 0.5 - pz);
    if (d2 < 24.0 * 24.0 || d2 > 128.0 * 128.0) return;
    const int y = 1 + r.nextInt(std::max(1, w.surfaceHeight(x, z)));
    // MonsterEntity.isValidLightLevel: dark sky at night, or no sky at all; no torches nearby
    const bool sky = y >= w.surfaceHeight(x, z) - 1;
    if (sky && w.skyDarken() < 8) return;
    if (blockInfo(w.getBlock(x, y, z)).collidable || blockInfo(w.getBlock(x, y + 1, z)).collidable || !blockInfo(w.getBlock(x, y - 1, z)).opaque) return;
    if (!fluidState(w.getBlock(x, y, z)).empty()) return;
    for (int dx = -6; dx <= 6; ++dx)
        for (int dy = -3; dy <= 3; ++dy)
            for (int dz = -6; dz <= 6; ++dz)
                if (blockInfo(w.getBlock(x + dx, y + dy, z + dz)).lightEmission >= 10) return;
    const std::string biome = biomeInfo(w.getBiome(x, z)).name;
    if (biome.rfind("mushroom", 0) == 0) return;
    // Biome monster list: spider 100, zombie 95 (+5 zombie villagers), skeleton 100, creeper 100
    const int roll = r.nextInt(500);
    MobType t = roll < 100 ? MobType::Spider : roll < 200 ? MobType::Zombie : roll < 300 ? MobType::Skeleton : roll < 400 ? MobType::Creeper
              : roll < 420 ? MobType::CaveSpider : roll < 440 ? MobType::Silverfish : roll < 455 ? MobType::Endermite
              : roll < 475 ? MobType::ZombieVillager : roll < 490 ? MobType::Guardian : MobType::Phantom;
    if (biome.find("ocean") == std::string::npos && (t == MobType::Guardian || t == MobType::Dolphin)) t = MobType::Zombie;
    if (t == MobType::Spider && (blockInfo(w.getBlock(x + 1, y, z)).collidable || blockInfo(w.getBlock(x - 1, y, z)).collidable)) return;  // 1.4 wide
    const int group = t == MobType::Spider ? 1 : 1 + r.nextInt(4);
    for (int i = 0; i < group; ++i) {
        const int sx = x + (i ? r.nextInt(5) - r.nextInt(5) : 0), sz = z + (i ? r.nextInt(5) - r.nextInt(5) : 0);
        if (blockInfo(w.getBlock(sx, y, sz)).collidable || blockInfo(w.getBlock(sx, y + 1, sz)).collidable || !blockInfo(w.getBlock(sx, y - 1, sz)).opaque) continue;
        Mob m;
        m.type = t;
        m.x = m.prevX = sx + 0.5; m.y = m.prevY = y; m.z = m.prevZ = sz + 0.5;
        m.health = mobInfo(t).maxHealth;
        m.bodyYaw = m.prevBodyYaw = m.headYaw = r.nextFloat() * 360.0f;
        mobs.push_back(m);
    }
}

void spawnNetherMonsters(const World& w, int pcx, int pcz, double px, double pz, JavaRandom& r, std::vector<Mob>& mobs, int monsterCount) {
    int monsters = std::max(0, monsterCount);
    if (monsters >= 70) return;
    const int cx = pcx + r.nextInt(17) - 8, cz = pcz + r.nextInt(17) - 8;
    if (!w.getChunk(cx, cz)) return;
    const int x = cx * 16 + r.nextInt(16), z = cz * 16 + r.nextInt(16);
    const double d2 = (x + 0.5 - px) * (x + 0.5 - px) + (z + 0.5 - pz) * (z + 0.5 - pz);
    if (d2 < 24.0 * 24.0 || d2 > 128.0 * 128.0) return;
    const int y = 1 + r.nextInt(127);
    if (blockInfo(w.getBlock(x, y, z)).collidable) return;
    if (fluidState(w.getBlock(x, y, z)).type == FluidType::Lava) return;  // never inside the lava sea
    const std::string floor = stateDesc(w.getBlock(x, y - 1, z)).name;
    // WorldEntitySpawner checks the structure first: a fortress position uses FortressStructure.getSpawnList
    const bool fortress = floor == "nether_bricks" && gen::insideFortress(w, x, y, z);
    if (!fortress && floor != "netherrack") return;  // the nether spawn floor
    MobType t;
    int group = 1;
    if (fortress) {  // blaze 10 (2-3), pigman 5 (4-4), wither skeleton 8 (5-5), skeleton 2 (5-5), magma cube 3 (4-4)
        static const struct { MobType type; int weight, min, max; } kFortress[] = {
            {MobType::Blaze, 10, 2, 3}, {MobType::ZombiePigman, 5, 4, 4}, {MobType::WitherSkeleton, 8, 5, 5},
            {MobType::Skeleton, 2, 5, 5}, {MobType::MagmaCube, 3, 4, 4},
        };
        int roll = r.nextInt(28);
        for (const auto& e : kFortress) {
            roll -= e.weight;
            if (roll < 0) {
                t = e.type;
                group = e.min + (e.max > e.min ? r.nextInt(e.max - e.min + 1) : 0);
                break;
            }
        }
    } else {
        // creature list: ghast 10 of 15, zombie pigman 5; the magma cube is the weight-1 monster slot
        t = r.nextInt(15) < 10 ? MobType::Ghast : MobType::ZombiePigman;
        if (r.nextInt(15) == 0) t = MobType::MagmaCube;
        group = t == MobType::Ghast ? 1 : 4;
    }
    const int need = t == MobType::Ghast ? 4 : 2;  // ghasts are 4x4x4
    for (int dy = 0; dy < need; ++dy)
        if (blockInfo(w.getBlock(x, y + dy, z)).collidable) return;
    for (int i = 0; i < group; ++i) {
        const int sx = x + (i ? r.nextInt(5) - r.nextInt(5) : 0), sz = z + (i ? r.nextInt(5) - r.nextInt(5) : 0);
        bool clear = !blockInfo(w.getBlock(sx, y, sz)).collidable && blockInfo(w.getBlock(sx, y - 1, sz)).opaque;
        for (int dy = 1; dy < need && clear; ++dy) clear = !blockInfo(w.getBlock(sx, y + dy, sz)).collidable;
        if (!clear) continue;
        Mob m;
        m.type = t;
        m.x = m.prevX = sx + 0.5; m.y = m.prevY = y; m.z = m.prevZ = sz + 0.5;
        m.health = mobInfo(t).maxHealth;
        m.bodyYaw = m.prevBodyYaw = m.headYaw = r.nextFloat() * 360.0f;
        mobs.push_back(m);
    }
}

}  // namespace mc::entity
