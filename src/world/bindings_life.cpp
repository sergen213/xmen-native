#include "world/bindings.h"
#include "world/entity_life.h"

namespace xmn::world {
namespace {
template <uint32_t Name> uint32_t event_name(Event*) { return Name; }
float combo_time(AIEntity*) { return guest::ref<float>(0x8cc340); }           // setting Debug.AI.Default.ComboTimer
uint32_t most_juggles(AIEntity*) { return guest::ref<uint32_t>(0x8cc358); }   // Debug.AI.Default.MaxJuggle
float hit_pause(AIEntity*) { return guest::ref<float>(0x8cc418); }            // Debug.AI.HitPauseTime
uint32_t unknown_setting(AIEntity*) { return guest::ref<uint32_t>(0x8cc238); }
float radius_of(AIEntity* e) { return e->definition->radius; }
float height_of(AIEntity* e) { return e->definition->height; }
float phantom_offset_of(AIEntity* e) { return e->definition->phantom_offset; }
float turn_speed_of(AIEntity* e) { return e->definition->turn_speed; }
float animation_factor_of(AIEntity* e) { return e->definition->animation_factor; }
int has_bone_bodies(addr self) { return guest::ref<uint32_t>(self + 0x494) >> 6 & 1; }
Matrix* copy_transform(Matrix* to, const Matrix* from) { *to = *from; return to; }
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
    method<&create_effects>(0x522840, "world::create_effects"),
    method<&ragdoll_touches>(0x522b60, "world::ragdoll_touches"),
    method<&ragdoll_leaves>(0x522c60, "world::ragdoll_leaves"),
    method<&forget_ignored>(0x522ef0, "world::forget_ignored"),
    method<&speak>(0x523ab0, "world::speak"),
    method<&stop_speaking>(0x523b70, "world::stop_speaking"),
    method<&say>(0x523be0, "world::say"),
    method<&say_target_lost>(0x523c30, "world::say_target_lost"),
    method<&update_physics_orders>(0x523c70, "world::update_physics_orders"),
    method<&damage_entity>(0x523f10, "world::damage_entity"),
    method<&react_to_damage>(0x5246b0, "world::react_to_damage"),
    method<&hears_teleport>(0x5248a0, "world::hears_teleport"),
    method<&hears_arrival>(0x524920, "world::hears_arrival"),
    method<&after_spawn>(0x524c50, "world::after_spawn"),
    method<&set_entity_velocity>(0x524d00, "world::set_entity_velocity"),
    method<&set_body_place>(0x524e00, "world::set_body_place"),
    method<&set_ignores_heroes>(0x524f80, "world::set_ignores_heroes"),
    method<&keep_off_others>(0x528f70, "world::keep_off_others"),
    method<&collect_bodies>(0x525030, "world::collect_bodies"),
    function<&move_by_hand>(0x525ed0, "world::move_by_hand"),
    method<&update_entity>(0x527c50, "world::update_entity"),
    method<&has_place>(0x528330, "world::has_place"),
    method<&event_name<zge::name_hash(0, "Collision")>>(0x51f2a0, "world::name_of_collision_event"),
    method<&event_name<zge::name_hash(0, "ContinueCombo")>>(0x51f2f0, "world::name_of_combo_event"),
    method<&event_name<0x7bbff0>>(0x530d30, "world::type_of_cancelled_event"),
    method<&event_name<0xa2fc144>>(0x530d40, "world::name_of_cancelled_event"),
    method<&event_name<zge::name_hash(0, "AboutToBeAttacked")>>(0x51f340, "world::name_of_attack_event"),
    method<&event_name<zge::name_hash(0, "AnimAttackCheck")>>(0x51ff90, "world::name_of_attack_check_event"),
    method<&event_name<zge::name_hash(0, "AnimVulnerableCheck")>>(0x51ffb0, "world::name_of_vulnerable_check_event"),
    method<&event_name<zge::name_hash(0, "ReadyToTeleport")>>(0x5200c0, "world::name_of_teleport_event"),
    method<&create_cloth>(0x51f730, "world::create_cloth"),
    method<&copy_transform>(0x51f940, "world::copy_transform"),
    method<&destroy_physics>(0x51f970, "world::destroy_physics"),
    method<&pose_bones>(0x51fc80, "world::pose_bones"),
    function<&collect_bone>(0x51fcf0, "world::collect_bone"),
    method<&create_bone_bodies>(0x521b00, "world::create_bone_bodies"),
    method<&play_animation>(0x521cc0, "world::play_animation"),
    method<&turn_bone>(0x521ed0, "world::turn_bone"),
    method<&turn_by_rotation>(0x524e80, "world::turn_by_rotation"),
    method<&move_bone_bodies>(0x5251b0, "world::move_bone_bodies"),
    method<&set_ragdoll>(0x5255c0, "world::set_ragdoll"),
    method<&create_proxy>(0x525a60, "world::create_proxy"),
    method<&step_proxy>(0x525fb0, "world::step_proxy"),
    method<&update_physics>(0x526370, "world::update_physics"),
    method<&limit_slopes>(0x526640, "world::limit_slopes"),
    method<&move_with_animation>(0x526840, "world::move_with_animation"),
    method<&turn_head>(0x526c70, "world::turn_head"),
    method<&turn_spine>(0x526ca0, "world::turn_spine"),
    method<&unknown_setting>(0x527480, "world::unknown_setting"),
    method<&has_bone_bodies>(0x527520, "world::has_bone_bodies"),
    method<&radius_of>(0x527560, "world::radius_of"),
    method<&height_of>(0x527570, "world::height_of"),
    method<&phantom_offset_of>(0x527580, "world::phantom_offset_of"),
    method<&turn_speed_of>(0x5275a0, "world::turn_speed_of"),
    method<&animation_factor_of>(0x5275b0, "world::animation_factor_of"),
    method<&combo_time>(0x527be0, "world::combo_time"),
    method<&most_juggles>(0x527bf0, "world::most_juggles"),
    method<&hit_pause>(0x527c00, "world::hit_pause"),
    function<&create_entity>(0x529fb0, "world::create_entity"),
    method<&construct_entity>(0x5293c0, "world::construct_entity"),
    method<&destruct_entity>(0x526ef0, "world::destruct_entity"),
    method<&create_weapons>(0x5284f0, "world::create_weapons"),
    method<&occupy_place>(0x529fe0, "world::occupy_place"),
    method<&entity_message>(0x522f40, "world::entity_message"),
    method<&end_entity>(0x524a70, "world::end_entity"),
    method<&start_effect>(0x522710, "world::start_effect"),
};
}
std::vector<std::span<const port::Binding>> life_bindings() { return {kLife}; }
} // namespace xmn::world
