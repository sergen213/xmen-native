// Bodies, their shapes and joints.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/bodies.h"
#include "zge/physics_world.h"
#include "zge/poses.h"
#include "zge/ragdoll.h"
#include "zge/shape_phantom.h"
#include "zge/shape_file.h"

namespace xmn::zge {
struct IndexList;
struct OuterReading;
void copy_description(BodyDescription*, const BodyDescription*);
void drop_shapes(BodyDescription*);
void copy_joint(Joint*, const Joint*);
BodyDescription* description_at(const BodySet*, uint32_t);
uint32_t description_count(const BodySet*);
void object_follows(GraphicObject*, uint32_t, uint32_t);
void* select_geometry(uint32_t);
void* material_pointers(const IndexList*);
struct Reading;
#define READER(name) int name(ChunkReader*, Reading*);
READER(read_body_record) READER(read_body) READER(read_body_chunk) READER(read_set_name)
READER(read_box) READER(read_sphere) READER(read_capsule) READER(read_cylinder) READER(read_convex) READER(read_shifted) READER(read_shift)
READER(read_placed) READER(read_place) READER(read_shape_list) READER(read_mesh_shape) READER(read_mesh_geometry) READER(read_triangles)
READER(read_tree) READER(read_tree_code) READER(read_hinge) READER(read_ragdoll_joint)
#undef READER
int read_body_set(ChunkReader*, OuterReading*);
int read_named_body_set(ChunkReader*, void*);
Vector* place_in_model_at(const ModelPart*, Vector*);
void delete_bones(Skeleton*);
namespace {
uint32_t may_be_ragdoll_of(const SceneObject* o) { return may_be_ragdoll(o); }
// The original hands the places over as the arrays that hold them.
void bone_places_of(const Ragdoll* r, const Ptr<BonePlace>* to, uint32_t space) { r->bone_places(to->get(), space); }
void body_pose_of(const Ragdoll* r, const Ptr<BonePlace>* to) { r->body_pose(to->get()); }
uint32_t ragdoll_in_world(const Ragdoll* r) { return r->in_world(); }
void model_pose_of(const Ragdoll* r, const Ptr<BonePlace>* to) { r->model_pose(to->get()); }
void start_pose_of(const Ragdoll* r, const Ptr<ModelPart>* parts, const Matrix* places, const Ptr<BonePlace>* to, BonePlace* root) { r->start_pose(parts, places, to->get(), root); }
} // namespace
void add_active(Ragdoll*);
void remove_active(Ragdoll*);
PhysicsArray<Ptr<RigidBody>>* ragdoll_bodies(const Ragdoll*);
namespace {
using port::At;
using port::function;
using port::function_std;
using port::method;
using port::registers;
using port::registers_std;
SingleBody* object_of_link(SingleBody* s) { return reinterpret_cast<SingleBody*>(s->object.get()); }
BodyDescription* copy_description_to(BodyDescription* to, const BodyDescription* from) { copy_description(to, from); return const_cast<BodyDescription*>(from); }

constexpr port::Binding kSingleBodies[] = {
    method<&object_of_link>(0x456a80, "zhkSingleBodyInterface:1"),
    function<&pull_body>(0x716850, "zge::pull_body"),
    registers<&drive_body, At::None, At::Ecx, At::Edi>(0x4f50f0, "zge::drive_body"),
    function<&create_bodies>(0x456a90, "zge::create_bodies"),
    method<plain<&SingleBody::create>>(0x456ad0, "zge::SingleBody.create"),
    method<plain<&SingleBody::destroy>>(0x456b30, "zge::SingleBody.destroy"),
    registers<plain<&SingleBody::end>, At::None, At::Esi>(0x456b70, "zge::SingleBody.end"),
    function<&user_data_of_part>(0x4505f0, "zge::user_data_of_part"),
    function<&part_of_key>(0x4578d0, "zge::part_of_key"),
    function<&owner_of_collidable>(0x4578f0, "zge::owner_of_collidable"),
    function<&copy_axes_and_place>(0x4577d0, "zge::copy_axes_and_place"),
    function<&copy_axes_flat>(0x457840, "zge::copy_axes_flat"),
    registers<+[](const BodyDescription* d) { return d->bone; }, At::Eax, At::Ecx>(0x4604a0, "zge::BodyDescription.bone"),
    registers<+[](const BodyDescription* d) { return d->motion; }, At::Eax, At::Ecx>(0x4604b0, "zge::BodyDescription.motion"), // spawners call it for their own word there
    registers<plain<&SingleBody::set_place>, At::None, At::Ecx, At::Eax>(0x456be0, "zge::SingleBody.set_place"),
    registers<&set_body_place, At::None, At::Esi, At::Ebx>(0x456d10, "zge::set_body_place"),
    method<plain<&SingleBody::follow>>(0x456d80, "zge::SingleBody.follow"),
    registers<&object_follows, At::None, At::Eax>(0x457100, "zge::object_follows"),
    function<&bodies_follow>(0x457130, "zge::bodies_follow"),
    method<plain<&SingleBody::enter>>(0x4571b0, "zge::SingleBody.enter"),
    method<plain<&SingleBody::leave>>(0x4571f0, "zge::SingleBody.leave"),
    method<plain<&SingleBody::in_world>>(0x457220, "zge::SingleBody.in_world"),
    method<plain<&SingleBody::restart>>(0x457240, "zge::SingleBody.restart"),
    method<plain<&SingleBody::lead>>(0x4572c0, "zge::SingleBody.lead"),
    function<&single_body>(0x457520, "zge::single_body"),
    function<&body_of>(0x457550, "zge::body_of"),
    function<&rigid_body>(0x457580, "zge::rigid_body"),
    function<&object_of>(0x4575d0, "zge::object_of"),
    function<pick<Entity*(void*)>(&entity_of)>(0x457610, "zge::entity_of"),
    function<&set_in_world>(0x457670, "zge::set_in_world"),
    registers<&create_body, At::Eax, At::Ebx>(0x4576f0, "zge::create_body"),
};
constexpr port::Binding kMatrices[] = {
    registers<&is_right_handed, At::Eax, At::Eax>(0x4341c0, "zge::is_right_handed"),
    registers<&mirror_x_axis, At::None, At::Eax, At::Ecx>(0x4343c0, "zge::mirror_x_axis"),
    function<&make_orthogonal>(0x434460, "zge::make_orthogonal"),
};
constexpr port::Binding kBodySets[] = {
    registers<&copy_description_to, At::Eax, At::Esi, At::Edi>(0x4600c0, "zge::copy_description"),
    registers<&drop_shapes, At::None, At::Esi>(0x4601e0, "zge::drop_shapes"),
    method<plain<&BodyDescription::body_info>>(0x460240, "zge::BodyDescription.body_info"),
    method<plain<&BodyDescription::place_matrix>>(0x460380, "zge::BodyDescription.place_matrix"),
    function_std<&make_rigid_body>(0x4604c0, "zge::make_rigid_body"),
    registers<&read_body, At::Eax, At::Eax, At::Edi>(0x460590, "zge::read_body"),
    function<&read_body_chunk>(0x4607c0, "zge::read_body_chunk"),
    function<&read_body_record>(0x4607d0, "zge::read_body_record"),
    registers<&copy_joint, At::None, At::Esi, At::Edi>(0x460830, "zge::copy_joint"),
    function_std<pick<void(BodySet*)>(&empty)>(0x460890, "zge::empty_body_set"),
    method<&description_at>(0x460a70, "zge::description_at"),
    method<&description_count>(0x460a90, "zge::description_count"),
    function_std<&add_description>(0x460aa0, "zge::add_description"),
    function_std<&add_joint>(0x460c20, "zge::add_joint"),
    function<&select_geometry>(0x4500a0, "zge::select_geometry"),
    function<&material_pointers>(0x450530, "zge::material_pointers"),
    function<&start_shape_readers>(0x4b3750, "zge::start_shape_readers"),
    port::registers_std<&set_cone, At::None, At::Esi, At::Stack, At::Stack>(0x4bfe30, "zge::set_cone"),
    function<&read_body_set>(0x4be990, "zge::read_body_set"),
    function<&read_named_body_set>(0x4beb10, "zge::read_named_body_set"),
    function<&read_set_name>(0x4beca0, "zge::read_set_name"),
};
constexpr port::Binding kShapeReaders[] = {
    function<&read_box>(0x4bed00, "zge::read_box"),
    function<&read_sphere>(0x4bee10, "zge::read_sphere"),
    function<&read_capsule>(0x4beef0, "zge::read_capsule"),
    function<&read_cylinder>(0x4bf030, "zge::read_cylinder"),
    function<&read_convex>(0x4bf170, "zge::read_convex"),
    function<&read_shifted>(0x4bf460, "zge::read_shifted"),
    function<&read_shift>(0x4bf560, "zge::read_shift"),
    function<&read_placed>(0x4bf620, "zge::read_placed"),
    function<&read_place>(0x4bf720, "zge::read_place"),
    function<&read_shape_list>(0x4bf820, "zge::read_shape_list"),
    function<&read_mesh_shape>(0x4bf970, "zge::read_mesh_shape"),
    function<&read_mesh_geometry>(0x4bf9a0, "zge::read_mesh_geometry"),
    function<&read_triangles>(0x4bf9d0, "zge::read_triangles"),
    function<&read_tree>(0x4bfbd0, "zge::read_tree"),
    function<&read_tree_code>(0x4bfcd0, "zge::read_tree_code"),
    function<&read_hinge>(0x4bff50, "zge::read_hinge"),
    function<&read_ragdoll_joint>(0x4c01f0, "zge::read_ragdoll_joint"),
    registers<&mirrored_points, At::Eax, At::Edi, At::Stack, At::Stack>(0x4b8ae0, "zge::mirrored_points"),
    registers<&mirrored_shifted, At::Eax, At::Eax, At::Stack, At::Ecx>(0x4b8db0, "zge::mirrored_shifted"),
    registers<&mirrored_placed, At::Eax, At::Eax, At::Stack, At::Ecx>(0x4b8e70, "zge::mirrored_placed"),
    registers<&mirrored_list, At::Eax, At::Eax, At::Stack>(0x4b8fa0, "zge::mirrored_list"),
    registers<&mirrored_mesh, At::Eax, At::Edi>(0x4b9100, "zge::mirrored_mesh"),
    function<&mirrored_tree>(0x4b9160, "zge::mirrored_tree"),
    method<&destruct_hull_shape>(0x4b87d0, "zge::destruct_hull_shape"),
    method<&destroy_hull_shape>(0x4b8820, "zge::destroy_hull_shape"),
    method<&destroy_shifted_shape>(0x4b8850, "zge::destroy_shifted_shape"),
    method<&destroy_placed_shape>(0x4b8880, "zge::destroy_placed_shape"),
    registers<&mirrored_triangle, At::Eax, At::Ecx, At::Edx, At::Stack>(0x4b88b0, "zge::mirrored_triangle"),
    registers<&mirrored_capsule, At::Eax, At::Esi, At::Eax, At::Edi>(0x4b8950, "zge::mirrored_capsule"),
    registers<&mirrored_cylinder, At::Eax, At::Esi, At::Edi, At::Stack>(0x4b8a10, "zge::mirrored_cylinder"),
    function<&answer_minus_one>(0x4b9370, "zge::answer_minus_one"),
    method<&cast_mirrored_nearest_tree_ray>(0x4c1a50, "zge::cast_mirrored_nearest_tree_ray"),
    method<&cast_mirrored_sphere_ray>(0x4c1ba0, "zge::cast_mirrored_sphere_ray"),
    method<&cast_mirrored_capsule_ray>(0x4c1c80, "zge::cast_mirrored_capsule_ray"),
    method<&cast_mirrored_cylinder_ray>(0x4c1cf0, "zge::cast_mirrored_cylinder_ray"),
    method<&cast_mirrored_points_ray>(0x4c1d60, "zge::cast_mirrored_points_ray"),
    function<&mirrored_in_x>(0x4b91d0, "zge::mirrored_in_x"),
    registers<&box_of_children, At::None, At::Esi, At::Stack, At::Stack, At::Ebx>(0x4c1750, "zge::box_of_children"),
    method<&destroy_list_shape>(0x4c17f0, "zge::destroy_list_shape"),
    method<&mirrored_child_of_list>(0x4c1820, "zge::mirrored_child_of_list"),
    method<&destroy_mesh_shape>(0x4c1840, "zge::destroy_mesh_shape"),
    method<&destruct_mesh_shape>(0x4c1890, "zge::destruct_mesh_shape"),
    method<&mirrored_child_of_mesh>(0x4c18c0, "zge::mirrored_child_of_mesh"),
    method<&box_of_mesh>(0x4c1970, "zge::box_of_mesh"),
    method<&destroy_tree_shape>(0x4c1990, "zge::destroy_tree_shape"),
    method<&ignore_two>(0x4c19c0, "zge::ignore_two"),
    method<&ignore_four>(0x4c19d0, "zge::ignore_four"),
    method<&query_mirrored_box>(0x4c19e0, "zge::query_mirrored_box"),
    method<&cast_mirrored_tree_ray>(0x4c1ac0, "zge::cast_mirrored_tree_ray"),
    method<&cast_mirrored_triangle_ray>(0x4c1b30, "zge::cast_mirrored_triangle_ray"),
    method<&cast_mirrored_box_ray>(0x4c1c10, "zge::cast_mirrored_box_ray"),
    method<&cast_mirrored_shifted_ray>(0x4c1dd0, "zge::cast_mirrored_shifted_ray"),
    method<&cast_mirrored_placed_ray>(0x4c1e40, "zge::cast_mirrored_placed_ray"),
    method<&answer_yes>(0x4c1f90, "zge::answer_yes"),
};
constexpr port::Binding kRagdoll[] = {
    function<&bone_matrix>(0x45b370, "zge::bone_matrix"),
    function<&collect_bone_name>(0x469060, "zge::collect_bone_name"),
    registers<&may_be_ragdoll_of, At::Eax, At::Ecx>(0x469350, "zge::may_be_ragdoll"),
    registers_std<&bone_places_of, At::None, At::Edi>(0x46a4d0, "zge::Ragdoll.bone_places"),
    registers_std<&start_pose_of, At::None, At::Edi>(0x46a600, "zge::Ragdoll.start_pose"),
    registers_std<&body_pose_of, At::None, At::Eax>(0x46a870, "zge::Ragdoll.body_pose"),
    registers_std<&model_pose_of, At::None, At::Eax>(0x46ac50, "zge::Ragdoll.model_pose"),
    method<plain<&Ragdoll::create>>(0x4690b0, "zge::Ragdoll.create"),
    method<plain<&Ragdoll::destroy>>(0x469120, "zge::Ragdoll.destroy"),
    registers<&delete_bones, At::None, At::Esi>(0x469170, "zge::delete_bones"),
    registers<plain<&Ragdoll::end>, At::None, At::Edi>(0x469200, "zge::Ragdoll.end"),
    function_std<&place_in_model_at>(0x469460, "zge::place_in_model"),
    function_std<plain<&Ragdoll::make_bodies>>(0x4694e0, "zge::Ragdoll.make_bodies"),
    method<plain<&Ragdoll::add_bone>>(0x469c00, "zge::Ragdoll.add_bone"),
    registers<plain<&Ragdoll::make_skeleton>, At::Eax, At::Edi>(0x469d10, "zge::Ragdoll.make_skeleton"),
    registers<plain<&Ragdoll::make_mappers>, At::None, At::Eax>(0x469e20, "zge::Ragdoll.make_mappers"),
    registers_std<plain<&Ragdoll::make>, At::Eax, At::Ecx, At::Eax>(0x46a010, "zge::Ragdoll.make"),
    method<plain<&Ragdoll::pose>>(0x46a160, "zge::Ragdoll.pose"),
    method<plain<&Ragdoll::enter>>(0x46a250, "zge::Ragdoll.enter"),
    method<plain<&Ragdoll::leave>>(0x46a3c0, "zge::Ragdoll.leave"),
    method<&ragdoll_in_world>(0x46a4a0, "zge::Ragdoll.in_world"),
    method<plain<&Ragdoll::follow>>(0x46a940, "zge::Ragdoll.follow"),
    method<plain<&Ragdoll::lead>>(0x46ada0, "zge::Ragdoll.lead"),
    method<plain<&Ragdoll::body_of_bone>>(0x46b4f0, "zge::Ragdoll.body_of_bone"),
    method<plain<&Ragdoll::bone_of_body>>(0x46b550, "zge::Ragdoll.bone_of_body"),
    method<&ragdoll_bodies>(0x46b5c0, "zge::ragdoll_bodies"),
    method<plain<&Ragdoll::body_number>>(0x46b5d0, "zge::Ragdoll.body_number"),
    method<plain<&Ragdoll::set_strength>>(0x46b640, "zge::Ragdoll.set_strength"),
    method<plain<&Ragdoll::root>>(0x46b670, "zge::Ragdoll.root"),
    registers<&add_active, At::None, At::Edi>(0x495990, "zge::add_active_ragdoll"),
    registers<&remove_active, At::None, At::Ebx>(0x4959e0, "zge::remove_active_ragdoll"),
};
constexpr port::Binding kRotations[] = {
    method<&rotations::normalize>(0x4f4ee0, "zge::rotations::normalize"),
    method<pick<void(Quaternion*, const Quaternion*, const Quaternion*)>(&rotations::multiply)>(0x4f4f60, "zge::rotations::multiply_turns"),
    method<&rotations::axis_of>(0x4f5010, "zge::rotations::axis_of"),
    method<&rotations::turn_around>(0x70c490, "zge::rotations::turn_around"),
    method<&rotations::turn_of>(0x70c4d0, "zge::rotations::turn_of"),
    method<&rotations::turn_between>(0x70c5f0, "zge::rotations::turn_between"),
    method<&rotations::is_turn>(0x70c750, "zge::rotations::is_turn"),
    method<&rotations::is_finite>(0x70c7d0, "zge::rotations::is_finite"),
    method<pick<void(Vector*, const Matrix*, const Vector*)>(&rotations::place)>(0x70c810, "zge::rotations::place"),
    method<&rotations::place_back>(0x70c880, "zge::rotations::place_back"),
    method<pick<void(Vector*, const BonePlace*, const Vector*)>(&rotations::place)>(0x70c8f0, "zge::rotations::place_with_bone"),
    method<&rotations::rotate_back>(0x70ca70, "zge::rotations::rotate_back"),
    method<&rotations::rotate>(0x70cad0, "zge::rotations::rotate"),
    method<&rotations::set_turn>(0x70cb30, "zge::rotations::set_turn"),
    method<&rotations::copy_to>(0x70cc10, "zge::rotations::copy_to"),
    method<&rotations::copy_from>(0x70cc80, "zge::rotations::copy_from"),
    method<&rotations::same>(0x70ccf0, "zge::rotations::same"),
    method<&rotations::invert>(0x70cde0, "zge::rotations::invert"),
    method<pick<void(Matrix*, const Matrix*, const Matrix*)>(&rotations::multiply)>(0x70ce60, "zge::rotations::multiply"),
    method<&rotations::multiply_back>(0x70cf10, "zge::rotations::multiply_back"),
    method<plain<&BonePlace::set>>(0x70cff0, "zge::rotations::BonePlace::set"),
    method<plain<&BonePlace::get>>(0x70d030, "zge::rotations::BonePlace::get"),
    method<plain<&BonePlace::same>>(0x70d060, "zge::rotations::BonePlace::same"),
    method<plain<&BonePlace::split>>(0x70d300, "zge::rotations::BonePlace::split"),
    method<plain<&BonePlace::invert>>(0x70d380, "zge::rotations::BonePlace::invert"),
    method<plain<&BonePlace::split_any>>(0x70d4f0, "zge::rotations::BonePlace::split_any"),
    method<plain<&BonePlace::multiply>>(0x70d520, "zge::rotations::BonePlace::multiply"),
    method<plain<&BonePlace::multiply_back>>(0x70d680, "zge::rotations::BonePlace::multiply_back"),
    function<&rotations::quick_arc_tangent>(0x70d6b0, "zge::rotations::quick_arc_tangent"),
    method<&rotations::difference>(0x70d750, "zge::rotations::difference"),
    function<&rotations::set_time>(0x70d820, "zge::rotations::set_time"),
    function<&rotations::move_centre>(0x70d840, "zge::rotations::move_centre"),
    method<&rotations::transpose>(0x70e940, "zge::rotations::transpose"),
    method<&rotations::set_transposed>(0x70e970, "zge::rotations::set_transposed"),
    method<&rotations::set_scaled>(0x70e9c0, "zge::rotations::set_scaled"),
    method<&rotations::same_axes>(0x70ea40, "zge::rotations::same_axes"),
    method<&rotations::invert_axes>(0x70ec60, "zge::rotations::invert_axes"),
    method<&rotations::add_axes>(0x70ede0, "zge::rotations::add_axes"),
    method<&rotations::multiply_axes>(0x70eed0, "zge::rotations::multiply_axes"),
    function<&rotations::split>(0x70f0f0, "zge::rotations::split"),
};
constexpr port::Binding kPoses[] = {
    method<plain<&SkeletonPairs::free>>(0x468ff0, "zge::SkeletonPairs::free"),
    registers<plain<&PairSearch::free>, At::None, At::Esi>(0x469fa0, "zge::PairSearch.free"),
    function<&find_pair>(0x6cf660, "zge::find_pair"),
    method<plain<&ChainPair::set>>(0x6cf6a0, "zge::ChainPair::set"),
    function<&find_pairs>(0x6cf760, "zge::find_pairs"),
    method<plain<&Mapper::destroy>>(0x6d1140, "zge::Mapper::destroy"),
    method<plain<&SkeletonPairs::set>>(0x6d11a0, "zge::SkeletonPairs::set"),
    function<&map_pose>(0x6d1570, "zge::map_pose"),
    method<plain<&Mapper::construct>>(0x6d1ca0, "zge::Mapper::construct"),
    function<&leave_parents>(0x6d1cf0, "zge::leave_parents"),
    function<&enter_parents>(0x6d1d50, "zge::enter_parents"),
    function<&enter_all>(0x6d1db0, "zge::enter_all"),
    function<&fix_places>(0x6d1df0, "zge::fix_places"),
    function<&find_bone>(0x6d1e30, "zge::find_bone"),
    function<&leave_parents_at_origin>(0x6d1e80, "zge::leave_parents_at_origin"),
    function<&enter_parents_at_origin>(0x6d1eb0, "zge::enter_parents_at_origin"),
    function<&keep_places>(0x6d1fb0, "zge::keep_places"),
    function<&find_chain>(0x6d2150, "zge::find_chain"),
};
constexpr port::Binding kPhysicsWorld[] = {
    function<&start_physics>(0x41d270, "zge::start_physics"),
    function<&end_physics>(0x41d3f0, "zge::end_physics"),
    function<&go_on_with_physics>(0x41d440, "zge::go_on_with_physics"),
    function<&stop_physics>(0x41d450, "zge::stop_physics"),
    function<&physics_runs>(0x41d460, "zge::physics_runs"),
    function<&step_physics>(0x41d470, "zge::step_physics"),
    method<+[](void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t) {}>(0x495880, "zge::ignores_five"), // in the tables of several classes
    function<&create_step_listeners>(0x495890, "zge::create_step_listeners"),
    method<+[](StepListeners* l, uint32_t release) { return destroy(l, release); }>(0x495910, "zge::StepListeners.destroy"),
    function<&tell_before_step>(0x495960, "zge::tell_before_step"),
    function<&move_objects_to_bodies>(0x495a30, "zge::move_objects_to_bodies"),
    function<&create_physics_world>(0x41d5a0, "zge::create_physics_world"),
    function<&destroy_physics_world>(0x41d770, "zge::destroy_physics_world"),
    function<&physics_world>(0x41d7e0, "zge::physics_world"),
    function<&is_inside_world>(0x41d7f0, "zge::is_inside_world"),
    function<&collision_filter>(0x41d840, "zge::collision_filter"),
    function<&set_error_reporter>(0x41d850, "zge::set_error_reporter"),
    function<&copy_to_physics>(0x41d8a0, "zge::copy_to_physics"),
    method<&flag_of>(0x41d8f0, "zge::flag_of"),
    function<&memory_of_physics>(0x41d900, "zge::memory_of_physics"),
    method<&property_of>(0x41e340, "zge::property_of"),
    function<&body_of_collidable>(0x41e3d0, "zge::body_of_collidable"),
    method<&set_data>(0x41e410, "zge::set_data"),
    function<&destroy_body_of>(0x41e420, "zge::destroy_body_of"),
    function<&owner_of_body>(0x41e450, "zge::owner_of_body"),
    function<&object_behind>(0x41e490, "zge::object_behind"),
    function<&object_behind_body>(0x41e4d0, "zge::object_behind_body"),
    function<&entity_behind>(0x41e4f0, "zge::entity_behind"),
    function<&entity_behind_body>(0x41e530, "zge::entity_behind_body"),
    method<&set_flag>(0x41e560, "zge::set_flag"),
};
constexpr port::Binding kPhysicsMemory[] = {
    method<plain<&PhysicsMemory::set_pile>>(0x6d2210, "zge::PhysicsMemory::set_pile"),
    method<plain<&PhysicsMemory::construct>>(0x6d2280, "zge::PhysicsMemory::construct"),
    function<&reserve_array>(0x6d23c0, "zge::reserve_array"),
    function<&grow_array>(0x6d2430, "zge::grow_array"),
    registers<&FreeListMemory::size_index, At::Eax, At::Eax>(0x4635b0, "zge::FreeListMemory::size_index"),
    registers<&FreeListMemory::size_of_index, At::Eax, At::Eax>(0x4636e0, "zge::FreeListMemory::size_of_index"),
    method<plain<&FreeListMemory::destroy>>(0x4637f0, "zge::FreeListMemory::destroy"),
    method<plain<&FreeListMemory::destruct>>(0x463810, "zge::FreeListMemory::destruct"),
    method<plain<&FreeListMemory::allocate>>(0x4639c0, "zge::FreeListMemory::allocate"),
    method<plain<&FreeListMemory::release>>(0x463a90, "zge::FreeListMemory::release"),
    method<plain<&FreeListMemory::allocate_chunk>>(0x463ba0, "zge::FreeListMemory::allocate_chunk"),
    method<plain<&FreeListMemory::release_chunk>>(0x463bb0, "zge::FreeListMemory::release_chunk"),
    method<plain<&EntityShapePhantom::create>>(0x463550, "zge::EntityShapePhantom::create"),
    method<plain<&EntityShapePhantom::destroy>>(0x463580, "zge::EntityShapePhantom::destroy"),
};
} // namespace
std::vector<std::span<const port::Binding>> physics_bindings() { return {kRagdoll, kPoses, kRotations, kPhysicsMemory, kPhysicsWorld, kSingleBodies, kMatrices, kBodySets, kShapeReaders}; }
} // namespace xmn::zge
