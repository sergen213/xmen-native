#include "world/entity_extras.h"
#include "world/entity_life.h"
#include "world/behavior_tree.h"
#include "world/setters.h"
#include "world/bindings.h"
#include "world/attack_group.h"
#include "world/entity.h"
#include "world/weapons.h"
#include <cstring>

namespace xmn::world {
namespace {
using port::function;
using port::method;
constexpr port::Binding kEntity[] = {
    method<&activate>(0x51f380, "world::activate"),
    method<&target_gone>(0x51f3f0, "world::target_gone"),
    method<&weapon_component>(0x51f420, "world::weapon_component"),
    method<&find_attack>(0x51f450, "world::find_attack"),
    method<&limb_of_mark>(0x51f470, "world::limb_of_mark"),
    method<&is_in_air>(0x51f5d0, "world::is_in_air"),
    method<&push>(0x51f600, "world::push"),
    method<&set_impulse>(0x51f650, "world::set_impulse"),
    method<&update_cloth>(0x51f8b0, "world::update_cloth"),
    method<&drop_effects>(0x51fb20, "world::drop_effects"),
    function<&tell_component>(0x51fba0, "world::tell_component"),
    method<&set_unknown_80>(0x51ff50, "world::set_unknown_80"),
    method<&choose_target>(0x5201c0, "world::choose_target"),
    method<&target_is_in_air>(0x5202e0, "world::target_is_in_air"),
    method<&set_wanted_name>(0x520350, "world::set_wanted_name"),
    method<&find_reactions>(0x520390, "world::find_reactions"),
    method<&choose_defence>(0x5203b0, "world::choose_defence"),
    method<&gun_with>(0x5206e0, "world::gun_with"),
    method<&gun_named>(0x520730, "world::gun_named"),
    method<&stop_attacks>(0x5207e0, "world::stop_attacks"),
    method<&show_weapons>(0x5208d0, "world::show_weapons"),
    method<&light_guns>(0x520950, "world::light_guns"),
    method<&change_weapon_effects>(0x520a20, "world::change_weapon_effects"),
    method<&light_weapon>(0x520b20, "world::light_weapon"),
    method<&light_weapons>(0x520b40, "world::light_weapons"),
    method<&light_weapons_named>(0x520ba0, "world::light_weapons_named"),
    method<&remove_weapon>(0x520c50, "world::remove_weapon"),
    method<&weapon_mark>(0x520e10, "world::weapon_mark"),
    method<&set_wanted_target>(0x520ec0, "world::set_wanted_target"),
    method<&find_spawner>(0x521180, "world::find_spawner"),
    method<&change_ragdoll_part>(0x5213c0, "world::change_ragdoll_part"),
    method<&turn_step>(0x521480, "world::turn_step"),
    method<&blocks_again>(0x522cb0, "world::blocks_again"),
    method<&may_be_countered>(0x522d30, "world::may_be_countered"),
    method<&radar_kind>(0x522da0, "world::radar_kind"),
    method<&name_of_class>(0x527490, "world::name_of_class"),
    method<&body_kind>(0x5274a0, "world::body_kind"),
    method<&home>(0x5274b0, "world::home"),
    method<&set_home>(0x5274c0, "world::set_home"),
    method<&circle_time>(0x5274f0, "world::circle_time"),
    method<&set_state>(0x527540, "world::set_state"),
    method<&moves_by>(0x527590, "world::moves_by"),
    method<&is_on_radar>(0x527610, "world::is_on_radar"),
    method<&radar_place>(0x527660, "world::radar_place"),
    method<&ask>(0x5276b0, "world::ask"),
    method<&obey>(0x527a10, "world::obey"),
    method<&radar_angle>(0x527c10, "world::radar_angle"),
    function<&direction_from>(0x52b6e0, "world::direction_from"),
    method<&attack_named>(0x4f1a10, "world::attack_named"),
    method<&reactions_named>(0x4f3170, "world::reactions_named"),
    method<&can_block>(0x520630, "world::can_block"),
    method<&count_ranged_weapons>(0x520780, "world::count_ranged_weapons"),
    method<&switch_hand_weapons>(0x5209b0, "world::switch_hand_weapons"),
    method<&remove_weapons_named>(0x520c00, "world::remove_weapons_named"),
    method<&change_look>(0x520f30, "world::change_look"),
    method<&switch_effects>(0x522780, "world::switch_effects"),
    method<&drop_model>(0x51f5b0, "world::drop_model"),
    method<&use_director_named>(0x51faf0, "world::use_director_named"),
    method<&react_with>(0x524820, "world::react_with"),
    function<&sentinel_frozen>(0x526dd0, "world::sentinel_frozen"),
    function<&thaw>(0x526cd0, "world::thaw"),
    function<&end_breaking_out>(0x522ee0, "world::end_breaking_out"),
    method<&reaction_at>(0x4f2f80, "world::reaction_at"),
    method<&reaction_against>(0x4f3010, "world::reaction_against"),
};
constexpr port::Binding kGroups[] = {
    method<&mark_member>(0x536e80, "world::mark_member"),
    method<&start_spawner>(0x536ed0, "world::start_spawner"),
    method<&stop_spawner>(0x536ef0, "world::stop_spawner"),
    method<&tell_spawners>(0x536f00, "world::tell_spawners"),
    method<&add_spawner>(0x536f30, "world::add_spawner"),
    method<&melee_group_reset>(0x536f70, "world::melee_group_reset"),
    method<&mask_members>(0x537e50, "world::mask_members"),
    method<&prepare_next_group>(0x536fa0, "world::prepare_next_group"),
    method<&start_spawners>(0x537040, "world::start_spawners"),
    method<&stop_spawners>(0x537080, "world::stop_spawners"),
    method<&member_in_place>(0x5370b0, "world::member_in_place"),
    method<&nth_member>(0x5370d0, "world::nth_member"),
    method<&add_group_listener>(0x537180, "world::add_group_listener"),
    method<&reset_group>(0x5371c0, "world::reset_group"),
    method<&despawn_members>(0x537250, "world::despawn_members"),
    method<&construct_group>(0x5372e0, "world::construct_group"),
    method<&group_type>(0x537480, "world::group_type"),
    method<&set_group_active>(0x5374a0, "world::set_group_active"),
    method<&destruct_group>(0x537500, "world::destruct_group"),
    method<&share_spawns>(0x537580, "world::share_spawns"),
    method<&start_next_group>(0x537cb0, "world::start_next_group"),
    method<&set_group_fights>(0x537db0, "world::set_group_fights"),
    method<&destroy_group>(0x537ec0, "world::destroy_group"),
    method<&group_message>(0x537ee0, "world::group_message"),
    method<&update_group>(0x5381a0, "world::update_group"),
    method<&remove_group_listener>(0x5382f0, "world::remove_group_listener"),
    method<&add_member>(0x538350, "world::add_member"),
    method<&remove_member>(0x538410, "world::remove_member"),
    function<&required_group>(0x537290, "world::required_group"),
    function<&create_group>(0x537550, "world::create_group"),
    function<&tell_end>(0x537d20, "world::tell_end"),
    function<&tell_new_member>(0x537d40, "world::tell_new_member"),
    function<&tell_lost_member>(0x537d60, "world::tell_lost_member"),
    function<&is_other_listener>(0x537d90, "world::is_other_listener"),
};
constexpr port::Binding kWeapons[] = {
    method<&will_hit>(0x53a370, "world::will_hit"),
    method<&update_gun>(0x53b020, "world::update_gun"),
    method<&shoot>(0x53a650, "world::shoot"),
    method<&construct_gun>(0x53a230, "world::construct_gun"),
    method<&attach_gun>(0x53a3e0, "world::attach_gun"),
    method<&detach_gun>(0x53a080, "world::detach_gun"),
    method<&animate_gun>(0x53a0b0, "world::animate_gun"),
    method<&shoot_once>(0x53a100, "world::shoot_once"),
    method<&shoot_burst>(0x53a150, "world::shoot_burst"),
    method<&stop_burst>(0x53a1f0, "world::stop_burst"),
    method<&forget_gun>(0x53a200, "world::forget_gun"),
    method<&set_muzzle>(0x53a220, "world::set_muzzle"),
    method<&show_gun_figure>(0x53a5b0, "world::show_gun_figure"),
    method<&destroy_gun>(0x53a610, "world::destroy_gun"),
    method<&reload_gun>(0x53af40, "world::reload_gun"),
    method<&collect_gun_body>(0x53afd0, "world::collect_gun_body"),
    function<&meeting_place>(0x4e1260, "world::meeting_place"),
    function<&create_effect>(0x420200, "world::create_effect"),
    method<&set_effect_matrix>(0x43b1f0, "world::set_effect_matrix"),
};
// Two words that the original never sets are read during a shot, so both sides must find the same there when it runs inside a function that
// is being compared. shoot() leaves out the fourth word of the muzzle's place, [esp+0x9c] of 0x53a650: 0x609b0e (mov eax,[ebp+0xc]) copies it
// into the sound. The box of the shot's picture is made 4 KB further down the stack: 0x4105c9 (movaps xmm6,[esp+0x30]) loads a corner of
// which three words are set. Nothing else is cleared, and only for this function.
void clear_frame_of_shot(const guest::Call& c, bool after) {
    if (!after) std::memset(guest::ptr(c.r.esp - 0x2000), 0, 0x2000);
}
// Matrices that original functions of the engine hand on without having set the fourth words of their rows. The callers are told apart by
// where the call returns to, because others do set them.
struct Setter { addr target, caller; };
Setter setter(const guest::Call& c, addr target) { return {target, c.r.eip}; }
void mark_rows(addr matrix, uint32_t rows) { for (uint32_t i = 0; i < rows; ++i) port::garbage(guest::ptr(matrix + i * 16 + 12), 4); }
void watch_object_matrix(const guest::Call& c, bool after) { // called by 0x45a070, which poses a figure; the second matrix is a copy
    static thread_local Setter s;
    if (!after) s = setter(c, c.args[0]);
    else if (s.caller == 0x45a094) mark_rows(s.target + 0x20, 4), mark_rows(s.target + 0x60, 4);
}
// The same as in update_times(BehaviorTree*, ...): the settings of a tree without times of its own were a local variable of construct_tree().
void watch_times(const guest::Call& c, bool after) {
    static thread_local ActionTimes* times;
    static thread_local bool ended[5];
    if (!after) {
        times = guest::ptr<ActionTimes>(c.r.ecx);
        constexpr uint32_t kStack = 0x100000;
        const bool is_gone = times->settings.value - c.r.esp + kStack < 2 * kStack;
        for (uint32_t i = 0; i < 5; ++i) ended[i] = is_gone && c.args[1] != i && times->kinds[i].since <= 0;
    } else for (uint32_t i = 0; i < 5; ++i) if (ended[i]) port::garbage(&times->kinds[i].left, 4);
}
void watch_bone_bodies(const guest::Call& c, bool after) { // the same as in create_bone_bodies()
    static thread_local AIEntity* entity;
    if (!after) entity = guest::ptr<AIEntity>(c.r.ecx);
    // NOLINTNEXTLINE(clang-analyzer-core.CallAndMessage): the call before has set it
    else if (const addr* const bodies = entity->bone_bodies.get())
        for (uint32_t i = 0, count = bone_body_count(entity); i < count; ++i) original::mark_property_padding(bodies[i]);
}
void watch_new_effect(const guest::Call& c, bool after) { // the same as in create_effect()
    if (after && c.r.eax) port::garbage(guest::ptr(c.r.eax + 0x92), 2);
}
void watch_effect_matrix(const guest::Call& c, bool after) { // called by 0x43c7a0: [esp+0x4c], 5c, 6c and 7c of its frame
    static thread_local Setter s;
    if (!after) s = setter(c, c.r.ecx);
    else if (s.caller == 0x43cbeb) mark_rows(s.target + 0x40, 4);
}
void watch_body_owner(const guest::Call& c, bool after) { // called by 0x4576f0, which has the matrix from 0x460380
    static thread_local Setter s;
    if (!after) s = setter(c, c.r.ecx);
    else if (s.caller == 0x45778d) mark_rows(s.target + 0x20, 4);
}
} // namespace
std::vector<std::span<const port::Binding>> entity_bindings() {
    port::watch(0x53a650, &clear_frame_of_shot);
    port::watch(0x42e860, &watch_object_matrix);
    port::watch(0x521b00, &watch_bone_bodies);
    port::watch(0x51b600, &watch_times);
    port::watch(0x420200, &watch_new_effect);
    port::watch(0x43b1f0, &watch_effect_matrix);
    port::watch(0x456ad0, &watch_body_owner);
    return {kEntity, kGroups, kWeapons};
}
} // namespace xmn::world
