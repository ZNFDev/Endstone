#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

#include "client/Game.hpp"

namespace {

// java.lang.String.hashCode, so text seeds behave like they do in vanilla.
int64_t javaStringHash(const std::string& s) {
    int32_t h = 0;
    for (unsigned char c : s) h = static_cast<int32_t>(static_cast<uint32_t>(h) * 31u + c);
    return h;
}

void usage() {
    std::puts(
        "Minecraft 1.14 C++/raylib port\n"
        "  --seed <number|text>     world seed (default: random)\n"
        "  --assets <folder>        unpacked resource pack (folder with textures/); default: ./assets\n"
        "  --distance <chunks>      render distance, 3-16 (default 8)\n"
        "  --width <px> --height <px>\n"
        "  --spawn <x> <z>          spawn at a fixed location\n"
        "  --y <height>             exact starting height (e.g. inside a cave)\n"
        "  --fly                    start in creative flight\n"
        "  --time <ticks>           start time of day (0 sunrise, 6000 noon, 18000 midnight)\n"
        "  --yaw <deg> --pitch <deg>  initial view direction\n"
        "  --raise <blocks>         spawn this many blocks above the ground\n"
        "  --world <name>                   save folder name (worlds are saved/loaded automatically)\n"
        "  --screenshot <file.png> [--frames N]   render N frames, save PNG and exit\n"
        "  --test-end | --test-endcity | --test-endportal | --test-travel | --test-dragon | --test-dragon-kill | --test-gateway\n"
        "Controls: WASD move, Space jump (double tap = fly), Shift sneak/descend, Ctrl or double-tap W sprint,\n"
        "  LMB break, RMB place, MMB pick, 1-9/wheel hotbar, E inventory, T skip time, G brightness, [ ] render distance,\n"
        "  F3 debug, F2 screenshot, Esc pause");
}

}  // namespace

int main(int argc, char** argv) {
    mc::client::GameConfig cfg;
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (a == "--help" || a == "-h") { usage(); return 0; }
        else if (a == "--seed") {
            const std::string v = next();
            char* end = nullptr;
            const long long n = std::strtoll(v.c_str(), &end, 10);
            cfg.seed = (end && *end == '\0' && !v.empty()) ? n : javaStringHash(v);
            cfg.seedGiven = true;
        }
        else if (a == "--assets") cfg.assets = next();
        else if (a == "--world") cfg.worldName = next();
        else if (a == "--distance") cfg.renderDistance = std::max(3, std::min(16, std::atoi(next())));
        else if (a == "--width") cfg.width = std::atoi(next());
        else if (a == "--height") cfg.height = std::atoi(next());
        else if (a == "--spawn") { cfg.spawnX = std::atoi(next()); cfg.spawnZ = std::atoi(next()); cfg.hasSpawn = true; }
        else if (a == "--y") { cfg.spawnY = std::atoi(next()); cfg.hasSpawnY = true; }
        else if (a == "--gamma") cfg.gamma = static_cast<float>(std::atof(next()));
        else if (a == "--fly") cfg.fly = true;
        else if (a == "--time") cfg.startTime = std::atoi(next());
        else if (a == "--yaw") { cfg.yaw = static_cast<float>(std::atof(next())); cfg.yawGiven = true; }
        else if (a == "--pitch") { cfg.pitch = static_cast<float>(std::atof(next())); cfg.pitchGiven = true; }
        else if (a == "--raise") cfg.raise = std::atof(next());
        else if (a == "--screenshot") cfg.screenshotPath = next();
        else if (a == "--test-inventory") cfg.testInventory = true;
        else if (a == "--test-survival-inventory") cfg.testSurvivalInventory = true;
        else if (a == "--inventory-row") { cfg.testInventory = true; cfg.testInventoryRow = std::atoi(next()); }
        else if (a == "--test-edit") cfg.testEdit = true;
        else if (a == "--test-build") cfg.testBuild = true;
        else if (a == "--test-fluids") cfg.testFluids = true;
        else if (a == "--creative") cfg.creative = true;
        else if (a == "--test-survival") cfg.testSurvival = true;
        else if (a == "--test-mobs") cfg.testMobs = true;
        else if (a == "--test-hostile") cfg.testHostile = true;
        else if (a == "--test-illusioner") cfg.testIllusioner = true;
        else if (a == "--test-mob") cfg.testMob = next();
        else if (a == "--mob-dist") cfg.testMobDist = static_cast<float>(std::atof(next()));
        else if (a == "--mob-yaw") cfg.testMobYaw = static_cast<float>(std::atof(next()));
        else if (a == "--test-drops") cfg.testDrops = true;
        else if (a == "--test-fangs") cfg.testFangs = true;
        else if (a == "--test-gear") cfg.testGear = true;
        else if (a == "--test-void") cfg.testVoid = true;
        else if (a == "--test-death") cfg.testDeath = true;
        else if (a == "--test-particles") cfg.testParticles = true;
        else if (a == "--test-redstone") cfg.testRedstone = true;
        else if (a == "--test-trade") cfg.testTrade = true;
        else if (a == "--test-tile") cfg.testTile = true;
        else if (a == "--test-enchant") cfg.testEnchant = true;
        else if (a == "--test-nether") cfg.testNether = true;
        else if (a == "--test-fortress") cfg.testFortress = true;
        else if (a == "--test-dragon") cfg.testDragon = cfg.testEnd = true;
        else if (a == "--test-dragon-kill") cfg.testDragonKill = cfg.testEnd = true;
        else if (a == "--test-gateway") cfg.testGateway = cfg.testEnd = true;
        else if (a == "--test-end") cfg.testEnd = true;
        else if (a == "--test-endcity") cfg.testEndCity = true;  // city block does its own End switch
        else if (a == "--test-endportal") cfg.testEndPortal = true;
        else if (a == "--test-portal") cfg.testPortal = true;
        else if (a == "--test-travel") cfg.testTravel = true;
        else if (a == "--hold") cfg.holdItem = next();
        else if (a == "--test-boom") cfg.testBoom = true;
        else if (a == "--menu") cfg.menu = next();
        else if (a == "--third-person") cfg.thirdPerson = std::atoi(next());
        else if (a == "--test-container") { cfg.testContainer = next(); cfg.testSurvival = true; }
        else if (a == "--test-growth") cfg.testGrowth = true;
        else if (a == "--ticks") cfg.fastTicks = std::atoi(next());
        else if (a == "--frames") cfg.frames = std::atoi(next());
        else { std::fprintf(stderr, "unknown option %s (try --help)\n", a.c_str()); return 1; }
    }
    cfg.directStart = cfg.directStart || cfg.testEnd || cfg.testEndCity || cfg.testEndPortal || cfg.testTravel || cfg.seedGiven || cfg.hasSpawn || (!cfg.screenshotPath.empty() && cfg.menu.empty());
    mc::client::Game game(cfg);
    return game.run();
}
