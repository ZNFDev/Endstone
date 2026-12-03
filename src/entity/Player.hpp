#pragma once
#include <vector>

namespace mc {
class World;
}

namespace mc::entity {

struct Aabb {
    double minX, minY, minZ, maxX, maxY, maxZ;
    Aabb offset(double x, double y, double z) const { return {minX + x, minY + y, minZ + z, maxX + x, maxY + y, maxZ + z}; }
    Aabb expand(double x, double y, double z) const {
        return {x < 0 ? minX + x : minX, y < 0 ? minY + y : minY, z < 0 ? minZ + z : minZ,
                x > 0 ? maxX + x : maxX, y > 0 ? maxY + y : maxY, z > 0 ? maxZ + z : maxZ};
    }
    bool intersects(const Aabb& o) const {
        return minX < o.maxX && maxX > o.minX && minY < o.maxY && maxY > o.minY && minZ < o.maxZ && maxZ > o.minZ;
    }
};

// Input sampled once per game tick (20 Hz), like MovementInput in vanilla.
struct PlayerInput {
    float forward = 0, strafe = 0;  // +1 forward, +1 left
    bool jump = false, sneak = false, sprintKey = false;
};

// Movement physics ported from LivingEntity.travel / Entity.move (1.14), creative-mode flavour.
class Player {
public:
    float speedScale = 1.0f;  // movement speed attribute / 0.1: potion effects reach the player through PlayerProxy
public:
    void tick(const World& world, const PlayerInput& input);

    Aabb boundingBox() const;
    double eyeHeight() const { return sneaking ? 1.27 : 1.62; }
    void toggleFlying() { flying = !flying; }
    void teleport(double nx, double ny, double nz);

    double x = 0, y = 80, z = 0;
    double prevX = 0, prevY = 80, prevZ = 0;
    double vx = 0, vy = 0, vz = 0;
    float yaw = 0, pitch = 0;   // degrees; yaw 0 faces +Z (south), like Minecraft
    bool onGround = false, flying = false, sprinting = false, sneaking = false;
    bool hasElytra = false, gliding = false;
    bool inWater = false, collidedHorizontally = false;

    static constexpr double kWidth = 0.6, kHeight = 1.8, kStepHeight = 0.6;

private:
    void travel(const World& world, float strafe, float forward);
    void moveRelative(float friction, float strafe, float forward);
    void move(const World& world, double dx, double dy, double dz);
    std::vector<Aabb> colliders(const World& world, const Aabb& area) const;
    void collide(const World& world, double mx, double my, double mz, double out[3]) const;
    void collideAxes(const std::vector<Aabb>& boxes, Aabb bb, double mx, double my, double mz, double out[3]) const;
    bool inLiquid(const World& world, const Aabb& bb) const;

    int jumpTicks_ = 0;
    float jumpMovementFactor_ = 0.02f;
};

}  // namespace mc::entity
