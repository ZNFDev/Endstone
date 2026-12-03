#include "client/Game.hpp"
#include "client/Particles.hpp"
#include "core/MathHelper.hpp"
#include "entity/boss/EndCrystalEntity.hpp"
#include "entity/boss/EnderDragonEntity.hpp"
#include "world/gen/EndGenerator.hpp"

namespace mc::client {
using entity::EndCrystalEntity;
using entity::EnderDragonEntity;

namespace {
constexpr BlockPos rim[] = {{3, 0, 0}, {-3, 0, 0}, {0, 0, 3}, {0, 0, -3}};
constexpr unsigned towerCrystals = 0x3ff, podiumCrystals = 0x3c00;
} // namespace

void Game::ensureDragonFight() {
    if (!endDragonDefeated_ || endDragonHealth_ > 0 || endDeathTicks_ != 0) {
        auto dragon = entity::spawn<EnderDragonEntity>(world_);
        dragon->setLocationAndAngles(0, 128 + std::max(0, endDeathTicks_) * 0.1, 0, 0, 0);
        dragon->setHealth(endDragonHealth_);
        dragon->deathTime = std::max(0, endDeathTicks_);
        entities_.push_back(std::move(dragon));
    }
    int i = 0;
    for (const auto &spike : gen::EndGenerator::spikes(world_->seed())) {
        if (endCrystalMask_ & (1u << i)) {
            auto crystal = std::make_unique<EndCrystalEntity>(world_, i);
            crystal->setLocationAndAngles(spike.centerX + 0.5, spike.height + 1, spike.centerZ + 0.5, 0, 0);
            entities_.push_back(std::move(crystal));
        }
        ++i;
    }
    if (endCrystalMask_ & podiumCrystals) {
        world_->ensureArea(-1, -1, 0, 0);
        for (auto p : rim) {
            if (endCrystalMask_ & (1u << i)) {
                auto crystal = std::make_unique<EndCrystalEntity>(world_, i);
                crystal->setLocationAndAngles(p.x + 0.5, gen::EndGenerator::podiumY(*world_) + 1, p.z + 0.5, 0, 0);
                entities_.push_back(std::move(crystal));
            }
            ++i;
        }
    }
}

void Game::syncDragonFight() {
    if (dimension_ != Dimension::End) return;
    endCrystalMask_ = 0;
    for (auto &e : entities_) {
        if (auto *c = dynamic_cast<EndCrystalEntity *>(e.get()); c && !c->removed) endCrystalMask_ |= 1u << c->spike;
        if (auto *d = dynamic_cast<EnderDragonEntity *>(e.get())) {
            endDragonHealth_ = d->getHealth();
            endDeathTicks_ = endDragonHealth_ == 0 && d->deathTime == 0 ? -1 : d->deathTime;
            if (d->removed && d->deathTime >= 200) pendingDragonDeath_ = true;
        }
    }
}

void Game::tickDragonFight() {
    syncDragonFight();
    if (endDeathTicks_ >= 180) {
        for (auto &e : entities_)
            if (dynamic_cast<EnderDragonEntity *>(e.get())) particles::explosion(e->posX, e->posY + 2, e->posZ, 12);
    }
    if (pendingDragonDeath_) processDragonDeath();
}

void Game::processDragonDeath() {
    pendingDragonDeath_ = false;
    const bool first = !endDragonDefeated_;
    endDragonDefeated_ = true;
    endDeathTicks_ = 0;
    gen::EndGenerator::activatePodium(*world_, first);
    auto levelAt = [](int points) {
        int level = 0;
        while (true) {
            const int cost = level < 15 ? 7 + level * 2 : level < 30 ? 37 + (level - 15) * 5 : 112 + (level - 30) * 9;
            if (points < cost) return level;
            points -= cost;
            ++level;
        }
    };
    const int oldLevel = levelAt(xp_);
    xp_ += first ? 12000 : 500;
    xpLevel_ += levelAt(xp_) - oldLevel;
    spawnEndGateway();
    if (cfg_.testGateway) {
        const BlockPos p = endGateways_.back().first;
        player_.teleport(p.x + 0.5, p.y, p.z + 0.5);
        portalCooldown_ = 0;
    }
}

void Game::spawnEndGateway() {
    // Space gateways evenly, offsetting successive rings once all twenty spokes are occupied.
    const double angle = (endGatewayIndex_ % 20 + 0.37 * (endGatewayIndex_ / 20)) * (2 * math::kPi / 20);
    BlockPos main{int(std::lround(96 * std::cos(angle))), 75, int(std::lround(96 * std::sin(angle)))};
    BlockPos far{};
    // Search along the circumference for an island. A platform also supports void-only endpoints.
    for (int i = 0; i < 64; ++i) {
        const double a = angle + i * (2 * math::kPi / 64);
        BlockPos candidate{int(std::lround(1024 * std::cos(a))), 75, int(std::lround(1024 * std::sin(a)))};
        if (i == 0) far = candidate;
        const int surface = world_->terrainHeight(candidate.x, candidate.z);
        if (surface > 10 && std::none_of(endGateways_.begin(), endGateways_.end(), [&](const auto &p) {
                return p.second.x == candidate.x && p.second.z == candidate.z;
            })) {
            far = candidate;
            far.y = surface + 2;
            break;
        }
    }
    for (auto p : {main, far}) {
        world_->ensureArea((p.x - 2) >> 4, (p.z - 2) >> 4, (p.x + 2) >> 4, (p.z + 2) >> 4);
        for (int dx = -2; dx <= 2; ++dx)
            for (int dz = -2; dz <= 2; ++dz)
                world_->setBlock(p.x + dx, p.y - 2, p.z + dz, blockState("end_stone"));
        const BlockId bedrock = blockState("bedrock");
        for (auto arm : rim) {
            const int x = p.x + arm.x / 3, z = p.z + arm.z / 3;
            world_->setBlock(x, p.y - 1, z, bedrock);
            world_->setBlock(x, p.y + 3, z, bedrock);
        }
        world_->setBlock(p.x, p.y - 1, p.z, bedrock);
        world_->setBlock(p.x, p.y + 4, p.z, bedrock);
        world_->setBlock(p.x, p.y, p.z, blockState("end_gateway"));
        for (int dy : {1, 2})
            world_->setBlock(p.x, p.y + dy, p.z, BlockId::Air);
    }
    endGateways_.emplace_back(main, far);
    ++endGatewayIndex_;
}

bool Game::travelEndGateway() {
    const int x = math::floorInt(player_.x), z = math::floorInt(player_.z);
    for (const auto &pair : endGateways_)
        for (bool reverse : {false, true}) {
            const auto &from = reverse ? pair.second : pair.first;
            if (from.x != x || from.z != z || player_.y >= from.y + 1 || player_.y + 1.8 <= from.y ||
                world_->getBlock(x, from.y, z) != blockState("end_gateway"))
                continue;
            const auto &to = reverse ? pair.first : pair.second;
            world_->ensureArea((to.x >> 4) - 1, (to.z >> 4) - 1, (to.x >> 4) + 1, (to.z >> 4) + 1);
            player_.teleport(to.x + 0.5, to.y + 1, to.z + 0.5);
            dimensionSwitched_ = true;
            fallDistance_ = 0;
            portalCooldown_ = 80;
            return true;
        }
    return false;
}

bool Game::placePodiumCrystal(BlockPos p) {
    if (dimension_ != Dimension::End || !endDragonDefeated_ || endDragonHealth_ > 0 || endDeathTicks_ != 0 ||
        p.y != gen::EndGenerator::podiumY(*world_) || world_->getBlock(p.x, p.y, p.z) != blockState("bedrock"))
        return false;
    for (int i = 0; i < 4; ++i) {
        if (p.x != rim[i].x || p.z != rim[i].z) continue;
        const int slot = 10 + i;
        syncDragonFight();
        if (endCrystalMask_ & (1u << slot)) return false;
        auto crystal = std::make_unique<EndCrystalEntity>(world_, slot);
        crystal->setLocationAndAngles(p.x + 0.5, p.y + 1, p.z + 0.5, 0, 0);
        entities_.push_back(std::move(crystal));
        endCrystalMask_ |= 1u << slot;
        if ((endCrystalMask_ & podiumCrystals) == podiumCrystals) restartDragonFight();
        return true;
    }
    return false;
}

void Game::restartDragonFight() {
    for (auto &e : entities_)
        if (dynamic_cast<EndCrystalEntity *>(e.get())) e->remove();
    endCrystalMask_ = towerCrystals;
    endDragonHealth_ = 200;
    const int y = gen::EndGenerator::podiumY(*world_);
    for (int x = -2; x <= 2; ++x)
        for (int z = -2; z <= 2; ++z)
            if (world_->getBlock(x, y, z) == blockState("end_portal")) world_->setBlock(x, y, z, BlockId::Air);
    ensureDragonFight();
}

void Game::setupDragonQA() {
    if (cfg_.testGateway && !endGateways_.empty()) {
        const auto p = endGateways_.back().first;
        world_->ensureArea(p.x >> 4, p.z >> 4, p.x >> 4, p.z >> 4);
        player_.teleport(p.x + 0.5, p.y, p.z + 0.5);
        portalCooldown_ = 0;
        return;
    }
    if (cfg_.testDragonKill || cfg_.testGateway) {
        if (endDragonDefeated_ && endDeathTicks_ == 0 && endDragonHealth_ == 0) restartDragonFight();
        for (auto &e : entities_)
            if (auto *dragon = dynamic_cast<EnderDragonEntity *>(e.get()))
                dragon->attackEntityFrom(entity::DamageSource::GENERIC, 1000);
    }
    if (!cfg_.hasSpawn) {
        if (cfg_.testDragonKill || cfg_.testGateway) {
            player_.teleport(0.5, world_->terrainHeight(0, 0) + 5, -9);
            if (!cfg_.pitchGiven) player_.pitch = 25;
        } else {
            player_.teleport(24, 110, -24);
            if (!cfg_.pitchGiven) player_.pitch = 5;
        }
    }
}
} // namespace mc::client
