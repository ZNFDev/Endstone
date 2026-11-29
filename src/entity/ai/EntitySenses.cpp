#include "entity/ai/EntitySenses.hpp"

#include <algorithm>

#include "entity/MobEntity.hpp"

namespace mc::entity::ai {

bool EntitySenses::canSee(const Entity& e) {
    if (std::find(seen_.begin(), seen_.end(), &e) != seen_.end()) return true;
    if (std::find(unseen_.begin(), unseen_.end(), &e) != unseen_.end()) return false;
    const bool ok = mob_.canEntityBeSeen(e);
    (ok ? seen_ : unseen_).push_back(&e);
    return ok;
}

}  // namespace mc::entity::ai
