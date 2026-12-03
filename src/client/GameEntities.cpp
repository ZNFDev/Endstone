// Bridge between the Game and the ported entity framework (src/entity): hostile mobs are MobEntity subclasses living in entities_,
// the player is a PlayerProxy, and the older Mob list keeps animals and the remaining kinds. The renderer takes a Mob view of each entity.
#include <algorithm>
#include <cmath>

#include "entity/boss/EnderDragonEntity.hpp"
#include "entity/boss/EndCrystalEntity.hpp"
#include "client/Game.hpp"
#include "entity/TravelEntities.hpp"
#include "entity/monster/ShulkerEntity.hpp"
#include "client/MobRenderer.hpp"
#include "entity/projectile/EvokerFangsEntity.hpp"
#include "entity/GenericMobEntity.hpp"
#include "entity/monster/HuskEntity.hpp"
#include "entity/monster/SlimeEntity.hpp"
#include "entity/monster/EndermanEntity.hpp"
#include "entity/monster/WitchEntity.hpp"
#include "entity/monster/DrownedEntity.hpp"
#include "entity/monster/PillagerEntity.hpp"
#include "entity/monster/EvokerEntity.hpp"
#include "entity/monster/VindicatorEntity.hpp"
#include "entity/monster/IllusionerEntity.hpp"
#include "entity/monster/StrayEntity.hpp"
#include "entity/monster/WitherSkeletonEntity.hpp"
#include "entity/monster/CaveSpiderEntity.hpp"
#include "entity/monster/ZombiePigmanEntity.hpp"
#include "entity/monster/GhastEntity.hpp"
#include "entity/monster/BlazeEntity.hpp"
#include "entity/passive/BatEntity.hpp"
#include "entity/passive/MooshroomEntity.hpp"
#include "entity/passive/RabbitEntity.hpp"
#include "entity/passive/ChickenEntity.hpp"
#include "entity/passive/CowEntity.hpp"
#include "entity/passive/PigEntity.hpp"
#include "entity/passive/SheepEntity.hpp"
#include "entity/passive/SquidEntity.hpp"
#include "entity/passive/VillagerEntity.hpp"
#include "entity/passive/IronGolemEntity.hpp"
#include "entity/passive/fish/AbstractFishEntity.hpp"
#include "entity/passive/fish/CodEntity.hpp"
#include "entity/passive/fish/SalmonEntity.hpp"
#include "entity/passive/fish/PufferfishEntity.hpp"
#include "entity/passive/fish/TropicalFishEntity.hpp"
#include "core/MathHelper.hpp"

namespace mc::client {

using entity::DamageSource;
using entity::Entity;
using entity::LivingEntity;
using entity::MobType;

void Game::setupEntities() {
    playerProxy_ = entity::spawn<entity::PlayerProxy>(world_);
    playerProxy_->onExhaust = [this](float e) { food_.addExhaustion(e); };
    playerProxy_->onFood = [this](int food, float sat) { food_.add(food, sat); };
    playerProxy_->onHurt = [this](const DamageSource& src, float amount) {
        hurt(amount, &src);
        Entity* by = src.getTrueSource();
        if (by) knockbackPlayer(by->posX, by->posZ, 0.4);
    };
    entity::WorldHooks::allEntities = [this] {
        std::vector<Entity*> v;
        if (playerProxy_ && !dead_) v.push_back(playerProxy_.get());
        for (auto& e : entities_) v.push_back(e.get());
        return v;
    };
    entity::WorldHooks::closestPlayer = [this](const Entity&) -> Entity* { return playerProxy_ && !dead_ ? playerProxy_.get() : nullptr; };
    entity::WorldHooks::isDaytime = [this] { return world_ && world_->skyDarken() < 4; };
    entity::WorldHooks::explode = [this](Entity*, double x, double y, double z, float power) { explode(x, y, z, power); };
    entity::WorldHooks::addEntity = [this](std::unique_ptr<Entity> e) { entities_.push_back(std::move(e)); };
    entity::WorldHooks::dropItem = [this](const ItemStack& st, double x, double y, double z) {
        JavaRandom& r = world_->random();
        spawnDrop(st, x, y, z, (r.nextFloat() - r.nextFloat()) * 0.1, r.nextFloat() * 0.05 + 0.2, (r.nextFloat() - r.nextFloat()) * 0.1);
    };
    entity::WorldHooks::difficultyId = 2;  // Normal (Settings has no difficulty yet)
}

static bool spawnGenericMob(entity::MobType type, double x, double y, double z, float yaw, mc::World* world,
                            std::vector<std::unique_ptr<entity::Entity>>& out) {
    if (type < entity::MobType::Wolf || type >= entity::MobType::MobTypeCount) return false;
    auto e = entity::spawn<entity::GenericMobEntity>(entity::GenericMobEntity::typeFor(type), world, type);
    e->setLocationAndAngles(x, y, z, yaw, 0.0f);
    e->rotationYawHead = e->renderYawOffset = e->prevRotationYawHead = e->prevRenderYawOffset = yaw;
    out.push_back(std::move(e));
    return true;
}

bool Game::spawnAnimal(const entity::Mob& m) {
    std::unique_ptr<entity::LivingEntity> e;
    switch (m.type) {
        case MobType::Bat: e = entity::spawn<entity::BatEntity>(world_); break;
        case MobType::Rabbit: {
            auto rb = entity::spawn<entity::RabbitEntity>(world_);
            rb->variant = entity::RabbitEntity::variantFromName(m.color);  // the spawner picked it from the biome
            e = std::move(rb);
            break;
        }
        case MobType::Mooshroom: {
            auto mo = entity::spawn<entity::MooshroomEntity>(world_);
            mo->brown = m.color == "brown";
            e = std::move(mo);
            break;
        }
        case MobType::Squid: e = entity::spawn<entity::SquidEntity>(world_); break;
        case MobType::Villager: e = entity::spawn<entity::VillagerEntity>(world_); break;
        case MobType::IronGolem: e = entity::spawn<entity::IronGolemEntity>(world_); break;
        case MobType::Cod: e = entity::spawn<entity::CodEntity>(world_); break;
        case MobType::Salmon: e = entity::spawn<entity::SalmonEntity>(world_); break;
        case MobType::Pig: e = entity::spawn<entity::PigEntity>(world_); break;
        case MobType::Cow: e = entity::spawn<entity::CowEntity>(world_); break;
        case MobType::Chicken: e = entity::spawn<entity::ChickenEntity>(world_); break;
        case MobType::Sheep: {
            auto sh = entity::spawn<entity::SheepEntity>(world_);
            sh->color = m.color;
            sh->sheared = m.sheared;
            e = std::move(sh);
            break;
        }
        default: return spawnGenericMob(m.type, m.x, m.y, m.z, m.bodyYaw, world_, entities_);
    }
    e->setLocationAndAngles(m.x, m.y, m.z, m.bodyYaw, 0.0f);
    e->rotationYawHead = e->renderYawOffset = e->prevRotationYawHead = e->prevRenderYawOffset = m.bodyYaw;
    entities_.push_back(std::move(e));
    return true;
}

void Game::convertMobs(size_t from) {
    for (size_t i = mobs_.size(); i > from; --i) {
        const entity::Mob& m = mobs_[i - 1];
        MobType t = m.type;  // desert zombies are husks, snowy-biome skeletons are strays (the spawn tables of 1.14)
        const std::string biome = biomeInfo(world_->getBiome(math::floorInt(m.x), math::floorInt(m.z))).name;
        if (t == MobType::Zombie && biome.rfind("desert", 0) == 0) t = MobType::Husk;
        if (t == MobType::Zombie && (biome.find("ocean") != std::string::npos || biome.find("river") != std::string::npos)) t = MobType::Drowned;
        if (t == MobType::Skeleton && biome.find("snowy") != std::string::npos) t = MobType::Stray;
        if (spawnAnimal(m) || spawnHostile(t, m.x, m.y, m.z, m.bodyYaw)) mobs_.erase(mobs_.begin() + static_cast<long>(i - 1));
    }
}

bool Game::interactEntity() {
    if (targetEntity_ < 0 || targetEntity_ >= static_cast<int>(entities_.size())) return false;
    if (auto* v = dynamic_cast<entity::VehicleEntity*>(entities_[targetEntity_].get())) {
        if (!v->removed && !dead_) { ridingId_ = v->getEntityId(); player_.flying = player_.gliding = false; }
        return true;
    }
    if (dynamic_cast<entity::VillagerEntity*>(entities_[static_cast<size_t>(targetEntity_)].get()) ||
        (dynamic_cast<const entity::GenericMobEntity*>(entities_[static_cast<size_t>(targetEntity_)].get()) &&
         static_cast<const entity::GenericMobEntity*>(entities_[static_cast<size_t>(targetEntity_)].get())->mobType() == entity::MobType::Villager))
        return openTrade(static_cast<size_t>(targetEntity_));
    entity::InteractContext ctx;
    ctx.held = &inv_[selected_];
    ctx.creative = creative_;
    ctx.giveOrThrow = [this](const ItemStack& s) { if (!giveItem(s)) throwItem(s); };
    entities_[static_cast<size_t>(targetEntity_)]->processInteract(ctx);
    return true;  // clicking an entity never places a block through it
}

bool Game::spawnHostile(MobType type, double x, double y, double z, float yaw) {
    std::unique_ptr<entity::MobEntity> e;
    switch (type) {
        case MobType::Zombie: e = entity::spawn<entity::ZombieEntity>(world_); break;
        case MobType::Evoker: e = entity::spawn<entity::EvokerEntity>(world_); break;
        case MobType::Vex: e = entity::spawn<entity::VexEntity>(world_); break;
        case MobType::Vindicator: e = entity::spawn<entity::VindicatorEntity>(world_); break;
        case MobType::Illusioner: {
            auto il = entity::spawn<entity::IllusionerEntity>(world_);
            il->spawnProjectile = [this](std::unique_ptr<Entity> a) { entities_.push_back(std::move(a)); };
            e = std::move(il);
            break;
        }
        case MobType::Pillager: {
            auto pi = entity::spawn<entity::PillagerEntity>(world_);
            pi->spawnProjectile = [this](std::unique_ptr<Entity> a) { entities_.push_back(std::move(a)); };
            e = std::move(pi);
            break;
        }
        case MobType::Witch: {
            auto wi = entity::spawn<entity::WitchEntity>(world_);
            wi->spawnProjectile = [this](std::unique_ptr<Entity> a) { entities_.push_back(std::move(a)); };
            e = std::move(wi);
            break;
        }
        case MobType::Enderman: e = entity::spawn<entity::EndermanEntity>(world_); break;
        case MobType::Slime: {
            auto sl = entity::spawn<entity::SlimeEntity>(world_);
            sl->setSlimeSize(1 << world_->random().nextInt(3), true);
            e = std::move(sl);
            break;
        }
        case MobType::Drowned: {
            auto dr = entity::spawn<entity::DrownedEntity>(world_);
            e = std::move(dr);
            break;
        }
        case MobType::Husk: e = entity::spawn<entity::HuskEntity>(world_); break;
        case MobType::Stray:
        case MobType::WitherSkeleton: {
            std::unique_ptr<entity::AbstractSkeletonEntity> sk;
            if (type == MobType::Stray) sk = entity::spawn<entity::StrayEntity>(world_);
            else sk = entity::spawn<entity::WitherSkeletonEntity>(world_);
            if (type == MobType::Stray) sk->setHeldItem(ItemStack{findItem("bow"), 1});
            sk->spawnProjectile = [this](std::unique_ptr<Entity> a) { entities_.push_back(std::move(a)); };
            e = std::move(sk);
            break;
        }
        case MobType::Skeleton: {
            auto sk = entity::spawn<entity::SkeletonEntity>(world_);
            sk->setHeldItem(ItemStack{findItem("bow"), 1});
            sk->spawnProjectile = [this](std::unique_ptr<Entity> a) { entities_.push_back(std::move(a)); };
            e = std::move(sk);
            break;
        }
        case MobType::Creeper: e = entity::spawn<entity::CreeperEntity>(world_); break;
        case MobType::Spider: e = entity::spawn<entity::SpiderEntity>(world_); break;
        case MobType::CaveSpider: e = entity::spawn<entity::CaveSpiderEntity>(world_); break;
        case MobType::MagmaCube: {
            auto mg = entity::spawn<entity::MagmaCubeEntity>(world_);
            mg->setSlimeSize(1 << world_->random().nextInt(3), true);
            e = std::move(mg);
            break;
        }
        case MobType::ZombiePigman: e = entity::spawn<entity::ZombiePigmanEntity>(world_); break;
        case MobType::Ghast: e = entity::spawn<entity::GhastEntity>(world_); break;
        case MobType::Shulker: e = entity::spawn<entity::ShulkerEntity>(world_); break;
        case MobType::Blaze: e = entity::spawn<entity::BlazeEntity>(world_); break;
        default: return spawnGenericMob(type, x, y, z, yaw, world_, entities_);
    }
    e->setLocationAndAngles(x, y, z, yaw, 0.0f);
    e->rotationYawHead = e->renderYawOffset = e->prevRotationYawHead = e->prevRenderYawOffset = yaw;
    entities_.push_back(std::move(e));
    return true;
}

void Game::tickEntities() {
    spawnCityMarkers();
    if (!playerProxy_) return;
    playerProxy_->creative = creative_;
    playerProxy_->syncFrom(player_.x, player_.y, player_.z, player_.onGround, player_.yaw, player_.pitch);
    playerProxy_->setHealth(health_);  // the game owns health; the proxy carries the potion effects acting on it
    playerProxy_->tickWindow();
    if (playerProxy_->getHealth() > health_) health_ = playerProxy_->getHealth();  // regeneration healed the proxy
    player_.speedScale = float(playerProxy_->getAttribute(entity::attr::MOVEMENT_SPEED)->value() / 0.1);
    playerProxy_->getItemInSlot(0) = inv_[selected_];  // what the player holds tempts animals
    JavaRandom& r = world_->random();
    const size_t n = entities_.size();  // arrows spawned this tick are ticked next tick
    for (size_t i = 0; i < n; ++i) {
        Entity& e = *entities_[i];
        if (e.removed) continue;
        if (!world_->getChunk(math::floorInt(e.posX) >> 4, math::floorInt(e.posZ) >> 4) &&
            !(dimension_ == Dimension::End && (e.getType().name == "ender_dragon" || e.getType().name == "end_crystal"))) continue;
        e.tick();
        if (e.getEntityId()==ridingId_ && !e.removed) {
            player_.x=e.posX; player_.y=e.posY+e.getHeight()*.75; player_.z=e.posZ;
        }
        if (e.isLivingEntity() && !creative_ && !dead_ && e.getBoundingBox().intersects(playerProxy_->getBoundingBox())) e.onCollideWithPlayer(*playerProxy_);
    }
    for (auto& up : entities_) {  // loot when something was killed (not when it despawned or blew up)
        Entity& e = *up;
        if (!e.removed || !e.isLivingEntity()) continue;
        LivingEntity& le = static_cast<LivingEntity&>(e);
        if (le.getHealth() <= 0.0f && le.dead) {
            const std::string table = e.getLootTableName();
            if (!table.empty())
            for (const ItemStack& s : lootDrops(table, BlockId::Air, kNoItem, e.killedByPlayer, r))
                spawnDrop(s, e.posX, e.posY + 0.5, e.posZ, r.nextDouble() * 0.2 - 0.1, 0.2, r.nextDouble() * 0.2 - 0.1);
            le.dead = false;  // paid out
        }
    }
    if (dimension_ == Dimension::End) tickDragonFight();
    entities_.erase(std::remove_if(entities_.begin(), entities_.end(), [](const std::unique_ptr<Entity>& e) { return e->removed; }), entities_.end());
    if (targetEntity_ >= static_cast<int>(entities_.size())) targetEntity_ = -1;
}

// The renderer works on the older Mob struct, so each frame fills one from the entity
static entity::Mob viewOf(const Entity& e, float alpha) {
    entity::Mob m;
    const std::string& n = e.getType().name;
    if (!Game::mobTypeByName(n, m.type)) m.type = MobType::Chicken;
    if (const auto* sh=dynamic_cast<const entity::ShulkerEntity*>(&e)) m.squish=sh->peek;
    m.onGround = e.onGround;
    if (const auto* a = dynamic_cast<const entity::AgeableEntity*>(&e)) m.child = a->isChild();
    m.inWater = e.isInWater();
    if (const auto* sl = dynamic_cast<const entity::SlimeEntity*>(&e)) { m.slimeSize = sl->getSlimeSize(); m.squish = sl->squishFactor; m.prevSquish = sl->prevSquishFactor; }
    if (const auto* bt = dynamic_cast<const entity::BatEntity*>(&e)) m.hanging = bt->getIsBatHanging();
    if (const auto* rb = dynamic_cast<const entity::RabbitEntity*>(&e)) { m.color = entity::RabbitEntity::variantName(rb->variant); m.tentacle = rb->getJumpCompletion(0.0f); m.prevTentacle = rb->getJumpCompletion(0.0f); }
    if (const auto* mo = dynamic_cast<const entity::MooshroomEntity*>(&e)) m.color = mo->brown ? "brown" : "red";
    if (const auto* sq = dynamic_cast<const entity::SquidEntity*>(&e)) { m.tentacle = sq->tentacleAngle; m.prevTentacle = sq->lastTentacleAngle; }
    if (const auto* sh = dynamic_cast<const entity::SheepEntity*>(&e)) { m.color = sh->color; m.sheared = sh->sheared; }
    m.x = e.posX; m.y = e.posY; m.z = e.posZ;
    m.prevX = e.prevPosX; m.prevY = e.prevPosY; m.prevZ = e.prevPosZ;
    const auto& le = static_cast<const LivingEntity&>(e);
    m.bodyYaw = le.renderYawOffset; m.prevBodyYaw = le.prevRenderYawOffset;
    m.headYaw = le.rotationYawHead; m.prevHeadYaw = le.prevRotationYawHead;
    m.pitch = le.rotationPitch;
    m.limbSwing = le.limbSwing; m.limbSwingAmount = le.limbSwingAmount; m.prevLimbSwingAmount = le.prevLimbSwingAmount;
    m.health = le.getHealth();
    m.hurtTime = le.hurtTime;
    m.deathTime = le.deathTime;
    m.age = le.ticksExisted;
    m.fire = le.getFireTicks();
    m.swingProgress = le.swingProgress > 0.0f ? 1.0f - le.swingProgress : 0.0f;  // the renderer counts down from 1
    if (const auto* mob = dynamic_cast<const entity::MobEntity*>(&e)) m.aggressive = mob->aggressive;
    if (const auto* en = dynamic_cast<const entity::EndermanEntity*>(&e)) m.aggressive = en->isScreaming();
    if (const auto* gh = dynamic_cast<const entity::GhastEntity*>(&e)) m.aggressive = gh->isAttacking();
    if (const auto* il = dynamic_cast<const entity::AbstractIllagerEntity*>(&e)) m.armPose = static_cast<int>(il->getArmPose());
    if (const auto* il = dynamic_cast<const entity::IllusionerEntity*>(&e)) {  // IllusionerRenderer: ghost copies while invisible
        m.invisible = il->isInvisible();
        if (m.invisible) il->getRenderLocations(alpha, m.ghost);
    }
    if (const auto* cr = dynamic_cast<const entity::CreeperEntity*>(&e)) { m.fuse = cr->getTimeSinceIgnited(); m.prevFuse = cr->getTimeSinceIgnited() - std::max(0, cr->getCreeperState()); }
    return m;
}

void Game::drawEntities(float alpha) {
    for (const auto& up : entities_) {
        const Entity& e = *up;
        if (e.removed) continue;
        const Vector3 pos{float(e.prevPosX + (e.posX - e.prevPosX) * alpha),
                          float(e.prevPosY + (e.posY - e.prevPosY) * alpha),
                          float(e.prevPosZ + (e.posZ - e.prevPosZ) * alpha)};
        if (const auto* v=dynamic_cast<const entity::VehicleEntity*>(&e)) {
            drawVehicle(pos,v->rotationYaw,v->boat,itemInfo(v->item).name,v->forward?(e.ticksExisted+alpha)*.3f:0);
            continue;
        }
        if (const auto* f=dynamic_cast<const entity::ItemFrameEntity*>(&e)) {
            drawItemFrame(pos, f->face, f->held.id, f->itemRotation, atlas_->texture());
            continue;
        }
        if (e.getType().name=="shulker_bullet") { drawShulkerBullet(pos,e.ticksExisted+alpha); continue; }
        if (const auto* dragon = dynamic_cast<const entity::EnderDragonEntity*>(&e)) {
            drawDragon(pos, dragon->rotationYaw, dragon->ticksExisted + alpha);
            for (const auto& candidate : entities_) {
                const auto* crystal = dynamic_cast<const entity::EndCrystalEntity*>(candidate.get());
                if (crystal && !crystal->removed && crystal->spike == dragon->healingSpike)
                    drawCrystalBeam({float(crystal->posX), float(crystal->posY + 1), float(crystal->posZ)}, {pos.x, pos.y+2, pos.z});
            }
            continue;
        }
        if (const auto* crystal = dynamic_cast<const entity::EndCrystalEntity*>(&e)) {
            drawEndCrystal(pos, crystal->innerRotation + alpha);
            continue;
        }
        const int bx = math::floorInt(e.posX), bz = math::floorInt(e.posZ), by = math::floorInt(e.posY + 1.0);
        const bool sky = by >= world_->surfaceHeight(bx, bz) - 1;
        const float light = sky ? 0.25f + 0.75f * sky_.daylight : 0.35f;
        if (e.getType().name == "potion") continue;  // no model yet
        if (e.getType().name == "evoker_fangs") {
            if (const auto* f = dynamic_cast<const entity::EvokerFangsEntity*>(&e)) {
                const double x = e.prevPosX + (e.posX - e.prevPosX) * alpha, y = e.prevPosY + (e.posY - e.prevPosY) * alpha, z = e.prevPosZ + (e.posZ - e.prevPosZ) * alpha;
                drawEvokerFangs(x, y, z, e.prevRotationYaw + (e.rotationYaw - e.prevRotationYaw) * alpha, f->getAnimationProgress(alpha), light);
            }
            continue;
        }
        if (e.getType().name == "arrow") {
            const double x = e.prevPosX + (e.posX - e.prevPosX) * alpha, y = e.prevPosY + (e.posY - e.prevPosY) * alpha, z = e.prevPosZ + (e.posZ - e.prevPosZ) * alpha;
            drawArrow(x, y, z, e.prevRotationYaw + (e.rotationYaw - e.prevRotationYaw) * alpha, e.prevRotationPitch + (e.rotationPitch - e.prevRotationPitch) * alpha, light);
            continue;
        }
        if (!e.isLivingEntity()) continue;
        const entity::Mob m = viewOf(e, alpha);
        drawMob(m, alpha, light);
    }
}

}  // namespace mc::client
