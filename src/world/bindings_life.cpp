#include "world/bindings.h"
#include "world/entity_life.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
constexpr port::Binding kLife[] = {
    method<&set_fixed>(0x51f6c0, "world::set_fixed"),
    method<&own_animation>(0x51fad0, "world::own_animation"),
    method<&despawn_entity>(0x51ffc0, "world::despawn_entity"),
    method<&may_be_targeted>(0x5200d0, "world::may_be_targeted"),
    method<&show_health>(0x520110, "world::show_health"),
    method<&place_weapons>(0x520ad0, "world::place_weapons"),
    function<&next_turn>(0x520f10, "world::next_turn"),
    method<&middle_place>(0x521000, "world::middle_place"),
    method<&head_place>(0x521080, "world::head_place"),
    method<&bone_at_height>(0x521730, "world::bone_at_height"),
    method<&collides_with_ground>(0x521820, "world::collides_with_ground"),
    method<&collides_with_other>(0x521900, "world::collides_with_other"),
    method<&velocity_for_ground>(0x521a50, "world::velocity_for_ground"),
    method<&phantom_touches>(0x521aa0, "world::phantom_touches"),
    method<&animation_name>(0x521ca0, "world::animation_name"),
    method<&start_effect>(0x522710, "world::start_effect"),
    method<&create_effects>(0x522840, "world::create_effects"),
    method<&ragdoll_touches>(0x522b60, "world::ragdoll_touches"),
    method<&ragdoll_leaves>(0x522c60, "world::ragdoll_leaves"),
    method<&forget_ignored>(0x522ef0, "world::forget_ignored"),
    method<&entity_message>(0x522f40, "world::entity_message"),
    method<&speak>(0x523ab0, "world::speak"),
    method<&stop_speaking>(0x523b70, "world::stop_speaking"),
    method<&say>(0x523be0, "world::say"),
    method<&say_target_lost>(0x523c30, "world::say_target_lost"),
    method<&update_physics_orders>(0x523c70, "world::update_physics_orders"),
    method<&damage_entity>(0x523f10, "world::damage_entity"),
    method<&react_to_damage>(0x5246b0, "world::react_to_damage"),
    method<&hears_teleport>(0x5248a0, "world::hears_teleport"),
    method<&hears_arrival>(0x524920, "world::hears_arrival"),
    method<&end_entity>(0x524a70, "world::end_entity"),
    method<&after_spawn>(0x524c50, "world::after_spawn"),
    method<&set_entity_velocity>(0x524d00, "world::set_entity_velocity"),
    method<&set_body_place>(0x524e00, "world::set_body_place"),
    method<&set_ignores_heroes>(0x524f80, "world::set_ignores_heroes"),
    method<&collect_bodies>(0x525030, "world::collect_bodies"),
    function<&move_by_hand>(0x525ed0, "world::move_by_hand"),
    method<&update_entity>(0x527c50, "world::update_entity"),
    method<&has_place>(0x528330, "world::has_place"),
};
}
std::vector<std::span<const port::Binding>> life_bindings() { return {kLife}; }
} // namespace xmn::world
