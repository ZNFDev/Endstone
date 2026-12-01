// net.minecraft.entity.passive.VillagerEntity: professions from nearby workstations, trade offers with restocking,
// gossip/reputation, a day/night schedule and breeding. Trades are opened by Game::interactEntity.
#pragma once

#include <algorithm>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "entity/ai/goal/BreedGoal.hpp"
#include "entity/ai/goal/FollowParentGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/PanicGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/ai/goal/TemptGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/passive/AnimalEntity.hpp"
#include "entity/passive/IronGolemEntity.hpp"
#include "world/Block.hpp"
#include "world/Trading.hpp"

namespace mc::entity {

class VillagerEntity : public AnimalEntity {
public:
    VillagerEntity(const EntityType& t, World* w) : AnimalEntity(t, w) {}
    static const EntityType& villagerType() {
        static EntityType t = [] {
            EntityType e;
            e.name = "villager";
            e.classification = EntityClassification::Creature;
            e.size = EntitySize::flexible(0.6f, 1.95f);
            return e;
        }();
        return t;
    }
    explicit VillagerEntity(World* w) : VillagerEntity(villagerType(), w) {}

    std::string getLootTableName() const override { return "entities/villager"; }
    const std::string& profession() const { return profession_; }
    int level() const { return level_; }
    std::vector<TradeOffer>& offers() { return offers_; }
    const std::vector<TradeOffer>& offers() const { return offers_; }
    const BlockPos& workstation() const { return workstation_; }
    bool hasWorkstation() const { return hasWorkstation_; }

    void setProfession(const std::string& p) {
        if (profession_ == p) return;
        profession_ = p;
        level_ = 1;
        offers_ = mc::tradesFor(p, level_);
    }
    void restock() {
        if (!hasWorkstation_) return;
        for (TradeOffer& o : offers_) o.uses = 0;
    }
    void addGossip(int playerId, int amount) {
        int& g = gossip_[playerId];
        g = std::clamp(g + amount, -100, 100);
    }
    int reputation(int playerId) const {
        auto it = gossip_.find(playerId);
        return it == gossip_.end() ? 0 : it->second;
    }
    // A bad reputation raises the emerald price of buying trades (VillagerEntity.updateTrades).
    int priceFor(const TradeOffer& o, int playerId) const {
        const int rep = reputation(playerId);
        if (rep <= -50) return o.input.count * 2;
        if (rep >= 50) return std::max(1, o.input.count - 1);
        return o.input.count;
    }

    bool isBreedingItem(const ItemStack& s) const override {
        if (s.empty()) return false;
        const std::string n = itemInfo(s.id).name;
        return n == "bread" || n == "carrot" || n == "potato" || n == "beetroot";
    }
    std::unique_ptr<AgeableEntity> createChild(AgeableEntity&) override {
        auto child = spawn<VillagerEntity>(world);
        child->setProfession("nitwit");
        // Villages defend themselves: a growing population occasionally summons an iron golem.
        if (world && WorldHooks::addEntity && (ticksExisted % 5 == 0)) {
            auto golem = spawn<IronGolemEntity>(world);
            golem->setLocationAndAngles(posX + 2.0, posY, posZ + 2.0, rotationYaw, 0.0f);
            WorldHooks::addEntity(std::move(golem));
        }
        return child;
    }

    void livingTick() override {
        AnimalEntity::livingTick();
        if (ticksExisted % 80 == 0) findWorkstation();
        if (ticksExisted % 2400 == 0) {  // one restock per full day when a workstation is reachable
            restock();
            if (hasWorkstation_ && level_ < 5 && ticksExisted % 9600 == 0) {
                ++level_;
                offers_ = mc::tradesFor(profession_, level_);
            }
        }
        // Schedule: villagers stay put at night and move around their workstation during the day.
        const bool day = !WorldHooks::isDaytime || WorldHooks::isDaytime();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(day ? 0.3 : 0.0);
    }

protected:
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(1, std::make_unique<PanicGoal>(*this, 1.0));
        goalSelector.addGoal(2, std::make_unique<BreedGoal>(*this, 0.5));
        goalSelector.addGoal(3, std::make_unique<TemptGoal>(*this, 0.5, std::set<std::string>{"bread", "carrot", "potato"}, false));
        goalSelector.addGoal(4, std::make_unique<FollowParentGoal>(*this, 0.5));
        goalSelector.addGoal(5, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 0.5));
        goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 6.0f));
        goalSelector.addGoal(7, std::make_unique<LookRandomlyGoal>(*this));
    }

    void registerAttributes() override {
        AnimalEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(20.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.3);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(48.0);
    }

private:
    void findWorkstation() {
        if (!world) return;
        const int px = static_cast<int>(posX), py = static_cast<int>(posY), pz = static_cast<int>(posZ);
        for (int dy = -1; dy <= 1; ++dy)
            for (int dz = -4; dz <= 4; ++dz)
                for (int dx = -4; dx <= 4; ++dx) {
                    const char* p = mc::professionForWorkstation(mc::stateDesc(world->getBlock(px + dx, py + dy, pz + dz)).name);
                    if (!p) continue;
                    workstation_ = {px + dx, py + dy, pz + dz};
                    hasWorkstation_ = true;
                    if (profession_ == "nitwit") setProfession(p);
                    return;
                }
        hasWorkstation_ = false;
    }

    std::string profession_ = "nitwit";
    std::vector<TradeOffer> offers_ = mc::tradesFor("nitwit", 1);
    int level_ = 1;
    BlockPos workstation_{};
    bool hasWorkstation_ = false;
    std::unordered_map<int, int> gossip_;
};

}  // namespace mc::entity
