#pragma once
#include "entity/Entity.hpp"

namespace mc::entity {
class EndCrystalEntity final : public Entity {
  public:
    EndCrystalEntity(World *world, int spike);
    bool canBeCollidedWith() const override { return !removed; }
    bool attackEntityFrom(const DamageSource &source, float amount) override;
    void tick() override {
        ++ticksExisted;
        ++innerRotation;
    }
    const int spike;
    int innerRotation;
};
} // namespace mc::entity
