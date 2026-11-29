#include "entity/ai/attributes/Attributes.hpp"

#include <random>
#include <stdexcept>

namespace mc::entity {

UUID UUID::random() {
    static std::mt19937_64 rng{std::random_device{}()};
    UUID u{rng(), rng()};
    u.hi = (u.hi & ~0xF000ULL) | 0x4000ULL;                       // version 4
    u.lo = (u.lo & 0x3FFFFFFFFFFFFFFFULL) | 0x8000000000000000ULL;  // IETF variant
    return u;
}

AttributeModifier::Operation AttributeModifier::operationById(int id) {
    if (id < 0 || id > 2) throw std::invalid_argument("No operation with value " + std::to_string(id));
    return static_cast<Operation>(id);
}

Attribute::Attribute(const Attribute* parent, std::string name, double def, double min, double max)
    : parent_(parent), name_(std::move(name)), default_(def), min_(min), max_(max) {
    if (min > max) throw std::invalid_argument("Minimum value cannot be bigger than maximum value!");
    if (def < min) throw std::invalid_argument("Default value cannot be lower than minimum value!");
    if (def > max) throw std::invalid_argument("Default value cannot be bigger than maximum value!");
}

void AttributeInstance::setBaseValue(double v) {
    if (v != base_) { base_ = v; flagForUpdate(); }
}

std::vector<ModifierPtr> AttributeInstance::modifiers() const {
    std::vector<ModifierPtr> out;
    for (const auto& kv : byUuid_) out.push_back(kv.second);
    return out;
}

std::vector<ModifierPtr> AttributeInstance::modifiers(AttributeModifier::Operation op) const {
    std::vector<ModifierPtr> out;
    for (const auto& kv : byUuid_) if (kv.second->operation() == op) out.push_back(kv.second);
    return out;
}

ModifierPtr AttributeInstance::modifier(const UUID& id) const {
    auto it = byUuid_.find(id);
    return it == byUuid_.end() ? nullptr : it->second;
}

void AttributeInstance::applyModifier(ModifierPtr m) {
    if (modifier(m->id())) throw std::invalid_argument("Modifier is already applied on this attribute!");
    byUuid_[m->id()] = std::move(m);
    flagForUpdate();
}

void AttributeInstance::removeModifier(const UUID& id) {
    if (byUuid_.erase(id)) flagForUpdate();
}
void AttributeInstance::removeModifier(const AttributeModifier& m) { removeModifier(m.id()); }

void AttributeInstance::removeAllModifiers() {
    if (byUuid_.empty()) return;
    byUuid_.clear();
    flagForUpdate();
}

void AttributeInstance::flagForUpdate() {
    needsUpdate_ = true;
    map_.onAttributeModified(*this);
}

double AttributeInstance::value() {
    if (needsUpdate_) { cached_ = computeValue(); needsUpdate_ = false; }
    return cached_;
}

// Modifiers of this attribute plus those of every ancestor attribute, as vanilla's func_220370_b
std::vector<ModifierPtr> AttributeInstance::withParents(AttributeModifier::Operation op) const {
    std::vector<ModifierPtr> out = modifiers(op);
    for (const Attribute* p = attr_.parent(); p; p = p->parent())
        if (AttributeInstance* pi = map_.instance(*p)) for (auto& m : pi->modifiers(op)) out.push_back(m);
    return out;
}

double AttributeInstance::computeValue() const {
    using Op = AttributeModifier::Operation;
    double d0 = base_;
    for (const auto& m : withParents(Op::Addition)) d0 += m->amount();
    double d1 = d0;
    for (const auto& m : withParents(Op::MultiplyBase)) d1 += d0 * m->amount();
    for (const auto& m : withParents(Op::MultiplyTotal)) d1 *= 1.0 + m->amount();
    return attr_.clampValue(d1);
}

AttributeInstance* AttributeMap::instance(const Attribute& a) {
    auto it = instances_.find(&a);
    return it == instances_.end() ? nullptr : it->second.get();
}

AttributeInstance* AttributeMap::instanceByName(const std::string& name) {
    auto it = byName_.find(name);
    if (it != byName_.end()) return it->second;
    auto d = byDescription_.find(name);
    return d == byDescription_.end() ? nullptr : d->second;
}

AttributeInstance& AttributeMap::registerAttribute(const Attribute& a) {
    if (byName_.count(a.name())) throw std::invalid_argument("Attribute is already registered!");
    auto inst = std::make_unique<AttributeInstance>(*this, a);
    AttributeInstance* raw = inst.get();
    instances_[&a] = std::move(inst);
    byName_[a.name()] = raw;
    for (const Attribute* p = a.parent(); p; p = p->parent()) descendants_.emplace(p, &a);
    if (!a.description().empty()) byDescription_[a.description()] = raw;
    return *raw;
}

std::vector<AttributeInstance*> AttributeMap::all() {
    std::vector<AttributeInstance*> out;
    for (auto& kv : byName_) out.push_back(kv.second);
    return out;
}

void AttributeMap::onAttributeModified(AttributeInstance& inst) {
    if (inst.attribute().shouldWatch()) dirty_.insert(&inst);
    auto range = descendants_.equal_range(&inst.attribute());
    for (auto it = range.first; it != range.second; ++it)
        if (AttributeInstance* d = instance(*it->second)) d->flagForUpdate();
}

std::vector<AttributeInstance*> AttributeMap::watchedAttributes() {
    std::vector<AttributeInstance*> out;
    for (AttributeInstance* i : all()) if (i->attribute().shouldWatch()) out.push_back(i);
    return out;
}

namespace attr {
namespace {
Attribute make(const char* name, const char* desc, double def, double min, double max, bool watch) {
    Attribute a(nullptr, name, def, min, max);
    if (desc && *desc) a.setDescription(desc);
    a.setShouldWatch(watch);
    return a;
}
}  // namespace
const Attribute MAX_HEALTH = make("generic.maxHealth", "Max Health", 20.0, 0.0, 1024.0, true);
const Attribute FOLLOW_RANGE = make("generic.followRange", "Follow Range", 32.0, 0.0, 2048.0, false);
const Attribute KNOCKBACK_RESISTANCE = make("generic.knockbackResistance", "Knockback Resistance", 0.0, 0.0, 1.0, false);
const Attribute MOVEMENT_SPEED = make("generic.movementSpeed", "Movement Speed", 0.7f, 0.0, 1024.0, true);
const Attribute FLYING_SPEED = make("generic.flyingSpeed", "Flying Speed", 0.4f, 0.0, 1024.0, true);
const Attribute ATTACK_DAMAGE = make("generic.attackDamage", "", 2.0, 0.0, 2048.0, false);
const Attribute ATTACK_KNOCKBACK = make("generic.attackKnockback", "", 0.0, 0.0, 5.0, false);
const Attribute ATTACK_SPEED = make("generic.attackSpeed", "", 4.0, 0.0, 1024.0, true);
const Attribute ARMOR = make("generic.armor", "", 0.0, 0.0, 30.0, true);
const Attribute ARMOR_TOUGHNESS = make("generic.armorToughness", "", 0.0, 0.0, 20.0, true);
const Attribute LUCK = make("generic.luck", "", 0.0, -1024.0, 1024.0, true);
}  // namespace attr

}  // namespace mc::entity
