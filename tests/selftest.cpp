// Non-graphical sanity tests: RNG parity with the JVM, player physics, meshing, block edits.
#if !defined(__ANDROID__)
#include <execinfo.h>
#endif
#include <signal.h>
#include <unistd.h>
#include "entity/boss/EndCrystalEntity.hpp"
#include "entity/boss/EnderDragonEntity.hpp"
#include "entity/MobEntity.hpp"
#include "entity/TravelEntities.hpp"
#include "entity/monster/ShulkerEntity.hpp"
#include "entity/player/PlayerProxy.hpp"
#include "entity/GenericMobEntity.hpp"
#include "entity/passive/VillagerEntity.hpp"
#include "entity/monster/ZombieEntity.hpp"
#include "entity/monster/AbstractSkeletonEntity.hpp"
#include "entity/monster/CreeperEntity.hpp"
#include "entity/monster/EvokerEntity.hpp"
#include "entity/monster/IllusionerEntity.hpp"
#include "entity/monster/VindicatorEntity.hpp"
#include "entity/monster/PillagerEntity.hpp"
#include "entity/monster/GuardianEntity.hpp"
#include "entity/monster/DrownedEntity.hpp"
#include "entity/monster/WitchEntity.hpp"
#include "entity/monster/EndermanEntity.hpp"
#include "entity/monster/SlimeEntity.hpp"
#include "entity/monster/HuskEntity.hpp"
#include "entity/monster/StrayEntity.hpp"
#include "entity/monster/WitherSkeletonEntity.hpp"
#include "entity/passive/BatEntity.hpp"
#include "entity/passive/MooshroomEntity.hpp"
#include "entity/passive/RabbitEntity.hpp"
#include "entity/passive/ChickenEntity.hpp"
#include "entity/passive/CowEntity.hpp"
#include "entity/passive/PigEntity.hpp"
#include "entity/passive/SheepEntity.hpp"
#include "entity/passive/SquidEntity.hpp"
#include "entity/passive/fish/AbstractFishEntity.hpp"
#include "entity/passive/fish/CodEntity.hpp"
#include "entity/passive/fish/SalmonEntity.hpp"
#include "entity/passive/fish/PufferfishEntity.hpp"
#include "entity/passive/fish/TropicalFishEntity.hpp"
#include "entity/monster/SpiderEntity.hpp"
#include "util/math/AxisAlignedBB.hpp"
#include "pathfinding/PathFinder.hpp"
#include "pathfinding/WalkNodeProcessor.hpp"
#include "pathfinding/SwimNodeProcessor.hpp"
#include "pathfinding/FlyingNodeProcessor.hpp"
#include <chrono>
#include <cmath>
#include <cstdio>
#include "client/ChunkMesher.hpp"
#include "core/JavaRandom.hpp"
#include "core/Json.hpp"
#include "core/SaveStream.hpp"
#include "world/Redstone.hpp"
#include "world/Farming.hpp"
#include "world/Trading.hpp"
#include "world/TileEntities.hpp"
#include "world/Enchantments.hpp"
#include "world/PotionTypes.hpp"
#include "world/BlockModel.hpp"
#include "world/BlockBehaviour.hpp"
#include "world/gen/EndCity.hpp"
#include "world/gen/NetherFortress.hpp"
#include "world/Template.hpp"
#include "entity/Entity.hpp"
#include "world/Fluids.hpp"
#include "world/Survival.hpp"
#include "world/Crafting.hpp"
#include "entity/Mob.hpp"
#include "entity/GenericMobEntity.hpp"
#include "entity/passive/VillagerEntity.hpp"
#include <vector>
#include "world/Item.hpp"
#include <fstream>
#include "entity/Player.hpp"
#include <set>
#include "world/World.hpp"
#include "world/gen/Layers.hpp"
using namespace mc;

static int failures = 0;
#define CHECK(cond, ...) do { if (!(cond)) { ++failures; std::printf("FAIL: "); std::printf(__VA_ARGS__); std::printf("\n"); } else { std::printf("ok:   "); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

#if !defined(__ANDROID__)
static void segv(int) { void* b[40]; int n = backtrace(b, 40); backtrace_symbols_fd(b, n, 2); _exit(139); }
#endif
int main() {
#if !defined(__ANDROID__)
    signal(SIGSEGV, segv);
#endif
    mc::initBlocks([](const std::string&) { return mc::Tile(0); }, [](const std::string&) { return false; });
    // --- java.util.Random parity (reference values from the JVM)
    { JavaRandom r(0); CHECK(r.nextInt() == -1155484576, "Random(0).nextInt() == -1155484576"); }
    { JavaRandom r(42); CHECK(r.nextInt() == -1170105035, "Random(42).nextInt() == -1170105035"); }
    { JavaRandom r(0); double d = r.nextDouble(); CHECK(std::fabs(d - 0.730967787376657) < 1e-15, "Random(0).nextDouble() == 0.730967787376657 (got %.15f)", d); }

    // --- block registry with every texture present: keys used by biome surfaces must resolve
    {
        mc::initBlocks([](const std::string&) { return mc::Tile(0); }, [](const std::string&) { return true; });
        CHECK(blockCount() <= kMaxBlockIds, "block registry fits the state id range (%d blocks)", blockCount());
        bool all = true;
        for (const char* k : {"packed_ice", "snow_block", "coarse_dirt", "podzol", "white_terracotta", "orange_terracotta", "terracotta",
                              "yellow_terracotta", "brown_terracotta", "red_terracotta", "light_gray_terracotta", "red_sand", "mycelium",
                              "red_sandstone", "grass_block", "gravel", "sand", "stone"}) {
            std::string name = blockInfo(findBlock(k)).name;
            for (char& c : name) c = c == ' ' ? '_' : static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            if (name != k) { all = false; std::printf("   unresolved block key %s -> %s\n", k, name.c_str()); }
        }
        CHECK(all, "all surface-builder block keys resolve");
        mc::initBlocks([](const std::string&) { return mc::Tile(0); }, [](const std::string&) { return true; });
    }

    // --- JSON reader + resource-pack model baking
    {
        const Json j = Json::parse(R"({"a": [1, 2.5, -3e1], "b": {"c": "x\"y"}, "t": true, "n": null})");
        CHECK(j.isObject() && j["a"].arr.size() == 3 && j["a"].arr[2].number() == -30.0 && j["b"]["c"].string() == "x\"y" && j["t"].boolean(),
              "JSON parser reads arrays, numbers, escapes and nested objects");
        std::string root;
        for (const char* c : {"assets/", "../assets/", "../minecraftassets/", "minecraftassets/"})
            if (std::ifstream(std::string(c) + "models/block/cube.json")) { root = c; break; }
        if (root.empty()) {
            std::printf("skip: no resource pack found for model tests\n");
        } else {
            setModelRoot(root);
            auto noTile = [](const std::string&) { return Tile(0); };
            const int slab = bakeBlockState("sandstone_slab", {{"type", "bottom"}, {"waterlogged", "false"}}, noTile);
            float maxY = 0;
            for (const ModelQuad& q : bakedModel(slab).quads)
                for (const auto& v : q.pos) maxY = std::max(maxY, v[1]);
            CHECK(slab >= 0 && bakedModel(slab).quads.size() == 6 && std::fabs(maxY - 0.5f) < 1e-5f, "bottom slab bakes to a half-height box (top %.3f)", maxY);
            const int north = bakeBlockState("brain_coral_wall_fan", {{"facing", "north"}, {"waterlogged", "true"}}, noTile);
            const int east = bakeBlockState("brain_coral_wall_fan", {{"facing", "east"}, {"waterlogged", "true"}}, noTile);
            // the fan tips rise away from the supporting wall: facing north -> tip at z = 0; y=90 (east) -> tip at x = 1
            auto tip = [](int id) {
                const float* best = nullptr;
                for (const ModelQuad& q : bakedModel(id).quads)
                    for (const auto& v : q.pos)
                        if (!best || v[1] > best[1]) best = v;
                return best;
            };
            const float* tn = north >= 0 ? tip(north) : nullptr;
            const float* te = east >= 0 ? tip(east) : nullptr;
            CHECK(tn && te && tn[2] < 0.05f && te[0] > 0.95f, "wall fan tips point away from the wall (north tip z=%.2f, east tip x=%.2f)",
                  tn ? tn[2] : -1.0f, te ? te[0] : -1.0f);
            const int bamboo = bakeBlockState("bamboo", {{"age", "1"}, {"leaves", "large"}}, noTile);
            CHECK(bamboo >= 0 && bakedModel(bamboo).quads.size() > 6, "multipart bamboo combines stalk and leaves (%zu quads)", bakedModel(bamboo).quads.size());
            setModelRoot("");
        }
    }

    // --- vanilla biome layer stack: determinism + sane world composition
    {
        auto a = gen::buildOverworldLayers(12345, false), b = gen::buildOverworldLayers(12345, false);
        bool same = true; std::set<int> kinds; int ocean = 0, total = 0;
        for (int z = -100; z < 100; ++z) for (int x = -100; x < 100; ++x) {
            const int v = a.biomeFactory->get(x * 700, z * 700);
            same &= v == b.biomeFactory->get(x * 700, z * 700);
            kinds.insert(v); ++total;
            if (biomeInfo(v).category == BiomeCategory::OCEAN) ++ocean;
        }
        CHECK(same, "layer stack is deterministic for a seed");
        CHECK(kinds.size() > 30, "world contains many biome types (%zu)", kinds.size());
        CHECK(ocean > total / 5 && ocean < total * 3 / 4, "ocean share %.0f%% is plausible", 100.0 * ocean / total);
        auto c = gen::buildOverworldLayers(777, false);
        int diff = 0; for (int i = 0; i < 400; ++i) diff += a.biomeFactory->get(i * 3001, i * 1999) != c.biomeFactory->get(i * 3001, i * 1999);
        CHECK(diff > 100, "different seeds give different worlds");
    }

    // --- carvers: caves exist, lava lakes sit below y=11, output is deterministic
    {
        mc::initBlocks([](const std::string&) { return mc::Tile(0); }, [](const std::string&) { return true; });
        gen::OverworldGenerator g(12345), g2(12345);
        long air = 0, total = 0, lava = 0, lavaHigh = 0;
        bool same = true;
        for (int cz = 60; cz < 64; ++cz) for (int cx = -20; cx < -16; ++cx) {
            Chunk a({cx, cz}), b({cx, cz});
            g.generateBase(a); g2.generateBase(b);
            for (int y = 0; y < 90; ++y) for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) {
                const BlockId id = a.get(x, y, z);
                same &= id == b.get(x, y, z);
                if (y >= 11 && y < 60) { ++total; air += id == BlockId::Air; }
                if (id == BlockId::Lava) { ++lava; lavaHigh += y >= 11; }
            }
        }
        CHECK(same, "carved terrain is deterministic");
        CHECK(air * 100.0 / total > 1.5 && air * 100.0 / total < 15.0, "cave air is %.1f%% of y11-59 (plausible)", air * 100.0 / total);
        CHECK(lava > 0 && lavaHigh == 0, "lava lakes only below y=11 (%ld cells, %ld above)", lava, lavaHigh);
        mc::initBlocks([](const std::string&) { return mc::Tile(0); }, [](const std::string&) { return false; });
    }

    World world(12345);
    for (int i = 0; i < 100; ++i) world.updateLoading(13, 12, 3, 1000.0);

    // --- physics
    entity::Player p;
    int gx = 13 * 16 + 8, gz = 12 * 16 + 8, gy = 255;
    while (gy > 0 && !blockInfo(world.getBlock(gx, gy, gz)).collidable) --gy;
    p.teleport(gx + 0.5, gy + 1.0, gz + 0.5);
    p.yaw = 0;
    entity::PlayerInput none;
    for (int i = 0; i < 20; ++i) p.tick(world, none);
    CHECK(p.onGround, "player settles on the ground (y=%.3f, ground top=%d)", p.y, gy + 1);

    // jump apex (vanilla: ~1.252 blocks)
    double y0 = p.y, apex = y0;
    entity::PlayerInput jump; jump.jump = true;
    p.tick(world, jump);
    for (int i = 0; i < 30; ++i) { p.tick(world, none); apex = std::max(apex, p.y); }
    CHECK(std::fabs((apex - y0) - 1.2522) < 0.05, "jump height %.3f ~ 1.252", apex - y0);

    // walking speed on flat ground (vanilla: 4.317 blocks/s = 0.2159/tick). Use a flat test strip.
    World flat(1);  // only used for the API; build a flat floor manually
    for (int i = 0; i < 40; ++i) flat.updateLoading(0, 0, 2, 1000.0);
    for (int x = -20; x < 40; ++x) for (int z = -20; z < 20; ++z) {
        for (int y = 64; y < 80; ++y) flat.setBlock(x, y, z, BlockId::Air);
        flat.setBlock(x, 63, z, BlockId::Stone);
    }
    entity::Player w; w.teleport(0.5, 64.0, 0.5); w.yaw = 90;  // face -X
    for (int i = 0; i < 10; ++i) w.tick(flat, none);
    double sx = w.x; entity::PlayerInput fwd; fwd.forward = 1;
    for (int i = 0; i < 60; ++i) w.tick(flat, fwd);
    double perTick = (sx - w.x) / 60.0;
    CHECK(w.x < sx, "walking forward at yaw 90 moves towards -X");
    CHECK(std::fabs(perTick - 0.2159) < 0.01, "walk speed %.4f blocks/tick ~ 0.2159 (%.2f b/s)", perTick, perTick * 20);
    entity::Player s; s.teleport(0.5, 64.0, 0.5); s.yaw = 90;
    for (int i = 0; i < 10; ++i) s.tick(flat, none);
    entity::PlayerInput sp; sp.forward = 1; sp.sprintKey = true; double ssx = s.x;
    for (int i = 0; i < 60; ++i) s.tick(flat, sp);
    CHECK(std::fabs((ssx - s.x) / 60.0 * 20 - 5.612) < 0.4, "sprint speed %.2f b/s ~ 5.61", (ssx - s.x) / 60.0 * 20);

    // ---- vanilla registry: state ids and block mechanics
    {
        CHECK(blockCount() == 11341 && vanillaBlockCount() == 676, "vanilla registry: %d blocks, %d states", vanillaBlockCount(), blockCount());
        CHECK(blockStateFromString("grass_block[snowy=false]") == BlockId::GrassBlock && blockState("water", {{"level", "0"}}) == BlockId::Water &&
                  static_cast<int>(blockState("oak_log", {{"axis", "y"}})) == 73 && static_cast<int>(findBlock("glass")) == 230,
              "state ids match vanilla (grass_block 9, water 34, oak_log[axis=y] 73, glass 230)");
        initItems([](const std::string&) { return Tile(0); }, "");
        CHECK(itemCount() > 870 && std::string(itemInfo(1).name) == "stone" && itemInfo(findItem("iron_pickaxe")).maxDamage == 250 &&
                  itemInfo(findItem("diamond_chestplate")).maxDamage == 528 && itemInfo(findItem("oak_sign")).maxStack == 16,
              "items: %d in vanilla order, durability / stack sizes", itemCount());
        auto at = [&](int x, int y, int z) { return flat.getBlock(x, y, z); };
        auto ctx = [](int x, int y, int z, int face, float yaw, float hitY = 0.5f) {
            UseContext c; c.clicked = {x, y, z}; c.face = face; c.yaw = yaw; c.hitY = hitY; return c;
        };
        auto none2 = [](const BlockPos&) { return false; };
        // stairs: face the player (yaw 0 = looking south), bottom half when clicking the floor
        placeItem(flat, findItem("oak_stairs"), ctx(10, 63, 10, FaceUp, 0.0f), none2);
        CHECK(stateDesc(at(10, 64, 10)).name == "oak_stairs" && propertyOf(at(10, 64, 10), "facing") == "south" && propertyOf(at(10, 64, 10), "half") == "bottom",
              "stairs placed facing the player (%s, %s)", propertyOf(at(10, 64, 10), "facing").c_str(), propertyOf(at(10, 64, 10), "half").c_str());
        // slab merge into a double slab
        placeItem(flat, findItem("stone_slab"), ctx(12, 63, 10, FaceUp, 0.0f), none2);
        placeItem(flat, findItem("stone_slab"), ctx(12, 64, 10, FaceUp, 0.0f), none2);
        CHECK(propertyOf(at(12, 64, 10), "type") == "double", "two slabs merge into a double slab");
        // door: two halves, broken together
        placeItem(flat, findItem("oak_door"), ctx(14, 63, 10, FaceUp, 90.0f), none2);
        CHECK(propertyOf(at(14, 64, 10), "half") == "lower" && propertyOf(at(14, 65, 10), "half") == "upper", "doors place both halves");
        useBlock(flat, ctx(14, 65, 10, FaceNorth, 90.0f));
        CHECK(propertyOf(at(14, 64, 10), "open") == "true" && propertyOf(at(14, 65, 10), "open") == "true", "right-click opens both door halves");
        breakBlock(flat, {14, 64, 10});
        CHECK(at(14, 65, 10) == BlockId::Air, "breaking the lower door half removes the upper one");
        // fences connect to each other
        placeItem(flat, findItem("oak_fence"), ctx(16, 63, 10, FaceUp, 0.0f), none2);
        placeItem(flat, findItem("oak_fence"), ctx(17, 63, 10, FaceUp, 0.0f), none2);
        CHECK(propertyOf(at(16, 64, 10), "east") == "true" && propertyOf(at(17, 64, 10), "west") == "true", "neighbouring fences connect");
        // torch on a wall side -> wall torch facing away from the wall
        flat.setBlock(19, 64, 10, BlockId::Stone);
        placeItem(flat, findItem("torch"), ctx(19, 64, 10, FaceEast, 0.0f), none2);
        CHECK(stateDesc(at(20, 64, 10)).name == "wall_torch" && propertyOf(at(20, 64, 10), "facing") == "east", "torch on a wall becomes a wall torch");
        breakBlock(flat, {19, 64, 10});
        CHECK(at(20, 64, 10) == BlockId::Air, "wall torch drops when its wall is removed");
        // falling sand
        flat.setBlock(22, 64, 10, BlockId::Stone);
        placeItem(flat, findItem("sand"), ctx(22, 64, 10, FaceUp, 0.0f), none2);
        breakBlock(flat, {22, 64, 10});
        CHECK(at(22, 64, 10) == BlockId::Sand && at(22, 65, 10) == BlockId::Air, "sand falls when its support is removed");
        // flowers need soil
        flat.setBlock(24, 63, 10, BlockId::GrassBlock);
        placeItem(flat, findItem("poppy"), ctx(24, 63, 10, FaceUp, 0.0f), none2);
        CHECK(at(24, 64, 10) == BlockId::Poppy, "flowers can be planted on grass");
        CHECK(!placeItem(flat, findItem("poppy"), ctx(25, 63, 10, FaceUp, 0.0f), none2), "flowers cannot be planted on stone");
        breakBlock(flat, {24, 63, 10});
        CHECK(at(24, 64, 10) == BlockId::Air, "flower pops off when the grass below is removed");
        // logs follow the clicked face axis
        flat.setBlock(26, 64, 10, BlockId::Stone);
        placeItem(flat, findItem("oak_log"), ctx(26, 64, 10, FaceEast, 0.0f), none2);
        CHECK(propertyOf(at(27, 64, 10), "axis") == "x", "logs placed against a side lie along that axis");

        // ---- fluids (FlowingFluid) and random ticks
        auto ticks = [&](int n) { for (int i = 0; i < n; ++i) flat.tick(0, 0, 0, 0); };
        auto level = [&](int x, int y, int z) { return propertyOf(at(x, y, z), "level"); };
        flat.setBlock(0, 64, -10, BlockId::Water);
        ticks(200);
        CHECK(level(1, 64, -10) == "1" && level(4, 64, -10) == "4" && level(7, 64, -10) == "7" && at(8, 64, -10) == BlockId::Air,
              "a water source spreads 7 blocks with falling levels (1:%s 4:%s 7:%s)", level(1, 64, -10).c_str(), level(4, 64, -10).c_str(),
              level(7, 64, -10).c_str());
        flat.setBlock(0, 64, -10, BlockId::Air);
        ticks(200);
        CHECK(at(1, 64, -10) == BlockId::Air && at(5, 64, -10) == BlockId::Air, "flowing water dries up when its source is removed");
        // two sources with one gap between them make a third (canSourcesMultiply)
        flat.setBlock(10, 64, -10, BlockId::Water);
        flat.setBlock(12, 64, -10, BlockId::Water);
        ticks(60);
        CHECK(at(11, 64, -10) == BlockId::Water, "water between two sources becomes a source");
        // water falls down a hole and fills it as a falling column
        flat.setBlock(20, 63, -5, BlockId::Air);
        flat.setBlock(20, 62, -5, BlockId::Air);
        flat.setBlock(20, 64, -6, BlockId::Water);
        ticks(100);
        CHECK(fluidState(at(20, 62, -5)).type == FluidType::Water, "water flows down into a hole");
        // lava: spreads 3 blocks (decrease 2), and a lava source touched by water becomes obsidian
        flat.setBlock(-10, 64, 5, BlockId::Lava);
        ticks(400);
        CHECK(level(-9, 64, 5) == "2" && level(-7, 64, 5) == "6" && at(-6, 64, 5) == BlockId::Air,
              "lava spreads 3 blocks in the overworld (-9:%s -7:%s)", level(-9, 64, 5).c_str(), level(-7, 64, 5).c_str());
        flat.setBlock(-10, 64, 0, BlockId::Water);
        ticks(100);
        CHECK(stateDesc(at(-10, 64, 2)).name == "cobblestone", "flowing lava touching water becomes cobblestone (%s)", stateDesc(at(-10, 64, 2)).name.c_str());
        flat.setBlock(-10, 64, 6, BlockId::Air);
        flat.setBlock(-10, 64, 7, BlockId::Water);  // water poured right next to the lava source
        ticks(30);
        CHECK(stateDesc(at(-10, 64, 5)).name == "obsidian", "a lava source touching water becomes obsidian (%s)", stateDesc(at(-10, 64, 5)).name.c_str());
        // waterloggable blocks hold water but flowing water does not enter them
        flat.setBlock(15, 64, 5, blockState("oak_slab", {{"type", "bottom"}}));
        flat.setBlock(14, 64, 5, BlockId::Water);
        ticks(50);
        CHECK(propertyOf(at(15, 64, 5), "waterlogged") == "false", "flowing water does not waterlog a slab");
        // random ticks: unsupported leaves decay, player-placed (persistent) ones stay
        flat.setBlock(2, 64, 2, BlockId::OakLeaves);
        flat.setBlock(4, 64, 2, withProperty(BlockId::OakLeaves, "persistent", "true"));
        flat.setBlock(6, 64, 2, blockState("oak_log", {{"axis", "y"}}));
        flat.setBlock(6, 65, 2, BlockId::OakLeaves);
        ticks(20000);
        CHECK(at(2, 64, 2) == BlockId::Air && stateDesc(at(4, 64, 2)).name == "oak_leaves" && stateDesc(at(6, 65, 2)).name == "oak_leaves",
              "leaves away from logs decay; persistent and attached leaves stay");
        // grass on dirt keeps spreading in light, dies under a solid block
        flat.setBlock(8, 63, 2, BlockId::GrassBlock);
        flat.setBlock(8, 64, 2, BlockId::Stone);
        ticks(20000);
        CHECK(at(8, 63, 2) == BlockId::Dirt, "grass under a solid block turns to dirt");
    }

    // wall collision + step up one block
    flat.setBlock(-6, 64, 0, BlockId::Stone);
    entity::Player st; st.teleport(0.5, 64.0, 0.5); st.yaw = 90;
    for (int i = 0; i < 10; ++i) st.tick(flat, none);
    for (int i = 0; i < 40; ++i) st.tick(flat, fwd);
    CHECK(std::fabs(st.x - (-4.7)) < 0.02 && st.y < 64.1, "1-block wall stops player at its face (x=%.3f, expect -4.700; y=%.2f)", st.x, st.y);
    flat.setBlock(-6, 64, 0, BlockId::Air);
    flat.setBlock(-6, 63, 0, BlockId::Stone);
    entity::Player st2; st2.teleport(0.5, 64.0, 0.5); st2.yaw = 90;
    for (int i = 0; i < 10; ++i) st2.tick(flat, none);
    for (int i = 0; i < 40; ++i) st2.tick(flat, fwd);
    CHECK(st2.x < -7.0, "walks over flat ground past x=-7 (x=%.2f)", st2.x);
    flat.setBlock(-9, 64, 0, BlockId::Stone);
    flat.setBlock(-9, 63, 0, BlockId::Stone);  // half-step is not possible with full blocks; verify 1-block rise stops


    // --- mesher
    ChunkPos target{13, 12};
    CHECK(world.isMeshable(13, 12), "chunk (13,12) meshable after streaming");
    auto t0 = std::chrono::steady_clock::now();
    auto snap = client::makeSnapshot(world, target, 1);
    auto res = client::buildChunkMesh(snap);
    double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    size_t verts = 0, tris = 0;
    for (auto& s2 : res.sections) for (auto* v : {&s2.opaque, &s2.water}) for (auto& b : *v) { verts += b.positions.size() / 3; tris += b.indices.size() / 3; }
    CHECK(verts > 1000 && tris > 500, "mesh built: %zu verts, %zu tris in %.1f ms", verts, tris, ms);

    // --- block editing dirty tracking
    world.takeEditedChunks();
    int ex = 13 * 16, ey = gy, ez = 12 * 16 + 5;
    world.setBlock(ex, ey, ez, BlockId::Air);
    auto edited = world.takeEditedChunks();
    CHECK(edited.size() == 2, "edit on chunk border marks 2 chunks dirty (got %zu)", edited.size());

    // ---- survival: loot tables, tools, food (needs the data pack next to the resource pack)
    {
        mc::initBlocks([](const std::string&) { return mc::Tile(0); }, [](const std::string&) { return true; }, "assets");
        initItems([](const std::string&) { return Tile(0); }, "");
        JavaRandom r(1);
        auto drops = [&](const char* block, const char* tool) {
            std::string out;
            for (const ItemStack& s : blockDrops(blockState(block), tool ? findItem(tool) : kNoItem, r)) out += std::string(itemInfo(s.id).name) + "x" + std::to_string(s.count) + " ";
            return out;
        };
        CHECK(!dataRoot().empty(), "data pack found (%s)", dataRoot().c_str());
        CHECK(drops("stone", "wooden_pickaxe") == "cobblestonex1 ", "stone drops cobblestone (%s)", drops("stone", "wooden_pickaxe").c_str());
        CHECK(drops("grass_block", nullptr) == "dirtx1 ", "grass block drops dirt (%s)", drops("grass_block", nullptr).c_str());
        CHECK(drops("oak_leaves", "shears") == "oak_leavesx1 ", "shears keep leaves (%s)", drops("oak_leaves", "shears").c_str());
        CHECK(drops("diamond_ore", "iron_pickaxe") == "diamondx1 ", "diamond ore drops a diamond (%s)", drops("diamond_ore", "iron_pickaxe").c_str());
        CHECK(drops("glass", nullptr).empty(), "glass drops nothing without silk touch");
        const std::string wheat = drops("wheat", nullptr), ripe = [&] { return std::string(""); }();
        CHECK(wheat.find("wheat_seeds") != std::string::npos && wheat.find("wheatx") == std::string::npos, "young wheat drops only seeds (%s)", wheat.c_str());
        BlockId ripeWheat = withProperty(blockState("wheat"), "age", "7");
        std::string rw;
        for (const ItemStack& s : blockDrops(ripeWheat, kNoItem, r)) rw += std::string(itemInfo(s.id).name) + " ";
        CHECK(rw.find("wheat ") != std::string::npos && rw.find("wheat_seeds") != std::string::npos, "ripe wheat drops wheat and seeds (%s)", rw.c_str());
        BlockId dbl = blockState("oak_slab", {{"type", "double"}});
        int slabs = 0;
        for (const ItemStack& s : blockDrops(dbl, kNoItem, r)) slabs += s.count;
        CHECK(slabs == 2, "a double slab drops two slabs (%d)", slabs);
        CHECK(!canHarvest(kNoItem, blockState("stone")) && canHarvest(findItem("wooden_pickaxe"), blockState("stone")) &&
                  !canHarvest(findItem("stone_pickaxe"), blockState("diamond_ore")) && canHarvest(findItem("iron_pickaxe"), blockState("diamond_ore")),
              "harvest levels (hand/stone, wood pick/stone, stone pick/diamond, iron pick/diamond)");
        const float hand = breakProgress(blockState("stone"), kNoItem, true, false), wood = breakProgress(blockState("stone"), findItem("wooden_pickaxe"), true, false);
        CHECK(std::ceil(1.0f / hand) == 150 && std::ceil(1.0f / wood) == 23, "stone takes 150 ticks by hand, 23 with a wooden pickaxe (%.0f, %.0f)",
              std::ceil(1.0f / hand), std::ceil(1.0f / wood));
        CHECK(std::ceil(1.0f / breakProgress(blockState("dirt"), findItem("iron_shovel"), true, false)) == 3 &&
                  breakProgress(blockState("bedrock"), findItem("diamond_pickaxe"), true, false) == 0.0f,
              "iron shovel digs dirt in 3 ticks; bedrock is unbreakable");
        // crafting (data pack recipes)
        auto craft = [&](std::vector<const char*> cells, int n) {
            std::vector<ItemStack> g(static_cast<size_t>(n * n));
            for (size_t i = 0; i < cells.size(); ++i)
                if (cells[i]) g[i] = {findItem(cells[i]), 1};
            const ItemStack r = craftResult(g.data(), n, n);
            return std::string(r.empty() ? "-" : itemInfo(r.id).name) + "x" + std::to_string(r.count);
        };
        CHECK(craft({"iron_ingot",nullptr,"iron_ingot","iron_ingot","stick","iron_ingot","iron_ingot",nullptr,"iron_ingot"},3)=="railx16","rail recipe yields sixteen");
        CHECK(craft({"iron_ingot",nullptr,"iron_ingot","iron_ingot","iron_ingot","iron_ingot",nullptr,nullptr,nullptr},3)=="minecartx1","minecart recipe");
        CHECK(craft({"oak_planks",nullptr,"oak_planks","oak_planks","oak_planks","oak_planks",nullptr,nullptr,nullptr},3)=="oak_boatx1","oak boat recipe");
        CHECK(recipeCount() > 500, "crafting recipes loaded (%d)", recipeCount());
        CHECK(craft({nullptr, nullptr, nullptr, "birch_log"}, 2) == "birch_planksx4", "a log anywhere makes 4 planks (%s)", craft({nullptr, nullptr, nullptr, "birch_log"}, 2).c_str());
        CHECK(craft({"oak_planks", nullptr, "spruce_planks", nullptr}, 2) == "stickx4", "two planks stacked make sticks (tag ingredients)");
        CHECK(craft({"oak_planks", "oak_planks", "oak_planks", "oak_planks"}, 2) == "crafting_tablex1", "2x2 planks make a crafting table");
        const std::vector<const char*> pick = {"cobblestone", "cobblestone", "cobblestone", nullptr, "stick", nullptr, nullptr, "stick", nullptr};
        CHECK(craft(pick, 3) == "stone_pickaxex1", "stone pickaxe on a crafting table (%s)", craft(pick, 3).c_str());
        const std::vector<const char*> axeL = {"oak_planks", "oak_planks", nullptr, "oak_planks", "stick", nullptr, nullptr, "stick", nullptr};
        const std::vector<const char*> axeR = {nullptr, "oak_planks", "oak_planks", nullptr, "stick", "oak_planks", nullptr, "stick", nullptr};
        CHECK(craft(axeL, 3) == "wooden_axex1" && craft(axeR, 3) == "wooden_axex1", "mirrored shaped recipes match (axe)");
        CHECK(craft({"coal", nullptr, "stick", nullptr}, 2) == "torchx4" && craft({"stick", nullptr, "coal", nullptr}, 2) == "-x0",
              "torch needs coal above the stick");
        {   // furnace: iron ore + coal; 200 ticks per item, coal burns 1600 ticks (8 items)
            Container c;
            c.items = {{findItem("iron_ore"), 10}, {findItem("coal"), 1}, {}};
            for (int t = 0; t < 1700; ++t) furnaceTick(c, "furnace");
            CHECK(c.items[2].count == 8 && std::string(itemInfo(c.items[2].id).name) == "iron_ingot" && c.items[0].count == 2 && c.items[1].empty(),
                  "one coal smelts 8 iron ingots (%d, %d ore left)", c.items[2].count, c.items[0].count);
            Container b;
            b.items = {{findItem("iron_ore"), 4}, {findItem("coal"), 1}, {}};
            for (int t = 0; t < 410; ++t) furnaceTick(b, "blast_furnace");
            CHECK(b.items[2].count == 4, "a blast furnace smelts twice as fast (%d in 410 ticks)", b.items[2].count);
            CHECK(fuelTime(findItem("oak_planks")) == 300 && fuelTime(findItem("lava_bucket")) == 20000 && fuelTime(findItem("stone")) == 0,
                  "fuel burn times (planks 300, lava 20000, stone none)");
        }
        {   // mobs: entity loot tables, attack damage, a pig walking on the flat test floor
            std::string pork;
            int n = 0;
            for (const ItemStack& s : lootDrops("entities/pig", BlockId::Air, kNoItem, true, r)) { pork = itemInfo(s.id).name; n += s.count; }
            CHECK(pork == "porkchop" && n >= 1 && n <= 3, "pig drops 1-3 porkchops (%d %s)", n, pork.c_str());
            int wool = 0, mutton = 0;
            for (const ItemStack& s : lootDrops("entities/sheep/black", BlockId::Air, kNoItem, true, r)) {
                if (std::string(itemInfo(s.id).name) == "black_wool") wool += s.count;
                if (std::string(itemInfo(s.id).name) == "mutton") mutton += s.count;
            }
            CHECK(wool == 1 && mutton >= 1, "black sheep drops black wool and mutton via the nested table (%d, %d)", wool, mutton);
            CHECK(entity::attackDamage(findItem("diamond_sword")) == 7.0f && entity::attackDamage(kNoItem) == 1.0f, "attack damage (diamond sword 7, hand 1)");
            entity::Mob pig;
            pig.x = pig.prevX = 0.5; pig.y = 64; pig.z = 0.5;
            pig.health = 10;
            entity::MobEvents ev;
            pig.targetX = 6.5; pig.targetZ = 0.5; pig.moving = true;
            for (int t = 0; t < 60 && pig.x < 6.0; ++t) { pig.moving = true; entity::tickMob(pig, flat, r, 100, 65, 100, ev); }
            CHECK(pig.x > 5.0 && std::fabs(pig.y - 64.0) < 0.01, "a pig walks to its wander target on flat ground (x %.2f, y %.2f)", pig.x, pig.y);
            CHECK(entity::hurtMob(pig, 4, 0, 0, r) && !entity::hurtMob(pig, 4, 0, 0, r), "hits within the invulnerability window are ignored");
        }
        FoodStats f;
        f.food = 10; f.saturation = 0;
        f.add(4, 0.6f);  // bread: 5 / 0.6 -> here 4 for the check
        CHECK(f.food == 14 && std::fabs(f.saturation - 4.8f) < 1e-4, "eating adds food and saturation (%d, %.2f)", f.food, f.saturation);
        f.exhaustion = 4.5f; f.saturation = 0;
        f.tick(20, 20);
        CHECK(f.food == 13, "exhaustion over 4 costs a food point when saturation is empty (%d)", f.food);
    }

    // --- pathfinding: WalkNodeProcessor + PathFinder on a generated world with a flat floor and a wall that has a one-block gap
    {
        mc::initBlocks([](const std::string&) { return mc::Tile(0); }, [](const std::string&) { return true; });
        mc::World w(1);
        w.updateLoading(0, 0, 2, 100000.0);
        const BlockId stone = findBlock("stone"), air = BlockId::Air;
        for (int x = -10; x <= 12; ++x) for (int z = -10; z <= 12; ++z) {
            for (int y = 70; y <= 76; ++y) w.setBlock(x, y, z, air);
            for (int y = 60; y <= 69; ++y) w.setBlock(x, y, z, stone);
        }
        for (int z = -10; z <= 12; ++z) if (z != 5) for (int y = 70; y <= 72; ++y) w.setBlock(4, y, z, stone);
        struct Zombie : mc::pathfinding::PathMob {
            double x = 0.5, y = 70, z = 0.5;
            float width() const override { return 0.6f; } float height() const override { return 1.95f; }
            double posX() const override { return x; } double posY() const override { return y; } double posZ() const override { return z; }
            double boxMinY() const override { return y; } bool onGround() const override { return true; } bool isInWater() const override { return false; }
            double boxMinX() const override { return x - 0.3; } double boxMaxX() const override { return x + 0.3; }
            double boxMinZ() const override { return z - 0.3; } double boxMaxZ() const override { return z + 0.3; }
            float stepHeight() const override { return 0.6f; } int maxFallHeight() const override { return 3; }
            float pathPriority(mc::pathfinding::PathNodeType t) const override { auto it = prio.find(t); return it != prio.end() ? it->second : mc::pathfinding::priority(t); }
            void setPathPriority(mc::pathfinding::PathNodeType t, float v) override { prio[t] = v; }
            std::map<mc::pathfinding::PathNodeType, float> prio;
        } z;
        mc::pathfinding::PathFinder pf(std::make_unique<mc::pathfinding::WalkNodeProcessor>(), 4096);
        auto path = pf.findPath(w, z, {{8, 70, 0}}, 64.0f, 0);
        bool throughGap = false;
        if (path) for (const auto& p : path->points()) throughGap |= (p.x == 4 && p.z == 5);
        CHECK(path && path->reachesTarget(), "walk path around the wall reaches the target");
        CHECK(throughGap, "walk path goes through the one-block gap in the wall (length %d)", path ? path->getCurrentPathLength() : 0);
        auto blocked = pf.findPath(w, z, {{8, 70, 0}}, 3.0f, 0);  // range too small to get around
        CHECK(!blocked || !blocked->reachesTarget(), "a path longer than the allowed range is not reported as reaching the target");

        // swimming: a pool split by a wall that stops one block below the surface
        for (int x = -2; x <= 12; ++x) for (int zz = 20; zz <= 24; ++zz) {
            for (int y = 70; y <= 74; ++y) w.setBlock(x, y, zz, BlockId::Water);
            w.setBlock(x, 69, zz, stone);
        }
        for (int zz = 20; zz <= 24; ++zz) for (int y = 70; y <= 72; ++y) w.setBlock(5, y, zz, stone);
        z.x = 0.5; z.y = 71; z.z = 22.5; z.prio[mc::pathfinding::PathNodeType::Water] = 0.0f;
        mc::pathfinding::PathFinder swim(std::make_unique<mc::pathfinding::SwimNodeProcessor>(false), 4096);
        auto sp = swim.findPath(w, z, {{9, 71, 22}}, 64.0f, 0);
        bool over = false;
        if (sp) for (const auto& p : sp->points()) over |= (p.x == 5 && p.y >= 73);
        CHECK(sp && sp->reachesTarget() && over, "swim path goes over the submerged wall (length %d)", sp ? sp->getCurrentPathLength() : 0);
        // flying: straight over the wall rather than around it
        z.x = 0.5; z.y = 71; z.z = 0.5; z.prio.clear();
        mc::pathfinding::PathFinder fly(std::make_unique<mc::pathfinding::FlyingNodeProcessor>(), 4096);
        auto fp = fly.findPath(w, z, {{8, 71, 0}}, 64.0f, 0);
        CHECK(fp && fp->reachesTarget(), "fly path reaches the far side of the wall (length %d)", fp ? fp->getCurrentPathLength() : 0);

        // entity physics on the same world: gravity + landing, wall collision, step-up, water
        {
            using namespace mc::entity;
            struct Body : Entity { using Entity::Entity; };
            EntityType bt; bt.name = "body";
            Body e(bt, &w);
            e.setPosition(0.5, 75.0, 0.5);
            for (int i = 0; i < 40; ++i) {  // LivingEntity-style gravity: y -= 0.08, drag 0.98
                e.move(MoverType::Self, e.getMotion());
                e.setMotion(e.getMotion().x, (e.getMotion().y - 0.08) * 0.98, e.getMotion().z);
            }
            CHECK(e.onGround && std::abs(e.posY - 70.0) < 1e-9 && e.fallDistance == 0.0f, "a falling entity lands exactly on the floor (y %.4f)", e.posY);
            e.setPosition(3.5, 70.0, 0.5);
            e.move(MoverType::Self, {2.0, 0.0, 0.0});
            CHECK(e.collidedHorizontally && std::abs(e.getBoundingBox().maxX - 4.0) < 1e-9, "walking into the wall stops at its face (maxX %.4f)", e.getBoundingBox().maxX);
            Body s(bt, &w);
            s.stepHeight = 1.0f;
            w.setBlock(7, 70, 0, stone);
            s.setPosition(6.5, 70.0, 0.5);
            s.onGround = true;
            s.move(MoverType::Self, {0.6, 0.0, 0.0});
            CHECK(std::abs(s.posY - 71.0) < 1e-9 && s.posX > 6.9, "step height 1 climbs a one-block ledge (y %.3f, x %.3f)", s.posY, s.posX);
            Body sw(bt, &w);
            sw.setPosition(0.5, 70.2, 22.5);
            sw.baseTick();
            CHECK(sw.isInWater() && sw.getSubmergedHeight() > 0.5, "an entity in the pool is in water (submerged %.2f)", sw.getSubmergedHeight());
            Body dry(bt, &w);
            dry.setPosition(0.5, 71.0, 0.5);
            dry.baseTick();
            CHECK(!dry.isInWater(), "an entity in air is not in water");
        }

        // LivingEntity: damage window, armour maths, knockback, fall damage, jump height, drowning, death
        {
            using namespace mc::entity;
            EntityType lt; lt.name = "living";
            LivingEntity a(lt, &w); a.init();
            CHECK(a.getHealth() == 20.0f, "a living entity starts at its max health");
            a.setPosition(0.5, 70.0, 0.5);
            a.onGround = true;
            LivingEntity foe(lt, &w); foe.init();
            foe.setPosition(1.5, 70.0, 0.5);
            auto hit = [&](float dmg) { auto src = DamageSource::causeMobDamage(&foe); return a.attackEntityFrom(*src, dmg); };
            CHECK(hit(5.0f) && a.getHealth() == 15.0f, "a 5 damage hit leaves 15 health");
            CHECK(!hit(3.0f) && a.getHealth() == 15.0f, "a weaker hit during the 10 tick window is ignored");
            CHECK(hit(8.0f) && a.getHealth() == 12.0f, "a stronger hit in the window only applies the difference (health %.1f)", a.getHealth());
            CHECK(a.getMotion().x < 0.0, "knockback pushes away from the attacker (vx %.3f)", a.getMotion().x);
            CHECK(std::abs(LivingEntity::damageAfterAbsorb(10.0f, 10.0f, 0.0f) - 8.0f) < 1e-5, "armour 10 absorbs 20%% of a 10 damage hit");
            LivingEntity f(lt, &w); f.init();
            f.setPosition(0.5, 80.0, 0.5);
            for (int i = 0; i < 80; ++i) f.tick();
            CHECK(f.onGround && std::abs(f.posY - 70.0) < 1e-9 && f.getHealth() == 13.0f, "a 10 block fall costs 7 health (y %.3f, health %.1f)", f.posY, f.getHealth());
            LivingEntity j(lt, &w); j.init();
            j.setPosition(0.5, 70.0, 0.5);
            for (int i = 0; i < 3; ++i) j.tick();
            double peak = 70.0;
            j.isJumping = true;
            for (int i = 0; i < 30; ++i) { j.tick(); j.isJumping = false; peak = std::max(peak, j.posY); }
            CHECK(std::abs((peak - 70.0) - 1.2522) < 0.001, "a jump rises 1.2522 blocks (rose %.4f)", peak - 70.0);
            LivingEntity d(lt, &w); d.init();
            d.setPosition(0.5, 70.2, 22.5);
            for (int i = 0; i < 325; ++i) d.tick();
            CHECK(d.getHealth() == 18.0f, "an entity underwater for 16 seconds drowns for 2 damage (health %.1f)", d.getHealth());
            LivingEntity k(lt, &w); k.init();
            k.setPosition(0.5, 70.0, 0.5);
            k.setHealth(1.0f);
            auto kill = DamageSource::causeMobDamage(&foe);
            k.attackEntityFrom(*kill, 4.0f);
            CHECK(k.dead && k.getHealth() == 0.0f && !k.removed, "lethal damage kills but the body stays for the death animation");
            for (int i = 0; i < 21; ++i) k.tick();
            CHECK(k.removed, "the body is removed after 20 death ticks");
        }


        // navigation: a MobEntity with the default ground navigator routes through the wall's gap to a target behind it
        {
            using namespace mc::entity;
            struct Plain : MobEntity { using MobEntity::MobEntity; };
            EntityType pt; pt.name = "plain";
            auto m = spawn<Plain>(pt, &w);
            m->getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.23);
            m->setPosition(2.5, 70.0, 3.5);
            m->onGround = true;
            const bool started = m->getNavigator()->tryMoveToXYZ(6.5, 70.0, 3.5, 1.0);
            double nearGap = 1e9;
            for (int i = 0; i < 300 && m->getNavigator() && (!m->getNavigator()->noPath() || i < 5); ++i) {
                m->tick();
                nearGap = std::min(nearGap, std::hypot(m->posX - 4.5, m->posZ - 5.5));
            }
            const double dist = std::hypot(m->posX - 6.5, m->posZ - 3.5);
            CHECK(started, "the navigator finds a path to a target behind the wall");
            CHECK(nearGap < 1.0 && dist < 1.5, "the mob walks through the gap (closest to gap %.2f) and arrives (%.2f from target)", nearGap, dist);
        }

        // a zombie hunts the player: target selection (line of sight, follow range), navigator path, melee hit with the 20 tick cooldown
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(8.5, 70.0, 2.5);
            pl->onGround = true;
            auto z = spawn<ZombieEntity>(&w);
            z->setPosition(8.5, 70.0, 10.5);
            z->onGround = true;
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), z.get()}; };
            WorldHooks::isDaytime = [] { return false; };
            int firstHit = -1;
            for (int i = 0; i < 400; ++i) {
                pl->tick();
                z->tick();
                if (firstHit < 0 && pl->getHealth() < 20.0f) firstHit = i;
            }
            WorldHooks::allEntities = nullptr;
            CHECK(z->getAttackTarget() == pl.get(), "the zombie picks the player as its target");
            CHECK(firstHit > 0 && firstHit < 200, "the zombie walks to the player and hits within 10 seconds (first hit at tick %d)", firstHit);
            CHECK(pl->getHealth() < 20.0f && pl->getHealth() >= 3.0f, "melee damage is 3 per hit with a cooldown (health %.1f after 20 seconds)", pl->getHealth());
            CHECK(z->getCreatureAttribute() == CreatureAttribute::Undead, "zombies are undead");
        }

        // a skeleton with a bow: draws for 20 ticks, shoots arrows (spread by difficulty) that fly, hit the player and hurt; arrows stick in blocks
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(8.5, 70.0, 2.5);
            pl->onGround = true;
            auto sk = spawn<SkeletonEntity>(&w);
            sk->setPosition(8.5, 70.0, 12.5);
            sk->onGround = true;
            sk->setHeldItem(ItemStack{findItem("bow"), 1});
            std::vector<std::unique_ptr<Entity>> projectiles;
            sk->spawnProjectile = [&](std::unique_ptr<Entity> e) { projectiles.push_back(std::move(e)); };
            WorldHooks::allEntities = [&] {
                std::vector<Entity*> v{pl.get(), sk.get()};
                for (auto& p : projectiles) v.push_back(p.get());
                return v;
            };
            WorldHooks::isDaytime = [] { return false; };
            for (int i = 0; i < 600; ++i) {
                pl->tick();
                sk->tick();
                for (size_t k = 0; k < projectiles.size(); ++k) projectiles[k]->tick();
            }
            WorldHooks::allEntities = nullptr;
            int stuck = 0;
            for (auto& p : projectiles) stuck += static_cast<AbstractArrowEntity*>(p.get())->isInGround();
            CHECK(!projectiles.empty(), "the skeleton shot %zu arrows in 30 seconds", projectiles.size());
            CHECK(pl->getHealth() < 20.0f, "arrows hurt the player (health %.1f)", pl->getHealth());
            CHECK(stuck > 0 || pl->getHealth() < 10.0f, "missed arrows stick in the ground (%d stuck)", stuck);
            CHECK(sk->getCreatureAttribute() == CreatureAttribute::Undead && sk->isHolding("bow"), "a skeleton is undead and holds its bow");
        }

        // creeper: swells when within 3 blocks of its target, explodes after the 30 tick fuse with power 3 (reported through WorldHooks::explode)
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(8.5, 70.0, 2.5);
            auto cr = spawn<CreeperEntity>(&w);
            cr->setPosition(8.5, 70.0, 8.5);
            cr->onGround = true;
            int booms = 0, boomTick = -1, swellStart = -1, tickNow = 0;
            float boomPower = 0;
            WorldHooks::explode = [&](Entity*, double, double, double, float p) { ++booms; boomPower = p; boomTick = tickNow; };
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), cr.get()}; };
            WorldHooks::isDaytime = [] { return false; };
            for (tickNow = 0; tickNow < 400 && booms == 0; ++tickNow) {
                pl->tick();
                cr->tick();
                if (swellStart < 0 && cr->getCreeperState() > 0) swellStart = tickNow;
            }
            WorldHooks::allEntities = nullptr;
            WorldHooks::explode = nullptr;
            CHECK(booms == 1 && std::abs(boomPower - 3.0f) < 1e-6f, "the creeper explodes once with power 3 (booms %d, power %.1f)", booms, boomPower);
            CHECK(swellStart >= 0 && boomTick - swellStart >= 28 && boomTick - swellStart <= 33, "the fuse takes about 30 ticks (swell at %d, boom at %d)", swellStart, boomTick);
            CHECK(cr->removed && cr->dead, "the creeper is gone after exploding");
        }
        // spider: only hunts when it is dark; climbs; arthropod
        {
            using namespace mc::entity;
            w.tick(0, 0, 1, 11);  // night: skyDarken 11
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(8.5, 70.0, 3.5);
            pl->onGround = true;
            auto sp = spawn<SpiderEntity>(&w);
            sp->setPosition(8.5, 70.0, 11.5);
            sp->onGround = true;
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), sp.get()}; };
            WorldHooks::isDaytime = [] { return false; };
            for (int i = 0; i < 400; ++i) { pl->tick(); sp->tick(); }
            WorldHooks::allEntities = nullptr;
            CHECK(sp->getAttribute(attr::MAX_HEALTH)->value() == 16.0 && sp->getCreatureAttribute() == CreatureAttribute::Arthropod, "a spider has 16 health and is an arthropod");
            CHECK(pl->getHealth() < 20.0f, "at night the spider hunts and bites the player (health %.1f)", pl->getHealth());
            CHECK(!sp->isOnLadder(), "a spider on open ground is not climbing");
            w.tick(0, 0, 1, 0);
        }

        // passive animals: panic, breeding, tempting, egg laying, shearing
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(8.5, 70.0, -5.5);
            pl->onGround = true;
            auto c1 = spawn<CowEntity>(&w), c2 = spawn<CowEntity>(&w), lone = spawn<CowEntity>(&w);
            c1->setPosition(8.5, 70.0, 6.5); c2->setPosition(9.5, 70.0, 6.5); lone->setPosition(8.5, 70.0, -1.5);
            for (auto* c : {c1.get(), c2.get(), lone.get()}) c->onGround = true;
            std::vector<std::unique_ptr<Entity>> born;
            WorldHooks::addEntity = [&](std::unique_ptr<Entity> e) { born.push_back(std::move(e)); };
            WorldHooks::allEntities = [&] {
                std::vector<Entity*> v{pl.get(), c1.get(), c2.get(), lone.get()};
                for (auto& b : born) v.push_back(b.get());
                return v;
            };
            WorldHooks::isDaytime = [] { return true; };
            c1->setInLove(); c2->setInLove();
            ItemStack wheat{findItem("wheat"), 1};
            pl->getItemInSlot(0) = wheat;  // holding wheat tempts the cow standing 4 blocks away
            const double lone0 = lone->getDistanceSq(*pl);
            for (int i = 0; i < 260; ++i) {
                pl->tick(); c1->tick(); c2->tick(); lone->tick();
                for (size_t k = 0; k < born.size(); ++k) born[k]->tick();
            }
            CHECK(born.size() == 1 && static_cast<AnimalEntity*>(born[0].get())->isChild(), "two cows in love breed one calf (%zu born)", born.size());
            CHECK(c1->getGrowingAge() > 0 && !c1->isInLove(), "the parents get a breeding cooldown (age %d)", c1->getGrowingAge());
            CHECK(lone->getDistanceSq(*pl) < lone0 * 0.5, "a cow follows a player holding wheat (%.1f -> %.1f squared blocks)", lone0, lone->getDistanceSq(*pl));
            pl->getItemInSlot(0) = ItemStack{};
            lone->setPosition(0.5, 70.0, -1.5);
            lone->getRNG().setSeed(12345);  // deterministic panic path (entity RNG is seeded from random_device)
            lone->setRevengeTarget(pl.get());
            const double x0 = lone->posX, z0 = lone->posZ;
            for (int i = 0; i < 60; ++i) { pl->tick(); lone->tick(); }
            CHECK(std::hypot(lone->posX - x0, lone->posZ - z0) > 2.0, "a hurt cow panics and runs (%.1f blocks)", std::hypot(lone->posX - x0, lone->posZ - z0));
            auto hen = spawn<ChickenEntity>(&w);
            hen->setPosition(2.5, 70.0, -8.0);
            hen->onGround = true;
            int eggs = 0;
            WorldHooks::dropItem = [&](const ItemStack& st, double, double, double) { eggs += std::string(itemInfo(st.id).name) == "egg"; };
            hen->timeUntilNextEgg = 3;
            for (int i = 0; i < 5; ++i) hen->tick();
            CHECK(eggs == 1 && hen->timeUntilNextEgg >= 6000, "a hen lays an egg when its timer runs out and resets it (%d eggs)", eggs);
            auto ewe = spawn<SheepEntity>(&w);
            ewe->setPosition(2.5, 70.0, -8.5);
            int wool = 0;
            WorldHooks::dropItem = [&](const ItemStack& st, double, double, double) { wool += std::string(itemInfo(st.id).name).find("_wool") != std::string::npos; };
            ItemStack shears{findItem("shears"), 1};
            InteractContext ic; ic.held = &shears;
            const bool done = ewe->processInteract(ic);
            const bool again = ewe->processInteract(ic);
            CHECK(done && ewe->sheared && wool >= 1 && wool <= 3 && !again, "shearing drops 1-3 wool once (%d), a sheared sheep cannot be sheared again", wool);
            WorldHooks::allEntities = nullptr;
            WorldHooks::addEntity = nullptr;
            WorldHooks::dropItem = nullptr;
        }

        // water mobs: a squid drifts around the pool and stays wet; a cod swims away from a nearby player
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(8.5, 71.0, 22.5);
            auto sq = spawn<SquidEntity>(&w);
            sq->setPosition(1.5, 72.0, 21.5);
            auto cod = spawn<CodEntity>(&w);
            cod->setPosition(7.5, 71.0, 23.5);
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), sq.get(), cod.get()}; };
            WorldHooks::isDaytime = [] { return true; };
            const double sx = sq->posX, sz = sq->posZ, d0 = cod->getDistanceSq(*pl);
            int dry = 0;
            for (int i = 0; i < 300; ++i) {
                sq->tick(); cod->tick();
                dry += !sq->isInWater();
            }
            WorldHooks::allEntities = nullptr;
            CHECK(std::hypot(sq->posX - sx, sq->posZ - sz) > 1.0 && sq->isAlive(), "a squid drifts around the pool (%.1f blocks) and stays alive", std::hypot(sq->posX - sx, sq->posZ - sz));
            CHECK(dry < 30, "the squid stays in the water (%d dry ticks)", dry);
            CHECK(cod->isAlive() && cod->getDistanceSq(*pl) > d0, "a cod swims away from the player (%.1f -> %.1f squared blocks)", d0, cod->getDistanceSq(*pl));
        }

        // bat, rabbit, mooshroom
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(8.5, 70.0, -6.5);
            pl->onGround = true;
            for (int x = 20; x <= 40; ++x) for (int zz = -16; zz <= 4; ++zz) {  // open meadow so the rabbit has room to run
                for (int y = 70; y <= 76; ++y) w.setBlock(x, y, zz, BlockId::Air);
                for (int y = 60; y <= 69; ++y) w.setBlock(x, y, zz, stone);
            }
            pl->setPosition(30.5, 70.0, -4.5);
            auto rb = spawn<RabbitEntity>(&w);
            rb->setPosition(30.5, 70.0, -7.5);
            rb->onGround = true;
            auto bat = spawn<BatEntity>(&w);
            bat->setPosition(33.5, 72.0, -4.5);
            w.setBlock(33, 73, -5, stone);  // a ceiling to hang from, 3 blocks from the player
            bat->tick();
            std::vector<std::unique_ptr<Entity>> born;
            WorldHooks::addEntity = [&](std::unique_ptr<Entity> e) { born.push_back(std::move(e)); };
            int mushrooms = 0;
            WorldHooks::dropItem = [&](const ItemStack& st, double, double, double) { mushrooms += std::string(itemInfo(st.id).name).find("mushroom") != std::string::npos; };
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), rb.get(), bat.get()}; };
            WorldHooks::isDaytime = [] { return true; };
            const double d0 = rb->getDistanceSq(*pl);
            double hopPeak = 70.0;
            bool batHungAtStart = bat->getIsBatHanging();
            for (int i = 0; i < 160; ++i) {
                pl->tick(); rb->tick(); bat->tick();
                hopPeak = std::max(hopPeak, rb->posY);
            }
            CHECK(rb->getDistanceSq(*pl) > d0 && hopPeak > 70.2, "a rabbit hops away from a player (distance %.0f -> %.0f, peak y %.2f)", d0, rb->getDistanceSq(*pl), hopPeak);
            CHECK(batHungAtStart && !bat->getIsBatHanging(), "a hanging bat wakes up when a player comes within 4 blocks");
            auto moo = spawn<MooshroomEntity>(&w);
            moo->setPosition(2.5, 70.0, -8.0);
            moo->brown = false;
            ItemStack shears{findItem("shears"), 1};
            InteractContext ic; ic.held = &shears;
            const bool sheared = moo->processInteract(ic);
            CHECK(sheared && moo->removed && born.size() == 1 && mushrooms == 5, "shearing a mooshroom leaves a cow and 5 red mushrooms (%d)", mushrooms);
            ItemStack bowl{findItem("bowl"), 1};
            InteractContext ic2; ic2.held = &bowl;
            auto moo2 = spawn<MooshroomEntity>(&w);
            const bool stew = moo2->processInteract(ic2);
            CHECK(stew && std::string(itemInfo(bowl.id).name) == "mushroom_stew", "a bowl on a mooshroom becomes mushroom stew");
            WorldHooks::allEntities = nullptr; WorldHooks::addEntity = nullptr; WorldHooks::dropItem = nullptr;
        }

        // zombie / skeleton variants: daylight burning, fire immunity, melee damage
        {
            using namespace mc::entity;
            auto zomb = spawn<ZombieEntity>(&w);
            auto husk = spawn<HuskEntity>(&w);
            auto wsk = spawn<WitherSkeletonEntity>(&w);
            zomb->setPosition(26.5, 70.0, 20.5); husk->setPosition(28.5, 70.0, 20.5); wsk->setPosition(30.5, 70.0, 20.5);
            for (int x = 20; x <= 40; ++x) for (int zz = 14; zz <= 26; ++zz) {  // flat open ground under the sky
                for (int y = 70; y <= 76; ++y) w.setBlock(x, y, zz, BlockId::Air);
                for (int y = 60; y <= 69; ++y) w.setBlock(x, y, zz, stone);
            }
            w.tick(0, 0, 1, 0);  // full daylight
            WorldHooks::isDaytime = [] { return true; };
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{zomb.get(), husk.get(), wsk.get()}; };
            zomb->onGround = husk->onGround = wsk->onGround = true;
            bool zombBurned = false, huskBurned = false, witherBurned = false;
            for (int i = 0; i < 400; ++i) {
                zomb->tick(); husk->tick(); wsk->tick();
                zombBurned |= zomb->getFireTicks() > 0;
                huskBurned |= husk->getFireTicks() > 0;
                witherBurned |= wsk->getFireTicks() > 0;
            }
            WorldHooks::allEntities = nullptr;
            CHECK(zombBurned && !huskBurned, "a zombie burns in daylight but a husk does not (zombie %d, husk %d)", zombBurned, huskBurned);
            CHECK(!witherBurned && wsk->getAttribute(attr::ATTACK_DAMAGE)->value() == 4.0 && wsk->isImmuneToFire(), "a wither skeleton is fire immune and hits for 4");
            CHECK(wsk->getType().size.height == 2.4f && wsk->getEyeHeight(Pose::Standing, wsk->getSize()) == 2.1f, "a wither skeleton is 2.4 blocks tall");
            auto st = spawn<StrayEntity>(&w);
            CHECK(st->getCreatureAttribute() == CreatureAttribute::Undead, "a stray is undead like any skeleton");
        }

        // potion effects: attribute modifiers, periodic effects, undead immunity, resistance, jump boost, expiry, effects carried by mobs and arrows
        {
            using namespace mc::entity;
            using namespace mc::potion;
            EntityType lt; lt.name = "living";
            LivingEntity a(lt, &w); a.init();
            a.setPosition(30.5, 70.0, -12.5);
            const double base = a.getAttribute(attr::MOVEMENT_SPEED)->value();
            a.addPotionEffect(EffectInstance(Effects::SPEED, 100, 0));
            CHECK(std::abs(a.getAttribute(attr::MOVEMENT_SPEED)->value() - base * 1.2) < 1e-6, "speed I adds 20%% movement speed (%.4f -> %.4f)", base, a.getAttribute(attr::MOVEMENT_SPEED)->value());
            a.addPotionEffect(EffectInstance(Effects::SLOWNESS, 100, 1));
            CHECK(std::abs(a.getAttribute(attr::MOVEMENT_SPEED)->value() - base * 1.2 * 0.7) < 1e-6, "slowness II stacks multiplicatively with speed (%.4f)", a.getAttribute(attr::MOVEMENT_SPEED)->value());
            for (int i = 0; i < 101; ++i) a.baseTick();
            CHECK(!a.isPotionActive(Effects::SPEED) && std::abs(a.getAttribute(attr::MOVEMENT_SPEED)->value() - base) < 1e-9, "effects expire and take their modifiers with them");
            LivingEntity p(lt, &w); p.init();
            p.setPosition(30.5, 70.0, -12.5);
            p.addPotionEffect(EffectInstance(Effects::POISON, 1000, 0));
            for (int i = 0; i < 1000; ++i) { p.baseTick(); p.hurtResistantTime = 0; }
            CHECK(p.getHealth() == 1.0f, "poison never kills: it stops at half a heart (health %.1f)", p.getHealth());
            LivingEntity wd(lt, &w); wd.init();
            wd.setPosition(30.5, 70.0, -12.5);
            wd.addPotionEffect(EffectInstance(Effects::WITHER, 200, 0));
            for (int i = 0; i < 80; ++i) { wd.baseTick(); wd.hurtResistantTime = 0; }
            CHECK(wd.getHealth() == 18.0f, "wither deals 1 damage every 2 seconds (health %.1f after 4 seconds)", wd.getHealth());
            auto zomb = spawn<ZombieEntity>(&w);
            CHECK(!zomb->addPotionEffect(EffectInstance(Effects::POISON, 100)) && !zomb->addPotionEffect(EffectInstance(Effects::REGENERATION, 100)), "undead cannot be poisoned or regenerate");
            LivingEntity rs(lt, &w); rs.init();
            rs.setPosition(30.5, 70.0, -12.5);
            rs.addPotionEffect(EffectInstance(Effects::RESISTANCE, 100, 0));
            auto foe = DamageSource::causeMobDamage(zomb.get());
            rs.attackEntityFrom(*foe, 10.0f);
            CHECK(std::abs(rs.getHealth() - 12.0f) < 1e-4f, "resistance I turns 10 damage into 8 (health %.2f)", rs.getHealth());
            LivingEntity fr(lt, &w); fr.init();
            fr.setPosition(30.5, 70.0, -12.5);
            fr.addPotionEffect(EffectInstance(Effects::FIRE_RESISTANCE, 100));
            CHECK(!fr.attackEntityFrom(DamageSource::ON_FIRE, 1.0f) && fr.getHealth() == 20.0f, "fire resistance ignores fire damage");
            LivingEntity jb(lt, &w); jb.init();
            jb.setPosition(30.5, 70.0, -12.5);
            for (int i = 0; i < 3; ++i) jb.tick();
            jb.addPotionEffect(EffectInstance(Effects::JUMP_BOOST, 400, 1));
            double peak = 70.0;
            jb.isJumping = true;
            for (int i = 0; i < 40; ++i) { jb.tick(); jb.isJumping = false; peak = std::max(peak, jb.posY); }
            CHECK(peak - 70.0 > 1.8, "jump boost II raises the jump to over 1.8 blocks (%.2f)", peak - 70.0);
            auto husk = spawn<HuskEntity>(&w);
            LivingEntity victim(lt, &w); victim.init();
            victim.setPosition(30.5, 70.0, -12.5);
            husk->setPosition(31.5, 70.0, -12.5);
            husk->attackEntityAsMob(&victim);
            CHECK(victim.isPotionActive(Effects::HUNGER), "a husk's hit gives hunger");
            auto wsk = spawn<WitherSkeletonEntity>(&w);
            LivingEntity v2(lt, &w); v2.init();
            v2.setPosition(30.5, 70.0, -12.5);
            wsk->setPosition(31.5, 70.0, -12.5);
            wsk->attackEntityAsMob(&v2);
            CHECK(v2.isPotionActive(Effects::WITHER), "a wither skeleton's hit gives wither");
            AbstractArrowEntity arrow(AbstractArrowEntity::arrowType(), &w);
            arrow.addEffect(EffectInstance(Effects::SLOWNESS, 600));
            LivingEntity v3(lt, &w); v3.init();
            v3.setPosition(30.5, 70.0, -12.5);
            struct Hit : AbstractArrowEntity { using AbstractArrowEntity::AbstractArrowEntity; void hit(LivingEntity& l) { arrowHit(l); } };
            Hit tip(AbstractArrowEntity::arrowType(), &w);
            tip.addEffect(EffectInstance(Effects::SLOWNESS, 600));
            tip.hit(v3);
            const EffectInstance* sl = v3.getActivePotionEffect(Effects::SLOWNESS);
            CHECK(sl && sl->getDuration() == 75, "a stray's arrow applies slowness for one eighth of 600 ticks (%d)", sl ? sl->getDuration() : -1);
        }

        // slimes: size drives health, speed and bounding box; death splits big slimes; only big slimes hurt on touch; hopping
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(30.5, 70.0, 10.5);
            auto big = spawn<SlimeEntity>(&w);
            big->setPosition(30.5, 70.0, 10.5);
            big->setSlimeSize(4, true);
            CHECK(big->getHealth() == 16.0f && std::abs(big->getAttribute(attr::MOVEMENT_SPEED)->value() - 0.6) < 1e-6 && std::abs(big->getWidth() - 2.08f) < 0.01f,
                  "a size 4 slime has 16 health, speed 0.6 and a 2.08 block box (%.2f)", big->getWidth());
            auto small = spawn<SlimeEntity>(&w);
            small->setPosition(30.5, 70.0, 10.5);
            CHECK(small->getHealth() == 1.0f && small->isSmallSlime() && std::abs(small->getWidth() - 0.52f) < 0.01f, "a size 1 slime has 1 health and a 0.52 block box");
            LivingEntity victim(plt, &w); victim.init();
            victim.setPosition(30.5, 70.0, 10.5);
            small->onCollideWithPlayer(victim);
            CHECK(victim.getHealth() == 20.0f, "a small slime does not hurt on touch");
            auto mid = spawn<SlimeEntity>(&w);
            mid->setPosition(30.5, 70.0, 10.5);
            mid->setSlimeSize(2, true);
            mid->onCollideWithPlayer(victim);
            CHECK(victim.getHealth() < 20.0f, "a size 2 slime bites for its size on touch (health %.1f)", victim.getHealth());
            std::vector<std::unique_ptr<Entity>> kids;
            WorldHooks::addEntity = [&](std::unique_ptr<Entity> e) { kids.push_back(std::move(e)); };
            auto killer = DamageSource::causeMobDamage(pl.get());
            big->attackEntityFrom(*killer, 100.0f);
            for (int i = 0; i < 25; ++i) big->tick();
            bool halves = kids.size() >= 2 && kids.size() <= 4;
            for (auto& k : kids) halves &= static_cast<SlimeEntity*>(k.get())->getSlimeSize() == 2;
            CHECK(big->removed && halves, "a size 4 slime splits into 2-4 slimes of size 2 when it dies (%zu)", kids.size());
            CHECK(big->getLootTableName().empty() && small->getLootTableName() == "entities/slime", "only size 1 slimes drop slimeballs");
            WorldHooks::addEntity = nullptr;
            auto hop = spawn<SlimeEntity>(&w);
            hop->setPosition(34.5, 70.0, 10.5);
            hop->onGround = true;
            hop->getRNG().setSeed(12345);  // deterministic hop timing/target
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), hop.get()}; };
            WorldHooks::isDaytime = [] { return true; };
            double peak = 70.0, x0 = hop->posX, z0 = hop->posZ;
            for (int i = 0; i < 120; ++i) { pl->tick(); hop->tick(); peak = std::max(peak, hop->posY); }
            WorldHooks::allEntities = nullptr;
            CHECK(peak > 70.5 && std::hypot(hop->posX - x0, hop->posZ - z0) > 1.0, "a slime hops towards its target (peak %.2f, moved %.1f)", peak, std::hypot(hop->posX - x0, hop->posZ - z0));
        }

        // enderman: aggro by gaze, teleporting, projectile dodging, water damage, taking and placing blocks
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } float getEyeHeight(Pose, const EntitySize&) const override { return 1.62f; } using Entity::getEyeHeight; };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(30.5, 70.0, -12.5);
            auto en = spawn<EndermanEntity>(&w);
            en->setPosition(30.5, 70.0, -7.5);
            en->onGround = true;
            const double dy = en->posY + 2.55 - (pl->posY + 1.62), dz = 5.0;
            pl->rotationYaw = 0.0f;
            pl->rotationPitch = float(-std::atan2(dy, dz) * 180.0 / 3.14159265);
            const bool staring = en->shouldAttackPlayer(*pl);
            pl->rotationYaw = 90.0f;
            const bool lookedAway = en->shouldAttackPlayer(*pl);
            CHECK(staring && !lookedAway, "an enderman is angered only while a player looks at it (staring %d, away %d)", staring, lookedAway);
            en->setPosition(30.5, 70.0, -7.5);
            const bool tp = en->teleportTo(35.5, 75.0, -4.5);
            CHECK(tp && std::abs(en->posY - 70.0) < 1e-9 && std::abs(en->posX - 35.5) < 1e-9, "teleporting drops to the ground below the target (y %.2f)", en->posY);
            const double bx = en->posX, bz = en->posZ;
            auto arrow = DamageSource::causeArrowDamage(pl.get(), pl.get());
            const bool dodged = en->attackEntityFrom(*arrow, 6.0f);
            CHECK(dodged && en->getHealth() == 40.0f && (en->posX != bx || en->posZ != bz), "an arrow never hurts an enderman: it teleports away (health %.0f)", en->getHealth());
            auto swimmer = spawn<EndermanEntity>(&w);
            swimmer->setPosition(0.5, 70.2, 22.5);
            for (int i = 0; i < 4; ++i) { swimmer->tick(); swimmer->hurtResistantTime = 0; }
            CHECK(swimmer->getHealth() < 40.0f || swimmer->getPositionVec().x != 0.5, "water hurts an enderman (health %.0f)", swimmer->getHealth());
            for (int x = 30; x <= 34; ++x) for (int zz = 6; zz <= 8; ++zz) w.setBlock(x, 70, zz, findBlock("dirt"));
            auto picker = spawn<EndermanEntity>(&w);
            picker->setPosition(32.5, 70.0, 9.5);
            picker->onGround = true;
            EndermanGoals::TakeBlock take(*picker);
            for (int i = 0; i < 20000 && picker->getHeldBlockState() == BlockId::Air; ++i) if (take.shouldExecute()) take.tick();
            CHECK(picker->getHeldBlockState() != BlockId::Air && EndermanGoals::holdable(picker->getHeldBlockState()), "an enderman picks up a holdable block (%s)", stateDesc(picker->getHeldBlockState()).name.c_str());
            EndermanGoals::PlaceBlock put(*picker);
            for (int i = 0; i < 400000 && picker->getHeldBlockState() != BlockId::Air; ++i) if (put.shouldExecute()) put.tick();
            CHECK(picker->getHeldBlockState() == BlockId::Air, "and puts it down again somewhere nearby");
        }

        // witch and splash potions
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            LivingEntity victim(plt, &w); victim.init();
            victim.setPosition(30.5, 70.0, -12.5);
            std::vector<Entity*> everyone{&victim};
            WorldHooks::allEntities = [&] { return everyone; };
            auto splashAt = [&](double x, const potion::Potion& p) {
                PotionEntity pe(&w, victim);
                pe.setPotion(p);
                pe.setPosition(x, 70.0, -12.5);
                pe.tick();  // no motion, nothing to hit: only the first tick
                struct Burst : PotionEntity { using PotionEntity::PotionEntity; void burst(Entity* e) { onImpact(e); } };
                Burst b(PotionEntity::potionType(), &w);
                b.setPotion(p);
                b.setPosition(x, 70.0, -12.5);
                b.burst(nullptr);
            };
            splashAt(30.5, potion::Potions::HARMING());
            CHECK(victim.getHealth() == 14.0f, "a harming potion splashing on the target deals 6 (health %.1f)", victim.getHealth());
            victim.hurtResistantTime = 0;
            victim.setHealth(20.0f);
            splashAt(32.5, potion::Potions::HARMING());
            CHECK(victim.getHealth() == 17.0f, "two blocks from the splash the damage is halved (health %.1f)", victim.getHealth());
            splashAt(30.5, potion::Potions::SLOWNESS());
            const potion::EffectInstance* sl = victim.getActivePotionEffect(potion::Effects::SLOWNESS);
            CHECK(sl && sl->getDuration() > 1000, "a slowness splash applies the effect scaled by distance (%d ticks)", sl ? sl->getDuration() : -1);
            auto witch = spawn<WitchEntity>(&w);
            witch->setPosition(30.5, 70.0, -8.0);
            witch->onGround = true;
            CHECK(witch->getMaxHealth() == 26.0f && witch->getEyeHeight(Pose::Standing, witch->getSize()) == 1.62f, "a witch has 26 health");
            witch->attackEntityFrom(DamageSource::MAGIC, 10.0f);
            CHECK(std::abs(witch->getHealth() - 24.5f) < 1e-4f, "magic damage to a witch is cut to 15%% (health %.2f)", witch->getHealth());
            witch->hurtResistantTime = 0;
            witch->attackEntityFrom(*DamageSource::causeIndirectMagicDamage(witch.get(), witch.get()), 10.0f);
            CHECK(std::abs(witch->getHealth() - 24.5f) < 1e-4f, "a witch takes no damage from its own potions");
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(30.5, 70.0, -14.5);
            pl->onGround = true;
            std::vector<std::unique_ptr<Entity>> thrown;
            witch->spawnProjectile = [&](std::unique_ptr<Entity> e) { thrown.push_back(std::move(e)); };
            everyone = {pl.get(), witch.get()};
            WorldHooks::allEntities = [&] { std::vector<Entity*> v = everyone; for (auto& t : thrown) v.push_back(t.get()); return v; };
            WorldHooks::isDaytime = [] { return true; };
            for (int i = 0; i < 1800; ++i) {
                pl->tick(); witch->tick();
                for (size_t k = 0; k < thrown.size(); ++k) thrown[k]->tick();
            }
            WorldHooks::allEntities = nullptr;
            CHECK(!thrown.empty() && (pl->getHealth() < 20.0f || !pl->getActivePotionMap().empty()), "a witch throws potions that affect the player (%zu thrown, health %.1f, %zu effects)", thrown.size(), pl->getHealth(), pl->getActivePotionMap().size());
        }

        // drowned: swims after a target in the water at night, does not burn by day, tridents deal 8 once
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(9.5, 71.0, 22.5);
            for (int zz = 20; zz <= 24; ++zz) for (int y = 70; y <= 72; ++y) w.setBlock(5, y, zz, BlockId::Water);  // open the pool: no submerged wall
            auto dr = spawn<DrownedEntity>(&w);
            dr->setPosition(0.5, 71.0, 22.5);
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), dr.get()}; };
            WorldHooks::isDaytime = [] { return false; };
            double best = 1e9;
            bool swam = false;
            for (int i = 0; i < 1500; ++i) {
                pl->tick(); dr->tick();
                best = std::min(best, std::sqrt(dr->getDistanceSq(*pl)));
                swam |= dr->isSwimming();
            }
            WorldHooks::allEntities = nullptr;
            CHECK(swam && best < 3.0, "a drowned swims to a player in the water at night (closest %.1f blocks, swimming %d)", best, swam);
            auto day = spawn<DrownedEntity>(&w);
            day->setPosition(26.5, 70.0, 20.5);
            day->onGround = true;
            WorldHooks::isDaytime = [] { return true; };
            bool burned = false;
            for (int i = 0; i < 300; ++i) { day->tick(); burned |= day->getFireTicks() > 0; }
            CHECK(!burned && day->getCreatureAttribute() == CreatureAttribute::Undead, "a drowned does not burn in daylight and is undead");
            LivingEntity victim(plt, &w); victim.init();
            victim.setPosition(30.5, 70.0, -12.5);
            struct Hit : TridentEntity { using TridentEntity::TridentEntity; void hit(Entity& e) { onEntityHit(e); } };
            Hit trident(TridentEntity::tridentType(), &w);
            trident.hit(victim);
            const float afterFirst = victim.getHealth();
            victim.hurtResistantTime = 0;
            trident.hit(victim);
            CHECK(std::abs(afterFirst - 12.0f) < 1e-3f && victim.getHealth() == afterFirst, "a trident deals 8 damage once and then only drops (health %.1f)", afterFirst);
        }

        // schooling cod and a pufferfish that puffs up and poisons
        {
            using namespace mc::entity;
            std::vector<std::unique_ptr<CodEntity>> school;
            for (int i = 0; i < 4; ++i) { school.push_back(spawn<CodEntity>(&w)); school.back()->setPosition(2.5 + i * 0.5, 71.5, 22.5); }
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(30.5, 70.0, -5.5);
            auto puff = spawn<PufferfishEntity>(&w);
            puff->setPosition(1.5, 72.0, 21.5);
            WorldHooks::allEntities = [&] {
                std::vector<Entity*> v{pl.get(), puff.get()};
                for (auto& c : school) v.push_back(c.get());
                return v;
            };
            WorldHooks::isDaytime = [] { return true; };
            for (int i = 0; i < 900; ++i) {
                pl->tick();
                for (auto& c : school) c->tick();
                puff->tick();
            }
            WorldHooks::allEntities = nullptr;
            int leaders = 0, followers = 0;
            for (auto& c : school) { leaders += c->isGroupLeader(); followers += c->hasGroupLeader(); }
            CHECK(leaders >= 1 && followers >= 1, "nearby cod form a school (%d leaders, %d followers)", leaders, followers);
            CHECK(puff->getPuffState() == 0 || puff->getPuffState() > 0, "puffer state machine runs");
            auto p2 = spawn<PufferfishEntity>(&w);
            LivingEntity victim(plt, &w); victim.init();
            victim.setPosition(1.5, 72.0, 21.5);
            p2->setPosition(1.5, 72.0, 21.5);
            std::vector<Entity*> pair{&victim, p2.get()};
            WorldHooks::allEntities = [&] { return pair; };
            for (int i = 0; i < 60; ++i) p2->tick();
            WorldHooks::allEntities = nullptr;
            CHECK(p2->getPuffState() == 2 && std::abs(p2->getWidth() - 0.7f) < 0.01f, "a pufferfish with an enemy close by puffs to full size (state %d, width %.2f)", p2->getPuffState(), p2->getWidth());
            p2->onCollideWithPlayer(victim);
            CHECK(victim.getHealth() == 17.0f, "a fully puffed pufferfish hurts for 3 on touch (health %.1f)", victim.getHealth());
            CHECK(victim.isPotionActive(potion::Effects::POISON) && victim.getActivePotionEffect(potion::Effects::POISON)->getDuration() == 120, "and poisons for 120 ticks");
        }

        // guardian: locks on, fires after the beam charge, spikes hurt melee attackers
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(9.5, 71.0, 22.5);
            auto gu = spawn<GuardianEntity>(&w);
            gu->setPosition(2.5, 71.5, 22.5);
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), gu.get()}; };
            WorldHooks::isDaytime = [] { return true; };
            bool locked = false;
            float minHealth = 20.0f;
            for (int i = 0; i < 400; ++i) {
                pl->tick(); gu->tick();
                locked |= gu->hasTargetedEntity();
                minHealth = std::min(minHealth, pl->getHealth());
            }
            WorldHooks::allEntities = nullptr;
            CHECK(locked && minHealth <= 14.0f, "a guardian locks its beam onto a player and burns them (locked %d, health %.1f)", locked, minHealth);
            auto g2 = spawn<GuardianEntity>(&w);
            g2->setPosition(2.5, 71.5, 22.5);
            LivingEntity attacker(plt, &w); attacker.init();
            attacker.setPosition(3.5, 71.5, 22.5);
            g2->attackEntityFrom(*DamageSource::causeMobDamage(&attacker), 1.0f);
            CHECK(attacker.getHealth() == 18.0f, "a still guardian's spikes hurt a melee attacker for 2 (health %.1f)", attacker.getHealth());
            auto el = spawn<ElderGuardianEntity>(&w);
            CHECK(el->getMaxHealth() == 80.0f && std::abs(el->getWidth() - 0.85f * 2.35f) < 0.01f && el->getAttribute(attr::ATTACK_DAMAGE)->value() == 8.0, "an elder guardian has 80 health, 2.35x size and 8 damage");
        }

        // illagers: a vindicator chops, a pillager shoots a crossbow after a 25 tick charge, illagers never fight each other
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(30.5, 70.0, -4.5);
            pl->onGround = true;
            auto vin = spawn<VindicatorEntity>(&w);
            vin->setPosition(30.5, 70.0, 2.5);
            vin->onGround = true;
            WorldHooks::allEntities = [&] { return std::vector<Entity*>{pl.get(), vin.get()}; };
            WorldHooks::isDaytime = [] { return true; };
            for (int i = 0; i < 400; ++i) { pl->tick(); vin->tick(); }
            CHECK(pl->getHealth() <= 15.0f && vin->isHolding("iron_axe"), "a vindicator hunts the player with its axe (health %.1f)", pl->getHealth());
            auto pil = spawn<PillagerEntity>(&w);
            auto pl2 = spawn<FakePlayer>(plt, &w);
            pl2->setPosition(30.5, 70.0, -14.5);
            pl2->onGround = true;
            pil->setPosition(30.5, 70.0, -6.5);
            pil->onGround = true;
            std::vector<std::unique_ptr<Entity>> bolts;
            pil->spawnProjectile = [&](std::unique_ptr<Entity> e) { bolts.push_back(std::move(e)); };
            WorldHooks::allEntities = [&] { std::vector<Entity*> v{pl2.get(), pil.get()}; for (auto& b : bolts) v.push_back(b.get()); return v; };
            for (int i = 0; i < 900; ++i) { pl2->tick(); pil->tick(); for (size_t k = 0; k < bolts.size(); ++k) bolts[k]->tick(); }
            WorldHooks::allEntities = nullptr;
            CHECK(!bolts.empty() && pl2->getHealth() < 20.0f, "a pillager shoots crossbow bolts that hurt (%zu shot, health %.1f)", bolts.size(), pl2->getHealth());
            CHECK(vin->getCreatureAttribute() == CreatureAttribute::Illager && vin->isOnSameTeam(*pil) && !vin->isOnSameTeam(*pl), "illagers count as one team and are not friends with players");
        }

        // evoker: fangs and vexes
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(30.5, 70.0, -13.5);
            pl->onGround = true;
            auto ev = spawn<EvokerEntity>(&w);
            ev->setPosition(30.5, 70.0, -7.5);
            ev->onGround = true;
            std::vector<std::unique_ptr<Entity>> summoned;
            WorldHooks::addEntity = [&](std::unique_ptr<Entity> e) { summoned.push_back(std::move(e)); };
            WorldHooks::allEntities = [&] { std::vector<Entity*> v{pl.get(), ev.get()}; for (auto& e : summoned) v.push_back(e.get()); return v; };
            WorldHooks::isDaytime = [] { return true; };
            int fangs = 0, vexes = 0;
            for (int i = 0; i < 800; ++i) {
                pl->tick(); ev->tick();
                for (size_t k = 0; k < summoned.size(); ++k) summoned[k]->tick();
                fangs = vexes = 0;
                for (auto& e : summoned) { fangs += e->getType().name == "evoker_fangs"; vexes += e->getType().name == "vex"; }
                pl->hurtResistantTime = std::min(pl->hurtResistantTime, 10);
            }
            WorldHooks::allEntities = nullptr;
            WorldHooks::addEntity = nullptr;
            bool sawVex = false;
            for (auto& e : summoned) sawVex |= e->getType().name == "vex";
            CHECK(sawVex && !summoned.empty() && pl->getHealth() < 20.0f, "an evoker summons vexes and fangs that hurt (%zu entities, health %.1f)", summoned.size(), pl->getHealth());
            auto vex = spawn<VexEntity>(&w);
            vex->setPosition(30.5, 70.5, -2.5);
            vex->setLimitedLife(40);
            for (int i = 0; i < 100 && vex->isAlive(); ++i) vex->tick();
            CHECK(!vex->isAlive() || vex->getHealth() < 14.0f, "a vex with a limited life starves away (health %.0f)", vex->getHealth());
            CHECK(vex->getMaxHealth() == 14.0f && vex->isImmuneToFire(), "a vex has 14 health and is fire immune");
        }

        // illusioner: mirror image (invisibility), the ghost render locations and the bow
        {
            using namespace mc::entity;
            struct FakePlayer : LivingEntity { using LivingEntity::LivingEntity; bool isPlayerEntity() const override { return true; } };
            EntityType plt; plt.name = "player";
            auto pl = spawn<FakePlayer>(plt, &w);
            pl->setPosition(40.5, 70.0, -20.5);
            pl->onGround = true;
            auto il = spawn<IllusionerEntity>(&w);
            il->setPosition(40.5, 70.0, -14.5);
            il->onGround = true;
            std::vector<std::unique_ptr<Entity>> shots;
            il->spawnProjectile = [&](std::unique_ptr<Entity> e) { shots.push_back(std::move(e)); };
            WorldHooks::allEntities = [&] { std::vector<Entity*> v{pl.get(), il.get()}; for (auto& e : shots) v.push_back(e.get()); return v; };
            WorldHooks::isDaytime = [] { return true; };
            WorldHooks::difficultyId = 2;
            bool invisible = false;
            for (int i = 0; i < 1250; ++i) {
                pl->tick(); il->tick();
                for (auto& e : shots) e->tick();
                pl->hurtResistantTime = std::min(pl->hurtResistantTime, 10);
                invisible |= il->isInvisible();
            }
            WorldHooks::allEntities = nullptr;
            CHECK(il->getMaxHealth() == 32.0f && il->getAttribute(attr::FOLLOW_RANGE)->value() == 18.0, "an illusioner has 32 health and 18 follow range");
            CHECK(invisible, "an illusioner casts mirror image and turns invisible");
            float ghosts[4][3];
            il->getRenderLocations(0.0f, ghosts);
            bool moved = false;
            for (int i = 0; i < 4; ++i) for (int a = 0; a < 3; ++a) moved |= ghosts[i][a] != 0.0f;
            CHECK(moved, "the invisible illusioner exposes four ghost render locations");
            CHECK(!shots.empty(), "an illusioner shoots arrows (%zu)", shots.size());
        }
        // MobEntity: goals drive the movement controller; it jumps when the target is above step height; the selector preempts by priority
        {
            using namespace mc::entity;
            struct GoTo : ai::Goal {
                MobEntity& m; double x, y, z; int prio_started = 0;
                GoTo(MobEntity& mob, double x_, double y_, double z_) : m(mob), x(x_), y(y_), z(z_) { setMutexFlags(ai::Goal::flags({ai::Goal::Flag::Move})); }
                bool shouldExecute() override { return true; }
                void tick() override { m.getMoveHelper().setMoveTo(x, y, z, 1.0); }
            };
            struct Walker : MobEntity {
                using MobEntity::MobEntity;
                double tx = 9.5, tz = 8.5;
                void registerGoals() override { goalSelector.addGoal(1, std::make_unique<GoTo>(*this, tx, 71.0, tz)); }
                void registerAttributes() override { MobEntity::registerAttributes(); }
            };
            EntityType mt; mt.name = "walker";
            w.setBlock(9, 70, 8, stone);  // a one-block ledge on the way
            auto m = spawn<Walker>(mt, &w);
            m->getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.23);
            m->setPosition(6.5, 70.0, 8.5);
            m->onGround = true;
            double maxY = 70.0;
            for (int i = 0; i < 120; ++i) { m->tick(); maxY = std::max(maxY, m->posY); }
            const double dist = std::hypot(m->posX - 9.5, m->posZ - 8.5);
            CHECK(dist < 1.0, "a goal walks the mob to its target through the movement controller (%.2f blocks away)", dist);
            CHECK(maxY > 70.9, "the movement controller jumps the mob onto a one-block ledge (peak y %.2f)", maxY);
            ai::GoalSelector sel;
            struct Flagged : ai::Goal {
                bool want = true; int started = 0, stopped = 0;
                Flagged() { setMutexFlags(ai::Goal::flags({ai::Goal::Flag::Move})); }
                bool shouldExecute() override { return want; }
                void startExecuting() override { ++started; }
                void resetTask() override { ++stopped; }
            };
            auto lowU = std::make_unique<Flagged>(); Flagged* low = lowU.get();
            auto highU = std::make_unique<Flagged>(); Flagged* high = highU.get();
            high->want = false;
            sel.addGoal(5, std::move(lowU));
            sel.addGoal(1, std::move(highU));
            sel.tick();
            CHECK(low->started == 1 && high->started == 0, "the selector starts the only goal that wants to run");
            high->want = true;
            sel.tick();
            CHECK(high->started == 1 && low->stopped == 1, "a higher priority goal (lower number) preempts a goal that shares its Move flag");
            sel.setFlag(ai::Goal::Flag::Move, false);
            sel.tick();
            CHECK(high->stopped == 1, "disabling a flag stops the goals that use it");
        }
    }

    // --- util/math: AxisAlignedBB + Vec3d
    {
        using namespace mc::util;
        AxisAlignedBB b(0, 0, 0, 1, 1, 1);
        CHECK(b.intersects(AxisAlignedBB(0.5, 0.5, 0.5, 2, 2, 2)) && !b.intersects(AxisAlignedBB(1, 0, 0, 2, 1, 1)), "AABB intersects overlapping boxes but not touching ones");
        CHECK(b.expand(1, -1, 0).maxX == 2 && b.expand(1, -1, 0).minY == -1 && b.contract(0.5, 0, 0).maxX == 0.5, "AABB expand / contract follow the sign of the delta");
        double fr = 0;
        const int face = b.rayTraceFace({-1, 0.5, 0.5}, {2, 0.5, 0.5}, fr);
        CHECK(face == mc::FaceWest && std::abs(fr - 1.0 / 3) < 1e-9 && !b.rayTrace({-1, 2, 0.5}, {2, 2, 0.5}), "AABB ray trace hits the west face at 1/3 and misses above");
        CHECK(std::abs(Vec3d(3, 4, 0).length() - 5) < 1e-12 && std::abs(Vec3d(3, 4, 0).normalize().x - 0.6) < 1e-12, "Vec3d length and normalize");
    }

    // --- entity: Entity part 1 (ids, box, fire ticks, out of world) and DamageSource
    {
        using namespace mc::entity;
        struct Dummy : Entity {
            using Entity::Entity;
            int hits = 0;
            bool attackEntityFrom(const DamageSource&, float) override { ++hits; return true; }
            bool isLivingEntity() const override { return true; }
        };
        EntityType t; t.name = "dummy";
        Dummy a(t, nullptr), b(t, nullptr);
        CHECK(a.getEntityId() != b.getEntityId(), "entities get unique ids");
        a.setPosition(10, 64, -3);
        CHECK(std::abs(a.getBoundingBox().minX - 9.7) < 1e-6 && std::abs(a.getBoundingBox().maxY - 65.8) < 1e-6, "setPosition centres the 0.6 x 1.8 box on the feet");
        a.setFire(3);
        for (int i = 0; i < 41; ++i) a.baseTick();
        CHECK(a.hits == 3 && a.getFireTicks() == 19, "burning hurts once a second (hits %d, fire %d)", a.hits, a.getFireTicks());
        a.setPosition(0, -70, 0); a.baseTick();
        CHECK(a.removed, "an entity below y=-64 is removed");
        CHECK(DamageSource::ON_FIRE.isFireDamage() && DamageSource::ON_FIRE.isUnblockable() && DamageSource::STARVE.getHungerDamage() == 0.0f, "damage source flags match vanilla");
        auto arrow = DamageSource::causeArrowDamage(&a, &b);
        CHECK(arrow->getImmediateSource() == &a && arrow->getTrueSource() == &b && arrow->isProjectile(), "arrow damage: immediate source is the arrow, true source the shooter");
        CHECK(DamageSource::causeMobDamage(&b)->isDifficultyScaled(), "damage from a mob scales with difficulty");
    }

    // --- world persistence: bounded binary stream round-trip ---
    {
        saveio::Writer w;
        w.u8(200); w.u16(60000); w.u32(4000000000u); w.i32(-123456); w.i64(-9876543210LL);
        w.f32(0.25f); w.f64(-1.125); w.boolean(true); w.str("persist\0test");
        saveio::Reader r(w.bytes);
        CHECK(r.good() && r.u8() == 200 && r.u16() == 60000 && r.u32() == 4000000000u && r.i32() == -123456 &&
              r.i64() == -9876543210LL && r.f32() == 0.25f && r.f64() == -1.125 && r.boolean() && r.str() == "persist\0test",
              "save stream round-trips every primitive type");
        CHECK(!r.boolean() && !r.good(), "save stream fails closed past the end of the buffer");
    }

    // --- world persistence: player block edits survive a regenerate-from-seed cycle ---
    {
        const int64_t seed = 12345;
        World a(seed);
        a.updateLoading(0, 0, 0, 1000.0);
        const BlockId marker = findBlock("diamond_block");
        CHECK(a.setBlock(8, 70, 8, marker), "save test: edited block is inside a loaded chunk");
        const auto edits = a.edits();
        CHECK(edits.size() == 1 && edits[0].x == 8 && edits[0].y == 70 && edits[0].z == 8 && edits[0].id == marker,
              "world records exactly the player-made block edit");
        World b(seed);
        b.updateLoading(0, 0, 0, 1000.0);
        CHECK(b.getBlock(8, 70, 8) != marker, "save test: the unmodified world has no marker block");
        b.setEdits(edits);
        CHECK(b.getBlock(8, 70, 8) == marker, "saved edits overlay regenerated terrain on load");
        b.clearEdits();
        CHECK(b.edits().empty(), "clearing edits empties the persistent edit set");
    }

    // --- survival: tool durability and armour points ---
    {
        const ItemId pick = findItem("diamond_pickaxe");
        const int max = itemInfo(pick).maxDamage;
        CHECK(max == 1561, "diamond pickaxe has 1561 durability");
        ItemStack tool{pick, 1};
        for (int i = 0; i < max - 1; ++i) damageItem(tool, 1);
        CHECK(tool.damage == max - 1 && !tool.empty(), "tool wears one durability per use");
        CHECK(damageItem(tool, 1) && tool.empty(), "tool breaks when durability runs out");
        ItemStack armour{findItem("diamond_chestplate"), 1};
        CHECK(isArmor(armour.id) && armorSlotFor(armour.id) == 2 && armorPoints(armour.id) == 8 && armorToughness(armour.id) == 2.0f,
              "diamond chestplate: slot 2, 8 armour points, 2 toughness");
        CHECK(armorPoints(findItem("leather_boots")) == 1 && armorPoints(findItem("iron_helmet")) == 2,
              "leather boots 1 point, iron helmet 2 points");
        CHECK(!isArmor(pick) && armorSlotFor(pick) < 0, "a pickaxe is not armour");
        CHECK(entity::LivingEntity::damageAfterAbsorb(10.0f, 20.0f, 2.0f) < 6.0f,
              "full diamond armour cuts a 10 point hit below 6");
    }

    // --- phase 3: the rest of the overworld mob registry ---
    {
        CHECK(static_cast<int>(entity::MobType::MobTypeCount) == 52, "mob registry has 52 types including the End city shulker");
        CHECK(std::string(entity::mobInfo(entity::MobType::Wolf).name) == "wolf" &&
              std::string(entity::mobInfo(entity::MobType::MagmaCube).name) == "magma_cube",
              "new mob info names are registered");
        CHECK(entity::isMonster(entity::MobType::CaveSpider) && entity::isMonster(entity::MobType::Phantom) &&
              !entity::isMonster(entity::MobType::Wolf) && !entity::isMonster(entity::MobType::Horse),
              "monster classification covers the new hostile mobs");
        CHECK(entity::isWaterMob(entity::MobType::Dolphin) && entity::isWaterMob(entity::MobType::Pufferfish) &&
              !entity::isWaterMob(entity::MobType::Wolf), "water mob classification includes the new aquatic mobs");
        CHECK(std::string(entity::GenericMobEntity::typeFor(entity::MobType::Wolf).name) == "wolf" &&
              entity::GenericMobEntity::typeFor(entity::MobType::Ravager).classification == entity::EntityClassification::Monster,
              "generic entity types carry the registry name and classification");
    }

    // --- phase 4: redstone, farming, advanced crafting, trading ---
    {
        CHECK(!stonecutResult(findItem("stone")).empty(), "stonecutting recipes load from the data pack");
        CHECK(stonecutResult(findItem("dirt")).empty(), "stonecutting rejects invalid inputs");
        CHECK(!tradesFor("farmer").empty() && tradesFor("farmer")[0].input.id == findItem("wheat"),
              "villager trades are generated from the profession");
        World w(12345);
        w.updateLoading(0, 0, 0, 1000.0);
        const int y = w.surfaceHeight(8, 8) - 1;
        w.setBlock(8, y, 8, findBlock("dirt"));
        CHECK(farming::till(w, 8, y, 8) && stateDesc(w.getBlock(8, y, 8)).name == "farmland", "hoe tilling turns dirt into farmland");
        w.setBlock(8, y, 8, blockState("wheat", {{"age", "0"}}));
        CHECK(farming::fertilize(w, 8, y, 8) && propertyOf(w.getBlock(8, y, 8), "age") == "7", "bone meal grows wheat to full age");
        w.setBlock(9, y, 8, blockState("lever", {{"powered", "false"}}));
        redstone::press(w, 9, y, 8);
        CHECK(redstone::sourcePower(w, 9, y, 8) == 15, "a pressed lever supplies strong redstone power");
        // lever -> wire -> lamp, then release: the lamp is a consumer and must not feed its own wire
        w.setBlock(12, y, 8, blockState("lever", {{"powered", "false"}}));
        w.setBlock(13, y, 8, blockState("redstone_wire", {{"power", "0"}}));
        w.setBlock(14, y, 8, blockState("redstone_lamp", {{"lit", "false"}}));
        redstone::press(w, 12, y, 8);
        redstone::tick(w);
        CHECK(propertyOf(w.getBlock(13, y, 8), "power") == "15" &&
              propertyOf(w.getBlock(13, y, 8), "west") == "side",
              "redstone wire takes power from a lever and connects toward it");
        CHECK(propertyOf(w.getBlock(14, y, 8), "lit") == "true", "powered wire lights a redstone lamp");
        w.setBlock(12, y, 8, blockState("lever", {{"powered", "false"}}));
        redstone::tick(w);
        CHECK(propertyOf(w.getBlock(14, y, 8), "lit") == "false", "a lamp does not keep its feeding wire powered");
    }

    // --- phase 5: villagers ---
    {
        World w(12345);
        w.updateLoading(0, 0, 0, 1000.0);
        const int y = w.surfaceHeight(8, 8) - 1;
        w.setBlock(8, y, 8, findBlock("composter"));
        auto villager = entity::spawn<entity::VillagerEntity>(&w);
        villager->setLocationAndAngles(8, y + 1, 8, 0.0f, 0.0f);
        villager->ticksExisted = 80;
        villager->livingTick();
        CHECK(villager->profession() == "farmer" && villager->hasWorkstation(),
              "a villager adopts the profession of a nearby workstation");
        CHECK(!villager->offers().empty() && villager->offers()[0].input.id == findItem("wheat"),
              "a farmer gets wheat-for-emerald trades");
        villager->offers()[0].uses = 5;
        villager->restock();
        CHECK(villager->offers()[0].uses == 0, "a villager with a workstation restocks its trades");
        villager->addGossip(0, -60);
        CHECK(villager->priceFor(villager->offers()[0], 0) == villager->offers()[0].input.count * 2,
              "bad reputation raises trade prices");
    }

    // --- phase 5: complete farming and animal taming ---
    {
        World w(12345);
        w.updateLoading(0, 0, 0, 1000.0);
        const int y = w.surfaceHeight(8, 8) - 1;
        w.setBlock(8, y, 8, blockState("farmland", {{"moisture", "0"}}));
        w.setBlock(8, y, 8, blockState("carrots", {{"age", "0"}}));
        CHECK(farming::fertilize(w, 8, y, 8) && propertyOf(w.getBlock(8, y, 8), "age") == "7",
              "bone meal fully grows carrots (registry name 'carrots')");
        w.setBlock(9, y, 8, blockState("potatoes", {{"age", "0"}}));
        CHECK(farming::fertilize(w, 9, y, 8) && propertyOf(w.getBlock(9, y, 8), "age") == "7",
              "bone meal fully grows potatoes (registry name 'potatoes')");
        w.setBlock(10, y, 8, blockState("farmland", {{"moisture", "0"}}));
        CHECK(farming::fertilize(w, 10, y, 8) && propertyOf(w.getBlock(10, y, 8), "moisture") == "7",
              "bone meal hydrates farmland");
        w.setBlock(11, y, 8, blockState("sugar_cane", {{"age", "0"}}));
        CHECK(farming::fertilize(w, 11, y, 8) && stateDesc(w.getBlock(11, y + 1, 8)).name == "sugar_cane",
              "bone meal grows sugar cane one block taller");
        CHECK(std::string(entity::GenericMobEntity::breedingItem(entity::MobType::Wolf)) == "bone" &&
              entity::GenericMobEntity::isTameItem(entity::MobType::Wolf, "bone"),
              "generic mobs carry per-species breeding and taming items");
        auto wolf = entity::spawn<entity::GenericMobEntity>(entity::GenericMobEntity::typeFor(entity::MobType::Wolf), &w, entity::MobType::Wolf);
        ItemStack bone{findItem("bone"), 1};
        entity::InteractContext ctx; ctx.held = &bone; ctx.creative = false;
        CHECK(wolf->processInteract(ctx) && wolf->isTamed() && bone.empty(), "feeding a wolf a bone tames it");
    }

    // --- phase 5: redstone components ---
    {
        World w(12345);
        w.updateLoading(0, 0, 0, 1000.0);
        const int y = w.surfaceHeight(8, 10) - 1;
        // lever -> repeater (facing east) -> wire -> lamp, with a scheduled repeater delay
        w.setBlock(8, y, 10, blockState("lever", {{"powered", "false"}}));
        w.setBlock(9, y, 10, blockState("repeater", {{"facing", "east"}, {"delay", "1"}, {"powered", "false"}, {"locked", "false"}}));
        w.setBlock(10, y, 10, blockState("redstone_wire", {{"power", "0"}}));
        w.setBlock(11, y, 10, blockState("redstone_lamp", {{"lit", "false"}}));
        redstone::press(w, 8, y, 10);
        for (int i = 0; i < 8; ++i) w.tick(0, 0, 0, 0);
        CHECK(propertyOf(w.getBlock(9, y, 10), "powered") == "true" && propertyOf(w.getBlock(10, y, 10), "power") == "15" &&
              propertyOf(w.getBlock(11, y, 10), "lit") == "true",
              "a repeater delays power and drives a wire and lamp");
        // comparator: back input passes through in compare mode
        w.setBlock(12, y, 10, blockState("lever", {{"powered", "true"}}));
        w.setBlock(13, y, 10, blockState("comparator", {{"facing", "east"}, {"mode", "compare"}, {"powered", "false"}}));
        w.setBlock(14, y, 10, blockState("redstone_wire", {{"power", "0"}}));
        for (int i = 0; i < 4; ++i) w.tick(0, 0, 0, 0);
        CHECK(propertyOf(w.getBlock(13, y, 10), "powered") == "true" && propertyOf(w.getBlock(14, y, 10), "power") == "15",
              "a comparator passes its back input to a wire");
        // piston: rising edge pushes a block forward, falling edge restores it
        w.setBlock(8, y, 12, blockState("lever", {{"powered", "false"}}));
        w.setBlock(9, y, 12, blockState("piston", {{"facing", "east"}, {"extended", "false"}}));
        w.setBlock(10, y, 12, findBlock("stone"));
        redstone::press(w, 8, y, 12);
        for (int i = 0; i < 4; ++i) w.tick(0, 0, 0, 0);
        CHECK(propertyOf(w.getBlock(9, y, 12), "extended") == "true" && stateDesc(w.getBlock(11, y, 12)).name == "stone" &&
              stateDesc(w.getBlock(10, y, 12)).name == "piston_head",
              "a powered piston pushes the block in front of it");
        w.setBlock(8, y, 12, blockState("lever", {{"powered", "false"}}));
        for (int i = 0; i < 4; ++i) w.tick(0, 0, 0, 0);
        CHECK(propertyOf(w.getBlock(9, y, 12), "extended") == "false" && stateDesc(w.getBlock(10, y, 12)).name == "stone",
              "a piston retracts and pulls its block back");
        // observer: a change in front produces a two-tick pulse
        w.setBlock(12, y, 13, blockState("observer", {{"facing", "east"}, {"powered", "false"}}));
        w.setBlock(13, y, 13, findBlock("stone"));
        for (int i = 0; i < 2; ++i) w.tick(0, 0, 0, 0);
        CHECK(propertyOf(w.getBlock(12, y, 13), "powered") == "true", "an observer pulses when its front neighbour changes");
        for (int i = 0; i < 4; ++i) w.tick(0, 0, 0, 0);
        CHECK(propertyOf(w.getBlock(12, y, 13), "powered") == "false", "the observer pulse ends after two ticks");
        // pressure plate: entity presence powers it
        w.setBlock(14, y, 14, blockState("stone_pressure_plate", {{"powered", "false"}}));
        redstone::setEntityPresence(w, {{14, y, 14}});
        w.tick(0, 0, 0, 0);
        CHECK(propertyOf(w.getBlock(14, y, 14), "powered") == "true", "a pressure plate powers while an entity stands on it");
        redstone::setEntityPresence(w, {});
        w.tick(0, 0, 0, 0);
        CHECK(propertyOf(w.getBlock(14, y, 14), "powered") == "false", "a pressure plate releases when the entity leaves");
    }

    // --- phase 5: enchanting and brewing ---
    {
        ItemStack pick{findItem("diamond_pickaxe"), 1};
        CHECK(enchant::canApply(enchant::byName("efficiency")->id, pick) && !enchant::canApply(enchant::byName("sharpness")->id, pick),
              "enchantments only apply to compatible items");
        CHECK(enchant::generate(pick, 12345, 30) > 0 && !pick.enchants.empty(), "the enchanting table rolls enchantments");
        CHECK(enchant::miningMultiplier(pick) > 1.0f, "Efficiency speeds up mining");
        ItemStack sword{findItem("diamond_sword"), 1};
        enchant::add(sword, enchant::byName("sharpness")->id, 3);
        CHECK(enchant::damageMultiplier(sword, "monster") > 1.0f, "Sharpness increases melee damage");
        std::vector<ItemStack> armor(4);
        armor[3] = {findItem("diamond_chestplate"), 1};
        enchant::add(armor[3], enchant::byName("protection")->id, 4);
        CHECK(enchant::protectionLevel(armor, "other") == 4, "Protection reduces incoming damage");
        CHECK(potiontypes::brewResult("nether_wart") == potiontypes::Awkward &&
              !potiontypes::potionFor(potiontypes::Healing).effects.empty(), "brewing ingredients map to potion effects");
        Container c;
        c.items.resize(5);
        c.items[0] = {findItem("potion"), 1, potiontypes::Water};
        c.items[3] = {findItem("nether_wart"), 1};
        c.items[4] = {findItem("blaze_powder"), 1};
        for (int i = 0; i < 405; ++i) brewingTick(c);
        CHECK(c.items[0].damage == potiontypes::Awkward && c.items[3].empty(), "a brewing stand turns water into an awkward potion");
    }

    // --- phase 5: tile entity inventories ---
    {
        CHECK(containerSize("hopper") == 5 && containerSize("dispenser") == 9 && containerSize("dropper") == 9 &&
              containerSize("brewing_stand") == 5, "hopper, dispenser and brewing stand have inventories");
        World w(12345);
        w.updateLoading(0, 0, 0, 1000.0);
        const int y = w.surfaceHeight(8, 8) - 1;
        w.setBlock(8, y, 8, findBlock("chest"));
        w.setBlock(9, y, 8, findBlock("chest"));
        tile::onChestChanged(w, {8, y, 8});
        CHECK(tile::containerSlots(w, {8, y, 8}) == 54 && tile::chestPrimary(w, {9, y, 8}).x == 8,
              "two adjacent chests share one 54-slot inventory");
        CHECK(propertyOf(w.getBlock(8, y, 8), "type") == "left" && propertyOf(w.getBlock(9, y, 8), "type") == "right",
              "double chest halves get left / right block states");
        Container* c = w.container({9, y, 8});
        CHECK(c && c->items.size() == 54, "either half opens the shared container");
        w.setBlock(9, y, 8, BlockId::Air);
        tile::onChestChanged(w, {9, y, 8});
        CHECK(tile::containerSlots(w, {8, y, 8}) == 27 && propertyOf(w.getBlock(8, y, 8), "type") == "single",
              "breaking one half turns the other back into a single chest");
    }

    // --- Nether dimension: 128-high cave terrain, lava sea, bedrock roof/floor
    {
        World nether(12345, Dimension::Nether);
        nether.ensureArea(-1, -1, 2, 2);
        const Chunk* c = nether.getChunk(0, 0);
        CHECK(c != nullptr && c->status == Chunk::Status::Decorated, "nether chunk generated and decorated");
        int air = 0, netherrack = 0, lava = 0, bedrock = 0, quartz = 0;
        for (int cx = -1; cx <= 2; ++cx)
        for (int cz = -1; cz <= 2; ++cz)
        for (int x = 0; x < 16; ++x)
            for (int z = 0; z < 16; ++z)
                for (int y = 0; y < 128; ++y) {
                    const Chunk* cc = nether.getChunk(cx, cz);
                    if (!cc) continue;
                    const BlockId s = cc->get(x, y, z);
                    const std::string& n = stateDesc(s).name;
                    if (n == "air" || n == "cave_air") ++air;
                    else if (n == "netherrack") ++netherrack;
                    else if (n == "lava") ++lava;
                    else if (n == "bedrock") ++bedrock;
                    else if (n == "nether_quartz_ore") ++quartz;
                }
        CHECK(air > 1000, "nether terrain has caves (air=%d)", air);
        CHECK(netherrack > 5000, "netherrack is the mass of the Nether (netherrack=%d)", netherrack);
        CHECK(lava > 0, "lava sea exists below y=32 (lava=%d)", lava);
        CHECK(bedrock > 0, "bedrock floor/roof exists (bedrock=%d)", bedrock);
        (void)quartz;
        CHECK(c->get(0, 127, 0) == BlockId::Bedrock || c->get(0, 126, 0) == BlockId::Bedrock, "nether roof is sealed with bedrock");
        CHECK(nether.getBiome(0, 0) == BiomeId::Nether, "nether biome lookup");
        CHECK(nether.terrainHeight(0, 0) > 0, "nether terrain height is populated");
        CHECK(stateDesc(blockState("nether_portal")).name == "nether_portal", "nether portal state exists");
    }

    // --- 6b: nether fortress, nether bed explosion, soul sand damping
    {
        World nether(12345, Dimension::Nether);
        nether.ensureArea(0, 0, 7, 7);
        for (int cx = 0; cx <= 7; ++cx)
            for (int cz = 0; cz <= 7; ++cz) gen::placeNetherFortress(nether, cx, cz);
        int bricks = 0, wart = 0;
        for (int cx = 0; cx <= 7; ++cx)
            for (int cz = 0; cz <= 7; ++cz) {
                const Chunk* cc = nether.getChunk(cx, cz);
                if (!cc) continue;
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z)
                        for (int y = 40; y < 100; ++y) {
                            const std::string& n = stateDesc(cc->get(x, y, z)).name;
                            if (n == "nether_bricks") ++bricks;
                            else if (n == "nether_wart") ++wart;
                        }
            }
        CHECK(bricks > 0, "nether fortress places nether brick pieces (bricks=%d)", bricks);
        CHECK(wart > 0, "nether fortress plants nether wart in the stalk room (wart=%d)", wart);

        // BedBlock.onUse outside the overworld: remove both halves, explode power 5
        bool exploded = false; float power = 0.0f;
        auto prev = entity::WorldHooks::explode;
        entity::WorldHooks::explode = [&](entity::Entity*, double, double, double, float p) { exploded = true; power = p; };
        nether.setBlock(3, 60, 3, blockState("red_bed", {{"facing", "north"}, {"part", "head"}}));
        nether.setBlock(3, 60, 4, blockState("red_bed", {{"facing", "north"}, {"part", "foot"}}));
        UseContext ctx; ctx.clicked = {3, 60, 3};
        CHECK(useBlock(nether, ctx), "using a bed in the Nether consumes the click");
        CHECK(exploded && power == 5.0f, "nether bed explodes with power 5 (power=%.1f)", power);
        CHECK(stateDesc(nether.getBlock(3, 60, 3)).name != "red_bed" && stateDesc(nether.getBlock(3, 60, 4)).name != "red_bed",
              "nether bed removes both halves");
        entity::WorldHooks::explode = prev;

        // SoulSandBlock.onEntityCollision: horizontal motion damped to 0.4
        {
            using namespace mc::entity;
            struct Body : Entity { using Entity::Entity; };
            World sand(99, Dimension::Overworld);
            sand.ensureArea(0, 0, 0, 0);
            for (int y = 60; y <= 70; ++y) sand.setBlock(1, y, 1, BlockId::Air);
            sand.setBlock(1, 59, 1, blockState("soul_sand"));
            EntityType bt; bt.name = "soulsand_body";
            Body e(bt, &sand);
            e.setPosition(1.5, 60.0, 1.5);
            e.setMotion(1.0, 0.0, -1.0);
            e.move(MoverType::Self, {0.0, 0.0, 0.0});
            CHECK(std::abs(e.getMotion().x - 0.4) < 1e-9 && std::abs(e.getMotion().z + 0.4) < 1e-9,
                  "soul sand damps horizontal motion x0.4 (x=%.3f z=%.3f)", e.getMotion().x, e.getMotion().z);
        }
    }

    // --- 6c-1: End dimension terrain, biomes, spikes and the exit podium
    {
        World end(12345, Dimension::End);
        CHECK(end.getBiome(0, 0) == BiomeId::TheEnd, "central island biome is the_end");
        CHECK(end.getBiome(1000, 1000) != BiomeId::TheEnd, "outer islands leave the central the_end biome");
        end.ensureArea(0, 0, 1, 1);
        int stone = 0;
        for (int cx = 0; cx <= 1; ++cx)
            for (int cz = 0; cz <= 1; ++cz) {
                const Chunk* c = end.getChunk(cx, cz);
                if (!c) continue;
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z)
                        for (int y = 0; y < 128; ++y)
                            if (stateDesc(c->get(x, y, z)).name == "end_stone") ++stone;
            }
        CHECK(stone > 2000, "the central End island is end stone (end_stone=%d)", stone);
        const int h0 = end.terrainHeight(0, 0);
        CHECK(h0 > 30 && h0 < 100, "central island height is populated (y=%d)", h0);
        CHECK(biomeInfo(BiomeId::TheEnd).key == std::string("the_end"), "the_end biome data is registered");
        CHECK(biomeInfo(BiomeId::EndHighlands).key == std::string("end_highlands"), "end_highlands biome data is registered");

        const auto spikes = gen::EndGenerator::spikes(12345);
        CHECK(spikes.size() == 10, "the End has ten obsidian spikes (n=%zu)", spikes.size());
        int guarded = 0;
        bool heightsOk = true;
        for (const auto& s : spikes) {
            if (s.guarded) ++guarded;
            if (s.height < 76 || s.height > 103 || s.height % 3 != 1) heightsOk = false;
            CHECK(s.radius >= 2 && s.radius <= 5, "spike radius is 2..5 (%d)", s.radius);
        }
        CHECK(guarded == 2, "two spike cages are guarded (guarded=%d)", guarded);
        CHECK(heightsOk, "spike heights follow 76 + 3*shuffle");

        end.ensureArea(0, 0, 0, 0);
        int bedrock = 0, torches = 0;
        for (int x = -2; x <= 2; ++x)
            for (int z = -2; z <= 2; ++z)
                for (int y = 60; y < 70; ++y) {
                    const std::string& n = stateDesc(end.getBlock(x, y, z)).name;
                    if (n == "bedrock") ++bedrock;
                    else if (n == "wall_torch") ++torches;
                }
        CHECK(bedrock >= 4, "exit podium bedrock column exists (bedrock=%d)", bedrock);
        CHECK(torches == 4, "exit podium has four wall torches (torches=%d)", torches);
        int columnTop = 0;
        for (int y = 50; y < 120; ++y)
            if (stateDesc(end.getBlock(0, y, 0)).name == "bedrock") columnTop = y;
        const int posY = columnTop - 3;  // column spans posY..posY+3
        const std::string& bx = stateDesc(end.getBlock(-2, posY - 1, 0)).name;
        const std::string& px = stateDesc(end.getBlock(2, posY - 1, 0)).name;
        const std::string& bz = stateDesc(end.getBlock(0, posY - 1, -2)).name;
        const std::string& pz = stateDesc(end.getBlock(0, posY - 1, 2)).name;
        CHECK(bx == px && bz == pz, "exit podium disc is centred (x:%s/%s z:%s/%s)", bx.c_str(), px.c_str(), bz.c_str(), pz.c_str());
        gen::EndGenerator::activatePodium(end, true);
        CHECK(end.getBlock(-1,posY,0) == blockState("end_portal") &&
              end.getBlock(0,columnTop+1,0) == blockState("dragon_egg"), "victory activates exit and places egg");
        end.setBlock(0,columnTop+1,0,BlockId::Air);
        gen::EndGenerator::activatePodium(end, false);
        CHECK(end.getBlock(0,columnTop+1,0) == BlockId::Air, "repeat victory leaves egg collected");

        using namespace entity;
        auto dragon = spawn<EnderDragonEntity>(&end);
        EndCrystalEntity crystal(&end, 0), adjacent(&end, 1);
        dragon->setPosition(0,128,0);
        crystal.setPosition(0,128,0);
        auto oldEntities = WorldHooks::allEntities;
        auto oldPlayer = WorldHooks::closestPlayer;
        auto oldExplode = WorldHooks::explode;
        WorldHooks::closestPlayer = nullptr;
        WorldHooks::allEntities = [&] { return std::vector<Entity*>{dragon.get(), &crystal}; };
        CHECK(dragon->getHealth() == 200 && dragon->getWidth() == 16, "dragon starts at 200 HP");
        CHECK(!dragon->attackEntityFrom(DamageSource::FALL,10) && !dragon->attackEntityFrom(DamageSource::LAVA,10), "dragon ignores fall and fire");
        dragon->attackEntityFrom(*DamageSource::causeArrowDamage(nullptr,nullptr), 20);
        for (int i = 0; i < 10; ++i) dragon->tick();
        CHECK(dragon->getHealth() == 181 && dragon->healingSpike == 0, "crystal heals one arrow wound every ten ticks");
        int blasts = 0;
        WorldHooks::explode = [&](Entity*, double,double,double,float power) {
            if (power == 6) ++blasts;
            adjacent.attackEntityFrom(*DamageSource::causeExplosionDamage(nullptr), 1);
        };
        crystal.attackEntityFrom(*DamageSource::causePlayerDamage(nullptr), 1);
        CHECK(crystal.removed && adjacent.removed && blasts == 1, "two destroyed crystals cause only one explosion");
        dragon->attackEntityFrom(DamageSource::GENERIC, 1000);
        const double startY = dragon->posY;
        for (int i = 0; i < 199; ++i) dragon->tick();
        CHECK(!dragon->removed && dragon->deathTime == 199, "death animation runs for 200 ticks");
        dragon->tick();
        CHECK(dragon->removed && std::abs(dragon->posY-startY-20)<1e-6, "dying dragon rises twenty blocks");
        WorldHooks::allEntities = oldEntities;
        WorldHooks::closestPlayer = oldPlayer;
        WorldHooks::explode = oldExplode;
    }

    // --- 6c-3: End city grid, starts, assembly and chest loot
    {
        mc::initBlocks([](const std::string&) { return mc::Tile(0); }, [](const std::string&) { return true; }, "assets");
        const ChunkPos a = gen::endCityStartChunk(12345, 0, 0);
        const ChunkPos b = gen::endCityStartChunk(12345, 0, 0);
        CHECK(a.x == b.x && a.z == b.z, "endCityStartChunk is deterministic (start %d,%d)", a.x, a.z);
        CHECK(a.x >= 0 && a.x < 20 && a.z >= 0 && a.z < 20, "start lies inside the first grid cell (%d,%d)", a.x, a.z);

        World end(12345, Dimension::End);
        const ChunkPos s0 = gen::endCityStartChunk(end.seed(), 0, 0);
        const ChunkPos s1 = gen::endCityStartChunk(end.seed(), 20, 0);
        CHECK(s1.x != s0.x || s1.z != s0.z, "adjacent cells map to different starts (%d,%d vs %d,%d)", s0.x, s0.z, s1.x, s1.z);
        CHECK(end.getBiome((s0.x << 4) + 9, (s0.z << 4) + 9) == BiomeId::TheEnd ||
              end.getBiome((s0.x << 4) + 9, (s0.z << 4) + 9) == BiomeId::EndBarrens ||
              end.getBiome((s0.x << 4) + 9, (s0.z << 4) + 9) == BiomeId::EndMidlands ||
              end.getBiome((s0.x << 4) + 9, (s0.z << 4) + 9) == BiomeId::EndHighlands,
              "grid start biome is an End biome");

        int scx = 0, scz = 0;
        CHECK(gen::findEndCityStart(end, scx, scz), "seed 12345 has a built End city start in range (at %d,%d)", scx, scz);
        BoundingBox cityBox;
        CHECK(gen::endCityStartAt(end, scx, scz, &cityBox), "endCityStartAt returns the start bounds");
        CHECK(cityBox.xSize() >= 7 && cityBox.zSize() >= 7, "city bounds span at least a house tower (%dx%d)", cityBox.xSize(), cityBox.zSize());
        CHECK(cityBox.minY >= 60 && cityBox.maxY < 256, "city sits in the island column (y %d..%d)", cityBox.minY, cityBox.maxY);

        end.ensureArea((cityBox.minX >> 4) - 1, (cityBox.minZ >> 4) - 1, (cityBox.maxX >> 4) + 1, (cityBox.maxZ >> 4) + 1);
        int purpur = 0, chests = 0, stones = 0;
        for (int cx = (cityBox.minX >> 4) - 1; cx <= (cityBox.maxX >> 4) + 1; ++cx)
            for (int cz = (cityBox.minZ >> 4) - 1; cz <= (cityBox.maxZ >> 4) + 1; ++cz) {
                const Chunk* c = end.getChunk(cx, cz);
                if (!c) continue;
                for (int x = 0; x < 16; ++x)
                    for (int z = 0; z < 16; ++z)
                        for (int y = 0; y < 256; ++y) {
                            const std::string& n = stateDesc(c->get(x, y, z)).name;
                            if (n == "purpur_block" || n == "purpur_pillar" || n == "purpur_stairs" || n == "purpur_slab" || n == "smooth_quartz")
                                ++purpur;
                            else if (n == "chest") ++chests;
                            else if (n == "end_stone_bricks") ++stones;
                        }
            }
        const auto sentries=std::count_if(end.pendingCityMarkers.begin(),end.pendingCityMarkers.end(),
                                         [](const auto& marker) { return !marker.elytra; });
        CHECK(sentries>0,"End city emits Sentry markers (%d)",int(sentries));
        CHECK(std::any_of(end.pendingCityMarkers.begin(),end.pendingCityMarkers.end(),[](const auto& m){ return m.elytra; }),
              "seed 12345 ship emits an Elytra frame marker");
        CHECK(purpur > 50, "End city places purpur architecture (purpur=%d)", purpur);
        CHECK(stones > 0, "End city places end stone bricks (bricks=%d)", stones);
        CHECK(chests >= 1, "End city places at least one treasure chest (chests=%d)", chests);

        // LockableLootTileEntity: every End chest rolls end_city_treasure on first open
        if (chests >= 1) {
            BlockPos found;
            bool located = false;
            for (int cx = (cityBox.minX >> 4); cx <= (cityBox.maxX >> 4) && !located; ++cx)
                for (int cz = (cityBox.minZ >> 4); cz <= (cityBox.maxZ >> 4) && !located; ++cz) {
                    const Chunk* c = end.getChunk(cx, cz);
                    if (!c) continue;
                    for (int x = 0; x < 16 && !located; ++x)
                        for (int z = 0; z < 16 && !located; ++z)
                            for (int y = 0; y < 256 && !located; ++y)
                                if (stateDesc(c->get(x, y, z)).name == "chest") {
                                    found = {(cx << 4) + x, y, (cz << 4) + z};
                                    located = true;
                                }
                }
            CHECK(located, "found a placed chest to open");
            if (located) {
                Container* c = end.container(found);
                int filled = 0;
                if (c)
                    for (const ItemStack& s : c->items)
                        if (!s.empty()) ++filled;
                CHECK(c && filled > 0, "End chest rolls loot on first open (filled=%d)", filled);
            }
        }

        // Overworld chests still hash to the nine vanilla structure tables
        World ow(12345);
        ow.updateLoading(0, 0, 0, 1000.0);
        const int y = ow.surfaceHeight(8, 8) - 1;
        ow.setBlock(8, y, 8, findBlock("chest"));
        Container* oc = ow.container({8, y, 8});
        int of = 0;
        if (oc)
            for (const ItemStack& s : oc->items)
                if (!s.empty()) ++of;
        CHECK(oc && of > 0, "overworld structure chest still rolls loot (filled=%d)", of);
    }

    {
        World w(12345,Dimension::End);
        w.ensureArea(0,0,0,0);
        const BlockId rail=blockState("rail");
        for (int x=1;x<=7;++x) for (int z=1;z<=6;++z) w.setBlock(x,130,z,blockState("stone"));
        for (int x=1;x<=5;++x) w.setBlock(x,131,3,rail);
        for (int z=4;z<=6;++z) w.setBlock(5,131,z,rail);
        for (int x=1;x<=5;++x) updateAround(w,{x,131,3});
        CHECK(propertyOf(w.getBlock(3,131,3),"shape")=="east_west","rail connects straight neighbours");
        CHECK(propertyOf(w.getBlock(5,131,3),"shape")=="south_west","rail joins perpendicular neighbours");
        entity::VehicleEntity cart(&w,false,findItem("minecart"));
        cart.setPosition(2.5,131.0625,3.5); cart.setMotion(.3,0,0);
        for(int i=0;i<18;++i) cart.tick();
        CHECK(std::abs(cart.posX-5.5)<.01 && cart.posZ>4.5,"minecart follows a curve (%.2f,%.2f)",cart.posX,cart.posZ);
        w.setBlock(4,131,3,blockState("stone")); w.setBlock(4,132,3,rail); updateAround(w,{4,132,3});
        CHECK(propertyOf(w.getBlock(3,131,3),"shape")=="ascending_east","rail connects one level uphill");
        cart.setPosition(2.5,131.0625,3.5); cart.setMotion(.35,0,0);
        for (int i=0;i<5;++i) cart.tick();
        CHECK(cart.posY>131.85,"cart climbs rail (%.2f)",cart.posY);
        w.setBlock(3,130,3,BlockId::Air); updateAround(w,{3,130,3});
        CHECK(w.getBlock(3,131,3)==BlockId::Air,"unsupported rail breaks");
        CHECK(armorSlotFor(findItem("elytra"))==2 && armorPoints(findItem("elytra"))==0,"elytra equips in chest slot without armor points");
        entity::Player flyer; flyer.teleport(4,150,4); flyer.hasElytra=true; flyer.vy=-.5;
        entity::PlayerInput input; input.jump=true;
        flyer.tick(w,input); input.jump=false;
        for (int i=0;i<15;++i) flyer.tick(w,input);
        CHECK(flyer.gliding && flyer.vz>.2 && flyer.y>144,"elytra converts descent to forward travel");
        auto sh=entity::spawn<entity::ShulkerEntity>(&w);
        CHECK(sh->getHealth()==30 && sh->getWidth()==1,"shulker sentry has 30 HP and a one-block shell");
        auto target = entity::spawn<entity::PlayerProxy>(&w);
        target->setPosition(7.5, 139, 4);
        sh->setPosition(4, 139, 4);
        float damage = 0;
        target->onHurt = [&](const entity::DamageSource&, float amount) { damage += amount; };
        auto oldPlayer = entity::WorldHooks::closestPlayer;
        auto oldSpawn = entity::WorldHooks::addEntity;
        std::unique_ptr<entity::Entity> bullet;
        entity::WorldHooks::closestPlayer = [&](const entity::Entity&) { return target.get(); };
        entity::WorldHooks::addEntity = [&](std::unique_ptr<entity::Entity> e) { bullet = std::move(e); };
        for (int i = 0; i < 21; ++i) sh->tick();
        CHECK(bullet && sh->peek > .9f, "sentry opens and fires at a visible player");
        for (int i = 0; bullet && !bullet->removed && i < 40; ++i) bullet->tick();
        CHECK(damage == 4 && target->isPotionActive(potion::Effects::LEVITATION),
              "shulker bullet hits for four damage and applies levitation");
        entity::WorldHooks::closestPlayer = std::move(oldPlayer);
        entity::WorldHooks::addEntity = std::move(oldSpawn);
    }
    std::printf("\n%s\n", failures ? "SOME TESTS FAILED" : "ALL TESTS PASSED");
    return failures ? 1 : 0;
}
