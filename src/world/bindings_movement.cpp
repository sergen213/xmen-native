#include "world/bindings.h"
#include "world/movement.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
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
};
}
std::vector<std::span<const port::Binding>> movement_bindings() { return {kMovement}; }
} // namespace xmn::world
