#pragma once
// Passive animals (PigEntity, CowEntity, SheepEntity, ChickenEntity): LivingEntity movement physics, the goals
// that matter for them (wander, panic when hurt, look at the player, swim, sheep eating grass, chickens laying
// eggs), damage / knockback / death, and world-generation spawning (WorldEntitySpawner.performWorldGenSpawning).
#include <string>
#include <vector>

#include "core/JavaRandom.hpp"
#include "core/Types.hpp"
#include "world/Survival.hpp"

namespace mc {
class World;
}

namespace mc::entity {

enum class MobType : uint8_t {
    Pig, Cow, Sheep, Chicken, Mooshroom, Rabbit, Squid, Cod, Salmon, Bat, Zombie, Skeleton, Creeper, Spider, Husk, Stray,
    WitherSkeleton, Slime, Enderman, Witch, Drowned, Vindicator, Pillager, Evoker, Vex, Illusioner,
    // phase 3: the rest of the overworld
    Wolf, Ocelot, Horse, Donkey, Mule, Llama, Panda, PolarBear, Dolphin, Turtle, Pufferfish, TropicalFish,
    CaveSpider, ZombieVillager, Silverfish, Endermite, Guardian, Phantom, Ravager, MagmaCube, Villager, IronGolem,
    // phase 6b: the Nether
    ZombiePigman, Ghast, Blaze, Shulker,
    MobTypeCount
};

struct MobInfo {
    const char* name;      // registry name ("pig")
    float width, height;
    float maxHealth, speed, panicSpeed;
};
const MobInfo& mobInfo(MobType t);

struct Mob {
    MobType type = MobType::Pig;
    double x = 0, y = 0, z = 0, prevX = 0, prevY = 0, prevZ = 0, vx = 0, vy = 0, vz = 0;
    float bodyYaw = 0, prevBodyYaw = 0, headYaw = 0, prevHeadYaw = 0, pitch = 0;
    float limbSwing = 0, limbSwingAmount = 0, prevLimbSwingAmount = 0;
    float health = 10, fallDistance = 0;
    int hurtTime = 0, invulnerable = 0, deathTime = 0, age = 0;
    bool onGround = false, inWater = false, collided = false;
    // AI
    double targetX = 0, targetZ = 0;
    bool moving = false;
    int panicTicks = 0, lookTicks = 0, eggTimer = 6000;
    double targetY = 0;
    int air = 300;
    float tentacle = 0, prevTentacle = 0;  // squid tentacle angle; rabbit jump progress
    // sheep colour / rabbit variant / mooshroom type
    std::string color = "white";
    bool sheared = false, child = false, hanging = false;
    float squish = 0, prevSquish = 0;
    int slimeSize = 1;
    int armPose = 0;  // illagers: 0 crossed, 1 attacking, 2 spellcasting, 3 bow, 4 crossbow hold, 5 crossbow charge
    bool invisible = false;  // illusioner: draw the four mirror copies (IllusionerRenderer.doRender)
    float ghost[4][3] = {};  // the four ghost offsets from IllusionerEntity.getRenderLocations
    // monsters
    int attackCooldown = 0, fire = 0, fuse = 0, prevFuse = 0, idle = 0;
    bool aggressive = false;
    float swingProgress = 0;
    bool dead() const { return health <= 0; }
};

struct MobEvents {
    bool playerTargetable = false;  // in: survival and alive
    std::vector<ItemStack> drops;   // items the mob dropped this tick (eggs)
    float playerDamage = 0;         // melee hit on the player
    struct Arrow { double x, y, z, vx, vy, vz; };
    std::vector<Arrow> arrows;      // skeleton shots
    bool explode = false;           // creeper
};

// One tick (Entity.tick / LivingEntity.livingTick); (px, pz) = player position for looking.
void tickMob(Mob& m, World& w, JavaRandom& r, double px, double py, double pz, MobEvents& ev);
// Player attack: damage and knockback from (fromX, fromZ). Returns true if the hit landed.
bool hurtMob(Mob& m, float damage, double fromX, double fromZ, JavaRandom& r);
// World-gen spawning for a freshly generated chunk: groups of animals on grass
void spawnChunkMobs(const World& w, int cx, int cz, JavaRandom& r, std::vector<Mob>& out);
// Natural spawning near the player (WorldEntitySpawner.spawnEntitiesInChunk): water creatures in oceans and
// rivers, bats in dark caves; caps of 15 water creatures and 15 bats, like the vanilla mob categories.
void spawnNaturalMobs(const World& w, int pcx, int pcz, JavaRandom& r, std::vector<Mob>& mobs, int waterCount = -1, int batCount = -1);
bool isWaterMob(MobType t);
bool isMonster(MobType t);
// WorldEntitySpawner for monsters: dark places (night sky or caves) at least 24 blocks away; cap 70
void spawnMonsters(const World& w, int pcx, int pcz, double px, double pz, JavaRandom& r, std::vector<Mob>& mobs, int monsterCount = -1);
// NetherBiome creature/monster lists: ghast 10, zombie pigman 5, magma cube 1
void spawnNetherMonsters(const World& w, int pcx, int pcz, double px, double pz, JavaRandom& r, std::vector<Mob>& mobs, int monsterCount = -1);
// SwordItem / ToolItem attack damage (hand 1)
float attackDamage(ItemId held);

}  // namespace mc::entity
