// net.minecraft.entity.ai.RandomPositionGenerator: picks wander / flee targets the navigator can stand on
#pragma once

#include <functional>
#include <optional>

#include "entity/CreatureEntity.hpp"

namespace mc::entity::ai::RandomPositionGenerator {

using util::Vec3d;
std::optional<Vec3d> findRandomTarget(CreatureEntity& c, int xz, int y);
std::optional<Vec3d> getLandPos(CreatureEntity& c, int maxXZ, int maxY);
std::optional<Vec3d> findRandomTargetBlockTowards(CreatureEntity& c, int xz, int y, const Vec3d& target);
std::optional<Vec3d> findRandomTargetTowardsScaled(CreatureEntity& c, int xz, int y, const Vec3d& target, double angle);
std::optional<Vec3d> findRandomTargetBlockAwayFrom(CreatureEntity& c, int xz, int y, const Vec3d& awayFrom);

}  // namespace mc::entity::ai::RandomPositionGenerator
