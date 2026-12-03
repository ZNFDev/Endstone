#include "client/Game.hpp"
#include "entity/TravelEntities.hpp"
#include "entity/monster/ShulkerEntity.hpp"
#include "world/BlockBehaviour.hpp"

namespace mc::client {
using entity::ItemFrameEntity;
using entity::ShulkerEntity;
using entity::VehicleEntity;

void Game::spawnCityMarkers() {
    if (dimension_ != Dimension::End) return;
    for (const auto& marker : world_->pendingCityMarkers) {
        const auto p = marker.pos;
        if (!spawnedCityMarkers_.insert({p.x, p.y, p.z}).second) continue;
        if (marker.elytra) {
            static constexpr int faces[] = {FaceSouth, FaceWest, FaceNorth, FaceEast};
            auto frame = std::make_unique<ItemFrameEntity>(world_);
            frame->hang(p, faces[static_cast<int>(marker.rotation)]);
            frame->held = {findItem("elytra"), 1};
            entity::WorldHooks::addEntity(std::move(frame));
        } else {
            auto sentry = entity::spawn<ShulkerEntity>(world_);
            sentry->setLocationAndAngles(p.x + .5, p.y, p.z + .5, 0, 0);
            entity::WorldHooks::addEntity(std::move(sentry));
        }
    }
    world_->pendingCityMarkers.clear();
}

void Game::parkTravelEntities() {
    spawnCityMarkers();
    auto& stored = parkedEntities_[static_cast<int>(dimension_)];
    for (auto& e : entities_) {
        if (e->removed) continue;
        if (auto* v = dynamic_cast<VehicleEntity*>(e.get())) v->forward = v->steer = 0;
        if (auto* shulker = dynamic_cast<ShulkerEntity*>(e.get())) {
            shulker->setRevengeTarget(nullptr);
            shulker->attackingPlayer = nullptr;
            shulker->lastAttackedEntity = nullptr;
        }
        if (dynamic_cast<VehicleEntity*>(e.get()) || dynamic_cast<ItemFrameEntity*>(e.get()) ||
            dynamic_cast<ShulkerEntity*>(e.get()))
            stored.push_back(std::move(e));
    }
    ridingId_ = -1;
    player_.gliding = false;
}

bool Game::useTravelItem(const RayHit& hit) {
    auto& held = inv_[selected_];
    if (held.empty()) return false;
    const std::string name = itemInfo(held.id).name;
    const bool boat = name.size() > 5 && name.compare(name.size() - 5, 5, "_boat") == 0;
    if (!boat && name != "minecart" && name != "item_frame") return false;
    std::unique_ptr<entity::Entity> e;
    if (boat) {
        // The normal picking ray ignores liquids. BoatItem targets the first water surface.
        const double heading = player_.yaw * math::kDegToRad, tilt = player_.pitch * math::kDegToRad;
        const double dir[]{-std::sin(heading) * std::cos(tilt), -std::sin(tilt), std::cos(heading) * std::cos(tilt)};
        for (double t = 0; t <= 5; t += .1) {
            const double x = player_.x + dir[0] * t, y = player_.y + player_.eyeHeight() + dir[1] * t,
                         z = player_.z + dir[2] * t;
            int by = math::floorInt(y);
            const BlockId s = world_->getBlock(math::floorInt(x), by, math::floorInt(z));
            if (blockInfo(s).collidable) break;
            if (fluidState(s).type != FluidType::Water) continue;
            e = std::make_unique<VehicleEntity>(world_, true, held.id);
            e->setLocationAndAngles(x, by + 1, z, player_.yaw, 0);
            break;
        }
    } else if (hit.hit) {
        const auto p = hit.block;
        auto s = world_->getBlock(p.x, p.y, p.z);
        if (name == "minecart" && isA(blockInfo(s), "AbstractRailBlock")) {
            e = std::make_unique<VehicleEntity>(world_, false, held.id);
            const bool slope = propertyOf(s, "shape").rfind("ascending_", 0) == 0;
            e->setLocationAndAngles(p.x + .5, p.y + .0625 + (slope ? .5 : 0), p.z + .5, player_.yaw, 0);
        } else if (name == "item_frame" && hit.face >= FaceNorth && blockInfo(s).collidable &&
                   !blockInfo(world_->getBlock(hit.previous.x, hit.previous.y, hit.previous.z)).collidable) {
            auto frame = std::make_unique<ItemFrameEntity>(world_);
            frame->hang(hit.previous, hit.face);
            e = std::move(frame);
        }
    }
    if (e) {
        for (const auto& other : entities_)
            if (!other->removed && e->getBoundingBox().intersects(other->getBoundingBox())) return true;
        entities_.push_back(std::move(e));
        if (!creative_ && --held.count == 0) held = {};
    }
    return true;
}

bool Game::tickRiding(const entity::PlayerInput& input) {
    if (ridingId_ < 0) return false;
    for (auto& e : entities_) {
        if (e->removed || e->getEntityId() != ridingId_) continue;
        auto* v = dynamic_cast<VehicleEntity*>(e.get());
        if (!v) break;
        if (input.sneak || input.jump || dead_ || v->eject) {
            v->forward = v->steer = 0;
            for (int face : {FaceEast, FaceWest, FaceNorth, FaceSouth, FaceUp}) {
                double x = v->posX + kFaceDx[face] * 1.3, y = v->posY + 1, z = v->posZ + kFaceDz[face] * 1.3;
                if (!v->collisionBoxesIn({x - .3, y, z - .3, x + .3, y + 1.8, z + .3}).empty()) continue;
                player_.teleport(x, y, z);
                break;
            }
            break;
        }
        v->forward = input.forward;
        v->steer = input.strafe;
        v->riderYaw = player_.yaw;
        player_.prevX = player_.x;
        player_.prevY = player_.y;
        player_.prevZ = player_.z;
        player_.vx = player_.vy = player_.vz = 0;
        player_.onGround = player_.flying = player_.gliding = false;
        fallDistance_ = 0;
        return true;
    }
    ridingId_ = -1;
    return false;
}
} // namespace mc::client
