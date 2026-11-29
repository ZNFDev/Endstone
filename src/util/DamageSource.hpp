// net.minecraft.util.DamageSource (+ EntityDamageSource, IndirectEntityDamageSource). Death messages are translation keys only.
#pragma once

#include <memory>
#include <string>

#include "util/math/Vec3d.hpp"

namespace mc::entity { class Entity; }

namespace mc::util {

class DamageSource {
public:
    explicit DamageSource(std::string type) : damageType(std::move(type)) {}
    virtual ~DamageSource() = default;

    DamageSource& setProjectile() { projectile_ = true; return *this; }
    DamageSource& setExplosion() { explosion_ = true; return *this; }
    DamageSource& setDamageBypassesArmor() { unblockable_ = true; hungerDamage_ = 0.0f; return *this; }
    DamageSource& setDamageAllowedInCreativeMode() { allowedInCreative_ = true; return *this; }
    DamageSource& setDamageIsAbsolute() { absolute_ = true; hungerDamage_ = 0.0f; return *this; }
    DamageSource& setFireDamage() { fire_ = true; return *this; }
    DamageSource& setDifficultyScaledFlag() { difficultyScaled_ = true; return *this; }
    DamageSource& setMagicDamage() { magic_ = true; return *this; }

    bool isProjectile() const { return projectile_; }
    bool isExplosion() const { return explosion_; }
    bool isUnblockable() const { return unblockable_; }
    float getHungerDamage() const { return hungerDamage_; }
    bool canHarmInCreative() const { return allowedInCreative_; }
    bool isDamageAbsolute() const { return absolute_; }
    bool isFireDamage() const { return fire_; }
    bool isMagicDamage() const { return magic_; }
    virtual bool isDifficultyScaled() const { return difficultyScaled_; }
    virtual entity::Entity* getImmediateSource() const { return getTrueSource(); }
    virtual entity::Entity* getTrueSource() const { return nullptr; }
    virtual bool getIsThornsDamage() const { return false; }
    bool isCreativePlayer() const;  // the true source is a player in creative mode
    virtual bool hasDamageLocation() const { return false; }
    virtual Vec3d getDamageLocation() const { return {}; }
    std::string deathMessageKey() const { return "death.attack." + damageType; }

    const std::string damageType;

    static const DamageSource IN_FIRE, LIGHTNING_BOLT, ON_FIRE, LAVA, HOT_FLOOR, IN_WALL, CRAMMING, DROWN, STARVE, CACTUS, FALL, FLY_INTO_WALL,
        OUT_OF_WORLD, GENERIC, MAGIC, WITHER, ANVIL, FALLING_BLOCK, DRAGON_BREATH, FIREWORKS, DRYOUT, SWEET_BERRY_BUSH;

    // factories (owning, since sources are short lived)
    static std::unique_ptr<DamageSource> causeMobDamage(entity::Entity* mob);
    static std::unique_ptr<DamageSource> causePlayerDamage(entity::Entity* player);
    static std::unique_ptr<DamageSource> causeIndirectDamage(entity::Entity* source, entity::Entity* indirect);
    static std::unique_ptr<DamageSource> causeArrowDamage(entity::Entity* arrow, entity::Entity* shooter);
    static std::unique_ptr<DamageSource> causeThrownDamage(entity::Entity* source, entity::Entity* indirect);
    static std::unique_ptr<DamageSource> causeTridentDamage(entity::Entity* trident, entity::Entity* shooter);
    static std::unique_ptr<DamageSource> causeFireballDamage(entity::Entity* fireball, entity::Entity* shooter);
    static std::unique_ptr<DamageSource> causeIndirectMagicDamage(entity::Entity* source, entity::Entity* indirect);
    static std::unique_ptr<DamageSource> causeThornsDamage(entity::Entity* source);
    static std::unique_ptr<DamageSource> causeExplosionDamage(entity::Entity* placedBy);  // nullptr: plain "explosion"

private:
    bool unblockable_ = false, allowedInCreative_ = false, absolute_ = false, fire_ = false, projectile_ = false, difficultyScaled_ = false, magic_ = false,
         explosion_ = false;
    float hungerDamage_ = 0.1f;
};

class EntityDamageSource : public DamageSource {
public:
    EntityDamageSource(std::string type, entity::Entity* e) : DamageSource(std::move(type)), source_(e) {}
    EntityDamageSource& setIsThornsDamage() { thorns_ = true; return *this; }
    bool getIsThornsDamage() const override { return thorns_; }
    entity::Entity* getTrueSource() const override { return source_; }
    bool isDifficultyScaled() const override;  // a non-player living entity attacks
    bool hasDamageLocation() const override { return source_ != nullptr; }
    Vec3d getDamageLocation() const override;

protected:
    entity::Entity* source_;
    bool thorns_ = false;
};

class IndirectEntityDamageSource : public EntityDamageSource {
public:
    IndirectEntityDamageSource(std::string type, entity::Entity* direct, entity::Entity* indirect) : EntityDamageSource(std::move(type), direct), indirect_(indirect) {}
    entity::Entity* getImmediateSource() const override { return source_; }
    entity::Entity* getTrueSource() const override { return indirect_; }

private:
    entity::Entity* indirect_;
};

}  // namespace mc::util
