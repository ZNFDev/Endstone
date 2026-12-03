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
int intProp(const World& w, int x, int y, int z, const char* p) { return std::atoi(propertyOf(w.getBlock(x, y, z), p).c_str()); }

void facingDelta(const std::string& f, int& dx, int& dy, int& dz) {
    dx = dy = dz = 0;
    if (f == "north") dz = -1;
    else if (f == "south") dz = 1;
    else if (f == "west") dx = -1;
    else if (f == "east") dx = 1;
    else if (f == "up") dy = 1;
    else dy = -1;
}

bool isWire(const std::string& n) { return n == "redstone_wire"; }
bool isRepeater(const std::string& n) { return n == "repeater"; }
bool isComparator(const std::string& n) { return n == "comparator"; }
bool isObserver(const std::string& n) { return n == "observer"; }
bool isPiston(const std::string& n) { return n == "piston" || n == "sticky_piston"; }
bool isButton(const std::string& n) { return n == "button" || n == "stone_button" || (n.size() > 7 && n.compare(n.size() - 7, 7, "_button") == 0); }
bool isPlate(const std::string& n) { return n.find("pressure_plate") != std::string::npos; }
bool isDevice(const std::string& n) {
    return n == "redstone_lamp" || isPiston(n) || n == "iron_door" || n == "iron_trapdoor" ||
           n == "note_block" || n == "powered_rail" || n == "activator_rail" || n == "detector_rail" || isRepeater(n) || isComparator(n) || n == "daylight_detector" ||
           n == "dispenser" || n == "dropper" || n == "hopper";
}
bool tracked(BlockId s) {
    const std::string n = stateDesc(s).name;
    return isWire(n) || isDevice(n) || isObserver(n) || n == "redstone_torch" || n == "redstone_wall_torch" ||
           isButton(n) || isPlate(n);
}

// Per-world transient simulation state.
std::unordered_map<const World*, std::unordered_map<int64_t, int>> g_timers;
std::unordered_map<const World*, std::unordered_set<int64_t>> g_positions;
std::unordered_map<const World*, bool> g_scanned;
std::unordered_map<const World*, std::unordered_set<int64_t>> g_entityBlocks, g_cartBlocks;
std::unordered_map<const World*, std::unordered_map<int64_t, int>> g_comparatorPower;
std::unordered_map<const World*, std::unordered_map<int64_t, bool>> g_pendingValue;
std::unordered_map<const World*, std::unordered_set<int64_t>> g_observerPending;
struct MovedBlock { int dist; BlockId id; };
std::unordered_map<const World*, std::unordered_map<int64_t, std::vector<MovedBlock>>> g_pistonMoved;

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

bool pushable(const std::string& n) {
    return n != "bedrock" && n != "obsidian" && n != "end_portal_frame" && n.find("shulker_box") == std::string::npos &&
           n != "furnace" && n != "chest" && n != "trapped_chest" && n != "barrel" && n != "piston" && n != "sticky_piston";
}

void extendPiston(World& w, int x, int y, int z) {
    const BlockId s = w.getBlock(x, y, z);
    const std::string n = stateDesc(s).name;
    int dx, dy, dz;
    facingDelta(propertyOf(s, "facing"), dx, dy, dz);
    std::vector<MovedBlock> moved;
    int count = 0;
    for (int i = 1; i <= 12; ++i) {
        const int bx = x + dx * i, by = y + dy * i, bz = z + dz * i;
        const BlockId b = w.getBlock(bx, by, bz);
        if (b == BlockId::Air) break;
        if (!pushable(stateDesc(b).name)) return;
        ++count;
    }
    if (count == 0 || count > 12) return;
    for (int i = count; i >= 1; --i) {
        const int bx = x + dx * i, by = y + dy * i, bz = z + dz * i;
        moved.push_back({i, w.getBlock(bx, by, bz)});
        w.setBlock(bx, by, bz, BlockId::Air);
    }
    for (const MovedBlock& m : moved)
        w.setBlock(x + dx * (m.dist + 1), y + dy * (m.dist + 1), z + dz * (m.dist + 1), m.id);
    BlockId head = findBlock("piston_head");
    head = withProperty(head, "facing", propertyOf(s, "facing"));
    head = withProperty(head, "type", n == "sticky_piston" ? "sticky" : "normal");
    w.setBlock(x + dx, y + dy, z + dz, head);
    g_pistonMoved[&w][key(x, y, z)] = moved;
    setProp(w, x, y, z, "extended", "true");
}

void retractPiston(World& w, int x, int y, int z) {
    const BlockId s = w.getBlock(x, y, z);
    int dx, dy, dz;
    facingDelta(propertyOf(s, "facing"), dx, dy, dz);
    auto it = g_pistonMoved[&w].find(key(x, y, z));
    w.setBlock(x + dx, y + dy, z + dz, BlockId::Air);  // remove the head before restoring the pushed blocks
    if (it != g_pistonMoved[&w].end()) {
        for (const MovedBlock& m : it->second) {
            w.setBlock(x + dx * (m.dist + 1), y + dy * (m.dist + 1), z + dz * (m.dist + 1), BlockId::Air);
            w.setBlock(x + dx * m.dist, y + dy * m.dist, z + dz * m.dist, m.id);
        }
        g_pistonMoved[&w].erase(it);
    } else {  // loaded save: shift everything in front back by one
        for (int i = 12; i >= 2; --i) {
            const BlockId b = w.getBlock(x + dx * i, y + dy * i, z + dz * i);
            if (b != BlockId::Air) w.setBlock(x + dx * (i - 1), y + dy * (i - 1), z + dz * (i - 1), b);
        }
        w.setBlock(x + dx * 12, y + dy * 12, z + dz * 12, BlockId::Air);
    }
    setProp(w, x, y, z, "extended", "false");
}

}  // namespace

int sourcePower(const World& w, int x, int y, int z) {
    const std::string n = name(w, x, y, z);
    if (isWire(n)) return intProp(w, x, y, z, "power");
    if (n == "redstone_torch" || n == "redstone_wall_torch") return prop(w, x, y, z, "lit") ? 15 : 0;
    if (n == "redstone_block") return 15;
    if (n == "lever" || n=="detector_rail" || isButton(n)) return prop(w, x, y, z, "powered") ? 15 : 0;
    if (isPlate(n)) {
        if (g_entityBlocks.find(&w) != g_entityBlocks.end() && g_entityBlocks.at(&w).count(key(x, y, z))) {
            const int p = intProp(w, x, y, z, "power");
            return p > 0 ? p : 15;
        }
        return 0;
    }
    if (isRepeater(n) || isObserver(n)) return prop(w, x, y, z, "powered") ? 15 : 0;
    if (isComparator(n)) {
        auto it = g_comparatorPower.find(&w);
        if (it != g_comparatorPower.end()) {
            auto p = it->second.find(key(x, y, z));
            if (p != it->second.end()) return p->second;
        }
        return 0;
    }
    if (n == "daylight_detector") return intProp(w, x, y, z, "power");
    return 0;  // lamps and other consumers never power their neighbours
}

bool canConnect(const World& w, int x, int y, int z) {
    const std::string n = name(w, x, y, z);
    if (isWire(n) || isRepeater(n) || isComparator(n) || isObserver(n)) return true;
    return n == "lever" || isButton(n) || n == "redstone_torch" || n == "redstone_wall_torch" ||
           n == "redstone_block" || n == "daylight_detector" || n == "tripwire_hook" || n == "target" ||
           n == "trapped_chest" || isPlate(n);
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
    if (n != "lever" && !isButton(n)) return;
    setProp(w, x, y, z, "powered", "true");
    if (isButton(n)) g_timers[&w][key(x, y, z)] = n == "stone_button" ? 60 : 20;
}

void setEntityPresence(World& w, const std::vector<BlockPos>& positions, const std::vector<BlockPos>& carts) {
    auto& detected=g_cartBlocks[&w];
    detected.clear();
    for (auto p : carts) detected.insert(key(p.x,p.y,p.z));
    auto& set = g_entityBlocks[&w];
    set.clear();
    for (const BlockPos& p : positions) set.insert(key(p.x, p.y, p.z));
}

void scheduledTick(World& w, BlockPos pos) {
    const int x = pos.x, y = pos.y, z = pos.z;
    const std::string n = name(w, x, y, z);
    const int64_t k = key(x, y, z);
    if (isRepeater(n)) {
        auto& pending = g_pendingValue[&w];
        auto it = pending.find(k);
        if (it != pending.end()) {
            setProp(w, x, y, z, "powered", it->second ? "true" : "false");
            pending.erase(it);
        }
        return;
    }
    if (isObserver(n)) {
        g_observerPending[&w].erase(k);
        const bool on = prop(w, x, y, z, "powered");
        setProp(w, x, y, z, "powered", on ? "false" : "true");
        if (!on) w.scheduleBlockTick(pos, 2);  // pulse length: two game ticks
        return;
    }
    if (isPiston(n)) {
        g_pendingValue[&w].erase(k);
        const bool on = prop(w, x, y, z, "extended");
        if (on) retractPiston(w, x, y, z);
        else extendPiston(w, x, y, z);
    }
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
    std::vector<int64_t> wires, devices, repeaters, comparators, pistons;
    for (int64_t k : g_positions[&w]) {
        const std::string n = name(w, kx(k), ky(k), kz(k));
        if (isWire(n)) wires.push_back(k);
        else if (isRepeater(n)) repeaters.push_back(k);
        else if (isComparator(n)) comparators.push_back(k);
        else if (isPiston(n)) pistons.push_back(k);
        else if (isDevice(n)) devices.push_back(k);
    }
    static const int dx[6] = {1, -1, 0, 0, 0, 0}, dy[6] = {0, 0, 1, -1, 0, 0}, dz[6] = {0, 0, 0, 0, 1, -1};

    // Daylight detectors derive their power from the world's sky-darken value.
    for (int64_t k : g_positions[&w]) {
        const int x = kx(k), y = ky(k), z = kz(k);
        if (name(w, x, y, z) != "daylight_detector") continue;
        const int p = prop(w, x, y, z, "inverted") ? w.skyDarken() : 15 - w.skyDarken();
        setProp(w, x, y, z, "power", std::to_string(p));
    }

    // Pressure plates: entity presence sets their powered / power state.
    for (int64_t k : g_positions[&w]) {
        const int x = kx(k), y = ky(k), z = kz(k);
        if (!isPlate(name(w, x, y, z))) continue;
        const bool on = g_entityBlocks[&w].count(k) != 0;
        setProp(w, x, y, z, "powered", on ? "true" : "false");
        if (propertyOf(w.getBlock(x, y, z), "power") != "") setProp(w, x, y, z, "power", on ? "15" : "0");
    }

    // Diode inputs: repeaters read only from behind, comparators read behind + both sides.
    for (int64_t k : repeaters) {
        const int x = kx(k), y = ky(k), z = kz(k);
        int fx, fy, fz;
        facingDelta(propertyOf(w.getBlock(x, y, z), "facing"), fx, fy, fz);
        const int bx = x - fx, by = y - fy, bz = z - fz;
        int input = 0;
        if (isWire(name(w, bx, by, bz))) input = intProp(w, bx, by, bz, "power");
        else input = sourcePower(w, bx, by, bz);
        const bool want = input > 0;
        if (want != prop(w, x, y, z, "powered") && !g_pendingValue[&w].count(k)) {
            g_pendingValue[&w][k] = want;
            w.scheduleBlockTick({x, y, z}, std::max(1, intProp(w, x, y, z, "delay")) * 2);
        }
    }
    for (int64_t k : comparators) {
        const int x = kx(k), y = ky(k), z = kz(k);
        int fx, fy, fz;
        facingDelta(propertyOf(w.getBlock(x, y, z), "facing"), fx, fy, fz);
        const int bx = x - fx, by = y - fy, bz = z - fz;
        int back = isWire(name(w, bx, by, bz)) ? intProp(w, bx, by, bz, "power") : sourcePower(w, bx, by, bz);
        int side = 0;
        for (int s = -1; s <= 1; s += 2) {
            const int sx = x - fz * s, sz = z + fx * s;
            const int p = isWire(name(w, sx, y, sz)) ? intProp(w, sx, y, sz, "power") : sourcePower(w, sx, y, sz);
            side = std::max(side, p);
        }
        const int out = propertyOf(w.getBlock(x, y, z), "mode") == "subtract" ? std::max(0, back - side) : back;
        g_comparatorPower[&w][k] = out;
        setProp(w, x, y, z, "powered", out > 0 ? "true" : "false");
    }

    // Wire power relaxation (max minus one), with directional diode output.
    std::unordered_map<int64_t, int> power;
    for (int64_t k : wires) power[k] = intProp(w, kx(k), ky(k), kz(k), "power");
    for (int pass = 0; pass < 15; ++pass) {
        bool changed = false;
        for (int64_t k : wires) {
            const int x = kx(k), y = ky(k), z = kz(k);
            int best = 0;
            for (int f = 0; f < 6; ++f) {
                const int nx = x + dx[f], ny = y + dy[f], nz = z + dz[f];
                const std::string n = name(w, nx, ny, nz);
                if (isWire(n)) {
                    auto it = power.find(key(nx, ny, nz));
                    if (it != power.end()) best = std::max(best, std::max(0, it->second - 1));
                } else if (isRepeater(n) || isComparator(n)) {
                    int fx, fy, fz;
                    facingDelta(propertyOf(w.getBlock(nx, ny, nz), "facing"), fx, fy, fz);
                    if (x == nx + fx && y == ny + fy && z == nz + fz) best = std::max(best, sourcePower(w, nx, ny, nz));
                } else best = std::max(best, sourcePower(w, nx, ny, nz));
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
        if (n=="detector_rail") setProp(w,wx,y,wz,"powered",g_cartBlocks[&w].count(k)?"true":"false");
        else if (n == "redstone_lamp") setProp(w, wx, y, wz, "lit", on ? "true" : "false");
        else if (n == "iron_door") {
            setProp(w, wx, y, wz, "open", on ? "true" : "false");
            const BlockPos other = propertyOf(w.getBlock(wx, y, wz), "half") == "lower"
                                 ? BlockPos{wx, y + 1, wz} : BlockPos{wx, y - 1, wz};
            if (name(w, other.x, other.y, other.z) == n) setProp(w, other.x, other.y, other.z, "open", on ? "true" : "false");
        } else if (n == "iron_trapdoor") setProp(w, wx, y, wz, "open", on ? "true" : "false");
        else if (n == "dispenser" || n == "dropper") setProp(w, wx, y, wz, "triggered", on ? "true" : "false");
        else if (n == "daylight_detector") { /* power handled above */ }
        else setProp(w, wx, y, wz, "powered", on ? "true" : "false");
    }

    // Pistons: rising edge extends, falling edge retracts (both through scheduled ticks for stable timing).
    for (int64_t k : pistons) {
        const int x = kx(k), y = ky(k), z = kz(k);
        int p = 0;
        for (int f = 0; f < 6; ++f) p = std::max(p, sourcePower(w, x + dx[f], y + dy[f], z + dz[f]));
        const bool on = p > 0, extended = prop(w, x, y, z, "extended");
        if (on != extended && !g_pendingValue[&w].count(k)) {
            g_pendingValue[&w][k] = on;
            w.scheduleBlockTick({x, y, z}, 1);
        }
    }
}

void onBlockChanged(World& w, int x, int y, int z, BlockId id) {
    // An observer watching this position pulses on any neighbour block change.
    static const int dx[6] = {1, -1, 0, 0, 0, 0}, dy[6] = {0, 0, 1, -1, 0, 0}, dz[6] = {0, 0, 0, 0, 1, -1};
    for (int f = 0; f < 6; ++f) {
        const int ox = x + dx[f], oy = y + dy[f], oz = z + dz[f];
        if (!isObserver(name(w, ox, oy, oz))) continue;
        int fx, fy, fz;
        facingDelta(propertyOf(w.getBlock(ox, oy, oz), "facing"), fx, fy, fz);
        if (x != ox + fx || y != oy + fy || z != oz + fz) continue;
        const int64_t ok = key(ox, oy, oz);
        if (g_observerPending[&w].insert(ok).second) w.scheduleBlockTick({ox, oy, oz}, 1);
    }
    auto it = g_positions.find(&w);
    if (it == g_positions.end()) return;  // the first tick will scan the world
    if (tracked(id)) it->second.insert(key(x, y, z));
    else it->second.erase(key(x, y, z));
}

void forget(World& w) {
    g_timers.erase(&w);
    g_positions.erase(&w);
    g_scanned.erase(&w);
    g_entityBlocks.erase(&w);
    g_cartBlocks.erase(&w);
    g_comparatorPower.erase(&w);
    g_pendingValue.erase(&w);
    g_observerPending.erase(&w);
    g_pistonMoved.erase(&w);
}

}  // namespace mc::redstone
