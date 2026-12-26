// Bodies, their shapes and joints.
#include "zge/bind.h"
#include "zge/bindings.h"
#include "zge/bodies.h"
#include "zge/ragdoll.h"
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
void delete_bones(original::Skeleton*);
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
    function<&create_bodies>(0x456a90, "zge::create_bodies"),
    method<plain<&SingleBody::create>>(0x456ad0, "zge::SingleBody.create"),
    method<plain<&SingleBody::destroy>>(0x456b30, "zge::SingleBody.destroy"),
    registers<plain<&SingleBody::set_place>, At::None, At::Ecx, At::Eax>(0x456be0, "zge::SingleBody.set_place"),
    registers<&set_body_place, At::None, At::Esi, At::Ebx>(0x456d10, "zge::set_body_place"),
    method<plain<&SingleBody::follow>>(0x456d80, "zge::SingleBody.follow"),
    registers<&object_follows, At::None, At::Eax>(0x457100, "zge::object_follows"),
    function<&bodies_follow>(0x457130, "zge::bodies_follow"),
    method<plain<&SingleBody::enter>>(0x4571b0, "zge::SingleBody.enter"),
    method<plain<&SingleBody::leave>>(0x4571f0, "zge::SingleBody.leave"),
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
    function<&mirrored_in_x>(0x4b91d0, "zge::mirrored_in_x"),
};
constexpr port::Binding kRagdoll[] = {
    function<&bone_matrix>(0x45b370, "zge::bone_matrix"),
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
    method<plain<&Ragdoll::leave>>(0x46a3c0, "zge::Ragdoll.leave"),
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
} // namespace
std::vector<std::span<const port::Binding>> physics_bindings() { return {kRagdoll, kSingleBodies, kMatrices, kBodySets, kShapeReaders}; }
} // namespace xmn::zge
