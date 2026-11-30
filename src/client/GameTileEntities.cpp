#include "Game.hpp"

#include <algorithm>
#include <string>

#include "world/BlockBehaviour.hpp"
#include "world/Crafting.hpp"
#include "world/TileEntities.hpp"

// Hopper and dispenser/dropper behaviour. Item entities live in Game (not World), so the transfer runs here
// rather than in World::tick; the world side only owns the container inventories and block states.

namespace mc::client {

namespace {

bool insertOne(mc::Container& c, mc::ItemStack& src) {
    if (src.empty()) return false;
    const int max = mc::itemInfo(src.id).maxStack;
    for (mc::ItemStack& s : c.items)
        if (!s.empty() && s.id == src.id && s.damage == src.damage && s.count < max) {
            ++s.count;
            --src.count;
            if (src.count <= 0) src = {};
            return true;
        }
    for (mc::ItemStack& s : c.items)
        if (s.empty()) {
            s = {src.id, 1, src.damage};
            --src.count;
            if (src.count <= 0) src = {};
            return true;
        }
    return false;
}

bool pullOne(mc::Container& dst, mc::Container& src) {
    for (auto it = src.items.rbegin(); it != src.items.rend(); ++it) {
        if (it->empty()) continue;
        mc::ItemStack one = {it->id, 1, it->damage};
        if (!insertOne(dst, one)) continue;
        if (--it->count <= 0) *it = {};
        return true;
    }
    return false;
}

void facingOffset(const std::string& f, int& dx, int& dy, int& dz) {
    dx = dy = dz = 0;
    if (f == "north") dz = -1;
    else if (f == "south") dz = 1;
    else if (f == "west") dx = -1;
    else if (f == "east") dx = 1;
    else if (f == "up") dy = 1;
    else dy = -1;
}

}  // namespace

void Game::tickTileEntities() {
    if (!world_) return;
    std::vector<mc::BlockPos> positions;
    positions.reserve(world_->containers().size());
    for (const auto& [key, entry] : world_->containers()) {
        (void)key;
        positions.push_back(entry.first);
    }
    for (const mc::BlockPos p : positions) {
        const mc::BlockId s = world_->getBlock(p.x, p.y, p.z);
        const std::string n = mc::stateDesc(s).name;
        mc::Container* c = world_->findContainer(p);
        if (!c) continue;

        if (n == "hopper") {
            if (c->cooldown > 0) { --c->cooldown; continue; }
            bool moved = false;
            if (mc::Container* above = world_->findContainer({p.x, p.y + 1, p.z})) moved = pullOne(*c, *above);
            if (!moved) {
                for (auto& d : drops_) {
                    if (!(d.x >= p.x - 0.5 && d.x < p.x + 1.5 && d.y >= p.y + 0.5 && d.y < p.y + 2.5 &&
                          d.z >= p.z - 0.5 && d.z < p.z + 1.5)) continue;
                    if (insertOne(*c, d.stack)) {
                        moved = true;
                        if (d.stack.empty()) d.stack = {};
                        break;
                    }
                }
            }
            if (!moved) {
                int dx, dy, dz;
                facingOffset(mc::propertyOf(s, "facing"), dx, dy, dz);
                if (mc::Container* target = world_->findContainer({p.x + dx, p.y + dy, p.z + dz}))
                    moved = pullOne(*target, *c);
            }
            if (moved) c->cooldown = 8;
        } else if (n == "dispenser" || n == "dropper") {
            if (mc::propertyOf(s, "triggered") != "true") continue;
            int dx, dy, dz;
            facingOffset(mc::propertyOf(s, "facing"), dx, dy, dz);
            mc::ItemStack taken;
            for (auto it = c->items.rbegin(); it != c->items.rend(); ++it)
                if (!it->empty()) { taken = {it->id, 1, it->damage}; if (--it->count <= 0) *it = {}; break; }
            if (!taken.empty()) {
                const mc::BlockPos out{p.x + dx, p.y + dy, p.z + dz};
                if (n == "dropper") {
                    if (mc::Container* target = world_->findContainer(out)) insertOne(*target, taken);
                }
                if (!taken.empty())
                    spawnDrop(taken, out.x + 0.5, out.y + 0.5, out.z + 0.5, dx * 0.4, dy * 0.4 + 0.1, dz * 0.4);
            }
            world_->setBlock(p.x, p.y, p.z, mc::withProperty(s, "triggered", "false"));
        }
    }
}

}  // namespace mc::client
