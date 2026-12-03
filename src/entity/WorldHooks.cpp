#include "entity/Entity.hpp"

namespace mc::entity {

std::function<Entity*(const Entity&)> WorldHooks::closestPlayer;
std::function<bool()> WorldHooks::isDaytime;
std::function<void(std::unique_ptr<Entity>)> WorldHooks::addEntity;
std::function<void(const ItemStack&, double, double, double)> WorldHooks::dropItem;
std::function<void(Entity*, double, double, double, float)> WorldHooks::explode;
std::function<std::vector<Entity*>()> WorldHooks::allEntities;
int WorldHooks::difficultyId = 2;

}  // namespace mc::entity
