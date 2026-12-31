// Vectors, matrices, entities.
#include "zge/animation.h"
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/entity.h"
#include "zge/light.h"
#include "zge/math.h"

namespace xmn::zge {
int update_child(SceneObject*, Matrix* parent);
int hide_child(SceneObject*, const uint32_t* hidden);
int copy_into(SceneObject*, const CopyPlace*);
int find_visited(SceneObject*, uint32_t name);
void sort_new_objects();
int body_moved(SceneObject*, const Vector*);
int body_turned(SceneObject*, const Quaternion*);
int body_updated(SceneObject*);
int body_hidden(SceneObject*, uint32_t);
uint32_t body_name(SceneObject*);
void body_bone_names(SceneObject*, uint32_t*);
void list_body(SceneObject*);
void unlist_body(SceneObject*);
int body_object_removed(SceneObject*);
SceneObject* copy_body_object(SceneObject*, uint32_t flags);
void place_in_world(SceneObject*, Matrix* parent);
namespace {
using port::At;
using port::function;
using port::method;
using port::registers;

// The original returns the place of the result, and some callers use it.
Quaternion* quaternion_of_matrix(Quaternion* to, const Matrix* m) { *to = quaternion_of(*m); return to; }
Quaternion* quaternion_of_angles(Quaternion* to, const Angles* a) { *to = quaternion_of(*a); return to; }
Angles* angles_of_matrix(const Matrix* m, Angles* to) { *to = angles_of(*m); return to; }

constexpr port::Binding kMath[] = {
    registers<&angles_of_matrix, At::Eax, At::Ecx, At::Stack>(0x4340e0, "zge::angles_of_matrix"),
    function<&normalize>(0x405020, "zge::normalize"),
    function<&rotate_x>(0x40f870, "zge::rotate_x"),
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

uint32_t target_of(const SceneObject* o) { return o->target.value; }
Quaternion* turn_of(SceneObject* o) { return &o->turn; }

constexpr port::Binding kEntity[] = {
    method<&has_scene_object>(0x411f90, "zge::Entity.has_scene_object"),
    function<&entity_type>(0x411fb0, "zge::entity_type"),
    function<&entity_type_name>(0x411fa0, "zge::entity_type_name"),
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
    method<plain<&Entity::set_emitter>>(0x412530, "zge::Entity.set_emitter"),
    method<plain<&Entity::set_light>>(0x4125e0, "zge::Entity.set_light"),
    method<plain<&Entity::scene_object_for_target>>(0x412690, "zge::Entity.scene_object_for_target"),
    method<plain<&Entity::attach>>(0x412760, "zge::Entity.attach"),
    method<plain<&Entity::get_scene_object>>(0x4127a0, "zge::Entity.get_scene_object"),
    function<&owner>(0x4128b0, "zge::owner"),
    function<&entity_of>(0x4128c0, "zge::entity_of"),
    method<plain<&Entity::object>>(0x4128d0, "zge::Entity.object"),
    method<plain<&Entity::emitter>>(0x412900, "zge::Entity.emitter"),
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

// Functions that only pointers of the scene lead to.
constexpr port::Binding kScene[] = {
    function<&update_child>(0x40c500, "zge::update_child"),
    only_new_callers(registers<&place_in_world, At::None, At::Esi, At::Edi>(0x40dbb0, "zge::place_in_world")),
    function<pick<void(SceneObject*)>(&update)>(0x40c7f0, "zge::SceneObject.update"),
    function<&update_scene_objects>(0x40c980, "zge::update_scene_objects"),
    function<&hide_child>(0x40c9c0, "zge::hide_child"),
    function<&create_scene_object>(0x40cbc0, "zge::create_scene_object"),
    function<&create_empty_object>(0x40cc50, "zge::create_empty_object"),
    function<pick<int(SceneObject*)>(&destroy)>(0x40cc90, "zge::SceneObject.destroy"),
    function<&destroy_tree>(0x40cda0, "zge::SceneObject.destroy_tree"),
    function<&copy_into>(0x40cdf0, "zge::copy_child"),
    function<&copy>(0x40ceb0, "zge::SceneObject.copy"),
    function<&target_of>(0x40cf20, "zge::SceneObject.target"),
    function<&move>(0x40cf30, "zge::SceneObject.move"),
    function<&world_matrix>(0x40cfa0, "zge::world_matrix"),
    function<&scale>(0x40d430, "zge::SceneObject.scale"),
    function<pick<void(SceneObject*, const Quaternion*)>(&turn)>(0x40d490, "zge::SceneObject.turn"),
    function<&turn_of>(0x40d510, "zge::SceneObject.turn_of"),
    function<pick<void(SceneObject*, const Matrix*)>(&turn)>(0x40d520, "zge::SceneObject.turn_to_matrix"),
    function<&hide>(0x40d580, "zge::SceneObject.hide"),
    function<&text_of>(0x40d5d0, "zge::SceneObject.text"),
    function<&mark_moved>(0x40d600, "zge::mark_moved"),
    registers<&visit_kind, At::Eax, At::Stack, At::Edi, At::Ebx>(0x40d640, "zge::visit_kind"),
    function<&sort_new_objects>(0x40d690, "zge::sort_new_objects"),
    function<&find_scene_object>(0x40d750, "zge::find_scene_object"),
    function<&attach>(0x40d8c0, "zge::SceneObject.attach"),
    registers<&detach, At::None, At::Esi, At::Stack>(0x40d990, "zge::SceneObject.detach"),
    function<&visit_children>(0x40daf0, "zge::visit_children"),
    function<&find_visited>(0x40db40, "zge::find_visited_child"),
    function<&find_child>(0x40db80, "zge::find_child"),
    function<&compare_objects>(0x40df90, "zge::compare_objects"),
    function<&name_of>(0x40dff0, "zge::SceneObject.name"),
};

constexpr port::Binding kBodies[] = {
    function<&move_emitter>(0x4416f0, "zge::move_emitter"),
    function<&body_moved>(0x4614c0, "zge::body_moved"),
    function<&body_turned>(0x4614f0, "zge::body_turned"),
    registers<&list_body, At::None, At::Esi>(0x462ba0, "zge::list_body"),
    registers<&unlist_body, At::None, At::Edi>(0x462c00, "zge::unlist_body"),
    function<&body_object_removed>(0x462c60, "zge::body_object_removed"),
    function<&copy_body_object>(0x462ca0, "zge::copy_body_object"),
    function<&body_updated>(0x462ce0, "zge::body_updated"),
    function<&body_hidden>(0x463270, "zge::body_hidden"),
    function<&body_name>(0x4632a0, "zge::body_name"),
    function<&body_bone_names>(0x4632b0, "zge::body_bone_names"),
    function<&create_emitter_object>(0x4632d0, "zge::create_emitter_object"),
    function<&attach_emitter_to_model>(0x4633d0, "zge::attach_emitter_to_model"),
    function<&attach_emitters>(0x4634d0, "zge::attach_emitters"),
    registers<&attach_emitters_of_model, At::None, At::Eax, At::Ecx>(0x463500, "zge::attach_emitters_of_model"),
    function<&zone_at>(0x4779f0, "zge::zone_at"),
};
// The same garbage as in body_updated(), when the original runs inside another comparison.
void watch_body(const guest::Call& c, bool after) {
    static thread_local bool turned = false;
    const auto& o = guest::ref<SceneObject>(c.args[0]);
    if (!after) {
        const Pose* const pose = main_pose(&o);
        turned = guest::ref<TargetPlace>(o.own_data).turned || (pose && pose->changed & BonePose::Turned);
    } else if (turned) for (const Vector& row : static_cast<const Emitter*>(o.target.get())->matrix.row) port::garbage(&row.w, 4);
}
// The fourth numbers of a box come from the stack of box_around(); everything that puts a figure into the level hands them on.
void watch_box(const guest::Call& c, bool after) {
    if (!after) return;
    const Box& box = guest::ref<Box>(c.args[0]);
    port::garbage(&box.low.w, 4);
    port::garbage(&box.high.w, 4);
}
} // namespace
std::vector<std::span<const port::Binding>> entity_bindings() {
    port::watch(0x462ce0, &watch_body);
    port::watch(0x410370, &watch_box);
    return {kMath, kEntity, kScene, kBodies};
}
} // namespace xmn::zge
