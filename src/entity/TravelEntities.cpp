#include "entity/TravelEntities.hpp"
#include "core/MathHelper.hpp"
#include "world/BlockBehaviour.hpp"
#include "world/World.hpp"

namespace mc::entity {
namespace {
const EntityType frameType{"item_frame", EntityClassification::Misc, false, true, false, EntitySize::makeFixed(.5f, .5f)};
const EntityType cartType{"minecart", EntityClassification::Misc, false, true, false, EntitySize::makeFixed(.98f, .7f)};
const EntityType boatType{"boat", EntityClassification::Misc, false, true, false, EntitySize::makeFixed(1.375f, .5625f)};
void drop(Entity& e, const ItemStack& stack) {
    if (!stack.empty() && WorldHooks::dropItem) WorldHooks::dropItem(stack, e.posX, e.posY + .25, e.posZ);
}
} // namespace
ItemFrameEntity::ItemFrameEntity(World* w) : Entity(frameType, w) { setNoGravity(true); }
void ItemFrameEntity::hang(BlockPos p, int facing) {
    face = facing;
    setLocationAndAngles(p.x + .5 - kFaceDx[face] * .46, p.y + .25, p.z + .5 - kFaceDz[face] * .46, 0, 0);
}
bool ItemFrameEntity::processInteract(InteractContext& ctx) {
    if (!held.empty()) {
        itemRotation = (itemRotation + 1) % 8;
        return true;
    }
    if (!ctx.held || ctx.held->empty()) return false;
    held = *ctx.held;
    held.count = 1;
    if (!ctx.creative && --ctx.held->count == 0) *ctx.held = {};
    return true;
}
bool ItemFrameEntity::attackEntityFrom(const DamageSource& src, float amount) {
    if (removed || amount <= 0) return false;
    if (!held.empty()) {
        drop(*this, held);
        held = {};
        itemRotation = 0;
    } else {
        if (!src.isCreativePlayer()) drop(*this, {findItem("item_frame"), 1});
        remove();
    }
    return true;
}

VehicleEntity::VehicleEntity(World* w, bool boat, ItemId item)
    : Entity(boat ? boatType : cartType, w), boat(boat), item(item) {}
bool VehicleEntity::attackEntityFrom(const DamageSource& src, float amount) {
    if (removed || amount <= 0) return false;
    if (!src.isCreativePlayer()) drop(*this, {item, 1});
    remove();
    return true;
}

// Follow the segment between the two connected edge midpoints in each rail cell.
void VehicleEntity::travelRail(BlockPos p, BlockId rail) {
    const std::string shape = propertyOf(rail, "shape");
    int a = FaceNorth, b = FaceSouth;
    const bool slope = shape.rfind("ascending_", 0) == 0;
    if (shape == "east_west" || shape == "ascending_east" || shape == "ascending_west") {
        a = FaceWest;
        b = FaceEast;
    } else if (shape == "north_east" || shape == "north_west" || shape == "south_east" || shape == "south_west") {
        a = shape[0] == 'n' ? FaceNorth : FaceSouth;
        b = shape.find("east") != std::string::npos ? FaceEast : FaceWest;
    }
    double ax = p.x + .5 + .5 * kFaceDx[a], az = p.z + .5 + .5 * kFaceDz[a];
    double dx = .5 * (kFaceDx[b] - kFaceDx[a]), dz = .5 * (kFaceDz[b] - kFaceDz[a]);
    const double length = std::hypot(dx, dz);
    dx /= length;
    dz /= length;
    const double along = (posX - ax) * dx + (posZ - az) * dz;
    auto velocity = getMotion();
    double speed = std::hypot(velocity.x, velocity.z);
    if (velocity.x * dx + velocity.z * dz < 0) speed = -speed;
    const double yaw = riderYaw * math::kDegToRad;
    speed += forward * .035 * (-std::sin(yaw) * dx + std::cos(yaw) * dz);
    bool risesForward = shape == "ascending_east" || shape == "ascending_south";
    if (slope) speed += risesForward ? -.008 : .008;
    if (stateDesc(rail).name == "powered_rail") {
        if (propertyOf(rail, "powered") == "true" && std::abs(speed) > .001)
            speed += std::copysign(.06, speed);
        else if (propertyOf(rail, "powered") != "true")
            speed *= .5;
    }
    speed = std::clamp(speed * .99, -.4, .4);
    const double next = along + speed;
    const double rise = slope ? std::clamp(risesForward ? next : 1 - next, 0., 1.) : 0.;
    setPosition(ax + next * dx, p.y + .0625 + rise, az + next * dz);
    setMotion(speed * dx, 0, speed * dz);
    if (std::abs(speed) > .001) rotationYaw = std::atan2(-speed * dx, speed * dz) * 57.29578;
    eject = stateDesc(rail).name == "activator_rail" && propertyOf(rail, "powered") == "true";
}

void VehicleEntity::tick() {
    Entity::tick();
    if (removed) return;
    BlockPos p{math::floorInt(posX), math::floorInt(posY), math::floorInt(posZ)};
    auto block = [&](int y) { return world->getBlock(p.x, y, p.z); };
    auto velocity = getMotion();
    eject = false;
    if (!boat) {
        if (!isA(blockInfo(block(p.y)), "AbstractRailBlock") && isA(blockInfo(block(p.y - 1)), "AbstractRailBlock")) --p.y;
        if (isA(blockInfo(block(p.y)), "AbstractRailBlock")) {
            travelRail(p, block(p.y));
            return;
        }
    }
    bool afloat = boat && fluidState(block(math::floorInt(posY - .09))).type == FluidType::Water;
    if (boat) {
        rotationYaw -= steer * 4;
        const double angle = rotationYaw * math::kDegToRad;
        velocity.x -= std::sin(angle) * forward * .04;
        velocity.z += std::cos(angle) * forward * .04;
    }
    velocity.y = afloat ? std::clamp((p.y + 1 - posY) * .12, -.08, .08) : std::max(-.8, velocity.y - .04);
    // Settle at the waterline when the hull is already above the water surface.
    if (afloat && fluidState(block(p.y)).type != FluidType::Water) velocity.y = (p.y - posY) * .25;
    const double drag = afloat ? .9 : onGround ? .5 : .98;
    setMotion(velocity.x * drag, velocity.y, velocity.z * drag);
    move(MoverType::Self, getMotion());
}
} // namespace mc::entity
