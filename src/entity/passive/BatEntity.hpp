// net.minecraft.entity.passive.BatEntity (+ AmbientEntity): hangs from ceilings until a player comes within 4 blocks, flutters between random
// targets otherwise. Not yet: the Halloween spawn bonus and sounds.
#pragma once

#include "entity/MobEntity.hpp"
#include "entity/EntityQuery.hpp"
#include "world/World.hpp"

namespace mc::entity {

class BatEntity : public MobEntity {
public:
    BatEntity(const EntityType& t, World* w) : MobEntity(t, w), hanging_(true) {
        predicate_.setDistance(4.0).allowFriendlyFire();
    }
    static const EntityType& batType() {
        static EntityType t = [] { EntityType e; e.name = "bat"; e.classification = EntityClassification::Ambient; e.size = EntitySize::flexible(0.5f, 0.9f); return e; }();
        return t;
    }
    explicit BatEntity(World* w) : BatEntity(batType(), w) {}
    bool getIsBatHanging() const { return hanging_; }
    void setIsBatHanging(bool h) { hanging_ = h; }
    bool canTriggerWalking() const override { return false; }
    void fall(float, float) override {}
    void updateFallState(double, bool, BlockId) override {}
    void tick() override {
        MobEntity::tick();
        if (hanging_) {
            setMotion(Vec3d::ZERO);
            posY = std::floor(posY) + 1.0 - double(getHeight());
        } else {
            setMotion(getMotion().mul(1.0, 0.6, 1.0));
        }
    }
    bool attackEntityFrom(const DamageSource& s, float a) override {
        if (isInvulnerableTo(s)) return false;
        if (hanging_) hanging_ = false;
        return MobEntity::attackEntityFrom(s, a);
    }

protected:
    static bool normalCube(const World& w, int x, int y, int z) { const BlockInfo& b = blockInfo(w.getBlock(x, y, z)); return b.opaque && b.collidable; }
    void updateAITasks() override {
        const int bx = int(std::floor(posX)), by = int(std::floor(posY)), bz = int(std::floor(posZ));
        if (hanging_) {
            if (normalCube(*world, bx, by + 1, bz)) {
                if (rand_.nextInt(200) == 0) rotationYawHead = float(rand_.nextInt(360));
                if (closestPlayer(predicate_, this, posX, posY, posZ)) hanging_ = false;
            } else {
                hanging_ = false;
            }
        } else {
            if (hasTarget_ && (!isAir(world->getBlock(target_.x, target_.y, target_.z)) || target_.y < 1)) hasTarget_ = false;
            const double dx0 = target_.x + 0.5 - posX, dy0 = target_.y - posY, dz0 = target_.z + 0.5 - posZ;
            if (!hasTarget_ || rand_.nextInt(30) == 0 || dx0 * dx0 + dy0 * dy0 + dz0 * dz0 < 4.0) {
                target_ = {int(std::floor(posX + double(rand_.nextInt(7)) - double(rand_.nextInt(7)))), int(std::floor(posY + double(rand_.nextInt(6)) - 2.0)),
                           int(std::floor(posZ + double(rand_.nextInt(7)) - double(rand_.nextInt(7))))};
                hasTarget_ = true;
            }
            const double d0 = double(target_.x) + 0.5 - posX, d1 = double(target_.y) + 0.1 - posY, d2 = double(target_.z) + 0.5 - posZ;
            auto sgn = [](double v) { return v > 0.0 ? 1.0 : (v < 0.0 ? -1.0 : 0.0); };
            const Vec3d v = getMotion();
            const Vec3d v1 = v.add((sgn(d0) * 0.5 - v.x) * double(0.1f), (sgn(d1) * double(0.7f) - v.y) * double(0.1f), (sgn(d2) * 0.5 - v.z) * double(0.1f));
            setMotion(v1);
            const float f = float(std::atan2(v1.z, v1.x) * double(180.0f / 3.14159265f)) - 90.0f;
            float f1 = std::fmod(f - rotationYaw, 360.0f);
            if (f1 >= 180.0f) f1 -= 360.0f;
            if (f1 < -180.0f) f1 += 360.0f;
            moveForward = 0.5f;
            rotationYaw += f1;
            if (rand_.nextInt(100) == 0 && normalCube(*world, bx, by + 1, bz)) hanging_ = true;
        }
    }
    void registerAttributes() override {
        MobEntity::registerAttributes();
        getAttribute(attr::MAX_HEALTH)->setBaseValue(6.0);
    }
    bool canDespawn(double) const override { return true; }

private:
    bool hanging_;
    BlockPos target_{};
    bool hasTarget_ = false;
    EntityPredicate predicate_;
};

}  // namespace mc::entity
