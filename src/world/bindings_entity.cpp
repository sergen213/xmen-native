#include "world/bindings.h"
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
    method<&reaction_at>(0x4f2f80, "world::reaction_at"),
    method<&reaction_against>(0x4f3010, "world::reaction_against"),
};
constexpr port::Binding kWeapons[] = {
    method<&will_hit>(0x53a370, "world::will_hit"),
    method<&shoot>(0x53a650, "world::shoot"),
    function<&meeting_place>(0x4e1260, "world::meeting_place"),
};
// Two words that the original never sets are read during a shot, so both sides must find the same there when it runs inside a function that
// is being compared. shoot() leaves out the fourth word of the muzzle's place, [esp+0x9c] of 0x53a650: 0x609b0e (mov eax,[ebp+0xc]) copies it
// into the sound. The box of the shot's picture is made 4 KB further down the stack: 0x4105c9 (movaps xmm6,[esp+0x30]) loads a corner of
// which three words are set. Nothing else is cleared, and only for this function.
void clear_frame_of_shot(const guest::Call& c, bool after) {
    if (!after) std::memset(guest::ptr(c.r.esp - 0x2000), 0, 0x2000);
}
} // namespace
std::vector<std::span<const port::Binding>> entity_bindings() {
    port::watch(0x53a650, &clear_frame_of_shot);
    return {kEntity, kWeapons};
}
} // namespace xmn::world
