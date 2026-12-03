#pragma once
#include <array>
#include <set>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include <raylib.h>

#include "client/Hud.hpp"
#include "client/Settings.hpp"
#include "client/Raycast.hpp"
#include "client/SkyRenderer.hpp"
#include "client/TextureAtlas.hpp"
#include "client/WorldRenderer.hpp"
#include "entity/Mob.hpp"
#include "entity/player/PlayerProxy.hpp"
#include "entity/monster/ZombieEntity.hpp"
#include "entity/monster/AbstractSkeletonEntity.hpp"
#include "entity/monster/CreeperEntity.hpp"
#include "entity/monster/SpiderEntity.hpp"
#include <memory>
#include "entity/Player.hpp"
#include "world/Survival.hpp"
#include "world/Trading.hpp"
#include "util/DamageSource.hpp"
#include "potion/Effects.hpp"
#include "world/World.hpp"

namespace mc::client {

// Top-level application: owns the window, world, renderer and player, runs the main loop.
class Game {
public:
    explicit Game(GameConfig config);
    ~Game();
    int run();

    // ---- world persistence (GameSave.cpp) ----
    std::string savePath() const;                 // saves/<world name>/level.dat
    bool saveWorld(const std::string& path);
    bool loadWorld(const std::string& path);
    // Reads just enough of a save to pick the world seed and spawn before the World is constructed.
    static bool peekSave(const std::string& path, int64_t& seed, double& x, double& y, double& z, int64_t& time,
                         Dimension& dimension);
    static bool mobTypeByName(const std::string& name, entity::MobType& out);

private:
    void findSpawn(int& x, int& z) const;
    void loadingPhase();
    void tick();
    void handleInput(float dt);
    void breakBlock();
    void placeBlock();
    void pickBlock();
    void buildShowcase();
    // world lifecycle and screens (GameScreens.cpp)
    enum class Menu { None, Title, CreateWorld, Options, Video, Controls, Pause, Death };
    void startWorld();
    void endWorld();
    void playLoop();
    bool titleLoop();
    void openMenu(Menu m);
    void closeMenu();
    void drawMenu(bool inWorld);
    void drawPanorama();
    void applySettings();
    Settings settings_;
    Menu menu_ = Menu::None, menuParent_ = Menu::None;
    bool toTitle_ = false, startRequested_ = false;
    std::string worldName_ = "New World", seedText_;
    int focusField_ = -1, bindingKey_ = -1, controlsScroll_ = 0, dragSlider_ = -1;
    double panoramaTime_ = 0;
    std::string splash_;
    // player model / camera feel
    float swing_ = 0, swingAmt_ = 0, prevSwingAmt_ = 0, bodyYaw_ = 0, prevBodyYaw_ = 0;
    float walkDist_ = 0, prevWalkDist_ = 0, bob_ = 0, prevBob_ = 0;
    RenderTexture2D previewRt_{};
    void drawInventoryPlayer();
    void buildFluidShowcase();
    void buildGrowthShowcase();
    BlockPos clearTestArea();
    // survival (GameSurvival.cpp)
    struct Drop {
        ItemStack stack;
        double x, y, z, vx, vy, vz;
        int age = 0, pickupDelay = 10;
        float hoverStart = 0.0f;  // ItemEntity.hoverStart: random bob phase
    };
    bool giveItem(ItemStack s);
    void spawnDrop(ItemStack s, double x, double y, double z, double vx, double vy, double vz);
    void dropBlockLoot(BlockId state, BlockPos p, ItemId tool);
    void throwItem(ItemStack s);
    void tickDrops();
    void tickTileEntities();
    void hurt(float amount, const util::DamageSource* src = nullptr, bool exhaustion = true);
    struct PlayerEffect { const potion::Effect* potion = nullptr; int duration = 0, amplifier = 0; };
    std::vector<PlayerEffect> effects_;
    void addEffect(const potion::Effect& e, int duration, int amplifier = 0);
    std::string deathCause_;
    void die();
    void respawn();
    void survivalTick(bool wasOnGround, double prevY);
    void clickSlot(int slot, bool right, bool shift = false);
    void refreshEnchantOffers();
    bool openTrade(size_t entityIndex);
    void drawDrops(float alpha);
    void drawBreakOverlay();
    bool creative_ = false, dead_ = false, breaking_ = false;
    std::array<ItemStack, 36> inv_{};
    std::array<ItemStack, 4> armor_{};  // 0 boots, 1 leggings, 2 chestplate, 3 helmet
    ItemStack offhand_{};               // offhand slot (inventory 53 / F swap)
    std::array<ItemStack, 9> grid_{};  // crafting grid (2x2 in the inventory, 3x3 at a crafting table)
    int craftSize_ = 2;
    int screen_ = 0;                   // HudData::screen of the open inventory
    BlockPos containerPos_{};
    bool enderOpen_ = false;
    std::string containerTitle_, furnaceGui_ = "furnace";
    std::vector<ItemStack> ender_ = std::vector<ItemStack>(27);
    std::vector<TradeOffer> tradeOffers_;
    std::vector<ItemStack> enchantOffers_;
    std::vector<int> enchantCosts_;
    int tradeTarget_ = -1, tradeSelected_ = 0;  // the player's ender chest
    std::vector<ItemStack>* openItems();
    bool openContainer(BlockPos pos);
    void dropContainer(BlockPos pos);
    ItemStack craftOutput() const;
    void closeContainer();
    ItemStack cursor_;
    std::vector<Drop> drops_;
    FoodStats food_;
    int xp_ = 0, xpLevel_ = 0;  // experience points and level (enchanting / anvil costs)
    float health_ = 20, lastDamage_ = 0, fallDistance_ = 0, breakAmount_ = 0;
    int invulnerable_ = 0, hurtTime_ = 0, air_ = 300, fireTicks_ = 0, useTicks_ = 0, breakDelay_ = 0;
    BlockPos breakPos_{}, spawnPos_{};
    Tile crack_[10] = {};
    // mobs (GameMobs.cpp)
    std::vector<entity::Mob> mobs_;
    std::vector<ChunkPos> mobChunksSeen_;
    std::unordered_set<int64_t> mobChunks_;
    int targetMob_ = -1;
    void tickMobs();
    void pickMob(double ex, double ey, double ez, const double look[3]);
    void attackMob();
    bool interactMob();
    void drawMobs(float alpha);
    // skeleton arrows (ArrowEntity), creeper explosions (Explosion), first-person hand
    struct Arrow {
        double x, y, z, prevX, prevY, prevZ, vx, vy, vz;
        float yaw = 0, pitch = 0;
        int age = 0;
        bool inGround = false, playerShot = false;
    };
    std::vector<Arrow> arrows_;
    RenderTexture2D handRT_{};  // the hand is drawn into its own buffer so it never clips into the world
    int swingTicks_ = 0;
    bool swinging_ = false;
    void startSwing() { if (!swinging_) { swinging_ = true; swingTicks_ = 0; } }
    void drawHand(float alpha);
    // entities of the ported class framework (zombie, skeleton, creeper, spider and their arrows) next to the older Mob list
    std::vector<std::unique_ptr<entity::Entity>> entities_;
    std::unique_ptr<entity::PlayerProxy> playerProxy_;
    int targetEntity_ = -1;
    void setupEntities();
    void tickEntities();
    void spawnCityMarkers();
    void parkTravelEntities();
    bool useTravelItem(const struct RayHit& hit);
    bool tickRiding(const entity::PlayerInput& input);
    int ridingId_ = -1;
    std::set<std::array<int, 3>> spawnedCityMarkers_;
    std::array<std::vector<std::unique_ptr<entity::Entity>>, 3> parkedEntities_;

    void drawEntities(float alpha);
    bool spawnHostile(entity::MobType type, double x, double y, double z, float yaw);
    void tickSpawners();  // MonsterSpawnerLogic for dungeon / mineshaft / fortress spawners
    bool spawnAnimal(const entity::Mob& m);  // pig / cow / sheep / chicken become ported entities
    void convertMobs(size_t from);           // converts ported kinds in mobs_[from..] into entities_
    bool interactEntity();
    void tickArrows();
    void drawArrows(float alpha);
    void explode(double x, double y, double z, float power);
    void knockbackPlayer(double fromX, double fromZ, double strength);
    void updateSky();
    void drawFrame(float alpha);

    // ---- dimensions and Nether portals (GameDimensions.cpp) ----
    struct DimensionPlayerState {
        double x = 0, y = 80, z = 0, vx = 0, vy = 0, vz = 0;
        float yaw = 0, pitch = 0;
        bool onGround = false, flying = false, sprinting = false, sneaking = false;
    };
    std::unique_ptr<World> dimensionWorlds_[3];  // Overworld / Nether / End; world_ points at the active one
    World* worldFor(Dimension d, bool create);
    Dimension dimension_ = Dimension::Overworld;
    DimensionPlayerState dimensionPlayers_[3];
    int portalTicks_ = 0, portalCooldown_ = 0;
    bool dimensionSwitched_ = false;  // a teleport this tick: do not bill the pre-teleport Y as fall distance
    BlockPos overworldPortal_{}, netherPortal_{};
    bool overworldPortalValid_ = false, netherPortalValid_ = false;
    bool dimensionInitialized_[3] = {false, false, false};
    bool endDragonDefeated_ = false, pendingDragonDeath_ = false;
    float endDragonHealth_ = 200;
    unsigned endCrystalMask_ = 1023;
    int endGatewayIndex_ = 0, endDeathTicks_ = 0;
    std::vector<std::pair<BlockPos, BlockPos>> endGateways_;
    void ensureDragonFight();
    void syncDragonFight();
    void processDragonDeath();
    void tickDragonFight();
    void spawnEndGateway();
    bool travelEndGateway();
    void setupDragonQA();
    bool placePodiumCrystal(BlockPos p);
    void restartDragonFight();
    void switchDimension(Dimension target);
    bool activateEndPortal(BlockPos clicked);
    void buildDevEndPortal();
    void buildEndSpawnPlatform();
    void capturePlayerState(DimensionPlayerState& out) const;
    void applyPlayerState(const DimensionPlayerState& in);
    void tickPortal();
    bool lightPortal(BlockPos clicked);
    bool findPortal(World& w, int originX, int originZ, BlockPos& out) const;
    BlockPos ensurePortal(World& w, int x, int y, int z, bool axisX);
    void teleportTo(Dimension target, BlockPos portal);
    bool buildDevPortal();
    void captureMouse(bool capture);

    GameConfig cfg_;
    std::unique_ptr<TextureAtlas> atlas_;
    std::unique_ptr<SkyRenderer> sky_renderer_;
    int inventoryScroll_ = 0;
    World* world_ = nullptr;
    std::unique_ptr<WorldRenderer> renderer_;
    entity::Player player_;
    Camera3D camera_{};
    RayHit target_;
    SkyState sky_;

    int selected_ = 0;
    float nameTimer_ = 0;
    std::vector<ItemId> inventory_;

    bool mouseCaptured_ = false, paused_ = false, inventoryOpen_ = false, showDebug_ = false;
    bool quit_ = false;
    long long time_ = 0;          // world ticks
    int breakCooldown_ = 0, placeCooldown_ = 0;
    double lastSpaceTap_ = -10, lastForwardTap_ = -10;
    bool prevForward_ = false;
    bool sprintToggle_ = false;
    int fpsSmooth_ = 0;
};

}  // namespace mc::client
