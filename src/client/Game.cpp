#include "client/Game.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <random>
#include <thread>

#include <raymath.h>
#include <rlgl.h>

#include "client/BitmapFont.hpp"
#include "client/MobRenderer.hpp"
#include "client/TextureAtlas.hpp"
#include "world/BlockBehaviour.hpp"
#include "world/Item.hpp"
#include "world/BlockModel.hpp"
#include "world/Fluids.hpp"
#include "core/MathHelper.hpp"
#include "entity/boss/EnderDragonEntity.hpp"
#include "entity/boss/EndCrystalEntity.hpp"
#include "entity/monster/IllusionerEntity.hpp"
#include "entity/projectile/EvokerFangsEntity.hpp"
#include "potion/Effects.hpp"
#include "client/Sound.hpp"
#include "client/Particles.hpp"
#include "world/Redstone.hpp"
#include "world/Farming.hpp"
#include "world/TileEntities.hpp"
#include "world/Template.hpp"
#include "world/gen/EndCity.hpp"
#include "entity/passive/VillagerEntity.hpp"

namespace mc::client {

namespace {

constexpr double kTickSeconds = 0.05;  // 20 ticks per second
constexpr double kReach = 5.0;
constexpr float kFov = 70.0f;

Color lerpColor(Color a, Color b, float t) {
    auto l = [&](unsigned char x, unsigned char y) { return static_cast<unsigned char>(x + (y - x) * t); };
    return {l(a.r, b.r), l(a.g, b.g), l(a.b, b.b), 255};
}

const char* facingName(float yaw) {
    const float y = std::fmod(std::fmod(yaw, 360.0f) + 360.0f, 360.0f);
    if (y < 45 || y >= 315) return "south (+Z)";
    if (y < 135) return "west (-X)";
    if (y < 225) return "north (-Z)";
    return "east (+X)";
}

void lookVector(float yaw, float pitch, double out[3]) {
    const double yr = yaw * math::kDegToRad, pr = pitch * math::kDegToRad;
    out[0] = -std::sin(yr) * std::cos(pr);
    out[1] = -std::sin(pr);
    out[2] = std::cos(yr) * std::cos(pr);
}

}  // namespace

// --test-mob: registry names the entity bridge and the old Mob list both know
bool Game::mobTypeByName(const std::string& n, entity::MobType& out) {
    static const std::pair<const char*, entity::MobType> kNames[] = {
        {"pig", entity::MobType::Pig}, {"cow", entity::MobType::Cow}, {"sheep", entity::MobType::Sheep},
        {"chicken", entity::MobType::Chicken}, {"mooshroom", entity::MobType::Mooshroom}, {"rabbit", entity::MobType::Rabbit},
        {"squid", entity::MobType::Squid}, {"cod", entity::MobType::Cod}, {"salmon", entity::MobType::Salmon},
        {"bat", entity::MobType::Bat}, {"zombie", entity::MobType::Zombie}, {"skeleton", entity::MobType::Skeleton},
        {"creeper", entity::MobType::Creeper}, {"spider", entity::MobType::Spider}, {"husk", entity::MobType::Husk},
        {"stray", entity::MobType::Stray}, {"wither_skeleton", entity::MobType::WitherSkeleton}, {"slime", entity::MobType::Slime},
        {"enderman", entity::MobType::Enderman}, {"witch", entity::MobType::Witch}, {"drowned", entity::MobType::Drowned},
        {"vindicator", entity::MobType::Vindicator}, {"pillager", entity::MobType::Pillager}, {"evoker", entity::MobType::Evoker},
        {"vex", entity::MobType::Vex}, {"illusioner", entity::MobType::Illusioner},
        {"wolf", entity::MobType::Wolf}, {"ocelot", entity::MobType::Ocelot}, {"cat", entity::MobType::Ocelot},
        {"horse", entity::MobType::Horse}, {"donkey", entity::MobType::Donkey}, {"mule", entity::MobType::Mule},
        {"llama", entity::MobType::Llama}, {"panda", entity::MobType::Panda}, {"polar_bear", entity::MobType::PolarBear},
        {"dolphin", entity::MobType::Dolphin}, {"turtle", entity::MobType::Turtle}, {"pufferfish", entity::MobType::Pufferfish},
        {"tropical_fish", entity::MobType::TropicalFish}, {"cave_spider", entity::MobType::CaveSpider},
        {"zombie_villager", entity::MobType::ZombieVillager}, {"silverfish", entity::MobType::Silverfish},
        {"endermite", entity::MobType::Endermite}, {"guardian", entity::MobType::Guardian}, {"phantom", entity::MobType::Phantom},
        {"ravager", entity::MobType::Ravager}, {"magma_cube", entity::MobType::MagmaCube}, {"villager", entity::MobType::Villager},
        {"iron_golem", entity::MobType::IronGolem},
        {"zombie_pigman", entity::MobType::ZombiePigman}, {"ghast", entity::MobType::Ghast}, {"blaze", entity::MobType::Blaze}, {"shulker", entity::MobType::Shulker},
    };
    for (const auto& [name, type] : kNames)
        if (n == name) { out = type; return true; }
    return false;
}

Game::Game(GameConfig config) : cfg_(std::move(config)) {
    worldName_ = cfg_.worldName.empty() ? "New World" : cfg_.worldName;
    if (!cfg_.seedGiven) cfg_.seed = static_cast<int64_t>(std::random_device{}()) << 8 ^ std::random_device{}();
    time_ = cfg_.startTime;

    SetTraceLogLevel(LOG_WARNING);
    SetConfigFlags(FLAG_WINDOW_RESIZABLE | FLAG_VSYNC_HINT);
    InitWindow(cfg_.width, cfg_.height, "Minecraft 1.14 - C++ / raylib port");
    SetExitKey(KEY_NULL);
    SetTargetFPS(0);
    sound::init();
    sound::setMasterVolume(settings_.soundVolume);

    // Locate the resource pack (the unpacked `assets` folder of a vanilla jar).
    std::vector<std::string> candidates;
    if (!cfg_.assets.empty()) candidates.push_back(cfg_.assets);
    const std::string appDir = GetApplicationDirectory();
    for (const char* c : {"assets", "../assets", "../../assets", "mc_assets", "../mc_assets", "minecraftassets", "../minecraftassets"}) candidates.push_back(c);
    candidates.push_back(appDir + "assets");
    candidates.push_back(appDir + "../assets");
    atlas_ = std::make_unique<TextureAtlas>();
    std::string error, lastError;
    bool ok = false;
    for (const std::string& c : candidates) {  // a folder with textures/, or one whose assets/ has it (jar layout)
        if ((ok = atlas_->init(c, lastError))) break;
        if ((ok = atlas_->init(c + "/assets", lastError))) break;
    }
    particles::init(atlas_->texture());
    if (!ok) {
        std::fprintf(stderr, "Could not load the resource pack: %s\nPass --assets <folder> (the folder containing textures/).\n", lastError.c_str());
        CloseWindow();
        std::exit(1);
    }
    initBlocks([&](const std::string& n) { return atlas_->tile(n); }, [&](const std::string& n) { return atlas_->exists(n); }, atlas_->root());
    initItems([&](const std::string& n) { return atlas_->tile(n); }, atlas_->root());
    for (int i = 0; i < 10; ++i) crack_[i] = atlas_->tile("destroy_stage_" + std::to_string(i));
    fluidState(BlockId::Air);  // builds the fluid tables before mesh workers read them
    atlas_->finalize();
    hud::load(atlas_->root());
    loadMobTextures(atlas_->root());
    sky_renderer_ = std::make_unique<SkyRenderer>();
    sky_renderer_->load(atlas_->root());

    // creative inventory: every item that has a creative tab, in registry order (like the vanilla tabs)
    for (int i = 1; i < itemCount(); ++i)
        if (itemInfo(static_cast<ItemId>(i)).group[0]) inventory_.push_back(static_cast<ItemId>(i));
    camera_.up = {0, 1, 0};
    camera_.fovy = kFov;
    camera_.projection = CAMERA_PERSPECTIVE;
}

// InventoryScreen.drawEntityOnScreen: the player in the black box, following the mouse
void Game::drawInventoryPlayer() {
    const int s = hud::guiScale(GetScreenWidth(), GetScreenHeight());
    const int w = 49 * s, h = 70 * s;
    if (previewRt_.id == 0 || previewRt_.texture.width != w) {
        if (previewRt_.id) UnloadRenderTexture(previewRt_);
        previewRt_ = LoadRenderTexture(w, h);
    }
    const float panelX = (GetScreenWidth() - 176.0f * s) / 2, panelY = (GetScreenHeight() - 166.0f * s) / 2;
    const Vector2 m = GetMousePosition();
    const float mx = (panelX + 51.0f * s - m.x) / s, my = (panelY + 75.0f * s - 50.0f * s - m.y) / s;
    PlayerPose pose;
    pose.elytra=armor_[2].id==findItem("elytra"); pose.gliding=player_.gliding;
    pose.bodyYaw = -std::atan(mx / 40.0f) * 20.0f;
    pose.headYaw = -std::atan(mx / 40.0f) * 40.0f;
    pose.pitch = -std::atan(my / 40.0f) * 20.0f;
    pose.age = static_cast<float>(time_);
    // screen mapping: translate(posX, posY) scale(-30, 30, 30) rotate(180, z) == diag(30, -30, 30), in RT pixels
    const float k = 30.0f * s;
    const float root[12] = {k, 0, 0, 25.0f * s, 0, -k, 0, 67.0f * s, 0, 0, k, 0};
    BeginTextureMode(previewRt_);
    ClearBackground(BLANK);
    rlMatrixMode(RL_PROJECTION);
    rlLoadIdentity();
    rlOrtho(0, w, h, 0, -1000.0, 1000.0);
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();
    rlEnableDepthTest();
    drawPlayer(root, pose, 1.0f, true);
    rlDisableDepthTest();
    EndTextureMode();
    DrawTexturePro(previewRt_.texture, {0, 0, static_cast<float>(w), static_cast<float>(-h)}, {panelX + 26.0f * s, panelY + 8.0f * s, static_cast<float>(w), static_cast<float>(h)},
                   {0, 0}, 0, WHITE);
}

// A new world: generator, renderer and a fresh player (CreateWorldScreen -> Minecraft.launchIntegratedServer)
void Game::startWorld() {
    // A save for this world name wins over the command-line seed: terrain is regenerated from the saved seed and
    // the player edits are overlaid when their chunks are generated.
    const std::string path = savePath();
    int64_t savedSeed = 0, savedTime = 0;
    double sx = 0, sy = 0, sz = 0;
    Dimension savedDimension = Dimension::Overworld;
    const bool hasSave = peekSave(path, savedSeed, sx, sy, sz, savedTime, savedDimension);
    const auto launchConfig = cfg_;
    if (hasSave) {
        cfg_.seed = savedSeed; cfg_.seedGiven = true;
        cfg_.hasSpawn = true; cfg_.hasSpawnY = true;
        cfg_.spawnX = math::floorInt(sx); cfg_.spawnY = math::floorInt(sy); cfg_.spawnZ = math::floorInt(sz);
    }
    endDragonDefeated_ = pendingDragonDeath_ = false;
    endDragonHealth_ = 200;
    endDeathTicks_ = endGatewayIndex_ = xp_ = xpLevel_ = 0;
    endCrystalMask_ = 1023;
    endGateways_.clear();
    ridingId_ = -1;
    spawnedCityMarkers_.clear();
    for (auto& list : parkedEntities_) list.clear();
    dimension_ = savedDimension;
    for (int i = 0; i < 3; ++i)
        dimensionWorlds_[i] = std::make_unique<World>(cfg_.seed, static_cast<Dimension>(i));
    world_ = dimensionWorlds_[static_cast<int>(savedDimension)].get();
    const int threads = std::clamp(static_cast<int>(std::thread::hardware_concurrency()) - 1, 1, 4);
    renderer_ = std::make_unique<WorldRenderer>(*world_, atlas_->texture(), threads);
    player_ = entity::Player{};
    player_.yaw = cfg_.yaw;
    mobs_.clear(); drops_.clear(); mobChunks_.clear(); entities_.clear(); targetEntity_ = -1;
    setupEntities();
    inv_ = {}; grid_ = {}; cursor_ = {}; ender_.assign(27, {});
    health_ = 20; food_ = FoodStats{}; air_ = 300; fireTicks_ = 0; dead_ = false; breaking_ = false;
    inventoryOpen_ = paused_ = false; screen_ = 0; craftSize_ = 2; targetMob_ = -1;
    time_ = cfg_.startTime;
    creative_ = cfg_.creative || cfg_.fly;
    if (creative_) {
        const char* start[9] = {"grass_block", "dirt", "stone", "cobblestone", "oak_planks", "oak_stairs", "glass", "oak_log", "torch"};
        for (int i = 0; i < 9; ++i) inv_[i] = {findItem(start[i]), 1};
    }
    if (!cfg_.holdItem.empty()) {
        const ItemId id = findItem(cfg_.holdItem);
        if (id != kNoItem) { inv_[0] = {id, 1}; selected_ = 0; }
    }
    menu_ = Menu::None;
    loadingPhase();
    if (hasSave) loadWorld(path);  // exact player state, inventory, edits, containers and entities
    cfg_.hasSpawn = launchConfig.hasSpawn; cfg_.hasSpawnY = launchConfig.hasSpawnY;
    cfg_.spawnX = launchConfig.spawnX; cfg_.spawnY = launchConfig.spawnY; cfg_.spawnZ = launchConfig.spawnZ;
    if (cfg_.fly) creative_ = player_.flying = true;
    if (cfg_.testEnd) {
        if (dimension_ != Dimension::End) switchDimension(Dimension::End);
        buildEndSpawnPlatform();
        if (cfg_.hasSpawn) {  // QA camera anywhere in the End
            world_->ensureArea((cfg_.spawnX >> 4) - 1, (cfg_.spawnZ >> 4) - 1, (cfg_.spawnX >> 4) + 1, (cfg_.spawnZ >> 4) + 1);
            player_.teleport(cfg_.spawnX + 0.5, cfg_.hasSpawnY ? cfg_.spawnY + 0.0 : player_.y, cfg_.spawnZ + 0.5);
        } else {
            player_.teleport(100.5, 50.0, 0.5);
        }
        player_.yaw = cfg_.yaw;
        player_.pitch = cfg_.pitch;
        player_.flying = cfg_.fly;
    }
    if (cfg_.testEndCity) {  // city QA: no dragon fight, camera goes to the nearest built End city start
        // suppress before switchDimension so ensureDragonFight spawns nothing; loadWorld may have
        // already spawned a dragon — erase it outright so syncDragonFight cannot re-pin health
        endDragonDefeated_ = true;
        endDragonHealth_ = 0;
        endDeathTicks_ = 0;
        endCrystalMask_ = 0;
        pendingDragonDeath_ = false;
        if (dimension_ != Dimension::End) switchDimension(Dimension::End);
        entities_.erase(std::remove_if(entities_.begin(), entities_.end(),
                                       [](const std::unique_ptr<entity::Entity> &e) {
                                           return dynamic_cast<entity::EnderDragonEntity *>(e.get()) ||
                                                  dynamic_cast<entity::EndCrystalEntity *>(e.get());
                                       }),
                        entities_.end());
        endDragonDefeated_ = true;
        endDragonHealth_ = 0;
        endDeathTicks_ = 0;
        endCrystalMask_ = 0;
        pendingDragonDeath_ = false;
        int scx = 0, scz = 0;
        if (gen::findEndCityStart(*world_, scx, scz)) {
            BoundingBox bb;
            gen::endCityStartAt(*world_, scx, scz, &bb);
            world_->ensureArea((bb.minX >> 4) - 2, (bb.minZ >> 4) - 2, (bb.maxX >> 4) + 2, (bb.maxZ >> 4) + 2);
            const int cx = (bb.minX + bb.maxX) / 2;
            const int cz = (bb.minZ + bb.maxZ) / 2;
            if (cfg_.hasSpawn) {
                world_->ensureArea((cfg_.spawnX >> 4) - 1, (cfg_.spawnZ >> 4) - 1, (cfg_.spawnX >> 4) + 1, (cfg_.spawnZ >> 4) + 1);
                player_.teleport(cfg_.spawnX + 0.5, cfg_.hasSpawnY ? cfg_.spawnY + 0.0 : player_.y, cfg_.spawnZ + 0.5);
                player_.yaw = cfg_.yaw;
                player_.pitch = cfg_.pitch;
            } else {
                // stand south-east of the city, far enough that the tower tops stay in frame
                const int px = cx + 40, pz = cz + 40;
                world_->ensureArea((px >> 4) - 1, (pz >> 4) - 1, (px >> 4) + 1, (pz >> 4) + 1);
                const int py = std::max(world_->terrainHeight(px, pz) + 22, bb.minY + 16);
                player_.teleport(px + 0.5, py, pz + 0.5);
                const double dx = static_cast<double>(cx) - px, dz = static_cast<double>(cz) - pz;
                if (!cfg_.yawGiven) player_.yaw = static_cast<float>(std::atan2(-dx, dz) * 180.0 / 3.14159265358979323846);
                if (!cfg_.pitchGiven) player_.pitch = 2;
            }
            player_.flying = cfg_.fly;
        }
    }
    if (cfg_.testDragon || cfg_.testDragonKill || cfg_.testGateway) setupDragonQA();
    if ((cfg_.testNether || cfg_.testFortress) && dimension_ == Dimension::Overworld) switchDimension(Dimension::Nether);
    if (cfg_.testFortress && cfg_.hasSpawn && dimension_ == Dimension::Nether) {  // fortress QA: camera goes where --spawn says
        player_.teleport(cfg_.spawnX + 0.5, cfg_.hasSpawnY ? cfg_.spawnY + 0.0 : player_.y, cfg_.spawnZ + 0.5);
        player_.yaw = cfg_.yaw;
        player_.pitch = cfg_.pitch;
        player_.flying = cfg_.fly;
    }
    if (cfg_.testEndPortal && dimension_ == Dimension::Overworld) buildDevEndPortal();
    if (cfg_.testPortal || (cfg_.testTravel && !cfg_.testEndPortal && dimension_ != Dimension::End)) buildDevPortal();
    if (cfg_.testTravel && !cfg_.testEndPortal && dimension_ == Dimension::Overworld && overworldPortalValid_) {
        player_.teleport(overworldPortal_.x + 0.5, overworldPortal_.y + 1.0, overworldPortal_.z + 0.5);
        player_.yaw = 180.0f;
    }
}

void Game::endWorld() {
    saveWorld(savePath());  // autosave on leaving the world (title / quit / screenshot runs)
    entities_.clear();
    playerProxy_.reset();
    entity::WorldHooks::allEntities = nullptr; entity::WorldHooks::closestPlayer = nullptr; entity::WorldHooks::isDaytime = nullptr; entity::WorldHooks::explode = nullptr;
    renderer_.reset();
    for (auto& w : dimensionWorlds_) w.reset();
    world_ = nullptr;
    dimension_ = Dimension::Overworld;
    dimensionInitialized_[0] = dimensionInitialized_[1] = dimensionInitialized_[2] = false;
    mobs_.clear();
    drops_.clear();
    captureMouse(false);
}

Game::~Game() {
    renderer_.reset();  // frees GPU meshes while the GL context still exists
    sky_renderer_.reset();
    if (previewRt_.id) UnloadRenderTexture(previewRt_);
    hud::unload();
    unloadMobTextures();
    if (handRT_.id != 0) UnloadRenderTexture(handRT_);
    atlas_.reset();
    particles::shutdown();
    sound::shutdown();
    CloseWindow();
}

void Game::captureMouse(bool capture) {
    if (capture == mouseCaptured_) return;
    mouseCaptured_ = capture;
    if (capture) DisableCursor(); else EnableCursor();
}

// ----------------------------------------------------------------------------- start-up
void Game::findSpawn(int& sx, int& sz) const {
    if (cfg_.hasSpawn) { sx = cfg_.spawnX; sz = cfg_.spawnZ; return; }
    if (world_->dimension() == Dimension::Nether) { sx = 0; sz = 0; return; }  // arrival portal is carved in loadingPhase
    if (world_->dimension() == Dimension::End) { sx = 100; sz = 0; return; }
    const auto& gen = world_->generator();
    // Walk outwards in rings until we find dry land that is not a river or beach.
    for (int r = 0; r < 600; ++r) {
        for (int i = -r; i <= r; ++i) {
            const int cand[4][2] = {{i * 8, -r * 8}, {i * 8, r * 8}, {-r * 8, i * 8}, {r * 8, i * 8}};
            for (auto& c : cand) {
                const int h = gen.terrainHeight(c[0], c[1], true);
                const BiomeId b = gen.biomes().getBiome(c[0], c[1]);
                if (h >= kSeaLevel + 3 && b != BiomeId::River && b != BiomeId::Beach && b != BiomeId::Mountains) {
                    sx = c[0]; sz = c[1];
                    return;
                }
            }
        }
    }
    sx = 0; sz = 0;
}

void Game::loadingPhase() {
    int sx, sz;
    findSpawn(sx, sz);
    const int scx = sx >> 4, scz = sz >> 4;
    const int readyRadius = std::min(cfg_.renderDistance, 3);
    const auto start = std::chrono::steady_clock::now();

    while (!WindowShouldClose()) {
        world_->updateLoading(scx, scz, cfg_.renderDistance, 25.0);
        renderer_->update(scx, scz, cfg_.renderDistance);
        const bool ready = renderer_->areaReady(scx, scz, readyRadius);
        const double waited = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();

        BeginDrawing();
        ClearBackground({20, 20, 28, 255});
        const char* msg = "Generating world...";
        DrawText(msg, (GetScreenWidth() - MeasureText(msg, 30)) / 2, GetScreenHeight() / 2 - 30, 30, WHITE);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%zu chunks generated, %d meshed", world_->loadedChunkCount(), renderer_->meshedChunkCount());
        DrawText(buf, (GetScreenWidth() - MeasureText(buf, 18)) / 2, GetScreenHeight() / 2 + 10, 18, LIGHTGRAY);
        EndDrawing();

        if (ready || waited > 90.0) break;
    }

    if (world_->dimension() == Dimension::End) {
        buildEndSpawnPlatform();
        player_.teleport(100.5, 50.0, 0.5);
        spawnPos_ = {100, 50, 0};
    } else if (world_->dimension() == Dimension::Nether) {
        if (cfg_.hasSpawn) {  // QA starts can name a spot instead of the arrival portal
            player_.teleport(sx + 0.5, cfg_.hasSpawnY ? cfg_.spawnY + 0.0 : 64.0, sz + 0.5);
            spawnPos_ = {sx, math::floorInt(player_.y), sz};
        } else {
            const BlockPos portal = ensurePortal(*world_, sx, 40, sz, true);
            netherPortal_ = portal; netherPortalValid_ = true;
            player_.teleport(portal.x + 0.5, portal.y + 1.0, portal.z + 0.5);
            spawnPos_ = {portal.x, portal.y + 1, portal.z};
        }
    } else {
        int y = kChunkHeight - 1;
        while (y > 0 && !blockInfo(world_->getBlock(sx, y, sz)).collidable) --y;
        player_.teleport(sx + 0.5, cfg_.hasSpawnY ? cfg_.spawnY + 0.0 : y + 1.0 + cfg_.raise, sz + 0.5);
        spawnPos_ = {sx, y + 1, sz};
    }
    if (cfg_.yawGiven) player_.yaw = cfg_.yaw;
    player_.pitch = cfg_.pitch;
    player_.flying = cfg_.fly;
}

// ----------------------------------------------------------------------------- simulation
void Game::tick() {
    entity::PlayerInput in;
    if (!inventoryOpen_) {
        if (settings_.down("key.forward")) in.forward += 1;
        if (settings_.down("key.back")) in.forward -= 1;
        if (settings_.down("key.left")) in.strafe += 1;
        if (settings_.down("key.right")) in.strafe -= 1;
        in.jump = settings_.down("key.jump");
        in.sneak = settings_.down("key.sneak");
        in.sprintKey = settings_.down("key.sprint") || sprintToggle_;
    }
    const bool wasOnGround = player_.onGround;
    const double prevY = player_.y;
    if (dead_) in = {};
    const auto& chest = armor_[2];
    player_.hasElytra = !chest.empty() && chest.id == findItem("elytra") && chest.damage + 1 < itemInfo(chest.id).maxDamage;
    if (playerProxy_ && playerProxy_->isPotionActive(potion::Effects::LEVITATION) && !player_.flying) {
        player_.hasElytra=false;
        player_.vy += (.12-player_.vy)*.5;
        fallDistance_=0;
    }
    if (!tickRiding(in)) player_.tick(*world_, in);
    if (player_.gliding && !creative_ && time_ % 20 == 0) ++armor_[2].damage;
    tickPortal();
    {   // LivingEntity limb swing, body yaw following the head, and PlayerEntity camera bob
        const double dx = player_.x - player_.prevX, dz = player_.z - player_.prevZ, d = std::sqrt(dx * dx + dz * dz);
        prevSwingAmt_ = swingAmt_;
        swingAmt_ += (std::min(static_cast<float>(d) * 4.0f, 1.0f) - swingAmt_) * 0.4f;
        swing_ += swingAmt_;
        prevBodyYaw_ = bodyYaw_;
        float diff = std::fmod(player_.yaw - bodyYaw_ + 540.0f, 360.0f) - 180.0f;
        if (d > 0.05) bodyYaw_ += diff * 0.3f;
        else if (std::fabs(diff) > 50.0f) bodyYaw_ += diff - (diff > 0 ? 50.0f : -50.0f);
        prevWalkDist_ = walkDist_;
        const float prevWalk = walkDist_;
        walkDist_ += static_cast<float>(d) * 0.6f;
        if (player_.onGround && !player_.flying && static_cast<int>(walkDist_ / 1.6f) != static_cast<int>(prevWalk / 1.6f))
            sound::play("step", 0.25f, 0.9f + static_cast<float>(std::rand() % 10) / 50.0f);
        prevBob_ = bob_;
        const float target = player_.onGround && !player_.flying ? std::min(0.1f, static_cast<float>(d)) : 0.0f;
        bob_ += (target - bob_) * 0.4f;
    }
    ++time_;
    {
        // World.calculateInitialSkylight (clear weather): how much night darkens sky light for growth checks
        double f = (std::fmod(static_cast<double>(time_), 24000.0)) / 24000.0 - 0.25;
        if (f < 0) f += 1.0;
        const double f1 = f;
        f = 1.0 - (std::cos(f * math::kPi) + 1.0) / 2.0;
        f = f1 + (f - f1) / 3.0;
        const double d2 = 0.5 + 2.0 * math::clamp(std::cos(f * 2.0 * math::kPi), -0.25, 0.25);
        const int darken = static_cast<int>((1.0 - d2) * 11.0);
        static const bool profile = std::getenv("MC_TICK_PROFILE") != nullptr;
        const auto t0 = std::chrono::steady_clock::now();
        world_->tick(static_cast<int>(std::floor(player_.x)) >> 4, static_cast<int>(std::floor(player_.z)) >> 4, 8, darken);
        if (profile) {
            static double total = 0;
            static int n = 0;
            total += std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (++n % 100 == 0) std::fprintf(stderr, "world tick: %.3f ms avg over %d\n", total / n, n);
        }
    }
    atlas_->tickAnimations();

    if (breakCooldown_ > 0) --breakCooldown_;
    if (placeCooldown_ > 0) --placeCooldown_;
    if (swinging_ && ++swingTicks_ >= 6) { swinging_ = false; swingTicks_ = 0; }  // LivingEntity.updateArmSwingProgress: 6 ticks
    if (mouseCaptured_ && !inventoryOpen_ && settings_.down("key.attack")) startSwing();
    if (mouseCaptured_ && !inventoryOpen_) {
        if (settings_.down("key.attack") && breakCooldown_ == 0 && targetMob_ < 0 && targetEntity_ < 0) { breakBlock(); breakCooldown_ = 5; }
        if (settings_.down("key.use") && placeCooldown_ == 0 && useTicks_ == 0 &&
            ((targetEntity_ < 0 && targetMob_ < 0) || inv_[selected_].id == findItem("bow"))) {
            placeBlock();
        }
    }
    survivalTick(dimensionSwitched_ ? true : wasOnGround, dimensionSwitched_ ? player_.y : prevY);
    dimensionSwitched_ = false;
    particles::tick(kTickSeconds);
    tickDrops();
    tickTileEntities();
    tickMobs();
    if (world_) {  // pressure plates read the positions of the player, mobs and item entities
        std::vector<mc::BlockPos> occupied;
        occupied.push_back({math::floorInt(player_.x), math::floorInt(player_.y), math::floorInt(player_.z)});
        for (const auto& m : mobs_) occupied.push_back({math::floorInt(m.x), math::floorInt(m.y), math::floorInt(m.z)});
        for (const auto& d : drops_) occupied.push_back({math::floorInt(d.x), math::floorInt(d.y), math::floorInt(d.z)});
        std::vector<BlockPos> carts;
        for (auto& e : entities_) if (!e->removed && e->getType().name=="minecart") {
            BlockPos p{math::floorInt(e->posX),math::floorInt(e->posY),math::floorInt(e->posZ)};
            if (!isA(blockInfo(world_->getBlock(p.x, p.y, p.z)), "AbstractRailBlock")) --p.y;
            carts.push_back(p);
        }
        mc::redstone::setEntityPresence(*world_, occupied, carts);
    }
}

void Game::breakBlock() {
    if (!creative_ || !target_.hit || target_.block.y <= 0) return;  // survival mines over time (survivalTick)
    dropContainer(target_.block);
    mc::breakBlock(*world_, target_.block);  // other halves, unsupported blocks, falling blocks...
}

void Game::placeBlock() {
    placeCooldown_ = 4;
    if (inv_[selected_].id == findItem("bow")) {
        double dir[3];
        lookVector(player_.yaw, player_.pitch, dir);
        const double ex = player_.x, ey = player_.y + player_.eyeHeight() - 0.1, ez = player_.z;
        arrows_.push_back({ex, ey, ez, ex, ey, ez, dir[0] * 1.6, dir[1] * 1.6, dir[2] * 1.6});
        arrows_.back().yaw = player_.yaw;
        arrows_.back().pitch = player_.pitch;
        arrows_.back().playerShot = true;
        sound::play("bow", 0.7f, 1.0f);
        placeCooldown_ = 20;  // bow pull / shot delay
        return;
    }
    if (inv_[selected_].id == findItem("elytra") && armor_[2].empty()) {
        std::swap(inv_[selected_], armor_[2]);
        return;
    }
    if (useTravelItem(target_)) return;
    if (!target_.hit) return;
    sound::play("place", 0.7f, 0.9f + static_cast<float>(std::rand() % 10) / 50.0f);
    UseContext c;
    c.clicked = target_.block;
    c.face = target_.face;
    c.hitX = static_cast<float>(target_.hx - target_.block.x);
    c.hitY = static_cast<float>(target_.hy - target_.block.y);
    c.hitZ = static_cast<float>(target_.hz - target_.block.z);
    c.yaw = player_.yaw;
    c.pitch = player_.pitch;
    c.sneaking = player_.sneaking;
    if (!c.sneaking && !creative_ && openContainer(c.clicked)) return;
    ItemStack& held = inv_[selected_];
    if (!held.empty() && itemInfo(held.id).name == "end_crystal" && c.face == FaceUp && placePodiumCrystal(c.clicked)) {
        if (!creative_ && --held.count == 0) held = {};
        return;
    }
    {
        if (!held.empty() && itemInfo(held.id).name == "flint_and_steel" &&
            stateDesc(world_->getBlock(c.clicked.x, c.clicked.y, c.clicked.z)).name == "obsidian" &&
            lightPortal(c.clicked)) {
            sound::play("fizz", 0.7f, 0.8f);
            if (!creative_) { if (--held.count <= 0) inv_[selected_] = {}; }  // durability is not modelled yet
            startSwing();
            return;
        }
    }
    if (!held.empty() && itemInfo(held.id).name == "ender_eye") {  // EndPortalFrameBlock: fill an eye, light the portal when all 12 are in
        BlockId clickedState = world_->getBlock(c.clicked.x, c.clicked.y, c.clicked.z);
        if (stateDesc(clickedState).name == "end_portal_frame" && propertyOf(clickedState, "eye") != "true" &&
            world_->dimension() == Dimension::Overworld) {
            world_->setBlock(c.clicked.x, c.clicked.y, c.clicked.z, withProperty(clickedState, "eye", "true"));
            if (!creative_) { if (--held.count <= 0) held = {}; }
            sound::play("place", 0.7f, 1.0f);
            if (activateEndPortal(c.clicked)) sound::play("portal", 0.8f, 1.0f);
            startSwing();
            return;
        }
    }
    if (!c.sneaking && useBlock(*world_, c)) return;  // doors, levers, gates... (sneak to place against them)
    if (!held.empty()) {
        const std::string hn = itemInfo(held.id).name;
        if (hn.size() >= 4 && hn.compare(hn.size() - 4, 4, "_hoe") == 0 &&
            farming::till(*world_, c.clicked.x, c.clicked.y, c.clicked.z)) {
            if (!creative_ && --held.count <= 0) held = {};
            return;
        }
        if (hn == "bone_meal" && farming::fertilize(*world_, c.clicked.x, c.clicked.y, c.clicked.z)) {
            particles::crit(c.clicked.x + 0.5, c.clicked.y + 0.8, c.clicked.z + 0.5, 10);
            if (!creative_ && --held.count <= 0) held = {};
            return;
        }
    }
    if (held.empty()) return;
    if (!creative_ && itemInfo(held.id).hunger > 0 && itemInfo(held.id).block < 0) return;  // food is eaten, not placed
    const bool placed = placeItem(*world_, held.id, c, [&](const BlockPos& p) {
        const entity::Aabb box{double(p.x), double(p.y), double(p.z), p.x + 1.0, p.y + 1.0, p.z + 1.0};
        return player_.boundingBox().intersects(box);
    });
    if (placed && !creative_ && --held.count <= 0) held = {};
}

// dev: places a row of blocks through the normal placement code (stairs, slabs, doors, fences, torches...)
BlockPos Game::clearTestArea() {
    const bool north = std::cos(player_.yaw * 3.14159265 / 180.0) < 0;  // build in front of the camera
    const int bx = math::floorInt(player_.x) - 6, by = math::floorInt(player_.y) - 1, bz = math::floorInt(player_.z) + (north ? -7 : 5);
    for (int x = bx - 4; x <= bx + 17; ++x)
        for (int z = bz - 8; z <= bz + 5; ++z) {
            world_->setBlock(x, by, z, BlockId::Stone);
            for (int y = by + 1; y <= by + 24; ++y) world_->setBlock(x, y, z, BlockId::Air);
        }
    return {bx, by, bz};
}

// Terraces with a water source on top (falls, spreads 7 blocks, makes a second source between two), a lava source
// that runs down onto water (obsidian / cobblestone / stone), and a waterlogged slab leaking.
void Game::buildFluidShowcase() {
    const BlockPos o = clearTestArea();
    const int bx = o.x, by = o.y, bz = o.z;
    auto fill = [&](int x0, int y0, int z0, int x1, int y1, int z1, BlockId s) {
        for (int x = x0; x <= x1; ++x)
            for (int y = y0; y <= y1; ++y)
                for (int z = z0; z <= z1; ++z) world_->setBlock(x, y, z, s);
    };
    // water: a 3-high tower with the source on top, falling onto the floor
    fill(bx, by + 1, bz - 6, bx + 1, by + 3, bz - 5, BlockId::Stone);
    world_->setBlock(bx, by + 4, bz - 6, BlockId::Water);
    // two sources one apart in a trench: the middle becomes a source (canSourcesMultiply)
    fill(bx + 5, by + 1, bz - 7, bx + 9, by + 1, bz - 7, BlockId::Stone);
    fill(bx + 5, by + 1, bz - 5, bx + 9, by + 1, bz - 5, BlockId::Stone);
    world_->setBlock(bx + 6, by + 1, bz - 6, BlockId::Water);
    world_->setBlock(bx + 8, by + 1, bz - 6, BlockId::Water);
    // lava on a ledge above a pool of water
    fill(bx + 11, by + 1, bz - 7, bx + 16, by + 1, bz - 2, BlockId::Stone);
    fill(bx + 12, by + 1, bz - 6, bx + 15, by + 1, bz - 3, BlockId::Water);
    fill(bx + 10, by + 2, bz - 7, bx + 10, by + 4, bz - 7, BlockId::Stone);
    world_->setBlock(bx + 10, by + 5, bz - 7, BlockId::Lava);
    // lava next to the pool edge: lava touching water turns into cobblestone / obsidian
    world_->setBlock(bx + 16, by + 2, bz - 4, BlockId::Lava);
    // a lone lava source on the floor
    world_->setBlock(bx + 3, by + 1, bz + 1, BlockId::Lava);
    // a waterlogged slab
    world_->setBlock(bx + 8, by + 1, bz + 1, blockState("oak_slab", {{"type", "bottom"}, {"waterlogged", "true"}}));
}

// A tiny farm: farmland with crops beside water, saplings on grass (a 2x2 of dark oak), sugar cane and cactus,
// pumpkin and melon stems, bamboo, and a dirt patch next to grass.
void Game::buildGrowthShowcase() {
    const BlockPos o = clearTestArea();
    const int bx = o.x, by = o.y, bz = o.z;
    const BlockId farmland = blockState("farmland", {{"moisture", "7"}});
    for (int x = bx; x <= bx + 8; ++x) {
        world_->setBlock(x, by, bz - 1, BlockId::Water);
        world_->setBlock(x, by, bz, farmland);
        world_->setBlock(x, by, bz - 2, farmland);
    }
    const char* crops[4] = {"wheat", "carrots", "potatoes", "beetroots"};
    for (int i = 0; i < 9; ++i) world_->setBlock(bx + i, by + 1, bz, blockState(crops[i % 4]));
    world_->setBlock(bx, by + 1, bz - 2, blockState("pumpkin_stem"));
    world_->setBlock(bx + 4, by + 1, bz - 2, blockState("melon_stem"));
    for (int x = bx - 2; x <= bx + 14; ++x)
        for (int z = bz - 8; z <= bz - 4; ++z) world_->setBlock(x, by, z, BlockId::GrassBlock);
    for (int x = bx + 6; x <= bx + 9; ++x)
        for (int z = bz - 8; z <= bz - 6; ++z) world_->setBlock(x, by, z, BlockId::Dirt);  // grass spreads over this
    const char* saplings[5] = {"oak_sapling", "birch_sapling", "spruce_sapling", "jungle_sapling", "acacia_sapling"};
    for (int i = 0; i < 5; ++i) world_->setBlock(bx - 2 + i * 2, by + 1, bz - 5, blockState(saplings[i]));
    for (int dx = 0; dx < 2; ++dx)
        for (int dz = 0; dz < 2; ++dz) world_->setBlock(bx + 11 + dx, by + 1, bz - 8 + dz, blockState("dark_oak_sapling"));
    // sugar cane by water, cactus on sand, bamboo
    world_->setBlock(bx + 10, by, bz - 1, BlockId::Water);
    world_->setBlock(bx + 10, by, bz, BlockId::Sand);
    world_->setBlock(bx + 10, by + 1, bz, blockState("sugar_cane"));
    world_->setBlock(bx + 12, by, bz, BlockId::Sand);
    world_->setBlock(bx + 12, by + 1, bz, blockState("cactus"));
    world_->setBlock(bx + 14, by, bz, BlockId::GrassBlock);
    world_->setBlock(bx + 14, by + 1, bz, blockState("bamboo_sapling"));
}

void Game::buildShowcase() {
    const BlockPos o = clearTestArea();
    const int bx = o.x, by = o.y, bz = o.z;
    auto place = [&](const char* item, int x, int y, int z, int face, float yaw, float hitY = 0.25f) {
        UseContext c;
        c.clicked = {x, y, z};
        c.face = face;
        c.yaw = yaw;
        c.hitY = hitY;
        placeItem(*world_, findItem(item), c, nullptr);
    };
    const int y = by;
    place("oak_stairs", bx, y, bz, FaceUp, 180.0f);
    place("oak_stairs", bx + 1, y, bz, FaceUp, 180.0f);
    place("stone_brick_stairs", bx + 1, y, bz - 1, FaceUp, 90.0f);
    place("stone_slab", bx + 3, y, bz, FaceUp, 0.0f);
    place("stone_slab", bx + 4, y, bz, FaceUp, 0.0f);
    place("stone_slab", bx + 4, y + 1, bz, FaceUp, 0.0f);
    place("oak_door", bx + 6, y, bz, FaceUp, 180.0f);
    for (int i = 0; i < 4; ++i) place("oak_fence", bx + 8 + i, y, bz, FaceUp, 0.0f);
    place("oak_fence", bx + 8, y, bz + 1, FaceUp, 0.0f);
    place("glass_pane", bx + 8, y, bz + 2, FaceUp, 0.0f);
    place("glass_pane", bx + 9, y, bz + 2, FaceUp, 0.0f);
    place("cobblestone_wall", bx + 12, y, bz + 1, FaceUp, 0.0f);
    place("cobblestone_wall", bx + 13, y, bz + 1, FaceUp, 0.0f);
    place("torch", bx + 13, y, bz, FaceUp, 0.0f);
    place("poppy", bx + 2, y, bz + 2, FaceUp, 0.0f);
    world_->setBlock(bx + 3, y, bz + 2, BlockId::GrassBlock);
    world_->setBlock(bx + 4, y, bz + 2, BlockId::GrassBlock);
    place("poppy", bx + 3, y, bz + 2, FaceUp, 0.0f);
    place("sunflower", bx + 4, y, bz + 2, FaceUp, 0.0f);
    place("red_bed", bx + 5, y, bz + 2, FaceUp, 90.0f);
    place("chest", bx + 2, y, bz - 1, FaceUp, 180.0f);
    place("furnace", bx + 3, y, bz - 1, FaceUp, 180.0f);
    place("crafting_table", bx + 4, y, bz - 1, FaceUp, 180.0f);
    place("lantern", bx + 5, y, bz - 1, FaceUp, 180.0f);
    place("oak_trapdoor", bx + 6, y, bz - 1, FaceUp, 180.0f);
    place("lever", bx + 7, y, bz - 1, FaceUp, 180.0f);
}

void Game::pickBlock() {
    if (!target_.hit) return;
    const ItemId id = itemForState(world_->getBlock(target_.block.x, target_.block.y, target_.block.z));
    if (id == kNoItem) return;
    for (int i = 0; i < 9; ++i)
        if (inv_[i].id == id) { selected_ = i; nameTimer_ = 2.0f; return; }
    if (!creative_) return;
    inv_[selected_] = {id, 1};
    nameTimer_ = 2.0f;
}

// ----------------------------------------------------------------------------- input
void Game::handleInput(float dt) {
    if (IsKeyPressed(KEY_F6)) saveWorld(savePath());  // manual save
    if (menu_ != Menu::None) return;  // screens handle their own input (GameScreens.cpp)
    if (dead_) { openMenu(Menu::Death); return; }
    if (IsKeyPressed(KEY_ESCAPE)) {
        if (inventoryOpen_) { inventoryOpen_ = false; closeContainer(); captureMouse(true); }
        else openMenu(Menu::Pause);
        return;
    }
    if (settings_.pressed("key.inventory")) {
        inventoryOpen_ = !inventoryOpen_;
        captureMouse(!inventoryOpen_);
        if (!inventoryOpen_) closeContainer();
        else { craftSize_ = 2; screen_ = 0; enderOpen_ = false; }
    }
    if (IsKeyPressed(KEY_F4)) {
        creative_ = !creative_;
        if (!creative_) player_.flying = false;
        nameTimer_ = 0;
    }
    if (IsKeyPressed(KEY_F) && !inventoryOpen_ && !dead_ && !creative_) std::swap(offhand_, inv_[selected_]);  // F swaps main/off hand
    if (settings_.pressed("key.drop") && !inventoryOpen_ && !inv_[selected_].empty()) {
        ItemStack& h = inv_[selected_];
        const int n = settings_.down("key.sprint") ? h.count : 1;
        throwItem({h.id, n});
        if ((h.count -= n) <= 0) h = {};
    }
    if (IsKeyPressed(KEY_F3)) showDebug_ = !showDebug_;
    if (IsKeyPressed(KEY_T)) time_ += 3000;
    if (IsKeyPressed(KEY_G)) cfg_.gamma = cfg_.gamma < 0.25f ? 0.5f : (cfg_.gamma < 0.75f ? 1.0f : 0.0f);
    if (IsKeyPressed(KEY_LEFT_BRACKET)) cfg_.renderDistance = std::max(3, cfg_.renderDistance - 1);
    if (IsKeyPressed(KEY_RIGHT_BRACKET)) cfg_.renderDistance = std::min(16, cfg_.renderDistance + 1);
    if (settings_.pressed("key.screenshot")) { TakeScreenshot("screenshot.png"); }
    if (settings_.pressed("key.togglePerspective")) settings_.thirdPerson = (settings_.thirdPerson + 1) % 3;
    if (settings_.pressed("key.fullscreen")) { settings_.fullscreen = !settings_.fullscreen; applySettings(); }

    if (nameTimer_ > 0) nameTimer_ -= dt;

    const double now = GetTime();
    if (settings_.pressed("key.jump") && creative_) {  // double tap = toggle creative flight
        if (now - lastSpaceTap_ < 0.3) { player_.toggleFlying(); lastSpaceTap_ = -10; }
        else lastSpaceTap_ = now;
    }
    if (settings_.pressed("key.forward")) {      // double tap = sprint
        if (now - lastForwardTap_ < 0.3) sprintToggle_ = true;
        lastForwardTap_ = now;
    }
    if (!settings_.down("key.forward")) sprintToggle_ = false;

    for (int i = 0; i < 9; ++i)
        if (settings_.pressed(("key.hotbar." + std::to_string(i + 1)).c_str())) { selected_ = i; nameTimer_ = 2.0f; }

    if (inventoryOpen_ && !creative_) {
        HudData d;
        d.screenW = GetScreenWidth(); d.screenH = GetScreenHeight(); d.inv = &inv_; d.craftSize = craftSize_; d.screen = screen_; d.container = openItems();
        const int slot = hud::survivalSlotAt(d, GetMousePosition());
        const bool shift = IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT);
        if (slot >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) clickSlot(slot, false, shift);
        if (slot >= 0 && IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) clickSlot(slot, true, shift);
        return;
    }
    if (inventoryOpen_) {
        {
            HudData rows; rows.inventory = &inventory_;
            const int maxScroll = std::max(0, hud::inventoryRowCount(rows) - hud::kInventoryRows);
            inventoryScroll_ = std::clamp(inventoryScroll_ - static_cast<int>(GetMouseWheelMove()), 0, maxScroll);
        }
        if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
            HudData d;
            d.screenW = GetScreenWidth(); d.screenH = GetScreenHeight();
            d.inventoryOpen = true; d.inventory = &inventory_; d.inventoryScroll = inventoryScroll_;
            const int slot = hud::inventorySlotAt(d, GetMousePosition());
            if (slot >= 0) { inv_[selected_] = {inventory_[slot], 1}; nameTimer_ = 2.0f; }
        }
        return;
    }

    const float wheel = GetMouseWheelMove();
    if (wheel != 0) { selected_ = ((selected_ - static_cast<int>(wheel > 0 ? 1 : -1)) % 9 + 9) % 9; nameTimer_ = 2.0f; }

    if (mouseCaptured_) {
        const Vector2 d = GetMouseDelta();
        const float f = settings_.sensitivity * 0.6f + 0.2f, k = f * f * f * 8.0f * 0.15f;  // MouseHelper.updatePlayerLook
        player_.yaw += d.x * k;  // mouse right = turn right (yaw 0 faces +Z, yaw 90 faces -X)
        player_.pitch = std::clamp(player_.pitch + d.y * k * (settings_.invertMouse ? -1.0f : 1.0f), -90.0f, 90.0f);
        if (settings_.pressed("key.attack")) {
            if (targetMob_ >= 0 || targetEntity_ >= 0) attackMob();
            else breakBlock();
            breakCooldown_ = 5;
            startSwing();
        }
        if (settings_.pressed("key.use") && placeCooldown_ == 0) {
            if (inv_[selected_].id != findItem("bow") && interactMob()) placeCooldown_ = 4;
            else { placeBlock(); if (target_.hit) startSwing(); }
        }
        if (settings_.pressed("key.pickItem")) pickBlock();
    }
}

// ----------------------------------------------------------------------------- sky / frame
void Game::updateSky() {
    if (dimension_ == Dimension::Nether) {
        sky_.nether = true;
        sky_.daylight = 0.22f;
        sky_.skyColor = {38, 11, 10, 255};
        return;
    }
    sky_.nether = false;
    if (dimension_ == Dimension::End) {
        sky_.end = true;
        sky_.daylight = 0.18f;
        sky_.skyColor = {10, 8, 16, 255};  // static starfield sky; no sun/moon in the End
        return;
    }
    sky_.end = false;
    const double angle = std::fmod(static_cast<double>(time_), 24000.0) / 24000.0 * 2.0 * math::kPi;
    const double elevation = std::sin(angle);  // 0 at sunrise/sunset, 1 at noon
    const float t = static_cast<float>(math::clamp((elevation + 0.2) / 0.45, 0.0, 1.0));
    sky_.daylight = t * t * (3.0f - 2.0f * t);
    sky_.skyColor = lerpColor({6, 8, 20, 255}, {120, 167, 255, 255}, sky_.daylight);
    const float dusk = static_cast<float>(math::clamp(1.0 - std::fabs(elevation) / 0.2, 0.0, 1.0)) * 0.35f;
    if (dusk > 0) sky_.skyColor = lerpColor(sky_.skyColor, {220, 130, 90, 255}, dusk);
}

void Game::drawFrame(float alpha) {
    const double px = player_.prevX + (player_.x - player_.prevX) * alpha;
    const double py = player_.prevY + (player_.y - player_.prevY) * alpha + player_.eyeHeight();
    const double pz = player_.prevZ + (player_.z - player_.prevZ) * alpha;
    double look[3];
    lookVector(player_.yaw, player_.pitch, look);
    double cx = px, cy = py, cz = pz;
    double dir[3] = {look[0], look[1], look[2]};
    if (settings_.thirdPerson == 0 && settings_.viewBobbing) {  // GameRenderer.applyBobbing (translation part)
        const float wd = -(walkDist_ + (walkDist_ - prevWalkDist_) * alpha), b = prevBob_ + (bob_ - prevBob_) * alpha;
        const double side = std::sin(wd * PI) * b * 0.5, up = -std::fabs(std::cos(wd * PI) * b);
        const double yr = player_.yaw * math::kDegToRad;
        cx += std::cos(yr) * side;
        cz += std::sin(yr) * side;
        cy += up;
    } else if (settings_.thirdPerson != 0) {  // ActiveRenderInfo.calcCameraDistance: 4 blocks back (or in front), stopped by blocks
        const double sgn = settings_.thirdPerson == 1 ? -1.0 : 1.0;
        double dist = 4.0;
        const RayHit back = raycast(*world_, px, py, pz, look[0] * sgn, look[1] * sgn, look[2] * sgn, 4.0);
        if (back.hit) dist = std::max(0.0, std::sqrt((back.hx - px) * (back.hx - px) + (back.hy - py) * (back.hy - py) + (back.hz - pz) * (back.hz - pz)) - 0.3);
        cx = px + look[0] * sgn * dist; cy = py + look[1] * sgn * dist; cz = pz + look[2] * sgn * dist;
        if (sgn > 0) { dir[0] = -look[0]; dir[1] = -look[1]; dir[2] = -look[2]; }
    }
    camera_.position = {static_cast<float>(cx), static_cast<float>(cy), static_cast<float>(cz)};
    camera_.target = {static_cast<float>(cx + dir[0]), static_cast<float>(cy + dir[1]), static_cast<float>(cz + dir[2])};

    sky_.underwater = world_->getBlock(math::floorInt(px), math::floorInt(py), math::floorInt(pz)) == BlockId::Water;
    updateSky();
    sky_.gamma = cfg_.gamma;
    if (sky_.underwater) {
        // FogRenderer: the biome's water fog colour, brightened to full saturation by the (adapted) water vision
        const uint32_t c = biomeInfo(world_->getBiome(math::floorInt(px), math::floorInt(pz))).waterFogColor;
        const float r = (c >> 16 & 255) / 255.0f, g = (c >> 8 & 255) / 255.0f, bl = (c & 255) / 255.0f;
        const float scale = 1.0f / std::max({r, g, bl, 1e-3f}) * (0.15f + 0.85f * sky_.daylight);
        auto ch = [&](float v) { return static_cast<unsigned char>(std::clamp(v * scale, 0.0f, 1.0f) * 255.0f); };
        sky_.skyColor = {ch(r), ch(g), ch(bl), 255};
    }
    target_ = raycast(*world_, px, py, pz, look[0], look[1], look[2], kReach);
    pickMob(px, py, pz, look);

    const int w = GetScreenWidth(), h = GetScreenHeight();
    BeginDrawing();
    ClearBackground(sky_.skyColor);
    BeginMode3D(camera_);
    if (sky_.end) sky_renderer_->drawEndSky(camera_);  // before terrain; depth writes off
    if (!sky_.underwater && !sky_.nether && !sky_.end) sky_renderer_->drawCelestials(camera_, time_, sky_.daylight);
    renderer_->draw(camera_, static_cast<float>(w) / h, sky_, cfg_.renderDistance);
    if (dimension_ != Dimension::Nether) sky_renderer_->drawEndPortalFaces(camera_, *world_);
    if (settings_.clouds && !sky_.nether && !sky_.end) sky_renderer_->drawClouds(camera_, time_, static_cast<float>(alpha), sky_.daylight, cfg_.renderDistance);
    if (target_.hit && !inventoryOpen_) {
        const BlockPos b = target_.block;
        DrawCubeWiresV({b.x + 0.5f, b.y + 0.5f, b.z + 0.5f}, {1.004f, 1.004f, 1.004f}, {0, 0, 0, 200});
    }
    drawBreakOverlay();
    drawDrops(alpha);
    drawMobs(alpha);
    particles::draw(camera_, alpha);
    if (settings_.thirdPerson != 0 && !dead_) {
        const float root[12] = {1, 0, 0, static_cast<float>(px), 0, 1, 0, static_cast<float>(py - player_.eyeHeight()), 0, 0, 1, static_cast<float>(pz)};
        PlayerPose pose;
    pose.elytra=armor_[2].id==findItem("elytra"); pose.gliding=player_.gliding;
        pose.bodyYaw = prevBodyYaw_ + (bodyYaw_ - prevBodyYaw_) * alpha;
        pose.headYaw = player_.yaw;
        pose.pitch = player_.pitch;
        pose.swingAmount = std::min(1.0f, prevSwingAmt_ + (swingAmt_ - prevSwingAmt_) * alpha);
        pose.swing = swing_ - swingAmt_ * (1.0f - alpha);
        pose.age = static_cast<float>(time_) + alpha;
        pose.sneaking = player_.sneaking;
        drawPlayer(root, pose, 0.25f + 0.75f * sky_.daylight, false);
    }
    EndMode3D();

    HudData d;
    d.bossHealth = dimension_ == Dimension::End ? endDragonHealth_ : 0;
    d.screenW = w; d.screenH = h; d.atlas = atlas_->texture(); d.inventoryScroll = inventoryScroll_;
    for (int i = 0; i < 9; ++i) { d.hotbar[i] = inv_[i].id; d.counts[i] = creative_ ? 0 : inv_[i].count; d.hotbarDamage[i] = inv_[i].damage; }
    d.selected = selected_; d.nameTimer = nameTimer_;
    d.survival = !creative_; d.health = health_; d.food = food_.food; d.saturation = food_.saturation; d.air = air_; d.hurtTime = hurtTime_; d.dead = dead_;
    d.armor = &armor_;
    d.offhand = &offhand_;
    d.armorPoints = 0;
    for (const ItemStack& a : armor_) if (!a.empty()) d.armorPoints += armorPoints(a.id);
    d.showAir = !creative_ && air_ < 300;
    if (inventoryOpen_) {
        d.inv = &inv_; d.cursor = cursor_; d.craftSize = craftSize_; d.grid = &grid_; d.craftOut = craftOutput();
        d.screen = screen_; d.container = openItems(); d.title = screen_ == 5 ? "Trading" : containerTitle_; d.furnaceGui = furnaceGui_;
        if (screen_ >= 2 && screen_ != 5 && !enderOpen_ && !d.container) { inventoryOpen_ = false; closeContainer(); captureMouse(true); }  // block gone
        if (screen_ == 2 && d.container) {
            const Container* c = world_->container(containerPos_);
            d.burnFrac = c->burnTotal > 0 ? static_cast<float>(c->burn) / c->burnTotal : 0.0f;
            d.cookFrac = c->cookTotal > 0 ? static_cast<float>(c->cook) / c->cookTotal : 0.0f;
        }
    }
    d.showDebug = showDebug_; d.underwater = sky_.underwater;
    d.trades = screen_ == 5 ? &tradeOffers_ : nullptr;
    d.tradeSelected = tradeSelected_;
    d.enchantOffers = screen_ == 8 ? enchantOffers_ : std::vector<ItemStack>{};
    d.enchantCosts = screen_ == 8 ? enchantCosts_ : std::vector<int>{};
    d.inventoryOpen = inventoryOpen_; d.paused = paused_; d.inventory = creative_ ? &inventory_ : nullptr;
    if (showDebug_) {
        char buf[160];
        const int bx = math::floorInt(player_.x), by = math::floorInt(player_.y), bz = math::floorInt(player_.z);
        fpsSmooth_ = static_cast<int>(fpsSmooth_ * 0.9 + GetFPS() * 0.1 + 0.5);
        std::snprintf(buf, sizeof(buf), "Minecraft 1.14 C++/raylib  seed %lld  %d fps", static_cast<long long>(cfg_.seed), GetFPS());
        d.debugLines.push_back(buf);
        std::snprintf(buf, sizeof(buf), "XYZ: %.3f / %.3f / %.3f", player_.x, player_.y, player_.z);
        d.debugLines.push_back(buf);
        std::snprintf(buf, sizeof(buf), "Block: %d %d %d  Chunk: %d %d", bx, by, bz, bx >> 4, bz >> 4);
        d.debugLines.push_back(buf);
        std::snprintf(buf, sizeof(buf), "Facing: %s (yaw %.1f / pitch %.1f)", facingName(player_.yaw), player_.yaw, player_.pitch);
        d.debugLines.push_back(buf);
        std::snprintf(buf, sizeof(buf), "Biome: %s  Time: %lld  %s%s", biomeInfo(world_->getBiome(bx, bz)).name, time_ % 24000,
                      player_.flying ? "[flying] " : "", player_.sprinting ? "[sprint]" : "");
        d.debugLines.push_back(buf);
        std::snprintf(buf, sizeof(buf), "Chunks: %zu loaded, %d meshed, %d sections drawn, %d jobs, dist %d", world_->loadedChunkCount(),
                      renderer_->meshedChunkCount(), renderer_->drawnSections(), renderer_->pendingJobs(), cfg_.renderDistance);
        d.debugLines.push_back(buf);
        if (target_.hit) {
            std::snprintf(buf, sizeof(buf), "Looking at: %s (%d %d %d)",
                          blockInfo(world_->getBlock(target_.block.x, target_.block.y, target_.block.z)).name,
                          target_.block.x, target_.block.y, target_.block.z);
            d.debugLines.push_back(buf);
        }
    }
    d.paused = false;
    d.dead = false;
    drawHand(alpha);
    hud::draw(d, GetMousePosition());
    if (inventoryOpen_ && !creative_ && screen_ == 0 && menu_ == Menu::None) drawInventoryPlayer();
    if (menu_ != Menu::None) drawMenu(true);
    EndDrawing();
}

// ----------------------------------------------------------------------------- main loop
int Game::run() {
    const bool direct = cfg_.directStart;
    if (!direct) {  // the real game: options.txt and the title screen
        settings_.load("options.txt");
        applySettings();
    }
    while (!quit_ && !WindowShouldClose()) {
        if (!direct && !titleLoop()) break;
        startWorld();
        playLoop();
        endWorld();
        if (direct) break;
    }
    if (!direct) settings_.save("options.txt");
    return 0;
}

void Game::playLoop() {
    toTitle_ = false;
    if (cfg_.screenshotPath.empty()) captureMouse(true);
    if (cfg_.testInventory) {
        inventoryOpen_ = true;
        inventoryScroll_ = std::max(0, std::min(cfg_.testInventoryRow, static_cast<int>((inventory_.size() + 8) / 9) - hud::kInventoryRows));
    }
    if (cfg_.testSurvivalInventory) { inventoryOpen_ = true; screen_ = 0; craftSize_ = 2; }

    double accumulator = 0.0;
    int frame = 0;
    while (!WindowShouldClose() && !quit_ && !toTitle_) {
        const float dt = std::min(GetFrameTime(), 0.25f);
        handleInput(dt);
        if (!paused_) {
            const bool fightCapture = !cfg_.screenshotPath.empty() && (cfg_.testDragon || cfg_.testDragonKill || cfg_.testGateway);
            accumulator += fightCapture ? kTickSeconds : dt;
            int steps = 0;
            while (accumulator >= kTickSeconds && steps < 5) { tick(); accumulator -= kTickSeconds; ++steps; }
            if (steps == 5) accumulator = 0.0;
        }

        const int pcx = math::floorInt(player_.x) >> 4, pcz = math::floorInt(player_.z) >> 4;
        world_->updateLoading(pcx, pcz, cfg_.renderDistance, 5.0);
        renderer_->update(pcx, pcz, cfg_.renderDistance);
        drawFrame(static_cast<float>(accumulator / kTickSeconds));

        if (cfg_.testEdit && (frame == 3 || frame == 4 || frame == 5) && target_.hit) breakBlock();
        if (frame == 2 && cfg_.menu == "pause") openMenu(Menu::Pause);
        if (frame == 0 && cfg_.thirdPerson) settings_.thirdPerson = cfg_.thirdPerson;
        if (frame == 2 && cfg_.testMobs) {
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            using MT = entity::MobType;
            const MT types[11] = {MT::Pig, MT::Cow, MT::Sheep, MT::Chicken, MT::Sheep, MT::Mooshroom, MT::Rabbit, MT::Squid, MT::Cod, MT::Salmon, MT::Bat};
            for (int i = 0; i < 11; ++i) {
                entity::Mob m;
                m.type = types[i];
                const double side = i < 6 ? (i - 2.5) * 1.6 : (i - 8.0) * 1.3;
                const double ahead = i < 6 ? 5.0 : 2.8;
                m.x = player_.x + fx * ahead + rx * side;
                m.z = player_.z + fz * ahead + rz * side;
                int y = kChunkHeight - 1;
                while (y > 0 && !blockInfo(world_->getBlock(math::floorInt(m.x), y, math::floorInt(m.z))).collidable) --y;
                m.y = y + 1 + (m.type == MT::Bat ? 1.6 : 0.0);
                m.prevX = m.x; m.prevY = m.y; m.prevZ = m.z;
                m.bodyYaw = m.prevBodyYaw = m.headYaw = m.prevHeadYaw = player_.yaw + 150.0f + i * 20.0f;
                m.health = entity::mobInfo(m.type).maxHealth;
                m.limbSwingAmount = m.prevLimbSwingAmount = i == 0 ? 0.8f : 0.0f;
                m.limbSwing = 3.0f;
                m.inWater = entity::isWaterMob(m.type);  // drawn swimming
                m.tentacle = m.prevTentacle = m.type == MT::Squid ? 0.6f : 0.0f;
                if (m.type == MT::Rabbit) m.color = "brown";
                if (m.type == MT::Mooshroom) m.color = "red";
                if (i == 4) { m.sheared = true; }
                if (i == 1) m.hurtTime = 5;
                mobs_.push_back(m);
            }
            convertMobs(0);  // pig, cow, sheep and chicken run as ported entities
        }
        if (frame == 2 && cfg_.testBoom) {  // dev: a creeper-sized blast and a flying arrow ahead of the player (--test-boom)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw);
            const double bx = player_.x + fx * 4, bz = player_.z + fz * 4;
            int y = kChunkHeight - 1;
            while (y > 0 && !blockInfo(world_->getBlock(math::floorInt(bx), y, math::floorInt(bz))).collidable) --y;
            explode(bx, y + 0.5, bz, 3.0f);
            Arrow ar{player_.x + fx * 3 + 2, player_.y + 1.6, player_.z + fz * 3, player_.x + fx * 3 + 2, player_.y + 1.6, player_.z + fz * 3, fx * 0.5, 0.05, fz * 0.5};
            ar.yaw = static_cast<float>(std::atan2(ar.vx, ar.vz) * 180.0 / math::kPi);
            ar.pitch = 3.0f;
            arrows_.push_back(ar);
        }
        if (frame == 2 && cfg_.testHostile) {  // dev: one of each hostile mob in front of the player (--test-hostile)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            using MT = entity::MobType;
            {  // a flat stone stage so the whole lineup is visible
                const int py = math::floorInt(player_.y);
                for (int dx = -14; dx <= 14; ++dx) for (int dz = 2; dz <= 12; ++dz) {
                    const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                    world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                    for (int dy = 0; dy < 5; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
                }
            }
            const MT types[16] = {MT::Zombie, MT::Skeleton, MT::Creeper, MT::Spider, MT::Husk, MT::Stray, MT::WitherSkeleton, MT::Slime, MT::Enderman, MT::Witch, MT::Drowned, MT::Vindicator, MT::Pillager, MT::Evoker, MT::Vex, MT::Illusioner};
            const int rowCount[3] = {6, 5, 5};  // staggered rows: the back rows peek between the front ones
            int idx = 0;
            for (int row = 0; row < 3; ++row) {
                const double dist = 5.0 + row * 3.0, spacing = row == 0 ? 1.25 : 1.6;
                for (int col = 0; col < rowCount[row]; ++col, ++idx) {
                    const double side = (col - (rowCount[row] - 1) / 2.0) * spacing;
                    const double x = player_.x + fx * dist + rx * side, z = player_.z + fz * dist + rz * side;
                    spawnHostile(types[idx], x, math::floorInt(player_.y), z, player_.yaw + 180.0f);
                }
            }
        }
        if (frame == 2 && !cfg_.testMob.empty()) {  // dev: one named mob on a clean stone pad (--test-mob)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            const int py = math::floorInt(player_.y);
            for (int dx = -4; dx <= 4; ++dx) for (int dz = -1; dz <= 8; ++dz) {
                const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                for (int dy = 0; dy < 6; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
            }
            entity::MobType t;
            if (mobTypeByName(cfg_.testMob, t)) {
                const double x = player_.x + fx * cfg_.testMobDist, z = player_.z + fz * cfg_.testMobDist;
                entity::Mob view;
                view.type = t;
                view.x = x; view.y = py; view.z = z; view.bodyYaw = player_.yaw + 180.0f + cfg_.testMobYaw;
                if (!spawnAnimal(view)) spawnHostile(t, x, py, z, player_.yaw + 180.0f + cfg_.testMobYaw);
            }
        }
        if (frame == 2 && cfg_.testIllusioner) {  // dev: illusioner mirror copies at close range (--test-illusioner)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            {  // clear a flat stone stage so trees do not hide the mob
                const int py = math::floorInt(player_.y);
                for (int dx = -6; dx <= 6; ++dx) for (int dz = -1; dz <= 9; ++dz) {
                    const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                    world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                    for (int dy = 0; dy < 6; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
                }
            }
            const double x = player_.x + fx * 6.0, z = player_.z + fz * 6.0;
            if (spawnHostile(entity::MobType::Illusioner, x, math::floorInt(player_.y), z, player_.yaw + 180.0f))
                for (auto& up : entities_)
                    if (auto* il = dynamic_cast<entity::IllusionerEntity*>(up.get())) {
                        il->addPotionEffect(potion::EffectInstance(potion::Effects::INVISIBILITY, 1200));
                        il->moveMirrorCopies();
                    }
        }
        if (frame == 2 && cfg_.testFangs) {  // dev: evoker fangs at several bite stages (--test-fangs)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            const int py = math::floorInt(player_.y);
            for (int dx = -4; dx <= 4; ++dx) for (int dz = 0; dz <= 7; ++dz) {
                const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                for (int dy = 0; dy < 5; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
            }
            for (int i = 0; i < 3; ++i) {
                const double side = (i - 1) * 1.6, ahead = 3.0 + i * 0.6;
                entities_.push_back(std::make_unique<entity::EvokerFangsEntity>(world_, player_.x + fx * ahead + rx * side, py + 1, player_.z + fz * ahead + rz * side, 0.0f, 0, nullptr));
            }
        }
        if (frame == 2 && cfg_.testTrade) {  // dev: villager + trading screen (--test-trade)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            const int py = math::floorInt(player_.y);
            for (int dx = -3; dx <= 3; ++dx) for (int dz = 0; dz <= 8; ++dz) {
                const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                for (int dy = 0; dy < 5; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
            }
            entity::Mob view;
            view.type = entity::MobType::Villager;
            view.x = player_.x + fx * 3; view.y = py; view.z = player_.z + fz * 3;
            view.bodyYaw = player_.yaw + 180.0f;
            if (spawnAnimal(view)) {
                targetEntity_ = static_cast<int>(entities_.size()) - 1;
                if (auto* v = dynamic_cast<entity::VillagerEntity*>(entities_.back().get())) v->setProfession("farmer");
                openTrade(static_cast<size_t>(targetEntity_));
            }
        }
        if (frame == 2 && cfg_.testRedstone) {  // dev: lever -> wire -> lamp (--test-redstone)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            const int py = math::floorInt(player_.y);
            for (int dx = -3; dx <= 3; ++dx) for (int dz = 0; dz <= 8; ++dz) {
                const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                for (int dy = 0; dy < 5; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
            }
            const int bx = math::floorInt(player_.x + fx * 3), bz = math::floorInt(player_.z + fz * 3);
            world_->setBlock(bx, py, bz, findBlock("lever"));
            for (int i = 1; i <= 3; ++i) world_->setBlock(bx + i, py, bz, findBlock("redstone_wire"));
            world_->setBlock(bx + 4, py, bz, findBlock("redstone_lamp"));
            redstone::press(*world_, bx, py, bz);
        }
        if (frame == 2 && cfg_.testTile) {  // dev: double chest + hopper + dispenser (--test-tile)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            const int py = math::floorInt(player_.y);
            for (int dx = -3; dx <= 3; ++dx) for (int dz = 0; dz <= 8; ++dz) {
                const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                for (int dy = 0; dy < 5; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
            }
            const int bx = math::floorInt(player_.x + fx * 3), bz = math::floorInt(player_.z + fz * 3);
            world_->setBlock(bx, py, bz, findBlock("chest"));
            world_->setBlock(bx + 1, py, bz, findBlock("chest"));
            world_->setBlock(bx - 1, py, bz, findBlock("hopper"));
            world_->setBlock(bx, py, bz + 1, findBlock("dispenser"));
            mc::tile::onChestChanged(*world_, {bx, py, bz});
            openContainer({bx, py, bz});
        }
        if (frame == 2 && cfg_.testEnchant) {  // dev: enchanting / anvil / grindstone / brewing (--test-enchant)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            const int py = math::floorInt(player_.y);
            for (int dx = -3; dx <= 3; ++dx) for (int dz = 0; dz <= 8; ++dz) {
                const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                for (int dy = 0; dy < 5; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
            }
            const int bx = math::floorInt(player_.x + fx * 3), bz = math::floorInt(player_.z + fz * 3);
            world_->setBlock(bx, py, bz, findBlock("enchanting_table"));
            world_->setBlock(bx + 2, py, bz, findBlock("anvil"));
            world_->setBlock(bx - 2, py, bz, findBlock("grindstone"));
            world_->setBlock(bx, py, bz + 2, findBlock("brewing_stand"));
            for (int dx = -2; dx <= 2; ++dx) for (int dz = -2; dz <= 2; ++dz)
                if (std::abs(dx) == 2 || std::abs(dz) == 2) world_->setBlock(bx + dx, py, bz + dz, findBlock("bookshelf"));
            Container* c = world_->container({bx, py, bz});
            if (c && c->items.size() >= 2) {
                c->items[0] = {findItem("diamond_pickaxe"), 1};
                c->items[1] = {findItem("lapis_lazuli"), 3};
            }
            openContainer({bx, py, bz});
        }
        if (frame == 2 && cfg_.testParticles) {
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw);
            particles::blockBreak(findBlock("stone"), player_.x + fx * 3, player_.y + 1.2, player_.z + fz * 3, 30);
            particles::flame(player_.x + fx * 3, player_.y + 1.2, player_.z + fz * 3, 12);
            particles::heart(player_.x + fx * 3, player_.y + 1.5, player_.z + fz * 3, 6);
            particles::crit(player_.x + fx * 3, player_.y + 1.5, player_.z + fz * 3, 12);
        }
        if (frame == 2 && cfg_.testVoid) player_.teleport(player_.x, -40, player_.z);
        if (frame == 2 && cfg_.testDeath) { dead_ = false; health_ = 20; hurt(100.0f, &util::DamageSource::FALL); }
        if (frame == 2 && cfg_.testGear) {  // dev: durability bars, armour bar and food effects (--test-gear)
            inv_[0] = {findItem("diamond_pickaxe"), 1, 1500};
            inv_[1] = {findItem("iron_sword"), 1, 240};
            inv_[2] = {findItem("rotten_flesh"), 5};
            inv_[3] = {findItem("golden_apple"), 2};
            armor_[0] = {findItem("diamond_boots"), 1};
            armor_[1] = {findItem("diamond_leggings"), 1};
            armor_[2] = {findItem("diamond_chestplate"), 1};
            armor_[3] = {findItem("diamond_helmet"), 1};
            offhand_ = {findItem("shield"), 1};
            health_ = 12; food_.food = 10; food_.saturation = 3.0f;
        }
        if (frame == 2 && cfg_.testDrops) {  // dev: dropped item entities (--test-drops)
            const double yaw = player_.yaw * math::kPi / 180.0;
            const double fx = -std::sin(yaw), fz = std::cos(yaw), rx = -fz, rz = fx;
            const int py = math::floorInt(player_.y);
            for (int dx = -5; dx <= 5; ++dx) for (int dz = 0; dz <= 8; ++dz) {
                const int bx = math::floorInt(player_.x + fx * dz + rx * dx), bz = math::floorInt(player_.z + fz * dz + rz * dx);
                world_->setBlock(bx, py - 1, bz, findBlock("stone"));
                for (int dy = 0; dy < 5; ++dy) world_->setBlock(bx, py + dy, bz, BlockId::Air);
            }
            const char* names[10] = {"grass_block", "oak_log", "stone", "crafting_table", "glass", "diamond_pickaxe", "apple", "torch", "oak_sapling", "redstone"};
            for (int i = 0; i < 10; ++i) {
                const double side = (i % 5 - 2.0) * 1.3, ahead = 3.2 + (i / 5) * 1.6;
                spawnDrop({findItem(names[i]), i == 9 ? 64 : 1}, player_.x + fx * ahead + rx * side, py + 0.6, player_.z + fz * ahead + rz * side, 0.0, 0.0, 0.0);
            }
        }
        if (frame == 2 && cfg_.testSurvival) {
            const char* items[6] = {"iron_pickaxe", "bread", "torch", "oak_log", "cobblestone", "apple"};
            const int counts[6] = {1, 5, 32, 12, 64, 3};
            for (int i = 0; i < 6; ++i) giveItem({findItem(items[i]), counts[i]});
            giveItem({findItem("diamond"), 7});
            health_ = 13; food_.food = 15; air_ = 200;
            if (cfg_.testInventory && cfg_.testContainer.empty()) {  // a crafting table with a stone pickaxe laid out
                craftSize_ = 3;
                screen_ = 1;
                const char* g[9] = {"cobblestone", "cobblestone", "cobblestone", nullptr, "stick", nullptr, nullptr, "stick", nullptr};
                for (int i = 0; i < 9; ++i) if (g[i]) grid_[i] = {findItem(g[i]), 1};
            }
            const int px = math::floorInt(player_.x), pz = math::floorInt(player_.z);
            const double yaw = player_.yaw * math::kPi / 180.0;
            const int fx = static_cast<int>(std::lround(-std::sin(yaw))), fz = static_cast<int>(std::lround(std::cos(yaw)));
            for (int i = 2; i <= 4; ++i) {  // dig a few blocks ahead the survival way: loot drops as items
                const int x = px + fx * i, z = pz + fz * i;
                int y = kChunkHeight - 1;
                while (y > 0 && !blockInfo(world_->getBlock(x, y, z)).collidable) --y;
                dropBlockLoot(world_->getBlock(x, y, z), {x, y, z}, findItem("iron_pickaxe"));
                mc::breakBlock(*world_, {x, y, z});
            }
            if (!cfg_.testContainer.empty()) {
                const BlockPos cp{px + fx * 2, math::floorInt(player_.y), pz + fz * 2};
                world_->setBlock(cp.x, cp.y, cp.z, blockState(cfg_.testContainer, {{"facing", fz < 0 ? "south" : "north"}}));
                if (Container* c = world_->container(cp)) {
                    if (c->items.size() == 3) {
                        c->items[0] = {findItem("iron_ore"), 12};
                        c->items[1] = {findItem("coal"), 5};
                        for (int t = 0; t < 330; ++t) furnaceTick(*c, cfg_.testContainer);
                    } else {
                        const char* loot[5] = {"bread", "iron_ingot", "gold_ingot", "string", "saddle"};
                        for (int i = 0; i < 5; ++i) c->items[static_cast<size_t>(i * 5 + 1)] = {findItem(loot[i]), 1 + i * 3};
                    }
                }
                openContainer(cp);
            }
            breaking_ = !cfg_.testInventory && cfg_.testContainer.empty(); breakAmount_ = 0.55f;
            breakPos_ = {px + fx * 2, math::floorInt(player_.y) - 1, pz + fz * 2 + 1};
        }
        if (frame == 2 && (cfg_.testBuild || cfg_.testFluids || cfg_.testGrowth)) {
            if (cfg_.testBuild) buildShowcase();
            if (cfg_.testFluids) buildFluidShowcase();
            if (cfg_.testGrowth) buildGrowthShowcase();
            const int pcx = math::floorInt(player_.x) >> 4, pcz = math::floorInt(player_.z) >> 4;
            for (int i = 0; i < cfg_.fastTicks; ++i) world_->tick(pcx, pcz, 2, 0);
            if (cfg_.testFluids || cfg_.testGrowth) {  // look down on the scene from above
                player_.flying = true;
                player_.teleport(player_.x, player_.y + cfg_.raise + 9, player_.z);
            }
        }
        if (!cfg_.screenshotPath.empty() && ++frame >= cfg_.frames) {
            Image shot = LoadImageFromScreen();
            ExportImage(shot, cfg_.screenshotPath.c_str());
            UnloadImage(shot);
            quit_ = true;
            break;
        }
    }
}

}  // namespace mc::client
