#include "world/bindings.h"
#include "world/movement.h"

namespace xmn::world {
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;
constexpr port::Binding kMovement[] = {
    method<&Movement::face>(0x4cbef0, "world::Movement::face"),
    method<&Movement::face_entity>(0x4cc010, "world::Movement::face_entity"),
    method<&Movement::limit_speed>(0x4cc0d0, "world::Movement::limit_speed"),
    function<&set_move>(0x4cc1f0, "world::set_move"),
    function<&end_move>(0x4cc260, "world::end_move"),
    function<&measure_velocity>(0x4cc290, "world::measure_velocity"),
    function<&clear_contacts>(0x4cc330, "world::clear_contacts"),
    function<&step_move>(0x4cc350, "world::step_move"),
    function<&show_move>(0x4cc4a0, "world::show_move"),
    function<&ground_kind>(0x4cc700, "world::ground_kind"),
    function<&collect_contacts>(0x4cc7e0, "world::collect_contacts"),
    method<&Movement::construct>(0x4cca10, "world::Movement::construct"),
    method<&Movement::set_axes>(0x4e3640, "world::Movement::set_axes"),
    method<&copy_stick_axes>(0x4e36e0, "world::copy_stick_axes"),
    function<&start_air>(0x4e3780, "world::start_air"),
    function<&turn_in_air>(0x4e3a60, "world::turn_in_air"),
    function<&move_in_air>(0x4e3bc0, "world::move_in_air"),
    function<&move_along_line>(0x4e4420, "world::move_along_line"),
    function<&look_along_line>(0x4e48a0, "world::look_along_line"),
    function<&start_slide>(0x4e4b00, "world::start_slide"),
    function<&slide>(0x4e4b20, "world::slide"),
    method<&Movement::set_velocity>(0x4e4f30, "world::Movement::set_velocity"),
    method<&set_flag_8>(0x4e4f60, "world::set_flag_8"),
    function<&square_axes>(0x4ec060, "world::square_axes"),
    registers<&play_climb_still, At::None, At::Esi>(0x4e4f90, "world::play_climb_still"),
    registers<&play_climb_down, At::None, At::Esi>(0x4e5090, "world::play_climb_down"),
    function<&hold_ladder>(0x4e5100, "world::hold_ladder"),
    function<&start_climb>(0x4e54d0, "world::start_climb"),
    function<&climb>(0x4e5600, "world::climb"),
    function<&climb_on>(0x4e5c00, "world::climb_on"),
    function<&end_climb>(0x4e5f40, "world::end_climb"),
    registers<&is_past_end, At::Eax, At::Ecx, At::Edx>(0x4e8fc0, "world::is_past_end"),
    function<&nearest_on_rail>(0x4e9030, "world::nearest_on_rail"),
    function<&end_rail>(0x4e98e0, "world::end_rail"),
    function<&hold_rail>(0x4e99c0, "world::hold_rail"),
    function<&start_rail>(0x4e9e70, "world::start_rail"),
    function<&go_on_rail>(0x4ea050, "world::go_on_rail"),
    function<&pole_velocity>(0x4edc70, "world::pole_velocity"),
    function<&move_on_pole>(0x4ee070, "world::move_on_pole"),
    function<&turn_on_pole>(0x4ee0d0, "world::turn_on_pole"),
    function<&end_walk>(0x4ea570, "world::end_walk"),
    function<&start_walk>(0x4ea590, "world::start_walk"),
    function<&walk>(0x4ea760, "world::walk"),
    function<&follow_ground>(0x4eb210, "world::follow_ground"),
    function<&stop_with_blend>(0x4eb2e0, "world::stop_with_blend"),
    function<&start_jump>(0x4eb310, "world::start_jump"),
    function<&may_step>(0x4eb3a0, "world::may_step"),
    function<&clear_push_of>(0x4eb3e0, "world::clear_push_of"),
    function<&move_in_fight>(0x4ebc50, "world::move_in_fight"),
    function<&turn_without_gravity>(0x4eba50, "world::turn_without_gravity"),
    function<&face_direction>(0x4ebde0, "world::face_direction"),
    function<&stands_on_floor>(0x4ec690, "world::stands_on_floor"),
    function<&clear_throwback>(0x4ed390, "world::clear_throwback"),
    function<&start_teleport>(0x4ee1c0, "world::start_teleport"),
    function<&is_teleporting>(0x4ee210, "world::is_teleporting"),
    function<&aim_teleport>(0x4ee230, "world::aim_teleport"),
    function<&has_teleported>(0x4ee3a0, "world::has_teleported"),
    function<&go_by_teleport>(0x4ee4e0, "world::go_by_teleport"),
    function<&teleport_quickly>(0x4ee660, "world::teleport_quickly"),
    function<&end_teleport>(0x4ee7c0, "world::end_teleport"),
};
}
std::vector<std::span<const port::Binding>> movement_bindings() { return {kMovement}; }
} // namespace xmn::world
