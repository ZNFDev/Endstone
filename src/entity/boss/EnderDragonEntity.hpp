#pragma once
#include "entity/LivingEntity.hpp"

namespace mc::entity {
class EnderDragonEntity final : public LivingEntity {
  public:
    enum class Phase { Holding, Strafe, Landing, Takeoff, Dying };
    explicit EnderDragonEntity(World *world);
    void tick() override;
    bool attackEntityFrom(const DamageSource &source, float amount) override;
    void fall(float, float) override {}
    void registerAttributes() override;
    std::string getLootTableName() const override { return {}; }
    Phase phase = Phase::Holding;
    int healingSpike = -1;

  private:
    int phaseTicks_ = 0;
};
} // namespace mc::entity
