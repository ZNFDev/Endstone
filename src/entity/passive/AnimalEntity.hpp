// net.minecraft.entity.passive.AnimalEntity: breeding (love mode), grass preference, never despawns. Not yet: spawn rules with
// light checks (animals are placed by the older spawner), experience orbs, love-cause statistics.
#pragma once

#include "entity/passive/AgeableEntity.hpp"
#include "world/World.hpp"

namespace mc::entity {

class AnimalEntity : public AgeableEntity {
public:
    using AgeableEntity::AgeableEntity;
    float getBlockPathWeight(const BlockPos& p) const override {
        return world->getBlock(p.x, p.y - 1, p.z) == findBlock("grass_block") ? 10.0f : brightnessAt(*world, p.x, p.y, p.z) - 0.5f;
    }
    bool canDespawn(double) const override { return false; }
    virtual bool isBreedingItem(const ItemStack& s) const { return !s.empty() && std::string(itemInfo(s.id).name) == "wheat"; }
    bool canBreed() const { return inLove_ <= 0; }
    void setInLove(int ticks) { inLove_ = ticks; }
    void setInLove() { inLove_ = 600; }
    bool isInLove() const { return inLove_ > 0; }
    void resetInLove() { inLove_ = 0; }
    bool canMateWith(const AnimalEntity& o) const {
        return &o != this && typeid(o) == typeid(*this) && isInLove() && o.isInLove();
    }
    void livingTick() override {
        AgeableEntity::livingTick();
        if (getGrowingAge() != 0) inLove_ = 0;
        if (inLove_ > 0) --inLove_;
    }
    bool attackEntityFrom(const DamageSource& s, float a) override {
        if (isInvulnerableTo(s)) return false;
        inLove_ = 0;
        return AgeableEntity::attackEntityFrom(s, a);
    }
    bool processInteract(InteractContext& ctx) override {
        if (ctx.held && isBreedingItem(*ctx.held)) {
            if (getGrowingAge() == 0 && canBreed()) {
                if (!ctx.creative) --ctx.held->count;
                setInLove();
                return true;
            }
            if (isChild()) {
                if (!ctx.creative) --ctx.held->count;
                ageUp(int(float(-getGrowingAge() / 20) * 0.1f), true);
                return true;
            }
        }
        return AgeableEntity::processInteract(ctx);
    }
    virtual void eatGrassBonus() {}

protected:
    int inLove_ = 0;
};

}  // namespace mc::entity
