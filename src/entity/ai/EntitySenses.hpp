// net.minecraft.entity.ai.EntitySenses: a per-tick cache of line-of-sight checks
#pragma once

#include <vector>

namespace mc::entity {
class Entity;
class MobEntity;
}

namespace mc::entity::ai {

class EntitySenses {
public:
    explicit EntitySenses(MobEntity& mob) : mob_(mob) {}
    void tick() { seen_.clear(); unseen_.clear(); }
    bool canSee(const Entity& e);

private:
    MobEntity& mob_;
    std::vector<const Entity*> seen_, unseen_;
};

}  // namespace mc::entity::ai
