// Small value types of net.minecraft.entity: Pose, MoverType, SpawnReason, EntitySize, EntityClassification, CreatureAttribute
#pragma once

#include <string>

namespace mc::entity {

enum class Pose { Standing, FallFlying, Sleeping, Swimming, SpinAttack, Sneaking, Dying };
enum class MoverType { Self, Player, Piston, ShulkerBox, Shulker };
enum class SpawnReason { Natural, ChunkGeneration, Spawner, Structure, Breeding, MobSummoned, Jockey, Event, Conversion, Reinforcement, Triggered, Bucket, SpawnEgg, Command, Dispenser, Patrol };
enum class CreatureAttribute { Undefined, Undead, Arthropod, Illager, Water };

struct EntitySize {
    float width = 0, height = 0;
    bool fixed = false;
    static EntitySize flexible(float w, float h) { return {w, h, false}; }
    static EntitySize makeFixed(float w, float h) { return {w, h, true}; }
    EntitySize scale(float wf, float hf) const { return !fixed && (wf != 1.0f || hf != 1.0f) ? flexible(width * wf, height * hf) : *this; }
    EntitySize scale(float f) const { return scale(f, f); }
};

enum class EntityClassification { Monster, Creature, Ambient, WaterCreature, Misc };
struct ClassificationInfo { const char* name; int maxCount; bool peaceful, animal; };
constexpr ClassificationInfo info(EntityClassification c) {
    switch (c) {
        case EntityClassification::Monster: return {"monster", 70, false, false};
        case EntityClassification::Creature: return {"creature", 10, true, true};
        case EntityClassification::Ambient: return {"ambient", 15, true, false};
        case EntityClassification::WaterCreature: return {"water_creature", 15, true, false};
        default: return {"misc", 15, true, false};
    }
}

}  // namespace mc::entity
