#pragma once
// GameSettings (options.txt in vanilla's "key:value" format) and KeyBinding (key_<name>:key.keyboard.w ...).
#include <cstdint>
#include <string>
#include <vector>

namespace mc::client {

struct GameConfig {
    int64_t seed = 0;
    bool seedGiven = false;
    int renderDistance = 8;
    int width = 1280, height = 720;
    std::string screenshotPath;   // if set: render `frames` frames, save a PNG and exit
    int frames = 30;
    float yaw = 0, pitch = 15;
    bool yawGiven = false, pitchGiven = false;
    int startTime = 1000;         // ticks; 0 = sunrise, 6000 = noon
    bool hasSpawn = false;
    int spawnX = 0, spawnZ = 0;
    bool hasSpawnY = false;
    int spawnY = 0;               // exact feet height (otherwise: standing on the ground)
    bool fly = false;
    std::string assets;           // path of the unpacked resource pack (default: search ./assets)
    std::string worldName;        // save folder name (default: "New World")
    bool testInventory = false;   // dev: open the creative inventory at start (screenshots)
    bool testSurvivalInventory = false;  // dev: open the survival inventory at start (screenshots)
    int testInventoryRow = 0;     // dev: first inventory row shown
    float gamma = 0.0f;           // brightness option (G cycles it in game)
    bool testEdit = false;        // dev: break 3 blocks ahead during a screenshot run
    bool testBuild = false;       // dev: build a showcase of placed blocks in front of the player (screenshots)
    bool testFluids = false;      // dev: water and lava sources on terraces in front of the player
    bool testGrowth = false;      // dev: a small farm (crops, saplings, cane, cactus, stems, bamboo)
    int fastTicks = 0;            // dev: world ticks to run right after building a test scene
    double raise = 0;
    bool creative = false;        // game mode (F4 toggles)
    bool directStart = false;
    int thirdPerson = 0;          // dev: start in third person (1 back, 2 front)     // skip the title screen (command-line world / screenshot runs)
    std::string menu;             // dev: open this screen ("title", "options", "video", "controls", "create", "pause")
    std::string testContainer;    // dev: place this container block in front of the player, fill it and open it
    bool testSurvival = false;
    bool testBoom = false;        // dev: an explosion and an arrow in front of the player
    bool testHostile = false;     // dev: a zombie, skeleton, creeper and spider in front of the player
    bool testIllusioner = false;  // dev: an invisible illusioner with its four mirror copies in front of the player
    std::string testMob;          // dev: spawn this one mob ("zombie", "cow", ...) on a stone pad in front of the player
    float testMobDist = 4.5f;     // dev: distance of the --test-mob subject
    float testMobYaw = 0.0f;      // dev: extra yaw on the --test-mob subject for side profile QA
    bool testMobs = false;        // dev: one of each animal in front of the player
    bool testDrops = false;       // dev: dropped item entities of blocks and flat items in front of the player
    bool testFangs = false;       // dev: evoker fangs biting in front of the player
    bool testGear = false;        // dev: worn-out tools, full diamond armour and food for survival QA
    bool testVoid = false;        // dev: drop the player into the void to QA void damage / respawn
    bool testDeath = false;       // dev: kill the player to QA the death screen and cause
    bool testParticles = false;   // dev: particle burst in front of the player
    bool testRedstone = false;    // dev: lever -> wire -> lamp circuit
    bool testTrade = false;       // dev: villager with the trading screen open
    bool testTile = false;        // dev: double chest, hopper and dispenser with the chest GUI open
    bool testEnchant = false;     // dev: enchanting table, anvil, grindstone and brewing stand
    bool testNether = false;      // dev: start in the Nether (dimension / portal QA)
    bool testFortress = false;    // dev: start in the Nether with the terrain untouched (fortress QA)
    bool testDragon = false, testDragonKill = false, testGateway = false;
    bool testEnd = false;         // dev: start in the End (dimension / island QA)
    bool testEndCity = false;     // dev: teleport to a built End city on the outer islands (city QA)
    bool testEndPortal = false;   // dev: build a lit stronghold portal and step through it
    bool testPortal = false;      // dev: build an obsidian portal frame in front of the player
    bool testTravel = false;      // dev: stand in the test portal long enough to travel (portal QA)
    std::string holdItem;         // dev: put this item in the selected hotbar slot (hand rendering screenshots)
};

struct KeyBind {
    const char* name;      // "key.forward" (also the lang key)
    const char* category;  // "key.categories.movement"
    int def;               // default code: raylib KEY_*, or -1/-2/-3 for the left / right / middle mouse button
    int code;
};

struct Settings {
    float fov = 70.0f;
    int renderDistance = 8;
    float gamma = 0.0f;
    int guiScale = 0;        // 0 = auto
    int maxFps = 120;        // 260 = unlimited
    bool vsync = true, viewBobbing = true, clouds = true, fullscreen = false, fancyGraphics = true, smoothLighting = true;
    bool autoJump = false;
    float sensitivity = 0.5f;
    float soundVolume = 0.5f;
    bool invertMouse = false;
    int thirdPerson = 0;     // 0 first person, 1 back, 2 front (F5)
    std::vector<KeyBind> keys;

    Settings();
    void load(const std::string& path);
    void save(const std::string& path) const;
    int key(const char* name) const;
    bool down(const char* name) const;
    bool pressed(const char* name) const;
};

// "key.keyboard.w" <-> code
std::string keyCodeName(int code);
int keyCodeFromName(const std::string& name);
// What the controls screen shows ("W", "Left Shift", "Button 1")
std::string keyDisplayName(int code);

}  // namespace mc::client
