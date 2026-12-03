#pragma once
#include "entity/Entity.hpp"

namespace mc::entity {

class ItemFrameEntity final : public Entity {
  public:
    explicit ItemFrameEntity(World* w);
    ItemStack held;
    int face = FaceSouth;
    int itemRotation = 0;
    void hang(BlockPos cell, int facing);
    bool canBeCollidedWith() const override { return !removed; }
    bool processInteract(InteractContext& ctx) override;
    bool attackEntityFrom(const DamageSource&, float) override;
};

class VehicleEntity final : public Entity {
  public:
    VehicleEntity(World* w, bool boat, ItemId item);
    void tick() override;
    bool canBeCollidedWith() const override { return !removed; }
    bool attackEntityFrom(const DamageSource&, float) override;
    const bool boat;
    const ItemId item;
    float forward = 0, steer = 0, riderYaw = 0;
    bool eject = false;

  private:
    void travelRail(BlockPos p, BlockId rail);
};
} // namespace mc::entity
