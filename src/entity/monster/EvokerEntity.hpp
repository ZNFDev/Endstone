// net.minecraft.entity.monster.EvokerEntity: casts fangs at its target (rings at close range, a line otherwise, 40 tick cast, 100 tick interval) and summons
// 3 vexes (100 tick cast, 340 tick interval, only when fewer than a random 1-8 are around). Not yet: the wololo spell on blue sheep, raids.
#pragma once

#include "entity/ai/goal/AvoidEntityGoal.hpp"
#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/monster/SpellcastingIllagerEntity.hpp"
#include "entity/monster/VexEntity.hpp"
#include "entity/projectile/EvokerFangsEntity.hpp"

namespace mc::entity {

class EvokerEntity : public SpellcastingIllagerEntity {
public:
    EvokerEntity(const EntityType& t, World* w) : SpellcastingIllagerEntity(t, w) { experienceValue = 10; }
    static const EntityType& evokerType() {
        static EntityType t = [] { EntityType e; e.name = "evoker"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.95f); return e; }();
        return t;
    }
    explicit EvokerEntity(World* w) : EvokerEntity(evokerType(), w) {}

protected:
    struct SummonSpell : ai::UseSpellGoal {
        explicit SummonSpell(EvokerEntity& e) : UseSpellGoal(e), evoker(e) { pred_.setDistance(16.0).setLineOfSiteRequired().setUseInvisibilityCheck().allowInvulnerable().allowFriendlyFire(); }
        bool shouldExecute() override {
            if (!UseSpellGoal::shouldExecute()) return false;
            int count = 0;
            for (Entity* e : Entity::entitiesWithinBox(evoker.getBoundingBox().grow(16.0)))
                if (dynamic_cast<VexEntity*>(e) && pred_.canTarget(&evoker, *static_cast<LivingEntity*>(e))) ++count;
            return evoker.getRNG().nextInt(8) + 1 > count;
        }
        int getCastingTime() const override { return 100; }
        int getCastingInterval() const override { return 340; }
        SpellcastingIllagerEntity::SpellType getSpellType() const override { return SpellcastingIllagerEntity::SpellType::SummonVex; }
        void castSpell() override {
            for (int i = 0; i < 3; ++i) {
                const BlockPos p{int(std::floor(evoker.posX)) - 2 + evoker.getRNG().nextInt(5), int(std::floor(evoker.posY)) + 1, int(std::floor(evoker.posZ)) - 2 + evoker.getRNG().nextInt(5)};
                auto vex = spawn<VexEntity>(evoker.world);
                vex->setLocationAndAngles(p.x + 0.5, p.y, p.z + 0.5, 0.0f, 0.0f);
                vex->setOwner(&evoker);
                vex->setBoundOrigin(p);
                vex->setLimitedLife(20 * (30 + evoker.getRNG().nextInt(90)));
                if (WorldHooks::addEntity) WorldHooks::addEntity(std::move(vex));
            }
        }
        EvokerEntity& evoker;
        EntityPredicate pred_;
    };
    struct AttackSpell : ai::UseSpellGoal {
        explicit AttackSpell(EvokerEntity& e) : UseSpellGoal(e), evoker(e) {}
        int getCastingTime() const override { return 40; }
        int getCastingInterval() const override { return 100; }
        SpellcastingIllagerEntity::SpellType getSpellType() const override { return SpellcastingIllagerEntity::SpellType::Fangs; }
        void castSpell() override {
            LivingEntity* t = evoker.getAttackTarget();
            const double d0 = std::min(t->posY, evoker.posY), d1 = std::max(t->posY, evoker.posY) + 1.0;
            const float f = float(std::atan2(t->posZ - evoker.posZ, t->posX - evoker.posX));
            if (evoker.getDistanceSq(*t) < 9.0) {
                for (int i = 0; i < 5; ++i) {
                    const float f1 = f + float(i) * 3.14159265f * 0.4f;
                    spawnFangs(evoker.posX + double(std::cos(f1)) * 1.5, evoker.posZ + double(std::sin(f1)) * 1.5, d0, d1, f1, 0);
                }
                for (int k = 0; k < 8; ++k) {
                    const float f2 = f + float(k) * 3.14159265f * 2.0f / 8.0f + 1.2566371f;
                    spawnFangs(evoker.posX + double(std::cos(f2)) * 2.5, evoker.posZ + double(std::sin(f2)) * 2.5, d0, d1, f2, 3);
                }
            } else {
                for (int l = 0; l < 16; ++l) {
                    const double d2 = 1.25 * double(l + 1);
                    spawnFangs(evoker.posX + double(std::cos(f)) * d2, evoker.posZ + double(std::sin(f)) * d2, d0, d1, f, l);
                }
            }
        }
        void spawnFangs(double x, double z, double minY, double maxY, float yaw, int warmup) {
            BlockPos p{int(std::floor(x)), int(std::floor(maxY)), int(std::floor(z))};
            bool ok = false;
            double extra = 0.0;
            for (;;) {
                const BlockPos down{p.x, p.y - 1, p.z};
                if (blockInfo(evoker.world->getBlock(down.x, down.y, down.z)).collidable) {
                    // EvokerEntity.AttackSpellGoal: air above a solid floor -> y + 1; solid -> step up, y - 1
                    if (isAir(evoker.world->getBlock(p.x, p.y, p.z))) extra = 1.0;
                    else { ++p.y; extra = -1.0; }
                    ok = true;
                    break;
                }
                --p.y;
                if (p.y < int(std::floor(minY)) - 1) break;
            }
            if (ok && WorldHooks::addEntity) WorldHooks::addEntity(std::make_unique<EvokerFangsEntity>(evoker.world, x, double(p.y) + extra, z, yaw, warmup, &evoker));
        }
        EvokerEntity& evoker;
    };
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(1, std::make_unique<CastingASpellGoal>(*this));
        goalSelector.addGoal(2, std::make_unique<AvoidEntityGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, 8.0f, 0.6, 1.0));
        goalSelector.addGoal(4, std::make_unique<SummonSpell>(*this));
        goalSelector.addGoal(5, std::make_unique<AttackSpell>(*this));
        goalSelector.addGoal(8, std::make_unique<RandomWalkingGoal>(*this, 0.6));
        goalSelector.addGoal(9, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 3.0f, 1.0f));
        goalSelector.addGoal(10, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return dynamic_cast<const MobEntity*>(&e) != nullptr; }, false, 8.0f));
        auto hurt = std::make_unique<HurtByTargetGoal>(*this, std::vector<EntityFilter>{[](const Entity& e) { return dynamic_cast<const AbstractIllagerEntity*>(&e) != nullptr; }});
        targetSelector.addGoal(1, std::move(hurt));
        targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.getType().name == "villager"; }, false, 10, true));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.getType().name == "iron_golem"; }, false, 10, true));
    }
    void registerAttributes() override {
        SpellcastingIllagerEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.5);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(12.0);
        getAttribute(attr::MAX_HEALTH)->setBaseValue(24.0);
    }
};

}  // namespace mc::entity
