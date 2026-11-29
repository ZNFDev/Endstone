// net.minecraft.entity.monster.MonsterEntity: hostile mobs. Peaceful difficulty removes them; bright places make them idle (so they despawn).
#pragma once

#include "entity/CreatureEntity.hpp"
#include "world/World.hpp"

namespace mc::entity {

class MonsterEntity : public CreatureEntity {
public:
    MonsterEntity(const EntityType& type, World* w) : CreatureEntity(type, w) { experienceValue = 5; }
    void livingTick() override {
        updateArmSwingProgress();
        if (getBrightness() > 0.5f) idleTime += 2;  // func_213623_ec
        CreatureEntity::livingTick();
    }
    void tick() override {
        CreatureEntity::tick();
        if (WorldHooks::difficultyId == 0) remove();
    }
    bool attackEntityFrom(const DamageSource& s, float a) override { return isInvulnerableTo(s) ? false : CreatureEntity::attackEntityFrom(s, a); }
    float getBlockPathWeight(const BlockPos& p) const override { return 0.5f - brightnessAt(*world, p.x, p.y, p.z); }
    // spawn rules (func_223323_a): dark enough, using the same light model as getBrightness
    static bool isDarkEnoughToSpawn(const World& w, const BlockPos& p, JavaRandom& r) {
        const int sky = (p.y >= w.surfaceHeight(p.x, p.z) - 1) ? std::max(0, 15 - w.skyDarken()) : 0;
        if (sky > r.nextInt(32)) return false;
        const int block = blockLightAt(w, p);
        return std::max(sky, block) <= r.nextInt(8);
    }
    int experienceValue = 0;
    bool crossbowCharging = false;  // ICrossbowUser.setCharging (drives the arm pose)

protected:
    void registerAttributes() override {
        CreatureEntity::registerAttributes();
        attributes_.registerAttribute(attr::ATTACK_DAMAGE);
    }
    static int blockLightAt(const World& w, const BlockPos& p) {
        int level = 0;
        for (int dx = -3; dx <= 3; ++dx)
            for (int dy = -3; dy <= 3; ++dy)
                for (int dz = -3; dz <= 3; ++dz) {
                    const int e = blockInfo(w.getBlock(p.x + dx, p.y + dy, p.z + dz)).lightEmission;
                    if (e > 0) level = std::max(level, e - (std::abs(dx) + std::abs(dy) + std::abs(dz)));
                }
        return level;
    }
};

}  // namespace mc::entity
