// net.minecraft.entity.passive.MooshroomEntity: a cow on mycelium. Bowls give mushroom stew, shears turn it into a cow and drop 5 mushrooms.
// Not yet: suspicious stew from flowers, lightning type change, breeding with a flower.
#pragma once

#include "entity/passive/CowEntity.hpp"

namespace mc::entity {

class MooshroomEntity : public CowEntity {
public:
    MooshroomEntity(const EntityType& t, World* w) : CowEntity(t, w) {}
    static const EntityType& mooshroomType() {
        static EntityType t = [] { EntityType e; e.name = "mooshroom"; e.classification = EntityClassification::Creature; e.size = EntitySize::flexible(0.9f, 1.4f); return e; }();
        return t;
    }
    explicit MooshroomEntity(World* w) : MooshroomEntity(mooshroomType(), w) {}
    float getBlockPathWeight(const BlockPos& p) const override {
        return world->getBlock(p.x, p.y - 1, p.z) == findBlock("mycelium") ? 10.0f : brightnessAt(*world, p.x, p.y, p.z) - 0.5f;
    }
    std::unique_ptr<AgeableEntity> createChild(AgeableEntity& other) override {
        auto child = spawn<MooshroomEntity>(world);
        child->brown = (rand_.nextInt(1024) == 0) ? !brown : (rand_.nextBoolean() ? brown : static_cast<MooshroomEntity&>(other).brown);
        return child;
    }
    bool processInteract(InteractContext& c) override {
        if (c.held && !c.held->empty()) {
            const std::string n = itemInfo(c.held->id).name;
            if (n == "bowl" && getGrowingAge() >= 0 && !c.creative) {
                if (--c.held->count <= 0) *c.held = ItemStack{findItem("mushroom_stew"), 1};
                else if (c.giveOrThrow) c.giveOrThrow(ItemStack{findItem("mushroom_stew"), 1});
                return true;
            }
            if (n == "shears" && getGrowingAge() >= 0) {
                remove();
                auto cow = spawn<CowEntity>(world);
                cow->setLocationAndAngles(posX, posY, posZ, rotationYaw, rotationPitch);
                cow->setHealth(getHealth());
                cow->renderYawOffset = renderYawOffset;
                if (WorldHooks::addEntity) WorldHooks::addEntity(std::move(cow));
                for (int k = 0; k < 5; ++k)
                    if (WorldHooks::dropItem) WorldHooks::dropItem(ItemStack{findItem(brown ? "brown_mushroom" : "red_mushroom"), 1}, posX, posY + double(getHeight()), posZ);
                return true;
            }
        }
        return CowEntity::processInteract(c);
    }
    bool brown = false;
};

}  // namespace mc::entity
