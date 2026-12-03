// Survival mode for the Game: mining with tools (progress + crack overlay), loot-table drops as item entities that
// can be picked up, a 36-slot inventory, health / food / air (fall, lava, fire, drowning, cactus, void, starving),
// eating, dying and respawning.
#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "client/Game.hpp"

#include <raymath.h>
#include <rlgl.h>

#include "client/ItemIcons.hpp"
#include "client/Sound.hpp"
#include "client/Particles.hpp"
#include "entity/LivingEntity.hpp"
#include "entity/passive/VillagerEntity.hpp"
#include "world/Enchantments.hpp"
#include "world/PotionTypes.hpp"
#include "entity/projectile/PotionEntity.hpp"
#include "core/MathHelper.hpp"
#include "world/Crafting.hpp"
#include "world/BlockBehaviour.hpp"
#include "world/BlockModel.hpp"
#include "world/Fluids.hpp"

namespace mc::client {

namespace {
bool solidAt(const World& w, double x, double y, double z) {
    return blockInfo(w.getBlock(math::floorInt(x), math::floorInt(y), math::floorInt(z))).collidable;
}
}  // namespace

bool Game::giveItem(ItemStack s) {
    const int max = itemInfo(s.id).maxStack;
    for (int pass = 0; pass < 2 && s.count > 0; ++pass)  // fill matching stacks, then empty slots (hotbar first)
        for (ItemStack& slot : inv_) {
            if (s.count <= 0) break;
            if (pass == 0 && slot.id == s.id && slot.damage == s.damage && slot.enchants == s.enchants && slot.count < max) {
                const int n = std::min(max - slot.count, s.count);
                slot.count += n;
                s.count -= n;
            } else if (pass == 1 && slot.empty()) {
                slot = {s.id, std::min(max, s.count), s.damage};
                slot.enchants = s.enchants;
                s.count -= slot.count;
            }
        }
    return s.count <= 0;
}

void Game::spawnDrop(ItemStack s, double x, double y, double z, double vx, double vy, double vz) {
    if (s.empty()) return;
    drops_.push_back({s, x, y, z, vx, vy, vz});
    // ItemEntity.hoverStart = rand.nextFloat() * 2pi, but deterministic per position so screenshot runs repeat
    const double h = std::sin(x * 12.9898 + y * 78.233 + z * 37.719) * 43758.5453;
    drops_.back().hoverStart = static_cast<float>((h - std::floor(h)) * 6.2831853);
}

// Block.spawnAsEntity
void Game::dropBlockLoot(BlockId state, BlockPos p, ItemId tool) {
    JavaRandom& r = world_->random();
    for (const ItemStack& s : blockDrops(state, tool, r)) {
        const double x = p.x + r.nextFloat() * 0.5 + 0.25, y = p.y + r.nextFloat() * 0.5 + 0.25, z = p.z + r.nextFloat() * 0.5 + 0.25;
        spawnDrop(s, x, y, z, r.nextDouble() * 0.2 - 0.1, 0.2, r.nextDouble() * 0.2 - 0.1);
    }
}

// PlayerEntity.dropItem: thrown forward from the eyes
void Game::throwItem(ItemStack s) {
    const double yaw = player_.yaw * math::kPi / 180.0, pitch = player_.pitch * math::kPi / 180.0;
    const double vx = -std::sin(yaw) * std::cos(pitch) * 0.3, vz = std::cos(yaw) * std::cos(pitch) * 0.3, vy = -std::sin(pitch) * 0.3 + 0.1;
    const std::string n = itemInfo(s.id).name;
    if ((n == "splash_potion" || n == "lingering_potion") && playerProxy_) {
        auto potion = std::make_unique<entity::PotionEntity>(world_, *playerProxy_);
        potion->setPotion(potiontypes::potionFor(s.damage));
        potion->shoot(vx * 3.0, vy * 3.0, vz * 3.0, 1.0f, 1.0f);
        entities_.push_back(std::move(potion));
        return;
    }
    spawnDrop(s, player_.x, player_.y + player_.eyeHeight() - 0.3, player_.z, vx, vy, vz);
    drops_.back().pickupDelay = 40;
}

void Game::tickDrops() {
    const entity::Aabb reach = player_.boundingBox();
    for (Drop& d : drops_) {
        ++d.age;
        const bool water = fluidState(world_->getBlock(math::floorInt(d.x), math::floorInt(d.y), math::floorInt(d.z))).type == FluidType::Water;
        if (water) d.vy = d.vy < 0.06 ? d.vy + 5.0e-4 : d.vy, d.vx *= 0.99, d.vz *= 0.99;
        else d.vy -= 0.04;
        if (solidAt(*world_, d.x, d.y, d.z)) d.vy = 0.1;  // pushed out of blocks
        const double ny = d.y + d.vy;
        bool onGround = false;
        if (d.vy < 0 && solidAt(*world_, d.x, ny - 0.125, d.z)) {
            d.y = std::floor(ny - 0.125) + 1.125;
            d.vy = 0;
            onGround = true;
        } else {
            d.y = ny;
        }
        if (!solidAt(*world_, d.x + d.vx, d.y, d.z)) d.x += d.vx; else d.vx = 0;
        if (!solidAt(*world_, d.x, d.y, d.z + d.vz)) d.z += d.vz; else d.vz = 0;
        const float slip = onGround ? blockInfo(world_->getBlock(math::floorInt(d.x), math::floorInt(d.y - 1), math::floorInt(d.z))).slipperiness * 0.98f : 0.98f;
        d.vx *= slip;
        d.vz *= slip;
        d.vy *= 0.98;
        if (onGround) d.vy *= -0.5;
        // PlayerEntity.collideWithNearbyEntities: pick up within the player box grown by (1, 0.5, 1)
        if (!dead_ && d.age >= d.pickupDelay && d.x > reach.minX - 1 && d.x < reach.maxX + 1 && d.y > reach.minY - 0.5 &&
            d.y < reach.maxY + 0.5 && d.z > reach.minZ - 1 && d.z < reach.maxZ + 1) {
            const int before = d.stack.count;
            ItemStack left = d.stack;
            // giveItem is all-or-nothing per call; add one at a time so partial pickups work
            while (left.count > 0 && giveItem({left.id, 1, left.damage})) { --left.count; sound::play("click", 0.35f, 1.2f); }
            d.stack = left;
            if (left.count != before) d.age = std::max(d.age, 6000 - 1);  // picked up (fully or partly)
            if (left.count > 0) d.age = d.pickupDelay;
        }
    }
    drops_.erase(std::remove_if(drops_.begin(), drops_.end(), [](const Drop& d) { return d.stack.empty() || d.age >= 6000 || d.y < -64; }), drops_.end());
}

void Game::addEffect(const potion::Effect& e, int duration, int amplifier) {
    for (PlayerEffect& fx : effects_)
        if (fx.potion == &e) { fx.duration = std::max(fx.duration, duration); fx.amplifier = std::max(fx.amplifier, amplifier); return; }
    effects_.push_back({&e, duration, amplifier});
}

void Game::hurt(float amount, const util::DamageSource* src, bool exhaustion) {
    if (creative_ || dead_ || amount <= 0) return;
    // LivingEntity.applyArmorCalculations / damageAfterAbsorb: armour reduces all but unblockable damage
    if (src && !src->isUnblockable()) {
        int armor = 0;
        float toughness = 0.0f;
        for (const ItemStack& a : armor_) {
            if (a.empty()) continue;
            armor += armorPoints(a.id);
            toughness += armorToughness(a.id);
        }
        amount = entity::LivingEntity::damageAfterAbsorb(amount, static_cast<float>(armor), toughness);
        const std::string dtype = src && src->isFireDamage() ? "fire" : src && src->isExplosion() ? "explosion"
                                : src && src->isProjectile() ? "projectile" : "other";
        const std::vector<ItemStack> armorVec(armor_.begin(), armor_.end());
        const int prot = enchant::protectionLevel(armorVec, dtype);
        if (prot > 0) amount *= std::max(0.0f, 1.0f - 0.04f * static_cast<float>(prot));
        // LivingEntity.damageArmor: each piece absorbs a quarter of the hit
        const int wear = std::max(1, static_cast<int>(std::ceil(amount / 4.0f)));
        for (ItemStack& a : armor_) if (!a.empty()) damageItem(a, wear);
    }
    if (amount <= 0) return;
    // LivingEntity.attackEntityFrom: during the first half of the invulnerability window only the extra counts
    if (invulnerable_ > 10) {
        if (amount <= lastDamage_) return;
        health_ -= amount - lastDamage_;
        lastDamage_ = amount;
    } else {
        lastDamage_ = amount;
        invulnerable_ = 20;
        health_ -= amount;
        hurtTime_ = 10;
    }
    sound::play("hurt", 0.8f, 0.9f + static_cast<float>(std::rand() % 10) / 50.0f);
    particles::crit(player_.x, player_.y + 1.0, player_.z, 4);
    if (exhaustion) food_.addExhaustion(src ? src->getHungerDamage() : 0.1f);
    if (src) deathCause_ = src->deathMessageKey();
    if (health_ <= 0) die();
}

void Game::die() {
    health_ = 0;
    dead_ = true;
    breaking_ = false;
    JavaRandom& r = world_->random();
    for (ItemStack& s : inv_) {  // PlayerInventory.dropAllItems: scattered
        if (s.empty()) continue;
        const float f = r.nextFloat() * 0.5f, a = r.nextFloat() * static_cast<float>(2 * math::kPi);
        spawnDrop(s, player_.x, player_.y + 1.32, player_.z, -std::sin(a) * f, 0.2, std::cos(a) * f);
        drops_.back().pickupDelay = 40;
        s = {};
    }
    for (ItemStack& a : armor_)  // dead players drop their armour as well
        if (!a.empty()) { spawnDrop(a, player_.x, player_.y + 1.32, player_.z, 0, 0.2, 0); a = {}; }
    if (!offhand_.empty()) { spawnDrop(offhand_, player_.x, player_.y + 1.32, player_.z, 0, 0.2, 0); offhand_ = {}; }
    for (ItemStack& g : grid_)
        if (!g.empty()) { spawnDrop(g, player_.x, player_.y + 1.32, player_.z, 0, 0.2, 0); g = {}; }
    if (!cursor_.empty()) spawnDrop(cursor_, player_.x, player_.y + 1.32, player_.z, 0, 0.2, 0);
    cursor_ = {};
    craftSize_ = 2;
    inventoryOpen_ = false;
    captureMouse(false);
}

void Game::respawn() {
    dead_ = false;
    health_ = 20;
    food_ = FoodStats{};
    air_ = 300;
    fireTicks_ = 0;
    fallDistance_ = 0;
    invulnerable_ = 0; hurtTime_ = 0; lastDamage_ = 0; useTicks_ = 0;
    breakAmount_ = 0; breakDelay_ = 0; breaking_ = false;
    effects_.clear(); deathCause_.clear();
    player_.teleport(spawnPos_.x + 0.5, spawnPos_.y, spawnPos_.z + 0.5);
    player_.vx = player_.vy = player_.vz = 0;
    captureMouse(true);
}

void Game::survivalTick(bool wasOnGround, double prevY) {
    if (invulnerable_ > 0) --invulnerable_;
    if (hurtTime_ > 0) --hurtTime_;
    if (dead_ || creative_) return;
    const entity::Aabb bb = player_.boundingBox();
    bool lava = false, cactus = false;
    for (int x = math::floorInt(bb.minX - 0.01); x <= math::floorInt(bb.maxX + 0.01); ++x)
        for (int y = math::floorInt(bb.minY); y <= math::floorInt(bb.maxY); ++y)
            for (int z = math::floorInt(bb.minZ - 0.01); z <= math::floorInt(bb.maxZ + 0.01); ++z) {
                const BlockId s = world_->getBlock(x, y, z);
                lava = lava || fluidState(s).type == FluidType::Lava;
                cactus = cactus || stateDesc(s).name == "cactus";
            }
    const BlockId eye = world_->getBlock(math::floorInt(player_.x), math::floorInt(player_.y + player_.eyeHeight()), math::floorInt(player_.z));
    const bool eyesInWater = fluidState(eye).type == FluidType::Water;

    // fall damage (LivingEntity.fall): ceil(distance - 3) on landing; water and flight reset it
    if (player_.inWater || player_.flying || player_.gliding || ridingId_ >= 0 || lava) fallDistance_ = 0;
    else if (player_.y < prevY) fallDistance_ += static_cast<float>(prevY - player_.y);
    if (player_.onGround && !wasOnGround) {
        const int dmg = static_cast<int>(std::ceil(fallDistance_ - 3.0f));
        if (dmg > 0) hurt(static_cast<float>(dmg));
        fallDistance_ = 0;
    }
    if (player_.onGround) fallDistance_ = 0;
    // lava sets on fire (Entity.setOnFireFromLava), fire hurts once a second, water puts it out
    if (lava) { hurt(4); fireTicks_ = std::max(fireTicks_, 300); }
    if (fireTicks_ > 0) {
        if (player_.inWater) fireTicks_ = 0;
        else if (--fireTicks_ % 20 == 0) hurt(1);
    }
    if (cactus) hurt(1);
    if (player_.y < -64) hurt(4);
    // air (LivingEntity.baseTick): -1 per tick under water, 2 damage each time it runs out
    if (eyesInWater) {
        if (--air_ <= -20) { air_ = 0; hurt(2); }
    } else {
        air_ = std::min(air_ + 4, 300);
    }
    // exhaustion: sprinting 0.1/m, swimming 0.01/m, jumping 0.05 (sprint-jump 0.2)
    const double moved = std::hypot(player_.x - player_.prevX, player_.z - player_.prevZ);
    if (player_.sprinting) food_.addExhaustion(0.1f * static_cast<float>(moved));
    else if (player_.inWater) food_.addExhaustion(0.01f * static_cast<float>(moved));
    if (wasOnGround && !player_.onGround && player_.vy > 0) food_.addExhaustion(player_.sprinting ? 0.2f : 0.05f);
    if (food_.food <= 6) player_.sprinting = false;
    // PlayerEntity.outOfWorld: the void hurts before the fallback teleport in Player::tick
    if (prevY < -32.0) {
        hurt(4.0f, &util::DamageSource::OUT_OF_WORLD, false);
        player_.teleport(spawnPos_.x + 0.5, spawnPos_.y, spawnPos_.z + 0.5);
        player_.vx = player_.vy = player_.vz = 0;
    }
    // potion effects on the player (regeneration / poison / hunger from food)
    for (size_t i = 0; i < effects_.size();) {
        PlayerEffect& fx = effects_[i];
        if (--fx.duration <= 0) { effects_.erase(effects_.begin() + static_cast<long>(i)); continue; }
        if (fx.potion == &potion::Effects::REGENERATION && fx.duration % (50 / (fx.amplifier + 1)) == 0)
            health_ = std::min(20.0f, health_ + 1.0f);
        else if (fx.potion == &potion::Effects::POISON && fx.duration % (25 / (fx.amplifier + 1)) == 0 && health_ > 1.0f)
            hurt(1.0f, &util::DamageSource::MAGIC, false);
        else if (fx.potion == &potion::Effects::HUNGER)
            food_.addExhaustion(0.005f * (fx.amplifier + 1));
        ++i;
    }
    const float dh = food_.tick(health_, 20.0f);
    if (dh > 0) health_ = std::min(20.0f, health_ + dh);
    else if (dh < 0) hurt(-dh, &util::DamageSource::STARVE, false);  // starvation must not feed its own exhaustion

    // mining: hold the button; progress from the tool and the block's hardness
    const bool attack = mouseCaptured_ && !inventoryOpen_ && settings_.down("key.attack") && targetMob_ < 0 && targetEntity_ < 0;
    if (!attack || !target_.hit) {
        if (!cfg_.testSurvival) breaking_ = false;
        else if (breaking_ && target_.hit) breakPos_ = target_.block;  // dev scene: show the cracks on the targeted block
    } else {
        if (!breaking_ || !(breakPos_ == target_.block)) { breaking_ = true; breakPos_ = target_.block; breakAmount_ = 0; }
        if (breakDelay_ > 0) {
            --breakDelay_;
        } else {
            const BlockId s = world_->getBlock(breakPos_.x, breakPos_.y, breakPos_.z);
            const ItemId tool = inv_[selected_].id;
            breakAmount_ += breakProgress(s, inv_[selected_], player_.onGround, eyesInWater);
            if (breakAmount_ >= 1.0f) {
                if (canHarvest(tool, s)) dropBlockLoot(s, breakPos_, tool);
                dropContainer(breakPos_);
                mc::breakBlock(*world_, breakPos_);
                sound::play("break", 0.7f, 0.9f + static_cast<float>(std::rand() % 10) / 50.0f);
                particles::blockBreak(s, breakPos_.x + 0.5, breakPos_.y + 0.5, breakPos_.z + 0.5);
                damageItem(inv_[selected_], 1);  // ItemStack.damageItem on block break
                food_.addExhaustion(0.005f);
                breaking_ = false;
                breakDelay_ = 5;  // PlayerController.blockHitDelay
            }
        }
    }
    // eating: hold use with food for 32 ticks (dried kelp 16)
    const ItemStack& held = inv_[selected_];
    const ItemInfo& hi = itemInfo(held.id);
    const std::string hn = hi.name;
    const bool edible = hi.hunger > 0 && (food_.food < 20 || hn == "golden_apple" || hn == "enchanted_golden_apple" || hn == "chorus_fruit");
    const bool drinkablePotion = hn == "potion" && potiontypes::drinkable(held.damage);
    if (drinkablePotion && mouseCaptured_ && !inventoryOpen_ && settings_.down("key.use")) {
        if (++useTicks_ >= 32) {
            const potion::Potion& p = potiontypes::potionFor(held.damage);
            for (const potion::EffectInstance& e : p.effects) addEffect(e.getPotion(), e.getDuration(), e.getAmplifier());
            sound::play("drink", 0.7f, 1.0f);
            ItemStack& slot = inv_[selected_];
            if (--slot.count <= 0) slot = {};
            giveItem({findItem("glass_bottle"), 1});
            useTicks_ = 0;
        }
    } else if (edible && mouseCaptured_ && !inventoryOpen_ && settings_.down("key.use")) {
        if (++useTicks_ >= (hn == "dried_kelp" ? 16 : 32)) {
            food_.add(hi.hunger, hi.saturation);
            sound::play("eat", 0.7f, 0.9f + static_cast<float>(std::rand() % 10) / 50.0f);
            particles::heart(player_.x, player_.y + 1.4, player_.z, 2);
            if (hn == "golden_apple") addEffect(potion::Effects::REGENERATION, 100, 1);
            else if (hn == "enchanted_golden_apple") { addEffect(potion::Effects::REGENERATION, 600, 1); addEffect(potion::Effects::ABSORPTION, 600, 1); }
            else if (hn == "rotten_flesh") addEffect(potion::Effects::HUNGER, 600, 0);
            else if (hn == "raw_chicken") addEffect(potion::Effects::HUNGER, 600, 0);
            else if (hn == "pufferfish") { addEffect(potion::Effects::POISON, 1200, 1); addEffect(potion::Effects::NAUSEA, 1200, 0); }
            ItemStack& slot = inv_[selected_];
            if (--slot.count <= 0) slot = {};
            if (hn == "mushroom_stew" || hn == "rabbit_stew" || hn == "beetroot_soup" || hn == "suspicious_stew") giveItem({findItem("bowl"), 1});
            useTicks_ = 0;
        }
    } else {
        useTicks_ = 0;
    }
}

ItemStack Game::craftOutput() const {
    std::array<ItemStack, 9> g{};
    for (int i = 0; i < craftSize_ * craftSize_; ++i) g[i] = grid_[i];
    ItemStack out = craftResult(g.data(), craftSize_, craftSize_);
    if (!out.empty()) return out;
    // Stonecutting: a single ingredient in any slot of the crafting grid
    for (int i = 0; i < craftSize_ * craftSize_; ++i)
        if (!g[i].empty()) { out = stonecutResult(g[i].id); if (!out.empty()) return out; }
    return {};
}

// Back to the inventory (or the ground) go the crafting grid and the cursor stack, like Container.onContainerClosed
std::vector<ItemStack>* Game::openItems() {
    if (enderOpen_) return &ender_;
    if (screen_ < 2) return nullptr;
    Container* c = world_->container(containerPos_);
    return c ? &c->items : nullptr;
}

// Right click on a block with a screen (crafting table, furnaces, chests, barrels, ender chest, shulker boxes)
bool Game::openContainer(BlockPos pos) {
    const std::string n = stateDesc(world_->getBlock(pos.x, pos.y, pos.z)).name;
    int screen = -1;
    std::string title;
    if (n == "crafting_table") screen = 1;
    else if (n == "furnace" || n == "blast_furnace" || n == "smoker") {
        screen = 2;
        title = n == "furnace" ? "Furnace" : n == "smoker" ? "Smoker" : "Blast Furnace";
        furnaceGui_ = n;
    } else if (n == "chest" || n == "trapped_chest" || n == "barrel" || n == "ender_chest") {
        screen = 3;
        title = n == "barrel" ? "Barrel" : n == "ender_chest" ? "Ender Chest" : "Chest";
    } else if (n.size() >= 11 && n.compare(n.size() - 11, 11, "shulker_box") == 0) {
        screen = 4;
        title = "Shulker Box";
    } else if (n == "hopper") {
        screen = 6;
        title = "Hopper";
    } else if (n == "dispenser" || n == "dropper") {
        screen = 7;
        title = n == "dispenser" ? "Dispenser" : "Dropper";
    } else if (n == "enchanting_table") {
        screen = 8;
        title = "Enchantment";
    } else if (n == "anvil" || n == "chipped_anvil" || n == "damaged_anvil") {
        screen = 9;
        title = "Anvil";
    } else if (n == "grindstone") {
        screen = 10;
        title = "Grindstone";
    } else if (n == "brewing_stand") {
        screen = 11;
        title = "Brewing Stand";
    }
    if (screen < 0) return false;
    screen_ = screen;
    craftSize_ = screen == 1 ? 3 : 2;
    containerPos_ = pos;
    enderOpen_ = n == "ender_chest";
    containerTitle_ = title;
    inventoryOpen_ = true;
    captureMouse(false);
    if (screen == 8) refreshEnchantOffers();
    return true;
}

// A broken container block spills its inventory (InventoryHelper.dropInventoryItems)
void Game::dropContainer(BlockPos pos) {
    JavaRandom& r = world_->random();
    for (const ItemStack& s : world_->takeContainer(pos))
        spawnDrop(s, pos.x + 0.1 + r.nextFloat() * 0.8, pos.y + 0.1 + r.nextFloat() * 0.8, pos.z + 0.1 + r.nextFloat() * 0.8,
                  r.nextGaussian() * 0.05, r.nextGaussian() * 0.05 + 0.2, r.nextGaussian() * 0.05);
}

void Game::closeContainer() {
    for (ItemStack& s : grid_)
        if (!s.empty()) { if (!giveItem(s)) throwItem(s); s = {}; }
    if (!cursor_.empty()) { if (!giveItem(cursor_)) throwItem(cursor_); cursor_ = {}; }
    craftSize_ = 2;
    screen_ = 0;
    enderOpen_ = false;
}

// Container.slotClick (PICKUP): swap / merge the clicked slot with the cursor stack (right click: half / one).
// The result slot (45) can only be taken from, and crafting consumes one of each grid ingredient.
bool Game::openTrade(size_t entityIndex) {
    if (entityIndex >= entities_.size()) return false;
    entity::VillagerEntity* villager = dynamic_cast<entity::VillagerEntity*>(entities_[entityIndex].get());
    if (villager) {
        tradeOffers_ = villager->offers();
        containerTitle_ = villager->profession();
    } else {
        static const char* kProfessions[] = {"farmer", "librarian", "blacksmith", "priest", "butcher"};
        tradeOffers_ = tradesFor(kProfessions[entityIndex % 5]);
        containerTitle_ = "Villager";
    }
    tradeTarget_ = static_cast<int>(entityIndex);
    tradeSelected_ = 0;
    screen_ = 5;
    inventoryOpen_ = true;
    captureMouse(false);
    return true;
}

void Game::refreshEnchantOffers() {
    enchantOffers_.clear();
    enchantCosts_.clear();
    Container* c = world_ ? world_->findContainer(containerPos_) : nullptr;
    if (!c || c->items.size() < 2 || c->items[0].empty()) return;
    int books = 0;
    for (int dz = -2; dz <= 2; ++dz)
        for (int dx = -2; dx <= 2; ++dx)
            if (std::abs(dx) == 2 || std::abs(dz) == 2)
                if (stateDesc(world_->getBlock(containerPos_.x + dx, containerPos_.y, containerPos_.z + dz)).name == "bookshelf") ++books;
    const int power = std::min(15, books) + 1;
    for (int i = 0; i < 3; ++i) {
        ItemStack offer = c->items[0];
        const int seed = static_cast<int>(world_->gameTime() * 31 + i * 7919 + containerPos_.x * 17 + containerPos_.z * 31);
        if (enchant::generate(offer, seed, power) == 0) continue;
        enchantOffers_.push_back(offer);
        enchantCosts_.push_back(1 + i * std::max(1, power / 3));
    }
}

void Game::clickSlot(int slot, bool right, bool shift) {
    if (screen_ == 5 && slot >= 60 && slot <= 64) {  // select a trade offer
        if (slot - 60 < static_cast<int>(tradeOffers_.size())) tradeSelected_ = slot - 60;
        return;
    }
    if (screen_ == 5 && slot == 65) {  // perform the selected trade
        if (tradeSelected_ < 0 || tradeSelected_ >= static_cast<int>(tradeOffers_.size())) return;
        TradeOffer& o = tradeOffers_[static_cast<size_t>(tradeSelected_)];
        if (o.uses >= o.maxUses) return;
        entity::VillagerEntity* villager = tradeTarget_ >= 0 && tradeTarget_ < static_cast<int>(entities_.size())
                                         ? dynamic_cast<entity::VillagerEntity*>(entities_[static_cast<size_t>(tradeTarget_)].get()) : nullptr;
        const int price = villager ? villager->priceFor(o, 0) : o.input.count;
        const ItemStack& held = cursor_;
        if (held.id != o.input.id || held.count < price) return;
        cursor_.count -= price;
        if (cursor_.count <= 0) cursor_ = {};
        if (!giveItem(o.output)) throwItem(o.output);
        ++o.uses;
        if (villager) {
            if (static_cast<size_t>(tradeSelected_) < villager->offers().size()) villager->offers()[static_cast<size_t>(tradeSelected_)].uses = o.uses;
            villager->addGossip(0, 1);  // a completed trade improves reputation
        }
        return;
    }
    if (screen_ == 8 && slot >= 60 && slot <= 62) {  // enchanting table: buy an offer
        const size_t k = static_cast<size_t>(slot - 60);
        if (k >= enchantOffers_.size() || k >= enchantCosts_.size()) return;
        Container* c = world_ ? world_->findContainer(containerPos_) : nullptr;
        if (!c || c->items.size() < 2 || c->items[1].id != findItem("lapis_lazuli") || c->items[1].count < enchantCosts_[k]) return;
        if (xpLevel_ < enchantCosts_[k]) return;
        c->items[0].enchants = enchantOffers_[k].enchants;
        c->items[1].count -= enchantCosts_[k];
        if (c->items[1].count <= 0) c->items[1] = {};
        xpLevel_ -= enchantCosts_[k];
        refreshEnchantOffers();
        return;
    }
    if (screen_ == 9 && slot == 48) {  // anvil: combine / repair two items
        Container* c = world_ ? world_->findContainer(containerPos_) : nullptr;
        if (!c || c->items.size() < 3 || c->items[0].empty()) return;
        ItemStack result = c->items[0];
        const ItemStack& second = c->items[1];
        if (!second.empty()) {
            for (const auto& [id, lvl] : second.enchants) {
                int found = -1;
                for (size_t i = 0; i < result.enchants.size(); ++i) if (result.enchants[i].first == id) found = static_cast<int>(i);
                if (found < 0) result.enchants.push_back({id, lvl});
                else result.enchants[static_cast<size_t>(found)].second =
                    std::min(enchant::byId(id) ? enchant::byId(id)->maxLevel : lvl, result.enchants[static_cast<size_t>(found)].second == lvl ? lvl + 1 : std::max(lvl, result.enchants[static_cast<size_t>(found)].second));
            }
            if (second.id == result.id) {
                const int max = itemInfo(result.id).maxDamage;
                result.damage = std::max(0, result.damage - (max - second.damage));
            }
        }
        const int cost = 1 + static_cast<int>(result.enchants.size());
        if (xpLevel_ < cost) return;
        if (!cursor_.empty() && (cursor_.id != result.id || cursor_.count + 1 > itemInfo(result.id).maxStack)) return;
        if (cursor_.empty()) cursor_ = {result.id, 1, result.damage};
        else ++cursor_.count;
        cursor_.enchants = result.enchants;
        c->items[0] = c->items[1] = {};
        xpLevel_ -= cost;
        return;
    }
    if (screen_ == 10 && slot == 48) {  // grindstone: strip enchantments
        Container* c = world_ ? world_->findContainer(containerPos_) : nullptr;
        if (!c || c->items.size() < 3) return;
        ItemStack result = c->items[0].empty() ? c->items[1] : c->items[0];
        if (result.empty()) return;
        result.enchants.clear();
        if (!cursor_.empty() && (cursor_.id != result.id || cursor_.count + 1 > itemInfo(result.id).maxStack)) return;
        if (cursor_.empty()) cursor_ = {result.id, 1, result.damage};
        else ++cursor_.count;
        c->items[0] = c->items[1] = {};
        return;
    }
    // Offhand slot (53) accepts any item.
    if (slot == 53) { std::swap(offhand_, cursor_); return; }
    // Armour slots: 49 helmet, 50 chest, 51 legs, 52 boots (armor_ is boots..helmet).
    if (slot >= 49 && slot <= 52) {
        const int ai = 52 - slot;
        ItemStack& a = armor_[static_cast<size_t>(ai)];
        if (cursor_.empty()) {
            if (!a.empty()) { cursor_ = a; a = {}; }
        } else if (armorSlotFor(cursor_.id) == ai) {
            std::swap(a, cursor_);
        }
        return;
    }
    // Right-click an armour piece in the inventory to equip it (vanilla: right-click / shift-click)
    if (right && slot < 36 && !inv_[slot].empty()) {
        const int idx = armorSlotFor(inv_[slot].id);
        if (idx >= 0) { std::swap(inv_[slot], armor_[idx]); return; }
    }
    if (shift && slot == 45) {  // shift-click the crafting result: craft into the inventory
        for (int n = 0; n < 64; ++n) {
            const ItemStack out = craftOutput();
            if (out.empty() || !giveItem(out)) break;
            for (int i = 0; i < craftSize_ * craftSize_; ++i) {
                ItemStack& g = grid_[i];
                if (g.empty()) continue;
                const std::string gn = itemInfo(g.id).name;
                const ItemId keep = (gn == "milk_bucket" || gn == "water_bucket" || gn == "lava_bucket") ? findItem("bucket")
                                  : gn == "honey_bottle" ? findItem("glass_bottle") : kNoItem;
                if (--g.count <= 0) g = {};
                if (keep != kNoItem && !giveItem({keep, 1})) throwItem({keep, 1});
            }
        }
        return;
    }
    if (shift && slot < 36 && !inv_[slot].empty()) {  // quick move into the crafting grid / container
        ItemStack& s0 = inv_[slot];
        for (int i = 0; i < craftSize_ * craftSize_; ++i)
            if (grid_[i].empty()) { grid_[i] = s0; s0 = {}; return; }
        std::vector<ItemStack>* items = openItems();
        if (items) for (ItemStack& it : *items) if (it.empty()) { it = s0; s0 = {}; return; }
        return;
    }
    if (slot == 45) {
        const ItemStack out = craftOutput();
        if (out.empty()) return;
        if (!cursor_.empty() && (cursor_.id != out.id || cursor_.count + out.count > itemInfo(out.id).maxStack)) return;
        cursor_ = {out.id, (cursor_.empty() ? 0 : cursor_.count) + out.count, cursor_.damage};
        cursor_.enchants = out.enchants;
        for (int i = 0; i < craftSize_ * craftSize_; ++i) {
            ItemStack& g = grid_[i];
            if (g.empty()) continue;
            const std::string n = itemInfo(g.id).name;  // Item.getContainerItem: buckets / bottles stay behind
            const ItemId keep = (n == "milk_bucket" || n == "water_bucket" || n == "lava_bucket") ? findItem("bucket")
                              : n == "honey_bottle" ? findItem("glass_bottle") : kNoItem;
            if (--g.count <= 0) g = {};
            if (keep != kNoItem) { if (g.empty()) g = {keep, 1}; else if (!giveItem({keep, 1})) throwItem({keep, 1}); }
        }
        return;
    }
    std::vector<ItemStack>* items = openItems();
    if (slot >= 46 && (!items || slot - 46 >= static_cast<int>(items->size()))) return;
    if (screen_ == 2 && slot == 48) {  // furnace result: take only
        ItemStack& o = (*items)[2];
        if (o.empty() || (!cursor_.empty() && (cursor_.id != o.id || cursor_.count + o.count > itemInfo(o.id).maxStack))) return;
        cursor_ = {o.id, (cursor_.empty() ? 0 : cursor_.count) + o.count, cursor_.damage};
        cursor_.enchants = o.enchants;
        o = {};
        return;
    }
    ItemStack& s = slot < 36 ? inv_[slot] : slot < 45 ? grid_[slot - 36] : (*items)[slot - 46];
    const int max = itemInfo(s.empty() ? cursor_.id : s.id).maxStack;
    if (cursor_.empty()) {
        if (s.empty()) return;
        const int take = right ? (s.count + 1) / 2 : s.count;
        cursor_ = {s.id, take, s.damage};
        cursor_.enchants = s.enchants;
        if ((s.count -= take) <= 0) s = {};
    } else if (s.empty() || (s.id == cursor_.id && s.damage == cursor_.damage)) {
        const int n = std::min(right ? 1 : cursor_.count, max - (s.empty() ? 0 : s.count));
        if (n <= 0) { if (!right) std::swap(s, cursor_); return; }
        s = {cursor_.id, (s.empty() ? 0 : s.count) + n, cursor_.damage};
        s.enchants = cursor_.enchants;
        if ((cursor_.count -= n) <= 0) cursor_ = {};
    } else {
        std::swap(s, cursor_);
    }
    if (screen_ == 8) refreshEnchantOffers();
}

void Game::drawDrops(float alpha) {
    // ItemRenderer.doRender: the real item model under the GROUND display transform (blocks: translate y 3/16,
    // scale 0.25; flat items: translate y 2/16, scale 0.5), bobbing and spinning around Y. Stacks draw up to five
    // copies like ItemRenderer.getModelCount.
    for (const Drop& d : drops_) {
        const ItemInfo& info = itemInfo(d.stack.id);
        const bool block = !info.flatIcon && icons::hasWorldModel(d.stack.id);
        const float gs = block ? 0.25f : 0.5f;
        const float gy = block ? 3.0f / 16.0f : 2.0f / 16.0f;
        const float bob = std::sin((d.age + alpha) / 10.0f + d.hoverStart) * 0.1f + 0.1f;
        const float spin = ((d.age + alpha) / 20.0f + d.hoverStart) * 180.0f / 3.14159265f;
        const int bx = math::floorInt(d.x), bz = math::floorInt(d.z), by = math::floorInt(d.y + 0.5);
        const bool sky = by >= world_->surfaceHeight(bx, bz) - 1;
        const float bright = sky ? 0.25f + 0.75f * sky_.daylight : 0.35f;
        // raylib row-vector matrices: leftmost transform is applied to the vertex first
        Matrix base = MatrixScale(gs, gs, gs);
        base = MatrixMultiply(base, MatrixTranslate(0, gy, 0));  // display.ground
        base = MatrixMultiply(base, MatrixRotateY(spin * DEG2RAD));
        const Matrix world = MatrixTranslate(static_cast<float>(d.x), static_cast<float>(d.y) + bob + 0.25f * gs, static_cast<float>(d.z));
        int copies = 1;
        if (d.stack.count > 48) copies = 5;
        else if (d.stack.count > 32) copies = 4;
        else if (d.stack.count > 16) copies = 3;
        else if (d.stack.count > 1) copies = 2;
        for (int k = 0; k < copies; ++k) {
            Matrix m = base;
            if (k > 0) {  // ItemRenderer's per-copy random jitter, made deterministic per drop
                const float j = 0.15f * (block ? 1.0f : 0.5f);
                const float ox = std::sin(d.age * 0.71f + k * 2.13f + d.hoverStart) * j;
                const float oy = std::sin(d.age * 0.53f + k * 3.71f + d.hoverStart * 2.0f) * j;
                const float oz = block ? std::sin(d.age * 0.97f + k * 1.37f + d.hoverStart * 3.0f) * j : 0.0f;
                m = MatrixMultiply(m, MatrixTranslate(ox, oy, oz));
            }
            m = MatrixMultiply(m, world);
            if (block) {
                icons::worldModel(atlas_->texture(), d.stack.id, m, bright);
                continue;
            }
            Texture2D tex;
            Rectangle src;
            Color tint;
            bool pre;
            if (!icons::source(atlas_->texture(), d.stack.id, tex, src, tint, pre)) continue;
            const float W = static_cast<float>(tex.width), H = static_cast<float>(tex.height);
            const float u0 = src.x / W, u1 = (src.x + src.width) / W;
            const float vTop = src.y / H, vBot = (src.y + src.height) / H;
            const float c = std::clamp(bright, 0.0f, 1.0f);
            const Vector3 p[4] = {Vector3Transform({-0.5f, 0.5f, 0.0f}, m), Vector3Transform({-0.5f, -0.5f, 0.0f}, m),
                                  Vector3Transform({0.5f, -0.5f, 0.0f}, m), Vector3Transform({0.5f, 0.5f, 0.0f}, m)};
            const float uv[4][2] = {{u0, vTop}, {u0, vBot}, {u1, vBot}, {u1, vTop}};
            rlDrawRenderBatchActive();
            rlDisableBackfaceCulling();
            BeginBlendMode(BLEND_ALPHA);
            rlSetTexture(tex.id);
            rlBegin(RL_QUADS);
            rlColor4ub(static_cast<unsigned char>(tint.r * c), static_cast<unsigned char>(tint.g * c), static_cast<unsigned char>(tint.b * c), 255);
            for (int i = 0; i < 4; ++i) { rlTexCoord2f(uv[i][0], uv[i][1]); rlVertex3f(p[i].x, p[i].y, p[i].z); }
            rlEnd();
            rlSetTexture(0);
            EndBlendMode();
            rlDrawRenderBatchActive();
            rlEnableBackfaceCulling();
        }
    }
}

// DestroyBlockProgress / BlockRendererDispatcher.renderBlockDamage: the crack texture laid over the block's own
// model quads (cubes, slabs, stairs, torches, plants...), pushed slightly towards the camera so it never z-fights.
void Game::drawBreakOverlay() {
    if (!breaking_ || breakAmount_ <= 0 || dead_) return;
    const BlockId state = world_->getBlock(breakPos_.x, breakPos_.y, breakPos_.z);
    if (state == BlockId::Air) return;
    const BlockInfo& info = blockInfo(state);
    const int stage = std::clamp(static_cast<int>(breakAmount_ * 10.0f), 0, 9);
    const TileUV uv = tileUV(crack_[stage]);
    struct Q { float p[4][3]; float t[4][2]; };
    std::vector<Q> quads;
    if (info.shape == RenderShape::Model && info.model >= 0) {
        for (const ModelQuad& mq : bakedModel(info.model).quads) {
            Q q;
            for (int v = 0; v < 4; ++v) {
                for (int i = 0; i < 3; ++i) q.p[v][i] = mq.pos[v][i];
                q.t[v][0] = mq.uv[v][0];
                q.t[v][1] = mq.uv[v][1];
            }
            quads.push_back(q);
        }
    } else if (info.shape == RenderShape::Cross) {
        quads.push_back({{{0.1f, 0, 0.1f}, {0.9f, 0, 0.9f}, {0.9f, 1, 0.9f}, {0.1f, 1, 0.1f}}, {{0, 1}, {1, 1}, {1, 0}, {0, 0}}});
        quads.push_back({{{0.1f, 0, 0.9f}, {0.9f, 0, 0.1f}, {0.9f, 1, 0.1f}, {0.1f, 1, 0.9f}}, {{0, 1}, {1, 1}, {1, 0}, {0, 0}}});
    } else {
        const float h = info.shape == RenderShape::Layer ? 0.125f : 1.0f;
        const float f[6][4][3] = {{{0, 0, 0}, {1, 0, 0}, {1, 0, 1}, {0, 0, 1}}, {{0, h, 0}, {0, h, 1}, {1, h, 1}, {1, h, 0}},
                                  {{1, 0, 0}, {0, 0, 0}, {0, h, 0}, {1, h, 0}}, {{0, 0, 1}, {1, 0, 1}, {1, h, 1}, {0, h, 1}},
                                  {{0, 0, 0}, {0, 0, 1}, {0, h, 1}, {0, h, 0}}, {{1, 0, 1}, {1, 0, 0}, {1, h, 0}, {1, h, 1}}};
        for (int k = 0; k < 6; ++k) {
            Q q;
            for (int v = 0; v < 4; ++v) {
                for (int i = 0; i < 3; ++i) q.p[v][i] = f[k][v][i];
                // block-space projection like vanilla's damage UVs: sides use (x or z, 1 - y), top / bottom use (x, z)
                const float a = k < 2 ? f[k][v][0] : (k < 4 ? f[k][v][0] : f[k][v][2]);
                const float b = k < 2 ? f[k][v][2] : 1.0f - f[k][v][1];
                q.t[v][0] = (k == 2 || k == 5) ? 1.0f - a : a;
                q.t[v][1] = b;
            }
            quads.push_back(q);
        }
    }
    // pull towards the camera in proportion to the distance (a stand-in for glPolygonOffset)
    const Vector3 cam = camera_.position;
    const float cx = breakPos_.x + 0.5f, cy = breakPos_.y + 0.5f, cz = breakPos_.z + 0.5f;
    const float dist = std::sqrt((cam.x - cx) * (cam.x - cx) + (cam.y - cy) * (cam.y - cy) + (cam.z - cz) * (cam.z - cz));
    const float pull = 0.003f + dist * 0.0008f;
    rlDrawRenderBatchActive();
    BeginBlendMode(BLEND_ALPHA);
    rlDisableBackfaceCulling();
    rlSetTexture(atlas_->texture().id);
    rlBegin(RL_QUADS);
    rlColor4ub(40, 40, 40, 200);  // the grey cracks read as dark lines, as with vanilla's multiplied overlay
    for (const Q& q : quads)
        for (int v = 0; v < 4; ++v) {
            float x = breakPos_.x + q.p[v][0], y = breakPos_.y + q.p[v][1], z = breakPos_.z + q.p[v][2];
            const float dx = cam.x - x, dy = cam.y - y, dz = cam.z - z, l = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (l > 1e-4f) { x += dx / l * pull; y += dy / l * pull; z += dz / l * pull; }
            rlTexCoord2f(uv.u0 + (uv.u1 - uv.u0) * q.t[v][0], uv.v0 + (uv.v1 - uv.v0) * q.t[v][1]);
            rlVertex3f(x, y, z);
        }
    rlEnd();
    rlSetTexture(0);
    rlDrawRenderBatchActive();
    rlEnableBackfaceCulling();
    EndBlendMode();
}

}  // namespace mc::client
