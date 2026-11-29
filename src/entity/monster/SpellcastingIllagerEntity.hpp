// net.minecraft.entity.monster.SpellcastingIllagerEntity: the casting state and the two goal bases that evokers and illusioners build their spells on
#pragma once

#include "entity/ai/goal/Goal.hpp"
#include "entity/monster/AbstractIllagerEntity.hpp"

namespace mc::entity {

class SpellcastingIllagerEntity : public AbstractIllagerEntity {
public:
    enum class SpellType { None = 0, SummonVex = 1, Fangs = 2, Wololo = 3, Disappear = 4, Blindness = 5 };
    using AbstractIllagerEntity::AbstractIllagerEntity;
    ArmPose getArmPose() const override { return isSpellcasting() ? ArmPose::Spellcasting : ArmPose::Crossed; }
    bool isSpellcasting() const { return spellTicks_ > 0; }
    void setSpellType(SpellType t) { activeSpell_ = t; }
    SpellType getSpellType() const { return activeSpell_; }
    int getSpellTicks() const { return spellTicks_; }
    int spellTicks_ = 0;

protected:
    void updateAITasks() override {
        MonsterEntity::updateAITasks();
        if (spellTicks_ > 0) --spellTicks_;
    }
    SpellType activeSpell_ = SpellType::None;
};

namespace ai {

class CastingASpellGoal : public Goal {
public:
    explicit CastingASpellGoal(SpellcastingIllagerEntity& c) : caster(c) { setMutexFlags(flags({Flag::Move, Flag::Look})); }
    bool shouldExecute() override { return caster.getSpellTicks() > 0; }
    void startExecuting() override { caster.getNavigator()->clearPath(); }
    void resetTask() override { caster.setSpellType(SpellcastingIllagerEntity::SpellType::None); }
    void tick() override {
        if (caster.getAttackTarget()) caster.getLookController().setLookPositionWithEntity(*caster.getAttackTarget(), float(caster.getHorizontalFaceSpeed()), float(caster.getVerticalFaceSpeed()));
    }
    SpellcastingIllagerEntity& caster;
};

class UseSpellGoal : public Goal {
public:
    explicit UseSpellGoal(SpellcastingIllagerEntity& c) : caster(c) {}
    bool shouldExecute() override {
        LivingEntity* t = caster.getAttackTarget();
        if (!t || !t->isAlive()) return false;
        if (caster.isSpellcasting()) return false;
        return caster.ticksExisted >= spellCooldown;
    }
    bool shouldContinueExecuting() override {
        LivingEntity* t = caster.getAttackTarget();
        return t && t->isAlive() && spellWarmup > 0;
    }
    void startExecuting() override {
        spellWarmup = getCastWarmupTime();
        caster.spellTicks_ = getCastingTime();
        spellCooldown = caster.ticksExisted + getCastingInterval();
        caster.setSpellType(getSpellType());
    }
    void tick() override { if (--spellWarmup == 0) castSpell(); }

protected:
    virtual void castSpell() = 0;
    virtual int getCastWarmupTime() const { return 20; }
    virtual int getCastingTime() const = 0;
    virtual int getCastingInterval() const = 0;
    virtual SpellcastingIllagerEntity::SpellType getSpellType() const = 0;
    SpellcastingIllagerEntity& caster;
    int spellWarmup = 0, spellCooldown = 0;
};

}  // namespace ai
}  // namespace mc::entity
