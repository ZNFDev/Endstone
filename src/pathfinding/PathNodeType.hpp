// net.minecraft.pathfinding.PathNodeType / PathType
#pragma once

namespace mc::pathfinding {

enum class PathType { Land, Water, Air };

enum class PathNodeType {
    Blocked, Open, Walkable, Trapdoor, Fence, Lava, Water, WaterBorder, Rail, DangerFire, DamageFire, DangerCactus, DamageCactus,
    DangerOther, DamageOther, DoorOpen, DoorWoodClosed, DoorIronClosed, Breach, Leaves
};

// The malus a node type adds to a path (PathNodeType.getPriority); negative values are impassable by default
constexpr float priority(PathNodeType t) {
    switch (t) {
        case PathNodeType::Blocked: case PathNodeType::Fence: case PathNodeType::Lava: case PathNodeType::DamageCactus:
        case PathNodeType::DamageOther: case PathNodeType::DoorWoodClosed: case PathNodeType::DoorIronClosed: case PathNodeType::Leaves:
            return -1.0f;
        case PathNodeType::Water: case PathNodeType::WaterBorder: case PathNodeType::DangerFire: case PathNodeType::DangerCactus:
        case PathNodeType::DangerOther:
            return 8.0f;
        case PathNodeType::DamageFire: return 16.0f;
        case PathNodeType::Breach: return 4.0f;
        default: return 0.0f;  // Open, Walkable, Trapdoor, Rail, DoorOpen
    }
}

}  // namespace mc::pathfinding
