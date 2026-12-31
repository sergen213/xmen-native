#include "world/bindings.h"
#include "world/aiming.h"

namespace xmn::world {
namespace {
using port::function;
using port::method;
constexpr port::Binding kAiming[] = {
    function<&file_name>(0x4dfa00, "world::file_name"),
    method<&clear_push>(0x4dfa30, "world::clear_push"),
    function<&mesh_of_model>(0x4dfb20, "world::mesh_of_model"),
    function<&emitter_of_object>(0x4dfb50, "world::emitter_of_object"),
    function<&basis_with_up>(0x4e00d0, "world::basis_with_up"),
    function<&level_basis>(0x4e02e0, "world::level_basis"),
    function<&random_place_around>(0x4e0500, "world::random_place_around"),
    function<&entity_of_place>(0x4e0630, "world::entity_of_place"),
    function<&play_director>(0x4e0680, "world::play_director"),
    function<&face>(0x4e06e0, "world::face"),
    function<&turn_towards>(0x4e07e0, "world::turn_towards"),
    function<&lead_target>(0x4e0d90, "world::lead_target"),
    function<&is_on_screen>(0x4e11f0, "world::is_on_screen"),
    function<&follow_path>(0x4e13f0, "world::follow_path"),
    function<&rotate_about>(0x4e1720, "world::rotate_about"),
    function<&is_blocked>(0x4e1560, "world::is_blocked"),
    function<&choose_victim>(0x4e1890, "world::choose_victim"),
    function<&nearest_enemy_in_view>(0x4e1f30, "world::nearest_enemy_in_view"),
    function<&explode>(0x4e2260, "world::explode"),
    function<&find_victim>(0x4e2800, "world::find_victim"),
    function<&find_accepted>(0x4e2840, "world::find_accepted"),
    method<&TouchedPlaces::construct>(0x4de950, "world::TouchedPlaces::construct"),
    method<&TouchedPlaces::destruct>(0x4de980, "world::TouchedPlaces::destruct"),
    function<&room_in_physics>(0x4e2880, "world::room_in_physics"),
};
}
std::vector<std::span<const port::Binding>> aiming_bindings() { return {kAiming}; }
} // namespace xmn::world
