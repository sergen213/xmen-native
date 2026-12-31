// Slice 2 (docs/physics.md): shapes. Until Havok stops stepping, they are only compared beside its own, when XMN_BODIES_COMPARE names a file.
#include "bodies/own_bindings.h"
#include "bodies/shape_compare.h"
#include "core/log.h"
#include "port/port.h"
#include <cstdlib>

namespace xmn::bodies {
namespace {
const char* report_path() {
    static const char* const path = std::getenv("XMN_BODIES_COMPARE");
    return path && *path ? path : nullptr;
}
constexpr port::Binding method(guest::addr at, const char* name, guest::Handler run, uint8_t arguments) {
    return {"xmen", at, name, run, port::Convention::Thiscall, port::Result::Dword, arguments, port::At::Eax, false};
}
constexpr port::Binding kCompare[] = {
    method(0x6d6670, "bodies::make_sphere", &compare::sphere, 1),
    method(0x6d7220, "bodies::make_box", &compare::box, 2),
    method(0x6d7f40, "bodies::make_capsule", &compare::capsule, 3),
    method(0x6db860, "bodies::make_cylinder", &compare::cylinder, 4),
    method(0x6d5f40, "bodies::make_points", &compare::points, 5),
    method(0x6d9660, "bodies::make_shifted", &compare::shifted, 2),
    method(0x6d9060, "bodies::make_placed", &compare::placed, 2),
    method(0x6d6ba0, "bodies::make_transform", &compare::transform, 2),
    method(0x6dbe60, "bodies::make_list", &compare::list, 2),
    method(0x6dc580, "bodies::make_mesh", &compare::mesh, 2),
    method(0x6dc4c0, "bodies::add_part", &compare::add_part_to, 1),
    method(0x6dc710, "bodies::make_tree", &compare::tree, 2),
    method(0x6d6700, "bodies::sphere_bounds", &compare::bounds_of, 3),
    method(0x6d72b0, "bodies::box_bounds", &compare::bounds_of, 3),
    method(0x6d8a70, "bodies::capsule_bounds", &compare::bounds_of, 3),
    method(0x6db900, "bodies::cylinder_bounds", &compare::bounds_of, 3),
    method(0x6d5e70, "bodies::points_bounds", &compare::bounds_of, 3),
    method(0x6d9a40, "bodies::shifted_bounds", &compare::bounds_of, 3),
    method(0x6d8fd0, "bodies::placed_bounds", &compare::bounds_of, 3),
    method(0x6d6b10, "bodies::transform_bounds", &compare::bounds_of, 3),
    method(0x6dbbc0, "bodies::list_bounds", &compare::bounds_of, 3),
    method(0x6dc340, "bodies::mesh_bounds", &compare::bounds_of, 3),
    method(0x6dc680, "bodies::child_bounds", &compare::bounds_of, 3),
    method(0x6d9ca0, "bodies::triangle_bounds", &compare::bounds_of, 3),
    method(0x6d6780, "bodies::sphere_ray", &compare::ray_of, 3),
    method(0x6d7740, "bodies::box_ray", &compare::ray_of, 3),
    method(0x6d8420, "bodies::capsule_ray", &compare::ray_of, 3),
    method(0x6daf30, "bodies::cylinder_ray", &compare::ray_of, 3),
    method(0x6d56e0, "bodies::points_ray", &compare::ray_of, 3),
    method(0x6d9710, "bodies::shifted_ray", &compare::ray_of, 3),
    method(0x6d91a0, "bodies::placed_ray", &compare::ray_of, 3),
    method(0x6d9f60, "bodies::triangle_ray", &compare::ray_of, 3),
    method(0x6dcb50, "bodies::list_ray", &compare::ray_of, 3),
    method(0x6dc900, "bodies::tree_ray", &compare::ray_of, 3),
    method(0x6d5b20, "bodies::points_of", &compare::points_asked, 1),
    method(0x6dc7b0, "bodies::keys_in", &compare::query, 2),
};
} // namespace

void install() {
    if (!report_path()) return;
    compare::start();
    port::install(kCompare, port::Mode::Native);
    log::info(log::Cat::App, "our shapes are compared beside Havok's: {}", report_path());
}
void report() {
    if (report_path()) compare::write(report_path());
}
} // namespace xmn::bodies
