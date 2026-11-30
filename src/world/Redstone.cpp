#include "world/Redstone.hpp"

#include <algorithm>
#include <cstdlib>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "world/BlockBehaviour.hpp"
#include "world/Block.hpp"

namespace mc::redstone {

namespace {

int64_t key(int x, int y, int z) {
    return (static_cast<int64_t>(x & 0x3FFFFFF) << 38) | (static_cast<int64_t>(z & 0x3FFFFFF) << 12) | static_cast<int64_t>(y & 0xFFF);
}
int kx(int64_t k) {
    int64_t v = (k >> 38) & 0x3FFFFFF;
    return static_cast<int>(v & (1 << 25) ? v | ~static_cast<int64_t>(0x3FFFFFF) : v);
}
int kz(int64_t k) {
    int64_t v = (k >> 12) & 0x3FFFFFF;
    return static_cast<int>(v & (1 << 25) ? v | ~static_cast<int64_t>(0x3FFFFFF) : v);
}
int ky(int64_t k) { return static_cast<int>(k & 0xFFF); }

const std::string name(const World& w, int x, int y, int z) { return stateDesc(w.getBlock(x, y, z)).name; }
bool prop(const World& w, int x, int y, int z, const char* p) { return propertyOf(w.getBlock(x, y, z), p) == "true"; }

// Buttons release after 20 ticks (stone: 60). Timers live here because they are transient simulation state.
std::unordered_map<const World*, std::unordered_map<int64_t, int>> g_timers;
// Every wire / powered-device position, so a tick is O(redstone blocks) instead of O(all loaded blocks).
std::unordered_map<const World*, std::unordered_set<int64_t>> g_positions;
std::unordered_map<const World*, bool> g_scanned;

bool isWire(const std::string& n) { return n == "redstone_wire"; }
bool isDevice(const std::string& n) {
    return n == "redstone_lamp" || n == "piston" || n == "sticky_piston" || n == "iron_door" ||
           n == "iron_trapdoor" || n == "note_block" || n == "repeater" || n == "comparator" || n == "observer";
}
bool tracked(BlockId s) {
    const std::string n = stateDesc(s).name;
    return isWire(n) || isDevice(n);
}

void scan(World& w) {
    auto& positions = g_positions[&w];
    positions.clear();
    for (const auto& [cp, chunk] : w.chunks()) {
        for (int y = 0; y < kChunkHeight; ++y) {
            if (chunk->sectionEmpty(y >> 4)) continue;
            for (int z = 0; z < 16; ++z)
                for (int x = 0; x < 16; ++x) {
                    const BlockId s = chunk->get(x, y, z);
                    if (tracked(s)) positions.insert(key(cp.x * 16 + x, y, cp.z * 16 + z));
                }
        }
    }
    g_scanned[&w] = true;
}

void setProp(World& w, int x, int y, int z, const char* p, const std::string& v) {
    const BlockId s = w.getBlock(x, y, z);
    if (propertyOf(s, p) == v) return;
    const BlockId next = withProperty(s, p, v);
    if (next != s && next != BlockId::Air) w.setBlock(x, y, z, next);
}

}  // namespace

int sourcePower(const World& w, int x, int y, int z) {
    const std::string n = name(w, x, y, z);
    if (n == "redstone_wire") {
        const int p = std::atoi(propertyOf(w.getBlock(x, y, z), "power").c_str());
        return p;
    }
    if (n == "redstone_torch") return prop(w, x, y, z, "lit") ? 15 : 0;
    if (n == "lever" || n == "button" || n == "stone_button" || n == "repeater" || n == "comparator" ||
        n == "observer" || n == "daylight_detector")
        return prop(w, x, y, z, "powered") || prop(w, x, y, z, "lit") ? 15 : 0;
    return 0;  // redstone lamps and other consumers never power their neighbours
}

bool canConnect(const World& w, int x, int y, int z) {
    const std::string n = name(w, x, y, z);
    if (isWire(n) || n == "repeater" || n == "comparator" || n == "observer") return true;
    return n == "lever" || n == "button" || n == "stone_button" || n == "redstone_torch" ||
           n == "redstone_wall_torch" || n == "redstone_block" || n == "daylight_detector" ||
           n == "tripwire_hook" || n == "target" || n == "trapped_chest" || n.find("pressure_plate") != std::string::npos;
}

// RedstoneWireBlock.getSide: horizontal wires show a side connection to wires and power sources.
void updateConnections(World& w, int x, int y, int z) {
    const BlockId s = w.getBlock(x, y, z);
    BlockId next = s;
    next = withProperty(next, "north", canConnect(w, x, y, z - 1) ? "side" : "none");
    next = withProperty(next, "south", canConnect(w, x, y, z + 1) ? "side" : "none");
    next = withProperty(next, "west", canConnect(w, x - 1, y, z) ? "side" : "none");
    next = withProperty(next, "east", canConnect(w, x + 1, y, z) ? "side" : "none");
    if (next != s && next != BlockId::Air) w.setBlock(x, y, z, next);
}

void press(World& w, int x, int y, int z) {
    const std::string n = name(w, x, y, z);
    if (n != "lever" && n != "button" && n != "stone_button") return;
    setProp(w, x, y, z, "powered", "true");
    if (n != "lever") g_timers[&w][key(x, y, z)] = n == "stone_button" ? 60 : 20;
}

void tick(World& w) {
    // button timers
    auto& timers = g_timers[&w];
    for (auto it = timers.begin(); it != timers.end();) {
        if (--it->second > 0) { ++it; continue; }
        const int x = kx(it->first), y = ky(it->first), z = kz(it->first);
        setProp(w, x, y, z, "powered", "false");
        it = timers.erase(it);
    }

    if (!g_scanned[&w]) scan(w);
    std::vector<int64_t> wires;
    std::vector<int64_t> devices;
    for (int64_t k : g_positions[&w]) {
        const std::string n = name(w, kx(k), ky(k), kz(k));
        if (isWire(n)) wires.push_back(k);
        else if (isDevice(n)) devices.push_back(k);
    }
    static const int dx[6] = {1, -1, 0, 0, 0, 0}, dy[6] = {0, 0, 1, -1, 0, 0}, dz[6] = {0, 0, 0, 0, 1, -1};
    std::unordered_map<int64_t, int> power;
    for (int64_t k : wires) power[k] = std::atoi(propertyOf(w.getBlock(kx(k), ky(k), kz(k)), "power").c_str());
    for (int pass = 0; pass < 15; ++pass) {
        bool changed = false;
        for (int64_t k : wires) {
            const int x = kx(k), y = ky(k), z = kz(k);
            int best = 0;
            for (int f = 0; f < 6; ++f) {
                const int nx = x + dx[f], ny = y + dy[f], nz = z + dz[f];
                const std::string n = name(w, nx, ny, nz);
                if (n == "redstone_wire") {
                    auto it = power.find(key(nx, ny, nz));
                    if (it != power.end()) best = std::max(best, std::max(0, it->second - 1));
                } else {
                    best = std::max(best, sourcePower(w, nx, ny, nz));
                }
            }
            if (best != power[k]) { power[k] = best; changed = true; }
        }
        if (!changed) break;
    }
    for (int64_t k : wires) {
        setProp(w, kx(k), ky(k), kz(k), "power", std::to_string(power[k]));
        updateConnections(w, kx(k), ky(k), kz(k));
    }

    // Devices: any adjacent powered wire or source turns them on.
    for (int64_t k : devices) {
        const int wx = kx(k), y = ky(k), wz = kz(k);
        const std::string n = name(w, wx, y, wz);
        int p = 0;
        for (int f = 0; f < 6; ++f) p = std::max(p, sourcePower(w, wx + dx[f], y + dy[f], wz + dz[f]));
        const bool on = p > 0;
        if (n == "redstone_lamp") setProp(w, wx, y, wz, "lit", on ? "true" : "false");
        else if (n == "piston" || n == "sticky_piston") setProp(w, wx, y, wz, "extended", on ? "true" : "false");
        else if (n == "iron_door" || n == "iron_trapdoor") setProp(w, wx, y, wz, "open", on ? "true" : "false");
        else setProp(w, wx, y, wz, "powered", on ? "true" : "false");
    }
}

void onBlockChanged(World& w, int x, int y, int z, BlockId id) {
    auto it = g_positions.find(&w);
    if (it == g_positions.end()) return;  // the first tick will scan the world
    if (tracked(id)) it->second.insert(key(x, y, z));
    else it->second.erase(key(x, y, z));
}

void forget(World& w) {
    g_timers.erase(&w);
    g_positions.erase(&w);
    g_scanned.erase(&w);
}

}  // namespace mc::redstone
