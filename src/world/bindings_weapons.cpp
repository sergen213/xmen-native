// Components of enemies that hit by touch.
#include "world/bindings.h"
#include "world/bosses.h"
#include "world/weapons_melee.h"
#include "world/weapons_ray.h"
#include "world/weapons.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
constexpr port::Binding kMeleeWeapons[] = {
    method<&set_touches_all>(0x538590, "world::set_touches_all"),
    method<&animate_melee>(0x5385a0, "world::animate_melee"),
    method<&show_melee_figure>(0x5385d0, "world::show_melee_figure"),
    method<static_cast<void (*)(MeleeWeapon*)>(&enter_world)>(0x538670, "world::enter_world"),
    method<&set_shown>(0x538910, "world::set_shown"),
    method<static_cast<void (*)(PhantomMeleeWeapon*)>(&enter_world)>(0x5396b0, "world::enter_world_with_bone"),
    method<&set_gun_hidden>(0x53a0e0, "world::set_gun_hidden"),
    method<&fire_on>(0x53a1a0, "world::fire_on"),
    method<&construct_lightning>(0x53d7c0, "world::construct_lightning"),
    method<&refuse_touch>(0x5385f0, "world::refuse_touch"),
    method<static_cast<void (*)(MeleeWeapon*)>(&leave_world)>(0x538640, "world::leave_world"),
    method<&construct_melee>(0x5386a0, "world::construct_melee"),
    method<&destroy_melee_listener>(0x538790, "world::destroy_melee_listener"),
    method<&detach_melee>(0x5387a0, "world::detach_melee"),
    function<&parts_of_way>(0x538810, "world::parts_of_way"),
    method<&destroy_melee>(0x538950, "world::destroy_melee"),
    method<&collect_melee_bodies>(0x5389a0, "world::collect_melee_bodies"),
    method<static_cast<void (*)(MeleeWeapon*, uint32_t, float)>(&strike)>(0x538a40, "world::strike"),
    method<&attach_melee>(0x538b00, "world::attach_melee"),
    method<&update_melee>(0x538cd0, "world::update_melee"),
    method<&detach_phantom_melee>(0x539330, "world::detach_phantom_melee"),
    method<&refuse_phantom_touch>(0x539370, "world::refuse_phantom_touch"),
    method<&construct_phantom_melee>(0x5393c0, "world::construct_phantom_melee"),
    method<&destroy_phantom_melee_listener>(0x539490, "world::destroy_phantom_melee_listener"),
    method<&destroy_phantom_melee>(0x5394a0, "world::destroy_phantom_melee"),
    method<&collect_phantom_melee_body>(0x5394f0, "world::collect_phantom_melee_body"),
    method<static_cast<void (*)(PhantomMeleeWeapon*, uint32_t, float)>(&strike)>(0x539540, "world::strike_with_bone"),
    method<static_cast<void (*)(PhantomMeleeWeapon*)>(&leave_world)>(0x539600, "world::leave_world_with_bone"),
    method<&attach_phantom_melee>(0x539760, "world::attach_phantom_melee"),
    method<&update_phantom_melee>(0x5398e0, "world::update_phantom_melee"),
};
constexpr port::Binding kRayWeapons[] = {
    method<&set_sound_strength>(0x53b890, "world::set_sound_strength"),
    method<&construct_named_effect_order>(0x53b910, "world::construct_named_effect_order"),
    method<&set_effect_place>(0x53b9a0, "world::set_effect_place"),
    function<&effect_named>(0x53b9c0, "world::effect_named"),
    function<&effect_without_place>(0x53ba10, "world::effect_without_place"),
    function<&effect_at>(0x51fd50, "world::effect_at"),
    method<&attach_ray_weapon>(0x53ba60, "world::attach_ray_weapon"),
    method<&find_ray_start>(0x53bbe0, "world::find_ray_start"),
    method<&find_ray_frame>(0x53bcb0, "world::find_ray_frame"),
    method<&find_ray_goal>(0x53bd90, "world::find_ray_goal"),
    method<&switch_ray_sounds>(0x53be70, "world::switch_ray_sounds"),
    method<&effect_runs>(0x53bf50, "world::effect_runs"),
    method<&detach_ray_weapon>(0x53bf90, "world::detach_ray_weapon"),
    method<&burn>(0x53c040, "world::burn"),
    method<&run_ray_weapon>(0x53c500, "world::run_ray_weapon"),
    method<&construct_ray_weapon>(0x53c550, "world::construct_ray_weapon"),
    method<&destruct_ray_weapon>(0x53c750, "world::destruct_ray_weapon"),
    method<&destroy_ray_weapon>(0x53c7d0, "world::destroy_ray_weapon"),
    method<&update_ray_weapon>(0x53c7f0, "world::update_ray_weapon"),
};
constexpr port::Binding kBosses[] = {
    method<&construct_magic>(0x53d760, "world::construct_magic"),
    method<&destruct_magic>(0x53d790, "world::destruct_magic"),
    method<&construct_quake>(0x53dd50, "world::construct_quake"),
    method<&destroy_quake>(0x53ddb0, "world::destroy_quake"),
    method<&end_quake>(0x53dde0, "world::end_quake"),
    method<&quake>(0x53ddf0, "world::quake"),
    method<&start_quake>(0x53e0e0, "world::start_quake"),
    method<&update_quake>(0x53e290, "world::update_quake"),
    method<&multiman_type>(0x53e2e0, "world::multiman_type"),
    method<&construct_multiman>(0x53e350, "world::construct_multiman"),
    method<&destroy_multiman>(0x53e3f0, "world::destroy_multiman"),
    method<&update_multiman>(0x53e460, "world::update_multiman"),
    method<&despawn_multiman>(0x53e500, "world::despawn_multiman"),
    method<&end_multiman>(0x53e570, "world::end_multiman"),
    method<&tire_multiman>(0x53e670, "world::tire_multiman"),
    method<&tire_multiman_and_drop>(0x53e710, "world::tire_multiman_and_drop"),
    method<&choose_multiman_phase>(0x53e7c0, "world::choose_multiman_phase"),
    method<&reabsorb_copies>(0x53e850, "world::reabsorb_copies"),
    function<&multiman_pool_event>(0x53ecd0, "world::multiman_pool_event"),
    function<&create_multiman>(0x53ed40, "world::create_multiman"),
    method<&damage_multiman>(0x53ed70, "world::damage_multiman"),
    method<&reset_sabretooth>(0x53eee0, "world::reset_sabretooth"),
    method<&construct_sabretooth>(0x53ef00, "world::construct_sabretooth"),
    method<&sabretooth_type>(0x53f070, "world::sabretooth_type"),
    method<&heal_sabretooth>(0x53f0d0, "world::heal_sabretooth"),
    method<&update_sabretooth>(0x53f1f0, "world::update_sabretooth"),
    method<&aim_axes>(0x51fdd0, "world::aim_axes"),
};
} // namespace
std::vector<std::span<const port::Binding>> weapon_bindings() { return {kMeleeWeapons, kRayWeapons, kBosses}; }
} // namespace xmn::world
