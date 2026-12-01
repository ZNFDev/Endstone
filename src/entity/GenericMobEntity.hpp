// Generic ported entity for the mobs that share vanilla's standard CreatureEntity AI: wander, panic, look at the
// player, and (for monsters) melee attack with player targeting. Passive species also feed, tame and breed.
// Loot comes from entities/<registry name>.json.
#pragma once

#include <array>
#include <cmath>
#include <string>

#include "entity/CreatureEntity.hpp"
#include "entity/Mob.hpp"
#include "entity/ai/attributes/Attributes.hpp"
#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MeleeAttackGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/PanicGoal.hpp"
#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "world/Item.hpp"

namespace mc::entity {

class GenericMobEntity : public CreatureEntity {
public:
    GenericMobEntity(const EntityType& t, World* w, MobType mt) : CreatureEntity(t, w), mobType_(mt) {}

    static const EntityType& typeFor(MobType mt) {
        static const std::array<EntityType, static_cast<size_t>(MobType::MobTypeCount)> types = [] {
            std::array<EntityType, static_cast<size_t>(MobType::MobTypeCount)> a{};
            for (int i = 0; i < static_cast<int>(MobType::MobTypeCount); ++i) {
                a[i].name = mobInfo(static_cast<MobType>(i)).name;
                a[i].classification = isMonster(static_cast<MobType>(i)) ? EntityClassification::Monster : EntityClassification::Creature;
                a[i].size = EntitySize::flexible(mobInfo(static_cast<MobType>(i)).width, mobInfo(static_cast<MobType>(i)).height);
            }
            return a;
        }();
        return types[static_cast<size_t>(mt)];
    }

    MobType mobType() const { return mobType_; }
    std::string getLootTableName() const override { return "entities/" + std::string(getType().name); }
    bool isChild() const override { return growingAge_ < 0; }
    int getGrowingAge() const { return growingAge_; }
    void setGrowingAge(int age) { growingAge_ = age; }
    bool isInLove() const { return inLove_ > 0; }
    bool isTamed() const { return tamed_; }

    // Vanilla's per-species breeding / taming items for the mobs that use this generic class.
    static const char* breedingItem(MobType mt) {
        switch (mt) {
            case MobType::Wolf: return "bone";
            case MobType::Ocelot: return "raw_cod";
            case MobType::Horse: case MobType::Donkey: case MobType::Mule: return "apple";
            case MobType::Llama: return "wheat";
            case MobType::Panda: return "bamboo";
            case MobType::PolarBear: case MobType::Dolphin: return "raw_salmon";
            case MobType::Turtle: return "seagrass";
            case MobType::Pig: return "carrot";
            case MobType::Rabbit: return "carrot";
            default: return "";
        }
    }
    static bool isTameItem(MobType mt, const std::string& item) {
        if (mt == MobType::Wolf) return item == "bone";
        if (mt == MobType::Ocelot) return item == "raw_cod" || item == "raw_salmon";
        if (mt == MobType::Horse) return item == "apple" || item == "golden_apple" || item == "sugar";
        return false;
    }

    bool processInteract(InteractContext& ctx) override {
        if (ctx.held && !isMonster(mobType_)) {
            const std::string item = itemInfo(ctx.held->id).name;
            if (!tamed_ && isTameItem(mobType_, item)) {
                if (!ctx.creative) --ctx.held->count;
                tamed_ = true;
                return true;
            }
            const char* food = breedingItem(mobType_);
            if (food && item == food) {
                if (growingAge_ == 0 && inLove_ <= 0) {
                    if (!ctx.creative) --ctx.held->count;
                    inLove_ = 600;
                    return true;
                }
                if (isChild()) {
                    if (!ctx.creative) --ctx.held->count;
                    growingAge_ = std::min(0, growingAge_ + 200);
                    return true;
                }
            }
        }
        return CreatureEntity::processInteract(ctx);
    }

    void livingTick() override {
        CreatureEntity::livingTick();
        if (growingAge_ < 0) ++growingAge_;
        else if (growingAge_ > 0) --growingAge_;
        if (inLove_ > 0) --inLove_;
        if (inLove_ <= 0 || growingAge_ != 0 || isMonster(mobType_)) return;
        if (++breedTicks_ < 60) return;
        breedTicks_ = 0;
        if (!WorldHooks::allEntities) return;
        for (Entity* other : WorldHooks::allEntities()) {
            auto* mate = dynamic_cast<GenericMobEntity*>(other);
            if (!mate || mate == this || mate->mobType_ != mobType_ || !mate->isInLove()) continue;
            const double d2 = (posX - mate->posX) * (posX - mate->posX) + (posZ - mate->posZ) * (posZ - mate->posZ);
            if (d2 > 9.0) continue;
            auto child = spawn<GenericMobEntity>(typeFor(mobType_), world, mobType_);
            child->setLocationAndAngles(posX, posY, posZ, rotationYaw, 0.0f);
            child->setGrowingAge(-24000);
            growingAge_ = 6000;
            mate->growingAge_ = 6000;
            inLove_ = mate->inLove_ = 0;
            if (WorldHooks::addEntity) WorldHooks::addEntity(std::move(child));
            break;
        }
    }

protected:
    void registerGoals() override {
        using namespace ai;
        const MobInfo& info = mobInfo(mobType_);
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        if (isMonster(mobType_)) {
            goalSelector.addGoal(2, std::make_unique<MeleeAttackGoal>(*this, 1.0, false));
            goalSelector.addGoal(5, std::make_unique<RandomWalkingGoal>(*this, 1.0));
            goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
            targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this));
            targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
        } else {
            goalSelector.addGoal(1, std::make_unique<PanicGoal>(*this, 1.2));
            goalSelector.addGoal(5, std::make_unique<RandomWalkingGoal>(*this, 1.0));
            goalSelector.addGoal(6, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
            goalSelector.addGoal(7, std::make_unique<LookRandomlyGoal>(*this));
            if (mobType_ == MobType::Wolf)
                targetSelector.addGoal(2, std::make_unique<ai::NearestAttackableTargetGoal>(
                    *this, [](const Entity& e) { const std::string n = e.getType().name; return n == "sheep" || n == "rabbit"; }, true, 16, true));
            else if (mobType_ == MobType::Ocelot)
                targetSelector.addGoal(2, std::make_unique<ai::NearestAttackableTargetGoal>(
                    *this, [](const Entity& e) { return std::string(e.getType().name) == "chicken"; }, true, 16, true));
        }
        (void)info;
    }

    void registerAttributes() override {
        CreatureEntity::registerAttributes();
        const MobInfo& info = mobInfo(mobType_);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(info.panicSpeed);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(info.speed);
        getAttribute(attr::MAX_HEALTH)->setBaseValue(info.maxHealth);
        attributes_.registerAttribute(attr::ATTACK_DAMAGE).setBaseValue(isMonster(mobType_) ? 3.0 : 1.0);
    }

private:
    MobType mobType_;
    int growingAge_ = 0, inLove_ = 0, breedTicks_ = 0;
    bool tamed_ = false;
};

}  // namespace mc::entity
