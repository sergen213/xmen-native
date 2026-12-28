// Cloth and the fast paths.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/cloth.h"
#include "zge/fast_paths.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::registers;

constexpr port::Binding kDescriptions[] = {
    function<&free_cloth_description>(0x426e40, "zge::free_cloth_description"),
    function<&delete_cloth_description>(0x427390, "zge::delete_cloth_description"),
    function<&read_cloth_header>(0x42b180, "zge::read_cloth_header"),
    function<&read_cloth_point>(0x42b240, "zge::read_cloth_point"),
    function<&read_cloth_bone>(0x42b5d0, "zge::read_cloth_bone"),
    function<&read_cloth_constraint>(0x42b720, "zge::read_cloth_constraint"),
    function<&read_cloth_hull>(0x42b9d0, "zge::read_cloth_hull"),
    function<&read_cloth_exemptions>(0x42bc70, "zge::read_cloth_exemptions"),
    function<&read_cloth_block>(0x42bd60, "zge::read_cloth_block"),
    function<&read_cloth_description>(0x42bdd0, "zge::read_cloth_description"),
    function<&register_cloth_readers>(0x42be40, "zge::register_cloth_readers"),
    function<&forget_cloth_descriptions>(0x42bee0, "zge::forget_cloth_descriptions"),
    registers<&descriptions_of_asset, At::Eax, At::Edi>(0x42bf30, "zge::descriptions_of_asset"),
    function<&cloth_by_name>(0x42bfa0, "zge::cloth_by_name"),
};
constexpr port::Binding kMaking[] = {
    function<&release_cloth_points>(0x4273b0, "zge::release_cloth_points"),
    function<&remove_point>(0x427500, "zge::remove_point"),
    function<&remove_constraint>(0x427560, "zge::remove_constraint"),
    function<&release_cloth_bones>(0x4275c0, "zge::release_cloth_bones"),
    function<&release_cloth_constraints>(0x427700, "zge::release_cloth_constraints"),
    function<&release_cloth_planes>(0x427840, "zge::release_cloth_planes"),
    function<&release_cloth_hulls>(0x427990, "zge::release_cloth_hulls"),
    function<&release_cloth_balls>(0x427ae0, "zge::release_cloth_balls"),
    function<&release_cloth_springs>(0x427c20, "zge::release_cloth_springs"),
    function<&destroy_cloth>(0x429260, "zge::destroy_cloth"),
    registers<&add_hull, At::Eax, At::Esi>(0x4293e0, "zge::add_hull"),
    function<&add_ball>(0x429430, "zge::add_ball"),
    registers<&add_plane, At::Eax, At::Stack, At::Stack, At::Stack, At::Esi>(0x4294b0, "zge::add_plane"),
    function<&add_cloth_bone>(0x429550, "zge::add_cloth_bone"),
    function<&make_empty_cloth>(0x429c80, "zge::make_empty_cloth"),
    registers<&add_fixed_constraint, At::Eax, At::Esi, At::Stack, At::Stack, At::Stack>(0x429ce0, "zge::add_fixed_constraint"),
    function<&add_offset_constraint>(0x429d60, "zge::add_offset_constraint"),
    function<&add_bone_constraint>(0x429ed0, "zge::add_bone_constraint"),
    registers<&add_distance_constraint, At::Eax, At::Stack, At::Stack, At::Esi, At::Stack>(0x42a090, "zge::add_distance_constraint"),
    function<&add_point>(0x42a130, "zge::add_point"),
    function<&find_point>(0x42bf70, "zge::find_point"),
    function<&make_cloth>(0x42bfe0, "zge::make_cloth"),
    function<&create_cloth>(0x42c530, "zge::create_cloth"),
};
constexpr port::Binding kMoving[] = {
    registers<&axes_of_cloth_bone, At::None, At::Stack, At::Esi>(0x427d60, "zge::axes_of_cloth_bone"),
    registers<&push_out_of_hulls, At::None, At::Edi>(0x428330, "zge::push_out_of_hulls"),
    registers<&place_plane, At::None, At::Esi>(0x428460, "zge::place_plane"),
    function<&place_cloth_plane>(0x4285b0, "zge::place_cloth_plane"),
    registers<&apply_offset_constraint, At::None, At::Esi>(0x4285d0, "zge::apply_offset_constraint"),
    function<&finish_cloth>(0x4287a0, "zge::finish_cloth"),
    registers<&push_out_of_ball, At::None, At::Eax, At::Edi>(0x42a2b0, "zge::push_out_of_ball"),
    registers<&apply_spring, At::None, At::Edx>(0x42a430, "zge::apply_spring"),
    function<&simulate_cloth>(0x42a5c0, "zge::simulate_cloth"),
    function<&settle_cloth>(0x42af90, "zge::settle_cloth"),
    function<&prepare_cloth>(0x42b0c0, "zge::prepare_cloth"),
    function<&set_cloth_iterations>(0x42cb90, "zge::set_cloth_iterations"),
};
constexpr port::Binding kFastPaths[] = {
    function<&read_fast_path_header>(0x42cba0, "zge::read_fast_path_header"),
    function<&read_fast_path>(0x42cd00, "zge::read_fast_path"),
    function<&read_fast_path_values>(0x42cfb0, "zge::read_fast_path_values"),
    function<&register_fast_path_readers>(0x42d070, "zge::register_fast_path_readers"),
    function<&forget_fast_paths>(0x42d0c0, "zge::forget_fast_paths"),
    function<&release_fast_paths>(0x42d0d0, "zge::release_fast_paths"),
};
} // namespace

std::vector<std::span<const port::Binding>> cloth_bindings() { return {kDescriptions, kMaking, kMoving, kFastPaths}; }
} // namespace xmn::zge
