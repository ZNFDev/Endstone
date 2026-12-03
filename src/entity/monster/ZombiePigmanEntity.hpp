// net.minecraft.entity.monster.ZombiePigmanEntity: neutral until hit; a non-creative player's hit angers this pigman
// (400 + rand(400) ticks) and, through the call-for-help goal, every pigman that can see the aggressor. Angry ones hunt
// players with a +0.05 speed boost and 5 attack damage; immune to fire and lava, always drawn with a golden sword.
// Not yet: the angry ambient sound timer, NBT anger persistence (entities do not save yet).
#pragma once

#include "entity/ai/goal/HurtByTargetGoal.hpp"
#include "entity/ai/goal/NearestAttackableTargetGoal.hpp"
#include "entity/ai/goal/ZombieAttackGoal.hpp"
#include "entity/monster/ZombieEntity.hpp"

namespace mc::entity {

class ZombiePigmanEntity : public ZombieEntity {
public:
    ZombiePigmanEntity(const EntityType& t, World* w) : ZombieEntity(t, w) {
        setPathPriority(pathfinding::PathNodeType::Lava, 8.0f);  // walks into lava on purpose
        experienceValue = 5;
    }
    static const EntityType& pigmanType() {
        static EntityType t = [] {
            EntityType e; e.name = "zombie_pigman"; e.classification = EntityClassification::Monster;
            e.size = EntitySize::flexible(0.6f, 1.95f); e.immuneToFire = true; return e;
        }();
        return t;
    }
    explicit ZombiePigmanEntity(World* w) : ZombiePigmanEntity(pigmanType(), w) {}
    void init() override {
        ZombieEntity::init();
        // setEquipmentBasedOnDifficulty in 1.14.4: unconditional golden sword
        getItemInSlot(0) = ItemStack{findItem("golden_sword"), 1};
    }
    bool isAngry() const { return angerLevel > 0; }
    int getAngerLevel() const { return angerLevel; }
    void setAttackTarget(LivingEntity* t) override {
        MobEntity::setAttackTarget(t);
        if (t) becomeAngryAt(*t);
    }

    bool attackEntityFrom(const DamageSource& source, float amount) override {
        if (isInvulnerableTo(source)) return false;
        Entity* src = source.getTrueSource();
        if (src && src->isPlayerEntity() && !static_cast<LivingEntity*>(src)->isCreativePlayer() && canEntityBeSeen(*src))
            becomeAngryAt(*src);
        return ZombieEntity::attackEntityFrom(source, amount);
    }

protected:
    void applyEntityAI() override {
        using namespace ai;
        goalSelector.addGoal(2, std::make_unique<ZombieAttackGoal>(*this, 1.0, false));
        goalSelector.addGoal(7, std::make_unique<WaterAvoidingRandomWalkingGoal>(*this, 1.0));
        targetSelector.addGoal(1, std::make_unique<HurtByAggressorGoal>(*this));
        targetSelector.addGoal(2, std::make_unique<TargetAggressorGoal>(*this));
    }
    void registerAttributes() override {
        ZombieEntity::registerAttributes();
        getAttribute(attr::MOVEMENT_SPEED)->setBaseValue(double(0.23f));
        getAttribute(attr::ATTACK_DAMAGE)->setBaseValue(5.0);
    }
    void updateAITasks() override {
        AttributeInstance* speed = getAttribute(attr::MOVEMENT_SPEED);
        LivingEntity* revenge = getRevengeTarget();
        if (isAngry()) {
            if (!isChild() && !speed->hasModifier(kAttackBoost)) speed->applyModifier(std::make_shared<AttributeModifier>(kAttackBoost));
            --angerLevel;
            LivingEntity* target = revenge ? revenge : getAttackTarget();
            if (!isAngry() && target) {
                if (!canEntityBeSeen(*target)) { setRevengeTarget(nullptr); setAttackTarget(nullptr); }
                else angerLevel = newAngerLevel();
            }
        } else if (speed->hasModifier(kAttackBoost)) {
            speed->removeModifier(kAttackBoost.id());
        }
        MobEntity::updateAITasks();
    }

    int newAngerLevel() { return 400 + rand_.nextInt(400); }
    void becomeAngryAt(Entity& e) {
        angerLevel = newAngerLevel();
        randomSoundDelay = rand_.nextInt(40);
        if (e.isLivingEntity()) setRevengeTarget(static_cast<LivingEntity*>(&e));
    }

    // HurtByAggressorGoal: vanilla's call-for-help goal; the pigman override of setAttackTarget turns every
    // alerted pigman's target into anger (400-800 ticks), which is what the group aggro really is
    struct HurtByAggressorGoal : ai::HurtByTargetGoal {
        explicit HurtByAggressorGoal(ZombiePigmanEntity& p) : ai::HurtByTargetGoal(p) { setCallsForHelp(); }
    };
    // TargetAggressorGoal: hunts players only while angry
    struct TargetAggressorGoal : ai::NearestAttackableTargetGoal {
        explicit TargetAggressorGoal(ZombiePigmanEntity& p) : ai::NearestAttackableTargetGoal(p, [](const Entity& e) { return e.isPlayerEntity(); }, true, 0, true) {}
        bool shouldExecute() override {
            const ZombiePigmanEntity& pigman = static_cast<const ZombiePigmanEntity&>(owner_);
            return pigman.isAngry() && ai::NearestAttackableTargetGoal::shouldExecute();
        }
    };

    static inline const AttributeModifier kAttackBoost{UUID{0x49455A497EC545BAULL, 0xB8863B90B23A1718ULL}, "Attacking speed boost", 0.05, AttributeModifier::Operation::Addition};
    int angerLevel = 0, randomSoundDelay = 0;
};

}  // namespace mc::entity
