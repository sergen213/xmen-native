#include "world/bindings.h"

namespace xmn::world {
std::vector<std::span<const port::Binding>> bindings() {
    std::vector<std::span<const port::Binding>> all;
    for (const auto group : {behavior_bindings, task_bindings, action_bindings, sight_bindings, entity_bindings, definition_bindings, weapon_bindings, life_bindings, pool_bindings, health_bindings, aiming_bindings, movement_bindings, object_bindings, mobile_bindings, spawner_bindings, trigger_bindings, objective_bindings, thing_bindings, breakable_bindings, special_bindings, mission_bindings, game_bindings, small_bindings, sound_bindings, attack_bindings, level_object_bindings, navigation_bindings, director_event_bindings, start_bindings}) {
        const auto tables = group();
        all.insert(all.end(), tables.begin(), tables.end());
    }
    return all;
}
} // namespace xmn::world
