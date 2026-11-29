// net.minecraft.entity.ai.controller: LookController, MovementController, JumpController, BodyController
#pragma once

#include "util/math/Vec3d.hpp"

namespace mc::entity {
class Entity;
class MobEntity;
}

namespace mc::entity::ai {

class LookController {
public:
    explicit LookController(MobEntity& mob) : mob_(mob) {}
    virtual ~LookController() = default;
    void setLookPosition(const util::Vec3d& v);
    void setLookPositionWithEntity(Entity& e, float deltaYaw, float deltaPitch);
    void setLookPosition(double x, double y, double z);
    void setLookPosition(double x, double y, double z, float deltaYaw, float deltaPitch);
    virtual void tick();
    bool getIsLooking() const { return isLooking_; }
    double getLookPosX() const { return posX_; }
    double getLookPosY() const { return posY_; }
    double getLookPosZ() const { return posZ_; }

protected:
    virtual bool resetsPitch() const { return true; }  // func_220680_b
    virtual float targetPitch() const;                 // func_220677_g
    virtual float targetYaw() const;                   // func_220678_h
    static float approachAngle(float from, float to, float maxDelta);  // func_220675_a
    MobEntity& mob_;
    float deltaLookYaw_ = 0, deltaLookPitch_ = 0;
    bool isLooking_ = false;
    double posX_ = 0, posY_ = 0, posZ_ = 0;
};

class MovementController {
public:
    enum class Action { Wait, MoveTo, Strafe, Jumping };
    explicit MovementController(MobEntity& mob) : mob_(mob) {}
    virtual ~MovementController() = default;
    bool isUpdating() const { return action_ == Action::MoveTo; }
    double getSpeed() const { return speed_; }
    virtual void setMoveTo(double x, double y, double z, double speed);
    void strafe(float forward, float strafe);
    virtual void tick();
    Action getAction() const { return action_; }
    double getX() const { return posX_; }
    double getY() const { return posY_; }
    double getZ() const { return posZ_; }

protected:
    float limitAngle(float source, float target, float maxChange) const;
    MobEntity& mob_;
    double posX_ = 0, posY_ = 0, posZ_ = 0, speed_ = 0;
    float moveForward_ = 0, moveStrafe_ = 0;
    Action action_ = Action::Wait;
};

class JumpController {
public:
    explicit JumpController(MobEntity& mob) : mob_(mob) {}
    virtual ~JumpController() = default;
    void setJumping() { isJumping_ = true; }
    virtual void tick();

protected:
    MobEntity& mob_;
    bool isJumping_ = false;
};

class BodyController {
public:
    explicit BodyController(MobEntity& mob) : mob_(mob) {}
    void updateRenderAngles();

private:
    MobEntity& mob_;
    int rotationTickCounter_ = 0;
    float prevRenderYawHead_ = 0;
};

}  // namespace mc::entity::ai
