// World persistence: one versioned binary file per world (saves/<name>/level.dat). Terrain is regenerated from the
// seed; only player-made block edits, container contents, entities and the player/game state are stored.
#include "client/Game.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <system_error>

#include "core/SaveStream.hpp"
#include "entity/LivingEntity.hpp"
#include "entity/TravelEntities.hpp"
#include "entity/monster/ShulkerEntity.hpp"
#include "entity/passive/VillagerEntity.hpp"

namespace mc::client {

namespace {

using saveio::Reader;
using saveio::Writer;

constexpr char kMagic[8] = {'M', 'C', 'P', 'P', 'W', 'L', 'D', '1'};
constexpr uint32_t kVersion = 12;

void writeItem(Writer& w, const ItemStack& s) {
    w.u16(s.id); w.i32(s.count); w.i32(s.damage);
    w.u32(static_cast<uint32_t>(s.enchants.size()));
    for (const auto& [id, lvl] : s.enchants) { w.i32(id); w.i32(lvl); }
}
ItemStack readItem(Reader& r) {
    ItemStack s{static_cast<ItemId>(r.u16()), r.i32(), r.i32()};
    const uint32_t n = r.u32();
    for (uint32_t i = 0; i < n && i < 64; ++i) s.enchants.push_back({r.i32(), r.i32()});
    return s;
}

void writeMob(Writer& w, const entity::Mob& m) {
    w.u8(static_cast<uint8_t>(m.type));
    w.f64(m.x); w.f64(m.y); w.f64(m.z);
    w.f64(m.prevX); w.f64(m.prevY); w.f64(m.prevZ);
    w.f64(m.vx); w.f64(m.vy); w.f64(m.vz);
    w.f32(m.bodyYaw); w.f32(m.prevBodyYaw); w.f32(m.headYaw); w.f32(m.prevHeadYaw); w.f32(m.pitch);
    w.f32(m.limbSwing); w.f32(m.limbSwingAmount); w.f32(m.prevLimbSwingAmount);
    w.f32(m.health); w.f32(m.fallDistance);
    w.i32(m.hurtTime); w.i32(m.invulnerable); w.i32(m.deathTime); w.i32(m.age); w.i32(m.air);
    w.i32(m.panicTicks); w.i32(m.lookTicks); w.i32(m.eggTimer);
    w.f64(m.targetX); w.f64(m.targetY); w.f64(m.targetZ);
    w.f32(m.tentacle); w.f32(m.prevTentacle); w.f32(m.squish); w.f32(m.prevSquish);
    w.i32(m.slimeSize); w.i32(m.armPose);
    w.i32(m.attackCooldown); w.i32(m.fire); w.i32(m.fuse); w.i32(m.prevFuse); w.i32(m.idle);
    w.f32(m.swingProgress);
    w.str(m.color);
    w.boolean(m.onGround); w.boolean(m.inWater); w.boolean(m.collided); w.boolean(m.moving);
    w.boolean(m.sheared); w.boolean(m.child); w.boolean(m.hanging); w.boolean(m.invisible); w.boolean(m.aggressive);
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) w.f32(m.ghost[i][j]);
}

entity::Mob readMob(Reader& r) {
    entity::Mob m;
    m.type = static_cast<entity::MobType>(r.u8());
    m.x = r.f64(); m.y = r.f64(); m.z = r.f64();
    m.prevX = r.f64(); m.prevY = r.f64(); m.prevZ = r.f64();
    m.vx = r.f64(); m.vy = r.f64(); m.vz = r.f64();
    m.bodyYaw = r.f32(); m.prevBodyYaw = r.f32(); m.headYaw = r.f32(); m.prevHeadYaw = r.f32(); m.pitch = r.f32();
    m.limbSwing = r.f32(); m.limbSwingAmount = r.f32(); m.prevLimbSwingAmount = r.f32();
    m.health = r.f32(); m.fallDistance = r.f32();
    m.hurtTime = r.i32(); m.invulnerable = r.i32(); m.deathTime = r.i32(); m.age = r.i32(); m.air = r.i32();
    m.panicTicks = r.i32(); m.lookTicks = r.i32(); m.eggTimer = r.i32();
    m.targetX = r.f64(); m.targetY = r.f64(); m.targetZ = r.f64();
    m.tentacle = r.f32(); m.prevTentacle = r.f32(); m.squish = r.f32(); m.prevSquish = r.f32();
    m.slimeSize = r.i32(); m.armPose = r.i32();
    m.attackCooldown = r.i32(); m.fire = r.i32(); m.fuse = r.i32(); m.prevFuse = r.i32(); m.idle = r.i32();
    m.swingProgress = r.f32();
    m.color = r.str();
    m.onGround = r.boolean(); m.inWater = r.boolean(); m.collided = r.boolean(); m.moving = r.boolean();
    m.sheared = r.boolean(); m.child = r.boolean(); m.hanging = r.boolean(); m.invisible = r.boolean(); m.aggressive = r.boolean();
    for (int i = 0; i < 4; ++i) for (int j = 0; j < 3; ++j) m.ghost[i][j] = r.f32();
    return m;
}

void writeEntity(Writer& w, const entity::Entity& e) {
    w.str(e.getType().name);
    w.f64(e.prevPosX); w.f64(e.prevPosY); w.f64(e.prevPosZ);
    w.f64(e.posX); w.f64(e.posY); w.f64(e.posZ);
    w.f32(e.prevRotationYaw); w.f32(e.prevRotationPitch); w.f32(e.rotationYaw); w.f32(e.rotationPitch);
    float headYaw = 0, bodyYaw = 0;
    if (const auto* le = dynamic_cast<const entity::LivingEntity*>(&e)) { headYaw = le->rotationYawHead; bodyYaw = le->renderYawOffset; }
    w.f32(headYaw); w.f32(bodyYaw);
    const auto& motion = e.getMotion();
    w.f64(motion.x); w.f64(motion.y); w.f64(motion.z);
    w.i32(e.ticksExisted); w.i32(e.hurtResistantTime); w.i32(e.getFireTicks()); w.i32(e.getAir());
    w.boolean(e.onGround); w.boolean(e.sneaking); w.boolean(e.sprinting);
    float health = 1.0f;
    int hurt = 0, death = 0;
    if (const auto* le = dynamic_cast<const entity::LivingEntity*>(&e)) {
        health = le->getHealth(); hurt = le->hurtTime; death = le->deathTime;
    }
    w.f32(health); w.i32(hurt); w.i32(death);
    if (const auto* v = dynamic_cast<const entity::VillagerEntity*>(&e)) {
        w.str(v->profession()); w.i32(v->level());
        w.u32(static_cast<uint32_t>(v->offers().size()));
        for (const TradeOffer& o : v->offers()) w.i32(o.uses);
        w.u32(0);  // gossip entries (player ids are session-local; reputation is rebuilt from trades)
    } else w.u32(0xffffffffu);
}

// A non-villager writes the sentinel. For villagers the first word is the profession string length.
bool readEntityExtras(Reader& r, entity::VillagerEntity* villager) {
    const uint32_t length = r.u32();
    if (length == 0xffffffffu) return r.good();
    if (!r.good() || length > r.size - r.pos) return false;
    std::string profession(length, char(0));
    r.raw(profession.data(), length);
    r.i32();  // level
    if (villager) villager->setProfession(profession);
    const auto offers = r.u32();
    for (uint32_t i = 0; i < offers && r.good(); ++i) {
        const int uses = r.i32();
        if (villager && i < villager->offers().size()) villager->offers()[i].uses = uses;
    }
    const auto gossip = r.u32();
    for (uint32_t i = 0; i < gossip && r.good(); ++i) { r.i32(); r.i32(); }
    return r.good();
}

std::string sanitize(const std::string& name) {
    std::string out;
    for (char c : name) {
        if (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') out.push_back(c);
        else if (c == ' ') out.push_back('_');
    }
    if (out.empty()) out = "world";
    return out;
}

}  // namespace

std::string Game::savePath() const {
    return "saves/" + sanitize(worldName_) + "/level.dat";
}

bool Game::peekSave(const std::string& path, int64_t& seed, double& x, double& y, double& z, int64_t& time,
                     Dimension& dimension) {
    dimension = Dimension::Overworld;
    std::vector<uint8_t> buf;
    Reader r;
    if (!r.readFile(path, buf) || buf.size() < 8 + 4) return false;
    if (std::memcmp(buf.data(), kMagic, 8) != 0) return false;
    r.pos = 8;
    const uint32_t version = r.u32();
    if (version < 2 || version > kVersion) return false;
    r.str();                       // world name
    seed = r.i64();
    if (version >= 7) dimension = static_cast<Dimension>(r.u8());
    time = r.i64();
    r.i64();                       // world time
    r.i32(); r.i32(); r.i32();     // spawn position
    for (int i = 0; i < 3; ++i) r.u8();  // creative, dead, (reserved)
    r.f32();                       // health
    r.i32(); r.i32(); r.f32(); r.f32();  // food, timer, saturation, exhaustion
    r.i32(); r.i32(); r.i32(); r.i32(); r.f32();  // air, fire, invulnerable, hurt, fall distance
    r.i32(); r.i32();              // selected, craft size
    if (version >= 6) { r.i32(); r.i32(); }  // experience precedes the player position
    x = r.f64(); y = r.f64(); z = r.f64();
    return r.good();
}

bool Game::saveWorld(const std::string& path) {
    syncDragonFight();
    if (!world_) return false;
    std::error_code ec;
    std::filesystem::create_directories(std::filesystem::path(path).parent_path(), ec);
    if (ec) return false;
    Writer w;
    w.raw(kMagic, 8);
    w.u32(kVersion);
    w.str(worldName_);
    w.i64(cfg_.seed);
    w.u8(static_cast<uint8_t>(dimension_));
    w.i64(time_);
    w.i64(world_->gameTime());
    w.i32(spawnPos_.x); w.i32(spawnPos_.y); w.i32(spawnPos_.z);
    w.boolean(creative_); w.boolean(dead_); w.boolean(false);
    w.f32(health_);
    w.i32(food_.food); w.i32(food_.timer); w.f32(food_.saturation); w.f32(food_.exhaustion);
    w.i32(air_); w.i32(fireTicks_); w.i32(invulnerable_); w.i32(hurtTime_); w.f32(fallDistance_);
    w.i32(selected_); w.i32(craftSize_);
    w.i32(xp_); w.i32(xpLevel_);
    w.f64(player_.x); w.f64(player_.y); w.f64(player_.z);
    w.f64(player_.prevX); w.f64(player_.prevY); w.f64(player_.prevZ);
    w.f64(player_.vx); w.f64(player_.vy); w.f64(player_.vz);
    w.f32(player_.yaw); w.f32(player_.pitch);
    w.boolean(player_.onGround); w.boolean(player_.flying); w.boolean(player_.sprinting); w.boolean(player_.sneaking);
    w.u32(static_cast<uint32_t>(inv_.size()));
    for (const ItemStack& s : inv_) writeItem(w, s);
    w.u32(static_cast<uint32_t>(grid_.size()));
    for (const ItemStack& s : grid_) writeItem(w, s);
    writeItem(w, cursor_);
    w.u32(static_cast<uint32_t>(ender_.size()));
    for (const ItemStack& s : ender_) writeItem(w, s);
    for (const ItemStack& s : armor_) writeItem(w, s);
    writeItem(w, offhand_);

    const auto edits = world_->edits();
    w.u32(static_cast<uint32_t>(edits.size()));
    for (const auto& e : edits) { w.i32(e.x); w.i32(e.y); w.i32(e.z); w.u16(static_cast<uint16_t>(e.id)); }
    w.u32(static_cast<uint32_t>(world_->containers().size()));
    for (const auto& [key, entry] : world_->containers()) {
        (void)key;
        w.i32(entry.first.x); w.i32(entry.first.y); w.i32(entry.first.z);
        w.u32(static_cast<uint32_t>(entry.second.items.size()));
        for (const ItemStack& s : entry.second.items) writeItem(w, s);
        w.i32(entry.second.burn); w.i32(entry.second.burnTotal); w.i32(entry.second.cook); w.i32(entry.second.cookTotal);
        w.i32(entry.second.cooldown); w.i32(entry.second.fuel); w.i32(entry.second.brew); w.i32(entry.second.signal);
        w.str(entry.second.spawnType); w.i32(entry.second.spawnDelay);
    }

    w.u32(static_cast<uint32_t>(mobs_.size()));
    for (const entity::Mob& m : mobs_) writeMob(w, m);
    auto saveEntity = [](const auto& e) { return e && !e->removed && e->getType().serializable; };
    w.u32(static_cast<uint32_t>(std::count_if(entities_.begin(), entities_.end(), saveEntity)));
    for (const auto& up : entities_) if (saveEntity(up)) writeEntity(w, *up);
    w.u32(static_cast<uint32_t>(drops_.size()));
    for (const Drop& d : drops_) {
        writeItem(w, d.stack);
        w.f64(d.x); w.f64(d.y); w.f64(d.z); w.f64(d.vx); w.f64(d.vy); w.f64(d.vz);
        w.i32(d.age); w.i32(d.pickupDelay); w.f32(d.hoverStart);
    }
    w.u32(static_cast<uint32_t>(arrows_.size()));
    for (const Arrow& a : arrows_) {
        w.f64(a.x); w.f64(a.y); w.f64(a.z); w.f64(a.prevX); w.f64(a.prevY); w.f64(a.prevZ);
        w.f64(a.vx); w.f64(a.vy); w.f64(a.vz); w.f32(a.yaw); w.f32(a.pitch); w.i32(a.age); w.boolean(a.inGround); w.boolean(a.playerShot);
    }

    // v10: every inactive dimension's visited flag, last player state, edits and containers.
    for (int di = 0; di < 3; ++di) {
        if (di == static_cast<int>(dimension_)) continue;
        const DimensionPlayerState& st = dimensionPlayers_[di];
        w.boolean(dimensionInitialized_[di]);
        w.f64(st.x); w.f64(st.y); w.f64(st.z);
        w.f64(st.vx); w.f64(st.vy); w.f64(st.vz);
        w.f32(st.yaw); w.f32(st.pitch);
        w.boolean(st.onGround); w.boolean(st.flying); w.boolean(st.sprinting); w.boolean(st.sneaking);
        const World* other = dimensionWorlds_[di].get();
        w.u32(other ? static_cast<uint32_t>(other->edits().size()) : 0u);
        if (other) for (const auto& e : other->edits()) { w.i32(e.x); w.i32(e.y); w.i32(e.z); w.u16(static_cast<uint16_t>(e.id)); }
        w.u32(other ? static_cast<uint32_t>(other->containers().size()) : 0u);
        if (other) for (const auto& [key, entry] : other->containers()) {
            (void)key;
            w.i32(entry.first.x); w.i32(entry.first.y); w.i32(entry.first.z);
            w.u32(static_cast<uint32_t>(entry.second.items.size()));
            for (const ItemStack& s2 : entry.second.items) writeItem(w, s2);
            w.i32(entry.second.burn); w.i32(entry.second.burnTotal); w.i32(entry.second.cook); w.i32(entry.second.cookTotal);
            w.i32(entry.second.cooldown); w.i32(entry.second.fuel); w.i32(entry.second.brew); w.i32(entry.second.signal);
            w.str(entry.second.spawnType); w.i32(entry.second.spawnDelay);
        }
    }
    w.i32(portalCooldown_);  // Entity.portalCooldown is persisted; without it a reload inside a portal bounces back
    w.boolean(endDragonDefeated_);
    w.f32(endDragonHealth_);
    w.i32(endGatewayIndex_);
    w.u32(static_cast<uint32_t>(endGateways_.size()));
    for (const auto& pair : endGateways_) for (const auto& p : {pair.first, pair.second}) {
        w.i32(p.x); w.i32(p.y); w.i32(p.z);
    }
    w.u16(endCrystalMask_);
    w.i32(endDeathTicks_);
    spawnCityMarkers();
    w.u32(static_cast<uint32_t>(spawnedCityMarkers_.size()));
    for (const auto& pos : spawnedCityMarkers_) for (int coordinate : pos) w.i32(coordinate);
    for (int di=0; di<3; ++di) {
        const auto& list = di==static_cast<int>(dimension_) ? entities_ : parkedEntities_[di];
        auto persistent = [](const auto& e) {
            return !e->removed && e->isAlive() && (dynamic_cast<entity::VehicleEntity*>(e.get()) ||
                   dynamic_cast<entity::ItemFrameEntity*>(e.get()) || dynamic_cast<entity::ShulkerEntity*>(e.get()));
        };
        w.u32(static_cast<uint32_t>(std::count_if(list.begin(),list.end(),persistent)));
        for (const auto& e : list) {
            if (!persistent(e)) continue;
            w.str(e->getType().name);
            w.f64(e->posX); w.f64(e->posY); w.f64(e->posZ); w.f32(e->rotationYaw);
            if (auto* v=dynamic_cast<entity::VehicleEntity*>(e.get())) {
                w.u16(v->item); w.boolean(v->getEntityId()==ridingId_);
                auto motion=v->getMotion(); w.f64(motion.x); w.f64(motion.y); w.f64(motion.z);
            } else if (auto* f=dynamic_cast<entity::ItemFrameEntity*>(e.get())) {
                w.u8(f->face); w.u8(f->itemRotation); writeItem(w,f->held);
            } else w.f32(static_cast<entity::ShulkerEntity&>(*e).getHealth());
        }
    }
    w.boolean(player_.gliding);
    return w.writeFile(path);
}

bool Game::loadWorld(const std::string& path) {
    if (!world_) return false;
    std::vector<uint8_t> buf;
    Reader r;
    if (!r.readFile(path, buf) || buf.size() < 8 + 4) return false;
    if (std::memcmp(buf.data(), kMagic, 8) != 0) return false;
    r.pos = 8;
    const uint32_t version = r.u32();
    if (version < 2 || version > kVersion || !r.good()) return false;
    r.str();  // the save's own name: keep the one the world was opened under (a copied save must not rename it)
    const int64_t seed = r.i64();
    if (seed != cfg_.seed) return false;  // startWorld must construct the World with the saved seed
    Dimension savedDimension = Dimension::Overworld;
    if (version >= 7) savedDimension = static_cast<Dimension>(r.u8());
    time_ = r.i64();
    world_->setGameTime(r.i64());
    spawnPos_ = {r.i32(), r.i32(), r.i32()};
    creative_ = r.boolean(); dead_ = r.boolean(); r.boolean();
    health_ = r.f32();
    food_.food = r.i32(); food_.timer = r.i32(); food_.saturation = r.f32(); food_.exhaustion = r.f32();
    air_ = r.i32(); fireTicks_ = r.i32(); invulnerable_ = r.i32(); hurtTime_ = r.i32(); fallDistance_ = r.f32();
    selected_ = r.i32(); craftSize_ = r.i32();
    if (version >= 6) { xp_ = r.i32(); xpLevel_ = r.i32(); }
    player_.x = r.f64(); player_.y = r.f64(); player_.z = r.f64();
    player_.prevX = r.f64(); player_.prevY = r.f64(); player_.prevZ = r.f64();
    player_.vx = r.f64(); player_.vy = r.f64(); player_.vz = r.f64();
    player_.yaw = r.f32(); player_.pitch = r.f32();
    player_.onGround = r.boolean(); player_.flying = r.boolean(); player_.sprinting = r.boolean(); player_.sneaking = r.boolean();
    const uint32_t nInv = r.u32();
    inv_ = {};
    for (uint32_t i = 0; i < nInv && i < inv_.size(); ++i) inv_[i] = readItem(r);
    const uint32_t nGrid = r.u32();
    grid_ = {};
    for (uint32_t i = 0; i < nGrid && i < grid_.size(); ++i) grid_[i] = readItem(r);
    cursor_ = readItem(r);
    const uint32_t nEnder = r.u32();
    ender_.assign(nEnder, {});
    for (uint32_t i = 0; i < nEnder; ++i) ender_[i] = readItem(r);
    armor_ = {};
    for (ItemStack& s : armor_) s = readItem(r);
    offhand_ = {};
    if (version >= 3) offhand_ = readItem(r);

    const uint32_t nEdits = r.u32();
    std::vector<World::BlockEdit> edits;
    edits.reserve(nEdits);
    for (uint32_t i = 0; i < nEdits; ++i) {
        const int x = r.i32(), y = r.i32(), z = r.i32();
        edits.push_back({x, y, z, static_cast<BlockId>(r.u16())});
    }
    world_->setEdits(edits);
    const uint32_t nContainers = r.u32();
    for (uint32_t i = 0; i < nContainers; ++i) {
        const BlockPos p{r.i32(), r.i32(), r.i32()};
        Container c;
        const uint32_t n = r.u32();
        c.items.resize(n);
        for (uint32_t j = 0; j < n; ++j) c.items[j] = readItem(r);
        c.burn = r.i32(); c.burnTotal = r.i32(); c.cook = r.i32(); c.cookTotal = r.i32();
        if (version >= 4) { c.cooldown = r.i32(); c.fuel = r.i32(); c.brew = r.i32(); c.signal = r.i32(); }
        if (version >= 9) { c.spawnType = r.str(); c.spawnDelay = r.i32(); }
        world_->setContainer(p, c);
    }

    mobs_.clear();
    const uint32_t nMobs = r.u32();
    for (uint32_t i = 0; i < nMobs; ++i) mobs_.push_back(readMob(r));
    entities_.clear();
    const uint32_t nEntities = r.u32();
    for (uint32_t i = 0; i < nEntities; ++i) {
        const std::string name = r.str();
        const double ox = r.f64(), oy = r.f64(), oz = r.f64();
        const double px = r.f64(), py = r.f64(), pz = r.f64();
        const float pry = r.f32(), prp = r.f32(), ry = r.f32(), rp = r.f32();
        const float hy = r.f32(), ofs = r.f32();
        const double mx = r.f64(), my = r.f64(), mz = r.f64();
        const int age = r.i32(), resist = r.i32(), fire = r.i32(), air = r.i32();
        const bool onGround = r.boolean(), sneaking = r.boolean(), sprinting = r.boolean();
        const float health = r.f32();
        const int hurt = r.i32(), death = r.i32();
        if (!r.good()) return false;
        entity::MobType type;
        entity::Mob view;
        view.x = px; view.y = py; view.z = pz; view.bodyYaw = ry; view.color = "white";
        const bool known = mobTypeByName(name, type);
        if (known) view.type = type;
        if (!known || (!spawnAnimal(view) && !spawnHostile(type, px, py, pz, ry))) {
            if (version >= 5 && !readEntityExtras(r, nullptr)) return false;
            continue;
        }
        entity::Entity& e = *entities_.back();
        e.setPosition(px, py, pz);
        e.prevPosX = ox; e.prevPosY = oy; e.prevPosZ = oz;
        e.setRotation(ry, rp);
        e.prevRotationYaw = pry; e.prevRotationPitch = prp;
        e.setMotion(mx, my, mz);
        e.ticksExisted = age; e.hurtResistantTime = resist; e.setFireTicks(fire); e.setAir(air);
        e.onGround = onGround; e.sneaking = sneaking; e.sprinting = sprinting;
        if (auto* le = dynamic_cast<entity::LivingEntity*>(&e)) {
            le->rotationYawHead = hy; le->renderYawOffset = ofs;
            le->prevRotationYawHead = hy; le->prevRenderYawOffset = ofs;
            le->setHealth(health); le->hurtTime = hurt; le->deathTime = death;
        }
        if (version >= 5 && !readEntityExtras(r, dynamic_cast<entity::VillagerEntity*>(&e))) return false;
    }
    drops_.clear();
    const uint32_t nDrops = r.u32();
    for (uint32_t i = 0; i < nDrops; ++i) {
        Drop d;
        d.stack = readItem(r);
        d.x = r.f64(); d.y = r.f64(); d.z = r.f64(); d.vx = r.f64(); d.vy = r.f64(); d.vz = r.f64();
        d.age = r.i32(); d.pickupDelay = r.i32(); d.hoverStart = r.f32();
        drops_.push_back(d);
    }
    arrows_.clear();
    const uint32_t nArrows = r.u32();
    for (uint32_t i = 0; i < nArrows; ++i) {
        Arrow a;
        a.x = r.f64(); a.y = r.f64(); a.z = r.f64(); a.prevX = r.f64(); a.prevY = r.f64(); a.prevZ = r.f64();
        a.vx = r.f64(); a.vy = r.f64(); a.vz = r.f64(); a.yaw = r.f32(); a.pitch = r.f32(); a.age = r.i32(); a.inGround = r.boolean(); a.playerShot = version >= 11 && r.boolean();
        arrows_.push_back(a);
    }
    if (version >= 10) {
        world_->ensureArea(math::floorInt(player_.x) >> 4, math::floorInt(player_.z) >> 4,
                           math::floorInt(player_.x) >> 4, math::floorInt(player_.z) >> 4);
        for (int di = 0; di < 3; ++di) {
            if (di == static_cast<int>(savedDimension)) continue;
            DimensionPlayerState st;
            const bool visited = r.boolean();
            st.x = r.f64(); st.y = r.f64(); st.z = r.f64();
            st.vx = r.f64(); st.vy = r.f64(); st.vz = r.f64();
            st.yaw = r.f32(); st.pitch = r.f32();
            st.onGround = r.boolean(); st.flying = r.boolean(); st.sprinting = r.boolean(); st.sneaking = r.boolean();
            const uint32_t nOtherEdits = r.u32();
            std::vector<World::BlockEdit> otherEdits;
            otherEdits.reserve(nOtherEdits);
            for (uint32_t i = 0; i < nOtherEdits; ++i)
                otherEdits.push_back({r.i32(), r.i32(), r.i32(), static_cast<BlockId>(r.u16())});
            const uint32_t nOtherContainers = r.u32();
            std::vector<std::pair<BlockPos, Container>> otherContainers;
            otherContainers.reserve(nOtherContainers);
            for (uint32_t i = 0; i < nOtherContainers; ++i) {
                const BlockPos p{r.i32(), r.i32(), r.i32()};
                Container c;
                const uint32_t n = r.u32();
                c.items.resize(n);
                for (uint32_t j = 0; j < n; ++j) c.items[j] = readItem(r);
                c.burn = r.i32(); c.burnTotal = r.i32(); c.cook = r.i32(); c.cookTotal = r.i32();
                c.cooldown = r.i32(); c.fuel = r.i32(); c.brew = r.i32(); c.signal = r.i32();
                c.spawnType = r.str(); c.spawnDelay = r.i32();
                otherContainers.emplace_back(p, c);
            }
            if (visited || !otherEdits.empty() || !otherContainers.empty()) {
                World* w = worldFor(static_cast<Dimension>(di), true);
                w->setEdits(otherEdits);
                for (auto& [p, c] : otherContainers) w->setContainer(p, c);
            }
            dimensionPlayers_[di] = st;
            dimensionInitialized_[di] = visited;
        }
    } else if (version >= 7) {
        world_->ensureArea(math::floorInt(player_.x) >> 4, math::floorInt(player_.z) >> 4,
                           math::floorInt(player_.x) >> 4, math::floorInt(player_.z) >> 4);
        const Dimension otherDim = savedDimension == Dimension::Overworld ? Dimension::Nether : Dimension::Overworld;
        if (!dimensionWorlds_[static_cast<int>(otherDim)])
            dimensionWorlds_[static_cast<int>(otherDim)] = std::make_unique<World>(cfg_.seed, otherDim);
        World* otherWorld = dimensionWorlds_[static_cast<int>(otherDim)].get();
        const uint32_t nOtherEdits = r.u32();
        std::vector<World::BlockEdit> otherEdits;
        otherEdits.reserve(nOtherEdits);
        for (uint32_t i = 0; i < nOtherEdits; ++i)
            otherEdits.push_back({r.i32(), r.i32(), r.i32(), static_cast<BlockId>(r.u16())});
        otherWorld->setEdits(otherEdits);
        const uint32_t nOtherContainers = r.u32();
        for (uint32_t i = 0; i < nOtherContainers; ++i) {
            const BlockPos p{r.i32(), r.i32(), r.i32()};
            Container c;
            const uint32_t n = r.u32();
            c.items.resize(n);
            for (uint32_t j = 0; j < n; ++j) c.items[j] = readItem(r);
            c.burn = r.i32(); c.burnTotal = r.i32(); c.cook = r.i32(); c.cookTotal = r.i32();
            c.cooldown = r.i32(); c.fuel = r.i32(); c.brew = r.i32(); c.signal = r.i32();
            if (version >= 9) { c.spawnType = r.str(); c.spawnDelay = r.i32(); }
            otherWorld->setContainer(p, c);
        }
        DimensionPlayerState otherState;
        const bool otherVisited = r.boolean();
        otherState.x = r.f64(); otherState.y = r.f64(); otherState.z = r.f64();
        otherState.vx = r.f64(); otherState.vy = r.f64(); otherState.vz = r.f64();
        otherState.yaw = r.f32(); otherState.pitch = r.f32();
        otherState.onGround = r.boolean(); otherState.flying = r.boolean();
        otherState.sprinting = r.boolean(); otherState.sneaking = r.boolean();
        dimensionPlayers_[static_cast<int>(otherDim)] = otherState;
        dimensionInitialized_[static_cast<int>(otherDim)] = otherVisited;
    }
    if (version >= 8) portalCooldown_ = r.i32();
    if (version >= 11) {
        endDragonDefeated_ = r.boolean();
        endDragonHealth_ = r.f32();
        endGatewayIndex_ = r.i32();
        const auto count = r.u32();
        if (!r.good() || count > (r.size - r.pos) / 24 || !std::isfinite(endDragonHealth_) ||
            endDragonHealth_ < 0 || endDragonHealth_ > 200 || endGatewayIndex_ < 0) return false;
        endGateways_.clear();
        for (uint32_t i = 0; i < count; ++i) {
            BlockPos main{r.i32(), r.i32(), r.i32()}, far{r.i32(), r.i32(), r.i32()};
            endGateways_.emplace_back(main, far);
        }
        endCrystalMask_ = r.u16();
        endDeathTicks_ = r.i32();
        if (endDeathTicks_ < -1 || endDeathTicks_ >= 200 || endCrystalMask_ > 0x3fff) return false;
    } else {
        endDragonDefeated_ = false;
        endDragonHealth_ = 200;
        endCrystalMask_ = 1023;
        endGatewayIndex_ = endDeathTicks_ = 0;
        endGateways_.clear();
    }
    if (!r.good()) return false;
    ridingId_ = -1;
    spawnedCityMarkers_.clear();
    for (auto& list : parkedEntities_) list.clear();
    if (version >= 12) {
        const auto markerCount=r.u32();
        if (markerCount>(r.size-r.pos)/12) return false;
        for (uint32_t i=0;i<markerCount;++i) spawnedCityMarkers_.insert({r.i32(),r.i32(),r.i32()});
        for (int di=0;di<3;++di) {
            auto& list=di==static_cast<int>(savedDimension) ? entities_ : parkedEntities_[di];
            World* owner=worldFor(static_cast<Dimension>(di),true);
            const auto count=r.u32();
            for (uint32_t i=0;i<count;++i) {
                const auto name=r.str();
                const double x=r.f64(), y=r.f64(), z=r.f64(); const float yaw=r.f32();
                std::unique_ptr<entity::Entity> e;
                if (name=="minecart" || name=="boat") {
                    const ItemId item=r.u16();
                    if (item>=itemCount()) return false;
                    auto v=std::make_unique<entity::VehicleEntity>(owner,name=="boat",item);
                    if (r.boolean() && di==static_cast<int>(savedDimension)) ridingId_=v->getEntityId();
                    const double vx=r.f64(), vy=r.f64(), vz=r.f64(); v->setMotion(vx,vy,vz);
                    e=std::move(v);
                } else if (name=="item_frame") {
                    auto f=std::make_unique<entity::ItemFrameEntity>(owner);
                    f->face=r.u8(); f->itemRotation=r.u8(); f->held=readItem(r);
                    if (f->face<FaceNorth || f->face>FaceEast || f->held.id>=itemCount() || f->itemRotation>7) return false;
                    e=std::move(f);
                } else if (name=="shulker") {
                    auto sh=entity::spawn<entity::ShulkerEntity>(owner);
                    sh->setHealth(r.f32()); e=std::move(sh);
                } else return false;
                if (!r.good()) return false;
                e->setLocationAndAngles(x,y,z,yaw,0);
                list.push_back(std::move(e));
            }
        }
    }
    player_.gliding=version>=12 && r.boolean();
    if (!r.good()) return false;
    dimension_ = savedDimension;
    pendingDragonDeath_ = false;
    if (dimension_ == Dimension::End) ensureDragonFight();
    dimensionInitialized_[static_cast<int>(savedDimension)] = true;
    breaking_ = false; inventoryOpen_ = false; paused_ = false; screen_ = 0;
    return true;
}

}  // namespace mc::client
