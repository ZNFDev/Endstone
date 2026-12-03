#include "entity/Player.hpp"

#include <algorithm>
#include <cmath>

#include "core/MathHelper.hpp"
#include "world/World.hpp"

namespace mc::entity {

namespace {
constexpr double kGravity = 0.08;
constexpr double kEps = 1e-7;
}  // namespace

Aabb Player::boundingBox() const {
    const double h = sneaking ? 1.5 : kHeight;
    return {x - kWidth / 2, y, z - kWidth / 2, x + kWidth / 2, y + h, z + kWidth / 2};
}

void Player::teleport(double nx, double ny, double nz) {
    gliding = false;
    x = prevX = nx; y = prevY = ny; z = prevZ = nz;
    vx = vy = vz = 0;
}

// ----------------------------------------------------------------------------- collision
std::vector<Aabb> Player::colliders(const World& world, const Aabb& area) const {
    std::vector<Aabb> out;
    for (int bx = math::floorInt(area.minX); bx <= math::floorInt(area.maxX); ++bx)
        for (int by = math::floorInt(area.minY); by <= math::floorInt(area.maxY); ++by)
            for (int bz = math::floorInt(area.minZ); bz <= math::floorInt(area.maxZ); ++bz)
                if (blockInfo(world.getBlock(bx, by, bz)).collidable)
                    out.push_back({double(bx), double(by), double(bz), bx + 1.0, by + 1.0, bz + 1.0});
    return out;
}

bool Player::inLiquid(const World& world, const Aabb& bb) const {
    for (int bx = math::floorInt(bb.minX + 0.001); bx <= math::floorInt(bb.maxX - 0.001); ++bx)
        for (int by = math::floorInt(bb.minY + 0.001); by <= math::floorInt(bb.maxY - 0.001); ++by)
            for (int bz = math::floorInt(bb.minZ + 0.001); bz <= math::floorInt(bb.maxZ - 0.001); ++bz)
                if (world.getBlock(bx, by, bz) == BlockId::Water) return true;
    return false;
}

void Player::collideAxes(const std::vector<Aabb>& boxes, Aabb bb, double mx, double my, double mz,
                         double out[3]) const {
    auto clipY = [&](const Aabb& b, double m) {
        for (const Aabb& o : boxes) {
            if (b.maxX <= o.minX || b.minX >= o.maxX || b.maxZ <= o.minZ || b.minZ >= o.maxZ) continue;
            if (m > 0 && b.maxY <= o.minY + kEps) m = std::min(m, o.minY - b.maxY);
            else if (m < 0 && b.minY >= o.maxY - kEps) m = std::max(m, o.maxY - b.minY);
        }
        return m;
    };
    auto clipX = [&](const Aabb& b, double m) {
        for (const Aabb& o : boxes) {
            if (b.maxY <= o.minY || b.minY >= o.maxY || b.maxZ <= o.minZ || b.minZ >= o.maxZ) continue;
            if (m > 0 && b.maxX <= o.minX + kEps) m = std::min(m, o.minX - b.maxX);
            else if (m < 0 && b.minX >= o.maxX - kEps) m = std::max(m, o.maxX - b.minX);
        }
        return m;
    };
    auto clipZ = [&](const Aabb& b, double m) {
        for (const Aabb& o : boxes) {
            if (b.maxX <= o.minX || b.minX >= o.maxX || b.maxY <= o.minY || b.minY >= o.maxY) continue;
            if (m > 0 && b.maxZ <= o.minZ + kEps) m = std::min(m, o.minZ - b.maxZ);
            else if (m < 0 && b.minZ >= o.maxZ - kEps) m = std::max(m, o.maxZ - b.minZ);
        }
        return m;
    };
    double dx = mx, dy = my, dz = mz;
    dy = clipY(bb, dy);
    bb = bb.offset(0, dy, 0);
    if (std::fabs(mx) < std::fabs(mz)) {
        dz = clipZ(bb, dz); bb = bb.offset(0, 0, dz);
        dx = clipX(bb, dx);
    } else {
        dx = clipX(bb, dx); bb = bb.offset(dx, 0, 0);
        dz = clipZ(bb, dz);
    }
    out[0] = dx; out[1] = dy; out[2] = dz;
}

// Entity.func_213306_e: collision with automatic step-up.
void Player::collide(const World& world, double mx, double my, double mz, double out[3]) const {
    const Aabb bb = boundingBox();
    const auto boxes = colliders(world, bb.expand(mx, my, mz).expand(0, kStepHeight, 0).expand(0, -kStepHeight, 0));
    double v[3];
    collideAxes(boxes, bb, mx, my, mz, v);

    const bool hitX = mx != v[0], hitY = my != v[1], hitZ = mz != v[2];
    const bool groundedForStep = onGround || (hitY && my < 0.0);
    if (groundedForStep && (hitX || hitZ)) {
        double up[3];
        collideAxes(boxes, bb, mx, kStepHeight, mz, up);
        double lift[3];
        collideAxes(boxes, bb.expand(mx, 0, mz), 0, kStepHeight, 0, lift);
        if (lift[1] < kStepHeight) {
            double over[3];
            collideAxes(boxes, bb.offset(lift[0], lift[1], lift[2]), mx, 0, mz, over);
            over[0] += lift[0]; over[1] += lift[1]; over[2] += lift[2];
            if (over[0] * over[0] + over[2] * over[2] > up[0] * up[0] + up[2] * up[2])
                std::copy(over, over + 3, up);
        }
        if (up[0] * up[0] + up[2] * up[2] > v[0] * v[0] + v[2] * v[2]) {
            double down[3];
            collideAxes(boxes, bb.offset(up[0], up[1], up[2]), 0, -up[1] + my, 0, down);
            out[0] = up[0] + down[0]; out[1] = up[1] + down[1]; out[2] = up[2] + down[2];
            return;
        }
    }
    std::copy(v, v + 3, out);
}

void Player::move(const World& world, double dx, double dy, double dz) {
    if (sneaking && onGround && dy <= 0.0) {  // Entity.maybeBackOffFromEdge
        const Aabb bb = boundingBox();
        auto supported = [&](double ox, double oz) { return !colliders(world, bb.offset(ox, -kStepHeight, oz)).empty(); };
        while (dx != 0.0 && !supported(dx, 0)) dx = std::fabs(dx) < 0.05 ? 0.0 : dx - std::copysign(0.05, dx);
        while (dz != 0.0 && !supported(0, dz)) dz = std::fabs(dz) < 0.05 ? 0.0 : dz - std::copysign(0.05, dz);
        while (dx != 0.0 && dz != 0.0 && !supported(dx, dz)) {
            dx = std::fabs(dx) < 0.05 ? 0.0 : dx - std::copysign(0.05, dx);
            dz = std::fabs(dz) < 0.05 ? 0.0 : dz - std::copysign(0.05, dz);
        }
    }
    double adj[3];
    collide(world, dx, dy, dz, adj);
    collidedHorizontally = dx != adj[0] || dz != adj[2];
    const bool collidedVertically = dy != adj[1];
    onGround = collidedVertically && dy < 0.0;
    x += adj[0]; y += adj[1]; z += adj[2];
    if (dx != adj[0]) vx = 0.0;
    if (dz != adj[2]) vz = 0.0;
    if (collidedVertically) vy = 0.0;
}

// ----------------------------------------------------------------------------- travel
void Player::moveRelative(float friction, float strafe, float forward) {
    double d = static_cast<double>(strafe) * strafe + static_cast<double>(forward) * forward;
    if (d < 1.0E-7) return;
    d = std::sqrt(d);
    if (d < 1.0) d = 1.0;
    d = friction / d;
    const float s = strafe * static_cast<float>(d), f = forward * static_cast<float>(d);
    const float sinY = std::sin(yaw * math::kDegToRad), cosY = std::cos(yaw * math::kDegToRad);
    vx += s * cosY - f * sinY;
    vz += f * cosY + s * sinY;
}

void Player::travel(const World& world, float strafe, float forward) {
    inWater = !flying && inLiquid(world, boundingBox());
    if (inWater) {
        gliding = false;
        moveRelative(0.02f, strafe, forward);
        move(world, vx, vy, vz);
        const double f = sprinting ? 0.9 : 0.8;
        vx *= f; vy *= 0.8; vz *= f;
        vy -= 0.02;
        if (collidedHorizontally) {
            const Aabb probe = boundingBox().offset(vx, vy + 0.6, vz);
            if (colliders(world, probe).empty() && !inLiquid(world, probe)) vy = 0.3;
        }
        return;
    }

    if (gliding) {
        const double heading = yaw * math::kDegToRad, tilt = pitch * math::kDegToRad;
        const double dx = -std::sin(heading), dz = std::cos(heading);
        const double horizontal = std::hypot(vx, vz), lift = std::cos(tilt) * std::cos(tilt);
        vy += -0.08 + 0.06 * lift;
        if (vy < 0) {
            const double forwardLift = -vy * 0.1 * lift;
            vy += forwardLift; vx += dx * forwardLift; vz += dz * forwardLift;
        }
        if (tilt < 0) {
            const double climb = horizontal * -std::sin(tilt) * 0.04;
            vy += climb * 3.2; vx -= dx * climb; vz -= dz * climb;
        }
        vx = (vx + (dx * horizontal - vx) * 0.1) * 0.99;
        vz = (vz + (dz * horizontal - vz) * 0.1) * 0.99;
        vy *= 0.98;
        move(world, vx, vy, vz);
        return;
    }
    float slipperiness = 0.6f;
    if (onGround && world.getBlock(math::floorInt(x), math::floorInt(boundingBox().minY - 1.0), math::floorInt(z)) == BlockId::Ice)
        slipperiness = 0.98f;
    const float drag = onGround ? slipperiness * 0.91f : 0.91f;
    const float speed = 0.1f * speedScale * (sprinting ? 1.3f : 1.0f);
    const float friction = onGround ? speed * (0.21600002f / (slipperiness * slipperiness * slipperiness)) : jumpMovementFactor_;

    moveRelative(friction, strafe, forward);
    move(world, vx, vy, vz);
    vy -= kGravity;
    vx *= drag; vy *= 0.98; vz *= drag;
}

// ----------------------------------------------------------------------------- tick
void Player::tick(const World& world, const PlayerInput& in) {
    prevX = x; prevY = y; prevZ = z;
    if (!world.getChunk(math::floorInt(x) >> 4, math::floorInt(z) >> 4)) return;  // wait for terrain

    gliding = hasElytra && !onGround && !flying && !inWater && (gliding || (in.jump && vy < 0));
    sneaking = in.sneak;
    float forward = in.forward, strafe = in.strafe;
    if (sneaking) { forward *= 0.3f; strafe *= 0.3f; }
    forward *= 0.98f; strafe *= 0.98f;

    if (!sprinting && in.sprintKey && in.forward >= 0.8f && !sneaking) sprinting = true;
    if (sprinting && (in.forward < 0.8f || collidedHorizontally || sneaking)) sprinting = false;

    if (jumpTicks_ > 0) --jumpTicks_;
    constexpr double kFlySpeed = 0.05;
    if (flying) {
        if (in.sneak) vy -= kFlySpeed * 3.0;
        if (in.jump) vy += kFlySpeed * 3.0;
    } else if (in.jump) {
        if (inWater) {
            vy += 0.04;
        } else if (onGround && jumpTicks_ == 0) {
            vy = 0.42;
            if (sprinting) {
                const float r = yaw * math::kDegToRad;
                vx -= std::sin(r) * 0.2f;
                vz += std::cos(r) * 0.2f;
            }
            jumpTicks_ = 10;
        }
    } else {
        jumpTicks_ = 0;
    }

    if (flying) {
        const double y0 = vy;
        jumpMovementFactor_ = static_cast<float>(kFlySpeed) * (sprinting ? 2.0f : 1.0f);
        travel(world, strafe, forward);
        vy = y0 * 0.6;
        jumpMovementFactor_ = 0.02f;
        if (onGround) flying = false;  // landing ends creative flight
    } else {
        jumpMovementFactor_ = sprinting ? 0.026f : 0.02f;
        travel(world, strafe, forward);
    }

    if (y < -32.0) teleport(x, 300.0, z);  // fell out of the world
}

}  // namespace mc::entity
