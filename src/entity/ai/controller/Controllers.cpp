#include "entity/ai/controller/Controllers.hpp"

#include <algorithm>
#include <cmath>

#include "entity/MobEntity.hpp"
#include "world/World.hpp"

namespace mc::entity::ai {

namespace {
constexpr float kDeg = 57.295776f;  // 180 / PI as a float, as in vanilla's (180F / (float)Math.PI)
float wrapDegrees(float v) {
    float f = std::fmod(v, 360.0f);
    if (f >= 180.0f) f -= 360.0f;
    if (f < -180.0f) f += 360.0f;
    return f;
}
float wrapSubtractDegrees(float a, float b) { return wrapDegrees(b - a); }
float approachDegrees(float a, float b, float maxDelta) {  // MathHelper.func_219800_b
    const float f1 = std::clamp(wrapSubtractDegrees(a, b), -maxDelta, maxDelta);
    return b - f1;
}
}  // namespace

// ---- LookController
void LookController::setLookPosition(const util::Vec3d& v) { setLookPosition(v.x, v.y, v.z); }

void LookController::setLookPositionWithEntity(Entity& e, float dy, float dp) {
    const double y = e.isLivingEntity() ? e.posY + double(e.getEyeHeight()) : (e.getBoundingBox().minY + e.getBoundingBox().maxY) / 2.0;
    setLookPosition(e.posX, y, e.posZ, dy, dp);
}

void LookController::setLookPosition(double x, double y, double z) {
    setLookPosition(x, y, z, float(mob_.func_213396_dB()), float(mob_.getVerticalFaceSpeed()));
}

void LookController::setLookPosition(double x, double y, double z, float dy, float dp) {
    posX_ = x; posY_ = y; posZ_ = z;
    deltaLookYaw_ = dy;
    deltaLookPitch_ = dp;
    isLooking_ = true;
}

void LookController::tick() {
    if (resetsPitch()) mob_.rotationPitch = 0.0f;
    if (isLooking_) {
        isLooking_ = false;
        mob_.rotationYawHead = approachAngle(mob_.rotationYawHead, targetYaw(), deltaLookYaw_);
        mob_.rotationPitch = approachAngle(mob_.rotationPitch, targetPitch(), deltaLookPitch_);
    } else {
        mob_.rotationYawHead = approachAngle(mob_.rotationYawHead, mob_.renderYawOffset, 10.0f);
    }
    if (mob_.getNavigator() && !mob_.getNavigator()->noPath())
        mob_.rotationYawHead = approachDegrees(mob_.rotationYawHead, mob_.renderYawOffset, float(mob_.getHorizontalFaceSpeed()));
}

float LookController::targetPitch() const {
    const double d0 = posX_ - mob_.posX, d1 = posY_ - (mob_.posY + double(mob_.getEyeHeight())), d2 = posZ_ - mob_.posZ;
    const double d3 = std::sqrt(d0 * d0 + d2 * d2);
    return float(-(std::atan2(d1, d3) * double(kDeg)));
}

float LookController::targetYaw() const {
    const double d0 = posX_ - mob_.posX, d1 = posZ_ - mob_.posZ;
    return float(std::atan2(d1, d0) * double(kDeg)) - 90.0f;
}

float LookController::approachAngle(float from, float to, float maxDelta) {
    return from + std::clamp(wrapSubtractDegrees(from, to), -maxDelta, maxDelta);
}

// ---- MovementController
void MovementController::setMoveTo(double x, double y, double z, double speed) {
    posX_ = x; posY_ = y; posZ_ = z; speed_ = speed;
    if (action_ != Action::Jumping) action_ = Action::MoveTo;
}

void MovementController::strafe(float forward, float strafe) {
    action_ = Action::Strafe;
    moveForward_ = forward;
    moveStrafe_ = strafe;
    speed_ = 0.25;
}

float MovementController::limitAngle(float source, float target, float maxChange) const {
    const float f = std::clamp(wrapDegrees(target - source), -maxChange, maxChange);
    float f1 = source + f;
    if (f1 < 0.0f) f1 += 360.0f; else if (f1 > 360.0f) f1 -= 360.0f;
    return f1;
}

void MovementController::tick() {
    const float speedAttr = float(mob_.getAttribute(attr::MOVEMENT_SPEED)->value());
    if (action_ == Action::Strafe) {
        float f1 = float(speed_) * speedAttr;
        float f2 = moveForward_, f3 = moveStrafe_;
        float f4 = std::sqrt(f2 * f2 + f3 * f3);
        if (f4 < 1.0f) f4 = 1.0f;
        f4 = f1 / f4;
        f2 *= f4; f3 *= f4;
        const float f5 = std::sin(mob_.rotationYaw * 0.017453292f), f6 = std::cos(mob_.rotationYaw * 0.017453292f);
        const float f7 = f2 * f6 - f3 * f5, f8 = f3 * f6 + f2 * f5;
        pathfinding::PathNavigator* nav = mob_.getNavigator();
        if (nav && nav->getNodeProcessor()) {  // do not strafe off into a node the mob cannot walk on
            const int bx = int(std::floor(mob_.posX + double(f7))), by = int(std::floor(mob_.posY)), bz = int(std::floor(mob_.posZ + double(f8)));
            if (nav->getNodeProcessor()->nodeTypeAtIn(*mob_.world, bx, by, bz) != pathfinding::PathNodeType::Walkable) {
                moveForward_ = 1.0f;
                moveStrafe_ = 0.0f;
                f1 = speedAttr;
            }
        }
        mob_.setAIMoveSpeed(f1);
        mob_.setMoveForward(moveForward_);
        mob_.setMoveStrafing(moveStrafe_);
        action_ = Action::Wait;
    } else if (action_ == Action::MoveTo) {
        action_ = Action::Wait;
        const double d0 = posX_ - mob_.posX, d1 = posZ_ - mob_.posZ, d2 = posY_ - mob_.posY;
        if (d0 * d0 + d2 * d2 + d1 * d1 < double(2.5000003E-7f)) {
            mob_.setMoveForward(0.0f);
            return;
        }
        const float f9 = float(std::atan2(d1, d0) * double(kDeg)) - 90.0f;
        mob_.rotationYaw = limitAngle(mob_.rotationYaw, f9, 90.0f);
        mob_.setAIMoveSpeed(float(speed_ * double(speedAttr)));
        // jump when the target is above step height, or when standing in a block whose collision box tops out below the target
        const int bx = int(std::floor(mob_.posX)), by = int(std::floor(mob_.posY)), bz = int(std::floor(mob_.posZ));
        const BlockInfo& here = blockInfo(mob_.world->getBlock(bx, by, bz));
        const bool solidHere = here.collidable && !isA(here, "DoorBlock") && !isA(here, "FenceBlock");
        if ((d2 > double(mob_.stepHeight) && d0 * d0 + d1 * d1 < double(std::max(1.0f, mob_.getWidth()))) || (solidHere && mob_.posY < double(by) + 1.0)) {
            mob_.getJumpController().setJumping();
            action_ = Action::Jumping;
        }
    } else if (action_ == Action::Jumping) {
        mob_.setAIMoveSpeed(float(speed_ * double(speedAttr)));
        if (mob_.onGround) action_ = Action::Wait;
    } else {
        mob_.setMoveForward(0.0f);
    }
}

// ---- JumpController
void JumpController::tick() {
    mob_.isJumping = isJumping_;
    isJumping_ = false;
}

// ---- BodyController
void BodyController::updateRenderAngles() {
    const double d0 = mob_.posX - mob_.prevPosX, d1 = mob_.posZ - mob_.prevPosZ;
    const float speed = float(mob_.getHorizontalFaceSpeed());
    if (d0 * d0 + d1 * d1 > double(2.5000003E-7f)) {  // moving: body follows the yaw, head follows the body
        mob_.renderYawOffset = mob_.rotationYaw;
        mob_.rotationYawHead = approachDegrees(mob_.rotationYawHead, mob_.renderYawOffset, speed);
        prevRenderYawHead_ = mob_.rotationYawHead;
        rotationTickCounter_ = 0;
    } else {  // standing: the body turns after the head, slowly after 10 ticks
        if (std::fabs(mob_.rotationYawHead - prevRenderYawHead_) > 15.0f) {
            rotationTickCounter_ = 0;
            prevRenderYawHead_ = mob_.rotationYawHead;
            mob_.renderYawOffset = approachDegrees(mob_.renderYawOffset, mob_.rotationYawHead, speed);
        } else {
            ++rotationTickCounter_;
            if (rotationTickCounter_ > 10) {
                const float f = std::clamp(float(rotationTickCounter_ - 10) / 10.0f, 0.0f, 1.0f);
                mob_.renderYawOffset = approachDegrees(mob_.renderYawOffset, mob_.rotationYawHead, speed * (1.0f - f));
            }
        }
    }
}

}  // namespace mc::entity::ai
