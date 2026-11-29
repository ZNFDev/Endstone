// net.minecraft.entity.passive.fish.PufferfishEntity: puffs up when something that is not a water creature comes within 2 blocks and poisons what touches it
// (1 + puff state damage, poison 60 ticks per state). Sizes 0.5 / 0.7 / 1.0 of 0.7 x 0.7 by puff state.
#pragma once

#include "entity/passive/fish/AbstractFishEntity.hpp"

namespace mc::entity {

class PufferfishEntity : public AbstractFishEntity {
public:
    PufferfishEntity(const EntityType& t, World* w) : AbstractFishEntity(t, w) {}
    static const EntityType& pufferType() {
        static EntityType t = [] { EntityType e; e.name = "pufferfish"; e.classification = EntityClassification::WaterCreature; e.size = EntitySize::flexible(0.7f, 0.7f); return e; }();
        return t;
    }
    explicit PufferfishEntity(World* w) : PufferfishEntity(pufferType(), w) {}
    int getPuffState() const { return puffState_; }
    void setPuffState(int s) { puffState_ = s; recalculateSize(); }
    EntitySize getSizeFor(Pose) const override { return getType().getSize().scale(puffSize(puffState_)); }
    static float puffSize(int s) { return s == 0 ? 0.5f : (s == 1 ? 0.7f : 1.0f); }
    static bool enemy(const Entity& e) {
        if (!e.isLivingEntity() || !e.isAlive()) return false;
        if (e.isPlayerEntity() && (e.isSpectator() || e.isCreativePlayer())) return false;
        return static_cast<const LivingEntity&>(e).getCreatureAttribute() != CreatureAttribute::Water;
    }
    void tick() override {
        if (isAlive() && isServerWorld()) {
            if (puffTimer_ > 0) {
                if (getPuffState() == 0) setPuffState(1);
                else if (puffTimer_ > 40 && getPuffState() == 1) setPuffState(2);
                ++puffTimer_;
            } else if (getPuffState() != 0) {
                if (deflateTimer_ > 60 && getPuffState() == 2) setPuffState(1);
                else if (deflateTimer_ > 100 && getPuffState() == 1) setPuffState(0);
                ++deflateTimer_;
            }
        }
        AbstractFishEntity::tick();
    }
    void livingTick() override {
        AbstractFishEntity::livingTick();
        if (isAlive() && getPuffState() > 0)
            for (Entity* e : Entity::entitiesWithinBox(getBoundingBox().grow(0.3)))
                if (dynamic_cast<MobEntity*>(e) && enemy(*e) && e->isAlive()) attack(static_cast<MobEntity&>(*e));
    }
    void onCollideWithPlayer(Entity& p) override {
        const int i = getPuffState();
        if (i > 0 && p.isLivingEntity()) {
            auto src = DamageSource::causeMobDamage(this);
            if (p.attackEntityFrom(*src, float(1 + i))) static_cast<LivingEntity&>(p).addPotionEffect(potion::EffectInstance(potion::Effects::POISON, 60 * i, 0));
        }
    }
    std::string getLootTableName() const override { return "entities/pufferfish"; }

protected:
    struct PuffGoal : ai::Goal {
        explicit PuffGoal(PufferfishEntity& f) : fish(f) {}
        bool shouldExecute() override {
            for (Entity* e : Entity::entitiesWithinBox(fish.getBoundingBox().grow(2.0))) if (e != &fish && enemy(*e)) return true;
            return false;
        }
        void startExecuting() override { fish.puffTimer_ = 1; fish.deflateTimer_ = 0; }
        void resetTask() override { fish.puffTimer_ = 0; }
        PufferfishEntity& fish;
    };
    void registerGoals() override {
        AbstractFishEntity::registerGoals();
        goalSelector.addGoal(1, std::make_unique<PuffGoal>(*this));
    }
    void registerAttributes() override {
        AbstractFishEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(3.0);
    }
    void attack(MobEntity& m) {
        const int i = getPuffState();
        auto src = DamageSource::causeMobDamage(this);
        if (m.attackEntityFrom(*src, float(1 + i))) m.addPotionEffect(potion::EffectInstance(potion::Effects::POISON, 60 * i, 0));
    }
    int puffState_ = 0, puffTimer_ = 0, deflateTimer_ = 0;
};

}  // namespace mc::entity
