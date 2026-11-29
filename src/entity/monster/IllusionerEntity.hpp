// net.minecraft.entity.monster.IllusionerEntity: a spellcasting illager with a bow (32 health, speed 0.5, follow range 18). It casts mirror image
// (invisibility for 1200 ticks, 340 tick interval) and, on Hard only, blindness at a new target (400 ticks, 180 tick interval), and shoots arrows like
// a skeleton. The client draws four ghost copies while it is invisible. Not yet: raids, the banner / patrol leader role.
#pragma once

#include <algorithm>
#include <cmath>

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/LookAtGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/RandomWalkingGoal.hpp"
#include "entity/ai/goal/RangedBowAttackGoal.hpp"
#include "entity/ai/goal/SwimGoal.hpp"
#include "entity/monster/SpellcastingIllagerEntity.hpp"
#include "entity/projectile/AbstractArrowEntity.hpp"

namespace mc::entity {

class IllusionerEntity : public SpellcastingIllagerEntity, public IRangedAttackMob {
public:
    IllusionerEntity(const EntityType& t, World* w) : SpellcastingIllagerEntity(t, w) { experienceValue = 5; }
    static const EntityType& illusionerType() {
        static EntityType t = [] { EntityType e; e.name = "illusioner"; e.classification = EntityClassification::Monster; e.size = EntitySize::flexible(0.6f, 1.95f); return e; }();
        return t;
    }
    explicit IllusionerEntity(World* w) : IllusionerEntity(illusionerType(), w) {}
    void init() override { SpellcastingIllagerEntity::init(); equipment_[0] = ItemStack{findItem("bow"), 1}; }
    ArmPose getArmPose() const override {
        if (isSpellcasting()) return ArmPose::Spellcasting;
        return isAggressive() ? ArmPose::BowAndArrow : ArmPose::Crossed;
    }
    // IllusionerEntity.livingTick (client half): while invisible the entity keeps four ghost positions that the
    // renderer draws as mirror copies. Updated when the illusioner is hit or every 1200 ticks.
    void livingTick() override {
        SpellcastingIllagerEntity::livingTick();
        if (!isInvisible()) return;
        if (ghostTime > 0) --ghostTime;
        if (ghostTime < 0) ghostTime = 0;
        if (hurtTime != 1 && ticksExisted % 1200 != 0) {
            if (hurtTime == maxHurtTime - 1) {
                ghostTime = 3;
                for (int k = 0; k < 4; ++k) {
                    for (int a = 0; a < 3; ++a) { renderLocations_[0][k][a] = renderLocations_[1][k][a]; renderLocations_[1][k][a] = 0.0f; }
                }
            }
        } else {
            moveMirrorCopies();
        }
    }
    // The random scatter half of the ghost update (also used by the --test-hostile lineup so a screenshot
    // can see the copies without waiting 1200 ticks).
    void moveMirrorCopies() {
        ghostTime = 3;
        for (int j = 0; j < 4; ++j) {
            for (int a = 0; a < 3; ++a) renderLocations_[0][j][a] = renderLocations_[1][j][a];
            renderLocations_[1][j][0] = float(-6 + getRNG().nextInt(13)) * 0.5f;
            renderLocations_[1][j][1] = float(std::max(0, getRNG().nextInt(6) - 4));
            renderLocations_[1][j][2] = float(-6 + getRNG().nextInt(13)) * 0.5f;
        }
    }
    // getRenderLocations: interpolate old and new ghost offsets while ghostTime counts down.
    void getRenderLocations(float partialTicks, float out[4][3]) const {
        double d0 = ghostTime <= 0 ? 0.0 : double((float(ghostTime) - partialTicks) / 3.0f);
        d0 = ghostTime <= 0 ? 0.0 : std::pow(d0, 0.25);
        for (int i = 0; i < 4; ++i)
            for (int a = 0; a < 3; ++a)
                out[i][a] = float(double(renderLocations_[1][i][a]) * (1.0 - d0) + double(renderLocations_[0][i][a]) * d0);
    }
    std::function<void(std::unique_ptr<Entity>)> spawnProjectile;  // set by whoever owns the entity list (defaults to WorldHooks::addEntity)
    void attackEntityWithRangedAttack(LivingEntity& target, float distanceFactor) override {
        auto arrow = std::make_unique<AbstractArrowEntity>(AbstractArrowEntity::arrowType(), *this, world);
        arrow->setEnchantmentEffectsFromEntity(*this, distanceFactor);
        const double d0 = target.posX - posX, d1 = target.getBoundingBox().minY + double(target.getHeight() / 3.0f) - arrow->posY, d2 = target.posZ - posZ;
        const double d3 = std::sqrt(d0 * d0 + d2 * d2);
        arrow->shoot(d0, d1 + d3 * double(0.2f), d2, 1.6f, float(14 - WorldHooks::difficultyId * 4));
        if (spawnProjectile) spawnProjectile(std::move(arrow));
        else if (WorldHooks::addEntity) WorldHooks::addEntity(std::move(arrow));
    }

protected:
    struct MirrorSpellGoal : ai::UseSpellGoal {
        explicit MirrorSpellGoal(IllusionerEntity& e) : UseSpellGoal(e), illusioner(e) {}
        bool shouldExecute() override { return UseSpellGoal::shouldExecute() && !illusioner.isPotionActive(potion::Effects::INVISIBILITY); }
        int getCastingTime() const override { return 20; }
        int getCastingInterval() const override { return 340; }
        SpellcastingIllagerEntity::SpellType getSpellType() const override { return SpellcastingIllagerEntity::SpellType::Disappear; }
        void castSpell() override { illusioner.addPotionEffect(potion::EffectInstance(potion::Effects::INVISIBILITY, 1200)); }
        IllusionerEntity& illusioner;
    };
    struct BlindnessSpellGoal : ai::UseSpellGoal {
        explicit BlindnessSpellGoal(IllusionerEntity& e) : UseSpellGoal(e), illusioner(e) {}
        bool shouldExecute() override {
            if (!UseSpellGoal::shouldExecute()) return false;
            LivingEntity* t = illusioner.getAttackTarget();
            if (!t || t->getEntityId() == lastTargetId) return false;
            return WorldHooks::difficultyId > 2;  // isHarderThan(NORMAL)
        }
        void startExecuting() override { UseSpellGoal::startExecuting(); lastTargetId = illusioner.getAttackTarget()->getEntityId(); }
        int getCastingTime() const override { return 20; }
        int getCastingInterval() const override { return 180; }
        SpellcastingIllagerEntity::SpellType getSpellType() const override { return SpellcastingIllagerEntity::SpellType::Blindness; }
        void castSpell() override { illusioner.getAttackTarget()->addPotionEffect(potion::EffectInstance(potion::Effects::BLINDNESS, 400)); }
        IllusionerEntity& illusioner;
        int lastTargetId = 0;
    };
    void registerGoals() override {
        using namespace ai;
        goalSelector.addGoal(0, std::make_unique<SwimGoal>(*this));
        goalSelector.addGoal(1, std::make_unique<CastingASpellGoal>(*this));
        goalSelector.addGoal(4, std::make_unique<MirrorSpellGoal>(*this));
        goalSelector.addGoal(5, std::make_unique<BlindnessSpellGoal>(*this));
        goalSelector.addGoal(6, std::make_unique<RangedBowAttackGoal>(*this, *this, 0.5, 20, 15.0f));
        goalSelector.addGoal(8, std::make_unique<RandomWalkingGoal>(*this, 0.6));
        goalSelector.addGoal(9, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 3.0f, 1.0f));
        goalSelector.addGoal(10, std::make_unique<LookAtGoal>(*this, [](const Entity& e) { return dynamic_cast<const MobEntity*>(&e) != nullptr; }, false, 8.0f));
        targetSelector.addGoal(1, std::make_unique<HurtByTargetGoal>(*this, std::vector<EntityFilter>{[](const Entity& e) { return dynamic_cast<const AbstractIllagerEntity*>(&e) != nullptr; }}));
        targetSelector.addGoal(2, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.isPlayerEntity(); }, true, 10, true));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.getType().name == "villager"; }, false, 10, true));
        targetSelector.addGoal(3, std::make_unique<NearestAttackableTargetGoal>(*this, [](const Entity& e) { return e.getType().name == "iron_golem"; }, false, 10, true));
    }
    void registerAttributes() override {
        SpellcastingIllagerEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(0.5);
        getAttribute(attr::FOLLOW_RANGE)->setBaseValue(18.0);
        getAttribute(attr::MAX_HEALTH)->setBaseValue(32.0);
    }

private:
    int ghostTime = 0;
    float renderLocations_[2][4][3] = {};
};

}  // namespace mc::entity
