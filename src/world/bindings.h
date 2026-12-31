#pragma once
#include "port/port.h"
#include <span>
#include <vector>

namespace xmn::world {
std::vector<std::span<const port::Binding>> bindings();    // one table for each group of functions: objects, spawning and AI
std::vector<std::span<const port::Binding>> behavior_bindings();
std::vector<std::span<const port::Binding>> level_object_bindings();
std::vector<std::span<const port::Binding>> pool_bindings();
std::vector<std::span<const port::Binding>> task_bindings();
std::vector<std::span<const port::Binding>> action_bindings();
std::vector<std::span<const port::Binding>> sight_bindings();
std::vector<std::span<const port::Binding>> entity_bindings();
std::vector<std::span<const port::Binding>> definition_bindings();
std::vector<std::span<const port::Binding>> weapon_bindings();
std::vector<std::span<const port::Binding>> life_bindings();
std::vector<std::span<const port::Binding>> health_bindings();
std::vector<std::span<const port::Binding>> aiming_bindings();
std::vector<std::span<const port::Binding>> navigation_bindings();
std::vector<std::span<const port::Binding>> movement_bindings();
std::vector<std::span<const port::Binding>> object_bindings();
std::vector<std::span<const port::Binding>> mobile_bindings();
std::vector<std::span<const port::Binding>> spawner_bindings();
std::vector<std::span<const port::Binding>> trigger_bindings();
std::vector<std::span<const port::Binding>> objective_bindings();
std::vector<std::span<const port::Binding>> thing_bindings();
std::vector<std::span<const port::Binding>> breakable_bindings();
std::vector<std::span<const port::Binding>> special_bindings();
std::vector<std::span<const port::Binding>> mission_bindings();
std::vector<std::span<const port::Binding>> game_bindings();
std::vector<std::span<const port::Binding>> sound_bindings();
std::vector<std::span<const port::Binding>> attack_bindings();
std::vector<std::span<const port::Binding>> small_bindings();
std::vector<std::span<const port::Binding>> director_event_bindings();
std::vector<std::span<const port::Binding>> start_bindings();
}
