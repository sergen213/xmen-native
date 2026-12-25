#include "world/bindings.h"

namespace xmn::world {
std::vector<std::span<const port::Binding>> bindings() {
    std::vector<std::span<const port::Binding>> all;
    // Not life_bindings: with some of them together mission 19 takes another course under many comparisons (docs/port-status.md).
    for (const auto group : {behavior_bindings, task_bindings, action_bindings, sight_bindings, entity_bindings, definition_bindings, weapon_bindings, pool_bindings}) {
        const auto tables = group();
        all.insert(all.end(), tables.begin(), tables.end());
    }
    return all;
}
} // namespace xmn::world
