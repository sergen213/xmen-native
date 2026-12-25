// Vectors, matrices, entities.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/entity.h"
#include "zge/math.h"

namespace xmn::zge {
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;

// The original returns the place of the result, and some callers use it.
Quaternion* quaternion_of_matrix(Quaternion* to, const Matrix* m) { *to = quaternion_of(*m); return to; }
Quaternion* quaternion_of_angles(Quaternion* to, const Angles* a) { *to = quaternion_of(*a); return to; }

constexpr port::Binding kMath[] = {
    function<&normalize>(0x405020, "zge::normalize"),
    function<&rotate_y>(0x40f8f0, "zge::rotate_y"),
    function<&rotate_z>(0x40f980, "zge::rotate_z"),
    function<pick<void(Vector*, const Vector*)>(&absolute)>(0x40fa00, "zge::absolute"),
    function<&turn_x>(0x40fa40, "zge::turn_x"),
    function<&turn_y>(0x40fbc0, "zge::turn_y"),
    function<&turn_z>(0x40fd30, "zge::turn_z"),
    function<&turn_axes_x>(0x40feb0, "zge::turn_axes_x"),
    function<&turn_axes_y>(0x410000, "zge::turn_axes_y"),
    function<&turn_axes_z>(0x410140, "zge::turn_axes_z"),
    function<&invert_rigid>(0x410280, "zge::invert_rigid"),
    registers<&box_around, At::None, At::Stack, At::Ecx, At::Edx>(0x410370, "zge::box_around"),
    function<&random_vector>(0x410980, "zge::random_vector"),
    function<&add_scaled>(0x410a10, "zge::add_scaled"),
    function<&quaternion_of_angles>(0x41bdc0, "zge::quaternion_of_angles"),
    function<&quaternion_of_matrix>(0x41bf40, "zge::quaternion_of_matrix"),
};

int has_scene_object(const Entity* e) { return e->has_scene_object(); }

constexpr port::Binding kEntity[] = {
    method<&has_scene_object>(0x411f90, "zge::Entity.has_scene_object"),
    function<&entity_type>(0x411fb0, "zge::entity_type"),
    method<plain<pick<Entity*()>(&Entity::create)>>(0x411fc0, "zge::Entity.create"),
    method<plain<&Entity::destroy_and_free>>(0x412000, "zge::Entity.destroy_and_free"),
    method<plain<pick<Entity*(const char*)>(&Entity::create)>>(0x412020, "zge::Entity.create_named"),
    method<plain<pick<Entity*(const char*, const EntitySource&)>(&Entity::create)>>(0x412070, "zge::Entity.create_from"),
    function<&remove_scene_object>(0x412150, "zge::remove_scene_object"),
    method<plain<&Entity::destroy>>(0x4121d0, "zge::Entity.destroy"),
    function<&set_owner>(0x4122b0, "zge::set_owner"),
    method<plain<&Entity::set_name>>(0x4122d0, "zge::Entity.set_name"),
    method<plain<&Entity::set_object>>(0x4122f0, "zge::Entity.set_object"),
    method<plain<&Entity::set_model>>(0x412400, "zge::Entity.set_model"),
    method<plain<&Entity::set_placement>>(0x412500, "zge::Entity.set_placement"),
    method<plain<&Entity::set_body>>(0x412530, "zge::Entity.set_body"),
    method<plain<&Entity::set_light>>(0x4125e0, "zge::Entity.set_light"),
    method<plain<&Entity::scene_object_for_target>>(0x412690, "zge::Entity.scene_object_for_target"),
    method<plain<&Entity::attach>>(0x412760, "zge::Entity.attach"),
    method<plain<&Entity::get_scene_object>>(0x4127a0, "zge::Entity.get_scene_object"),
    function<&owner>(0x4128b0, "zge::owner"),
    function<&entity_of>(0x4128c0, "zge::entity_of"),
    method<plain<&Entity::object>>(0x4128d0, "zge::Entity.object"),
    method<plain<&Entity::body>>(0x412900, "zge::Entity.body"),
    method<plain<&Entity::light>>(0x412910, "zge::Entity.light"),
    method<&brain_of>(0x412920, "zge::brain_of"),
    method<plain<&Entity::unknown_11>>(0x412980, "zge::Entity.unknown_11"),
    method<plain<&Entity::unknown_12>>(0x4129f0, "zge::Entity.unknown_12"),
    method<plain<&Entity::place>>(0x412a60, "zge::Entity.place"),
    method<plain<&Entity::set_place>>(0x412ad0, "zge::Entity.set_place"),
    method<plain<&Entity::set_turn>>(0x412cb0, "zge::Entity.set_turn"),
    method<plain<&Entity::set_matrix>>(0x413000, "zge::Entity.set_matrix"),
    method<plain<&Entity::turn>>(0x413250, "zge::Entity.turn"),
    method<plain<&Entity::matrix>>(0x413350, "zge::Entity.matrix"),
    registers<plain<&Entity::remove_components>, At::None, At::Edi>(0x413930, "zge::Entity.remove_components"),
    method<plain<&Entity::add_component>>(0x4139b0, "zge::Entity.add_component"),
};
} // namespace
std::vector<std::span<const port::Binding>> entity_bindings() { return {kMath, kEntity}; }
} // namespace xmn::zge
