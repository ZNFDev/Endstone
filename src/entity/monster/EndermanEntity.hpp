// net.minecraft.entity.monster.EndermanEntity: teleports (randomly, away from water and daylight, towards a distant target, when hurt by something
// that is not a projectile), angers when a player looks at its head, picks up and puts down blocks. Not yet: drawing the carried block,
// endermites, ender pearls dropped through loot (the table drives that), pumpkin helmets from the inventory slot beyond what the proxy copies.
#pragma once

#include "entity/EntityQuery.hpp"
#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/LookRandomlyGoal.hpp"
#include "entity/ai/goal/MeleeAttackGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/ai/goal/WaterAvoidingRandomWalkingGoal.hpp"
#include "entity/monster/MonsterEntity.hpp"

namespace mc::entity {

class EndermanEntity : public MonsterEntity {
public:
    EndermanEntity(const EntityType& t, World* w) : MonsterEntity(t, w) {
        stepHeight = 1.0f;
        setPathPriority(pathfinding::PathNodeType::Water, -1.0f);
    }
    static const EntityType& endermanType() {
        static EntityType t = [] { EntityType e; e.name = "enderman"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 2.9f); return e; }();
        return t;
    }
    explicit EndermanEntity(World* w) : EndermanEntity(endermanType(), w) {}
    using Entity::getEyeHeight;
    float getEyeHeight(Pose, const EntitySize&) const override { return 2.55f; }
    bool isScreaming() const { return screaming_; }
    BlockId getHeldBlockState() const { return held_; }
    void setHeldBlockState(BlockId b) { held_ = b; }
    void setAttackTarget(LivingEntity* t) override {
        MobEntity::setAttackTarget(t);
        static const UUID kBoost{0x020E0DFB87AE4653ULL, 0x9556831010E291A0ULL};
        AttributeInstance* speed = getAttribute(attr::MOVEMENT_SPEED);
        if (!t) {
            targetChangeTime_ = 0;
            speed->removeModifier(kBoost);
            screaming_ = false;
        } else {
            targetChangeTime_ = ticksExisted;
            if (!speed->hasModifier(AttributeModifier(kBoost, "Attacking speed boost", 0.15, AttributeModifier::Operation::Addition)))
                speed->applyModifier(std::make_shared<AttributeModifier>(kBoost, "Attacking speed boost", 0.15, AttributeModifier::Operation::Addition));
            screaming_ = true;
        }
    }
    bool shouldAttackPlayer(const LivingEntity& player) const {
        const ItemStack& helmet = const_cast<LivingEntity&>(player).getItemInSlot(5);
        if (!helmet.empty() && std::string(itemInfo(helmet.id).name) == "carved_pumpkin") return false;
        const Vec3d look = player.getLook().normalize();
        Vec3d to(posX - player.posX, getBoundingBox().minY + double(getEyeHeight()) - (player.posY + double(player.getEyeHeight())), posZ - player.posZ);
        const double d0 = to.length();
        to = to.normalize();
        const double d1 = look.dotProduct(to);
        return d1 > 1.0 - 0.025 / d0 ? player.canEntityBeSeen(*this) : false;
    }
    bool teleportRandomly() {
        const double x = posX + (rand_.nextDouble() - 0.5) * 64.0, y = posY + double(rand_.nextInt(64) - 32), z = posZ + (rand_.nextDouble() - 0.5) * 64.0;
        return teleportTo(x, y, z);
    }
    bool teleportToEntity(const Entity& e) {
        Vec3d v(posX - e.posX, getBoundingBox().minY + double(getHeight() / 2.0f) - e.posY + double(e.getEyeHeight()), posZ - e.posZ);
        v = v.normalize();
        const double x = posX + (rand_.nextDouble() - 0.5) * 8.0 - v.x * 16.0, y = posY + double(rand_.nextInt(16) - 8) - v.y * 16.0, z = posZ + (rand_.nextDouble() - 0.5) * 8.0 - v.z * 16.0;
        return teleportTo(x, y, z);
    }
    bool teleportTo(double x, double y, double z) {
        int by = int(std::floor(y));
        const int bx = int(std::floor(x)), bz = int(std::floor(z));
        while (by > 0 && !blockInfo(world->getBlock(bx, by, bz)).collidable) --by;
        if (!blockInfo(world->getBlock(bx, by, bz)).collidable) return false;
        return attemptTeleport(x, y, z);
    }
    bool attackEntityFrom(const DamageSource& s, float a) override {
        if (isInvulnerableTo(s)) return false;
        if (dynamic_cast<const util::IndirectEntityDamageSource*>(&s) == nullptr && &s != &DamageSource::FIREWORKS) {
            const bool hurt = MonsterEntity::attackEntityFrom(s, a);
            if (s.isUnblockable() && rand_.nextInt(10) != 0) teleportRandomly();
            return hurt;
        }
        for (int i = 0; i < 64; ++i) if (teleportRandomly()) return true;  // projectiles always miss: it teleports away
        return false;
    }
    void livingTick() override {
        isJumping = false;
        MonsterEntity::livingTick();
    }
    std::string getLootTableName() const override { return "entities/enderman"; }

protected:
    void updateAITasks() override {
        if (isInWater()) attackEntityFrom(DamageSource::DROWN, 1.0f);  // water (and rain) hurts
        if (WorldHooks::isDaytime && WorldHooks::isDaytime() && ticksExisted >= targetChangeTime_ + 600) {
            const float f = getBrightness();
            if (f > 0.5f && int(std::floor(posY)) >= world->surfaceHeight(int(std::floor(posX)), int(std::floor(posZ))) - 1 && rand_.nextFloat() * 30.0f < (f - 0.4f) * 2.0f) {
                setAttackTarget(nullptr);
                teleportRandomly();
            }
        }
        MonsterEntity::updateAITasks();
    }
    void registerGoals() override;
    void registerAttributes() override {
        MonsterEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(40.0);
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.3f));
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(7.0);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(64.0);
    }
    friend struct EndermanGoals;

private:
    BlockId held_ = BlockId::Air;
    int targetChangeTime_ = 0;
    bool screaming_ = false;
};

struct EndermanGoals {
    static bool holdable(BlockId id) {  // BlockTags.ENDERMAN_HOLDABLE (plus the small flowers / mushrooms tags)
        static const char* names[] = {"dirt", "grass_block", "podzol", "coarse_dirt", "mycelium", "sand", "red_sand", "gravel", "dandelion", "poppy", "blue_orchid", "allium",
                                      "azure_bluet", "red_tulip", "orange_tulip", "white_tulip", "pink_tulip", "oxeye_daisy", "brown_mushroom", "red_mushroom", "tnt", "cactus",
                                      "clay", "pumpkin", "carved_pumpkin", "melon", "terracotta"};
        const std::string& n = stateDesc(id).name;
        for (const char* x : names) if (n == x) return true;
        return false;
    }
    struct Stare : ai::Goal {
        explicit Stare(EndermanEntity& e) : enderman(e) { setMutexFlags(flags({Flag::Jump, Flag::Move})); }
        bool shouldExecute() override {
            LivingEntity* t = enderman.getAttackTarget();
            if (!t || !t->isPlayerEntity()) return false;
            return enderman.getDistanceSq(*t) > 256.0 ? false : enderman.shouldAttackPlayer(*t);
        }
        void startExecuting() override { enderman.getNavigator()->clearPath(); }
        EndermanEntity& enderman;
    };
    struct FindPlayer : ai::NearestAttackableTargetGoal {
        explicit FindPlayer(EndermanEntity& e)
            : NearestAttackableTargetGoal(e, [](const Entity& x) { return x.isPlayerEntity(); }, true, 10, false), enderman(e) {
            seen_.setDistance(getTargetDistance()).setCustomPredicate([&e](const LivingEntity& p) { return e.shouldAttackPlayer(p); });
            los_.setLineOfSiteRequired();
        }
        bool shouldExecute() override {
            player_ = closestPlayer(seen_, &enderman, enderman.posX, enderman.posY + double(enderman.getEyeHeight()), enderman.posZ);
            return player_ != nullptr;
        }
        void startExecuting() override { aggroTime_ = 5; teleportTime_ = 0; }
        void resetTask() override { player_ = nullptr; TargetGoal::resetTask(); }
        bool shouldContinueExecuting() override {
            if (player_) {
                if (!enderman.shouldAttackPlayer(*player_)) return false;
                enderman.faceEntity(*player_, 10.0f, 10.0f);
                return true;
            }
            return nearest_ && los_.canTarget(&enderman, *nearest_) ? true : TargetGoal::shouldContinueExecuting();
        }
        void tick() override {
            if (player_) {
                if (--aggroTime_ <= 0) {
                    nearest_ = player_;
                    player_ = nullptr;
                    NearestAttackableTargetGoal::startExecuting();
                }
            } else {
                if (nearest_) {
                    if (enderman.shouldAttackPlayer(*nearest_)) {
                        if (nearest_->getDistanceSq(enderman) < 16.0) enderman.teleportRandomly();
                        teleportTime_ = 0;
                    } else if (nearest_->getDistanceSq(enderman) > 256.0 && teleportTime_++ >= 30 && enderman.teleportToEntity(*nearest_)) {
                        teleportTime_ = 0;
                    }
                }
                TargetGoal::tick();
            }
        }
        EndermanEntity& enderman;
        LivingEntity* player_ = nullptr;
        int aggroTime_ = 0, teleportTime_ = 0;
        EntityPredicate seen_, los_;
    };
    struct PlaceBlock : ai::Goal {
        explicit PlaceBlock(EndermanEntity& e) : enderman(e) {}
        bool shouldExecute() override { return enderman.getHeldBlockState() != BlockId::Air && enderman.getRNG().nextInt(2000) == 0; }
        void tick() override {
            JavaRandom& r = enderman.getRNG();
            const int i = int(std::floor(enderman.posX - 1.0 + r.nextDouble() * 2.0)), j = int(std::floor(enderman.posY + r.nextDouble() * 2.0)), k = int(std::floor(enderman.posZ - 1.0 + r.nextDouble() * 2.0));
            World& w = *enderman.world;
            if (isAir(w.getBlock(i, j, k)) && !isAir(w.getBlock(i, j - 1, k)) && blockInfo(w.getBlock(i, j - 1, k)).opaque && blockInfo(w.getBlock(i, j - 1, k)).collidable) {
                w.setBlock(i, j, k, enderman.getHeldBlockState());
                enderman.setHeldBlockState(BlockId::Air);
            }
        }
        EndermanEntity& enderman;
    };
    struct TakeBlock : ai::Goal {
        explicit TakeBlock(EndermanEntity& e) : enderman(e) {}
        bool shouldExecute() override { return enderman.getHeldBlockState() == BlockId::Air && enderman.getRNG().nextInt(20) == 0; }
        void tick() override {
            JavaRandom& r = enderman.getRNG();
            World& w = *enderman.world;
            const int i = int(std::floor(enderman.posX - 2.0 + r.nextDouble() * 4.0)), j = int(std::floor(enderman.posY + r.nextDouble() * 3.0)), k = int(std::floor(enderman.posZ - 2.0 + r.nextDouble() * 4.0));
            const BlockId b = w.getBlock(i, j, k);
            const Vec3d from(std::floor(enderman.posX) + 0.5, double(j) + 0.5, std::floor(enderman.posZ) + 0.5), to(i + 0.5, j + 0.5, k + 0.5);
            const auto hit = Entity::rayTraceBlocks(w, from, to);
            const bool visible = hit && int(std::floor(hit->x + (to.x - from.x) * 1e-4)) == i && int(std::floor(hit->y + (to.y - from.y) * 1e-4)) == j && int(std::floor(hit->z + (to.z - from.z) * 1e-4)) == k;
            if (holdable(b) && visible) {
                enderman.setHeldBlockState(b);
                w.setBlock(i, j, k, BlockId::Air);
            }
        }
        EndermanEntity& enderman;
    };
};

inline void EndermanEntity::registerGoals() {
    using namespace ai;
    goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
    goalSelector.addGoal(1, std::make_unique<EndermanGoals::Stare>(*this));
    goalSelector.addGoal(2, std::make_unique<MeleeAttackGoal>(*this, 1.0, false));
    goalSelector.addGoal(7, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0, 0.0f));
    goalSelector.addGoal(8, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 8.0f));
    goalSelector.addGoal(8, std::make_unique<LookRandomlyGoal>(*this));
    goalSelector.addGoal(10, std::make_unique<EndermanGoals::PlaceBlock>(*this));
    goalSelector.addGoal(11, std::make_unique<EndermanGoals::TakeBlock>(*this));
    targetSelector.addGoal(1, std::make_unique<EndermanGoals::FindPlayer>(*this));
    targetSelector.addGoal(2, std::make_unique<HurtByTargetGoal>(*this));
}

}  // namespace mc::entity
