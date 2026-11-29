// Port of net.minecraft.entity.ai.attributes (Attribute, RangedAttribute, AttributeModifier, ModifiableAttributeInstance,
// AbstractAttributeMap / AttributeMap) and SharedMonsterAttributes. NBT (de)serialisation is left for when the NBT layer lands.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace mc::entity {

struct UUID {
    uint64_t hi = 0, lo = 0;
    bool operator<(const UUID& o) const { return hi != o.hi ? hi < o.hi : lo < o.lo; }
    bool operator==(const UUID& o) const { return hi == o.hi && lo == o.lo; }
    static UUID random();  // MathHelper.getRandomUUID
};

class AttributeModifier {
public:
    enum class Operation { Addition = 0, MultiplyBase = 1, MultiplyTotal = 2 };
    static Operation operationById(int id);  // throws std::invalid_argument for an unknown id

    AttributeModifier(std::string name, double amount, Operation op) : AttributeModifier(UUID::random(), std::move(name), amount, op) {}
    AttributeModifier(UUID id, std::string name, double amount, Operation op) : id_(id), name_(std::move(name)), amount_(amount), op_(op) {}
    const UUID& id() const { return id_; }
    const std::string& name() const { return name_; }
    Operation operation() const { return op_; }
    double amount() const { return amount_; }
    bool isSaved() const { return saved_; }
    AttributeModifier& setSaved(bool s) { saved_ = s; return *this; }

private:
    UUID id_;
    std::string name_;
    double amount_;
    Operation op_;
    bool saved_ = true;
};
using ModifierPtr = std::shared_ptr<AttributeModifier>;

// IAttribute + Attribute + RangedAttribute in one type (the interface only ever had RangedAttribute implementations).
class Attribute {
public:
    Attribute(const Attribute* parent, std::string name, double def, double min, double max);
    const std::string& name() const { return name_; }
    double defaultValue() const { return default_; }
    bool shouldWatch() const { return watch_; }
    Attribute& setShouldWatch(bool w) { watch_ = w; return *this; }
    const Attribute* parent() const { return parent_; }
    const std::string& description() const { return description_; }
    Attribute& setDescription(std::string d) { description_ = std::move(d); return *this; }
    double clampValue(double v) const { return v < min_ ? min_ : (v > max_ ? max_ : v); }

private:
    const Attribute* parent_;
    std::string name_, description_;
    double default_, min_, max_;
    bool watch_ = false;
};

class AttributeMap;

class AttributeInstance {
public:
    AttributeInstance(AttributeMap& map, const Attribute& attr) : map_(map), attr_(attr), base_(attr.defaultValue()) {}
    const Attribute& attribute() const { return attr_; }
    double baseValue() const { return base_; }
    void setBaseValue(double v);
    std::vector<ModifierPtr> modifiers() const;
    std::vector<ModifierPtr> modifiers(AttributeModifier::Operation op) const;
    ModifierPtr modifier(const UUID& id) const;
    bool hasModifier(const AttributeModifier& m) const { return byUuid_.count(m.id()) != 0; }
    void applyModifier(ModifierPtr m);  // throws std::invalid_argument when already applied
    void removeModifier(const AttributeModifier& m);
    void removeModifier(const UUID& id);
    void removeAllModifiers();
    double value();
    void flagForUpdate();

private:
    double computeValue() const;
    std::vector<ModifierPtr> withParents(AttributeModifier::Operation op) const;
    AttributeMap& map_;
    const Attribute& attr_;
    std::map<UUID, ModifierPtr> byUuid_;
    double base_;
    double cached_ = 0;
    bool needsUpdate_ = true;
};

class AttributeMap {
public:
    AttributeInstance* instance(const Attribute& a);
    AttributeInstance* instanceByName(const std::string& name);
    AttributeInstance& registerAttribute(const Attribute& a);  // throws std::invalid_argument when registered twice
    std::vector<AttributeInstance*> all();
    void onAttributeModified(AttributeInstance& inst);
    const std::set<AttributeInstance*>& dirtyInstances() const { return dirty_; }
    std::vector<AttributeInstance*> watchedAttributes();

private:
    std::map<const Attribute*, std::unique_ptr<AttributeInstance>> instances_;
    std::map<std::string, AttributeInstance*> byName_;      // generic.maxHealth
    std::map<std::string, AttributeInstance*> byDescription_;  // "Max Health"
    std::multimap<const Attribute*, const Attribute*> descendants_;
    std::set<AttributeInstance*> dirty_;
};

// SharedMonsterAttributes
namespace attr {
extern const Attribute MAX_HEALTH, FOLLOW_RANGE, KNOCKBACK_RESISTANCE, MOVEMENT_SPEED, FLYING_SPEED, ATTACK_DAMAGE, ATTACK_KNOCKBACK,
    ATTACK_SPEED, ARMOR, ARMOR_TOUGHNESS, LUCK;
}

}  // namespace mc::entity
