#pragma once
// All that this module takes from Havok: its functions, its memory and the fields of its objects. src/physics will take the place of this header.
#include "zge/math.h"
#include "zge/physics_memory.h"
#include "zge/rotations.h"

namespace xmn::zge {
struct Shape;                                            // hkShape
struct RigidBody;                                        // hkRigidBody
struct Skeleton;
struct ShapeUser { addr table; uint16_t bytes, users; uint32_t data; }; // how shapes, bodies and joints begin. bytes 0: nobody counts the users
enum class Motion : uint8_t { Dynamic = 1, Sphere, StableSphere, Box, StableBox, Keyframed, Fixed, ThinBox };
struct BodyInfo {                                        // hkRigidBodyCinfo
    uint32_t layer;
    Ptr<Shape> shape;
    uint32_t unknown_08[2];
    Vector place;
    Quaternion turn;
    Vector speed, spin;
    Vector inertia[3];
    Vector centre;                                       // of the mass
    float mass, damping, spin_damping, friction, bounce;
    uint32_t unknown_a4[3];
    uint8_t motion, unknown_b1[15];
};
static_assert(sizeof(BodyInfo) == 0xc0);

uint32_t user_data_of_part(Shape*, int32_t key);      // of the part that a key names; of the shape itself if it has no parts. 0: none
int32_t part_of_key(addr shape, int32_t key);         // the number within one mesh; -1 stays
addr owner_of_collidable(addr collidable);            // the body or phantom that it is part of
// Four rows of three numbers between a matrix of the game and a transform of the library.
void copy_axes_and_place(void* to, const void* from); // the fourth column stays
void copy_axes_flat(void* to, const void* from);      // the fourth column becomes 0

namespace original {
template <class S> consteval port::Original<S> physics(addr at) { return {"xmen", at, port::Convention::Thiscall}; }
template <class S> consteval port::Original<S> physics_function(addr at) { return {"xmen", at, port::Convention::Cdecl}; }
// ---- memory ----
inline PhysicsMemory* physics_memory() { return guest::ref<Ptr<PhysicsMemory>>(0x9b1660).get(); }
inline constexpr addr kMemoryTable = 0x7f0bdc, kCountedTable = 0x7aeaf8, kMapperTable = 0x7f0b58;
enum MemoryKind : uint32_t { kArrays = 0x14, kErrorReporters = 0x15, kShapes = 0x24, kJoints = 0x29, kBodies = 0x2a, kWorlds = 0x2c, kPhantoms = 0x2e };
inline addr allocate_physics(uint32_t bytes, uint32_t kind) { return guest::to_guest(take_block(bytes, kind)); }
inline void release_physics(addr memory, uint32_t bytes, uint32_t kind) { free_block(guest::ptr(memory), bytes, kind); }
inline addr allocate_counted(uint32_t bytes, uint32_t kind) {
    const addr memory = allocate_physics(bytes, kind);
    guest::ref<uint16_t>(memory + 4) = uint16_t(bytes);
    return memory;
}
template <class T> void append(PhysicsArray<Ptr<T>>& a, T* v) { a.add({guest::to_guest(v)}); }
inline void add_user(void* o) { auto* const u = static_cast<ShapeUser*>(o); if (u->bytes) ++u->users; }
inline void remove_user(void* o) { auto* const u = static_cast<ShapeUser*>(o); if (u->bytes && !--u->users) port::virtual_call<void>(o, 0, 1u); }
// ---- the library and its world ----
inline constexpr auto start_library = physics_function<void(PhysicsMemory*, addr report, addr context)>(0x6d3a90);
inline constexpr auto quit_library = physics_function<void()>(0x6d3b30);
inline constexpr auto construct_pointer_map = physics<void(void* map)>(0x6d2ba0);
inline constexpr auto construct_group_filter = physics<addr(void* memory)>(0x6d6330);
inline constexpr auto construct_world_info = physics<void(void* info)>(0x6fc810);
inline constexpr auto construct_world = physics<void*(void* memory, const void* info, uint32_t version)>(0x6f6df0);
inline constexpr auto register_agents = physics_function<void(addr dispatcher)>(0x6d8df0);
inline constexpr auto step_world = physics<void(void* world, float seconds)>(0x6f5e80);
// ---- what of the game is still original around a step ----
// ---- phantoms ----
inline constexpr auto construct_shape_phantom = physics<void(void*, Shape*, const Matrix*, uint32_t filter)>(0x6fa350);
inline constexpr auto destruct_shape_phantom = physics<void(void*)>(0x6fa390);
// ---- shapes ----
enum class ShapeType : uint32_t { Sphere = 4, Cylinder = 5, Triangle = 6, Box = 7, Capsule = 8, Points = 9, List = 12, Shifted = 14, Placed = 15, Mesh = 16, Tree = 24 };
inline ShapeType type_of(Shape* s) { return ShapeType(port::virtual_call<uint32_t>(s, 2)); }
inline int32_t child_count(Shape* s) { return port::virtual_call<int32_t>(s, 7); }
inline float& extra_radius() { return guest::ref<float>(0x85b1ec); }  // that boxes, cylinders and meshes get
struct PointList { addr items; uint32_t count, distance; }; // three words of the call
inline constexpr auto make_sphere = physics<Shape*(addr memory, float radius)>(0x6d6670);
inline constexpr auto make_box = physics<Shape*(addr memory, const Vector* half, float extra)>(0x6d7220);
inline constexpr auto make_capsule = physics<Shape*(addr memory, const Vector* from, const Vector* to, float radius)>(0x6d7f40);
inline constexpr auto make_cylinder = physics<Shape*(addr memory, const Vector* from, const Vector* to, float radius, float extra)>(0x6db860);
inline constexpr auto make_points = physics<Shape*(addr memory, addr points, uint32_t count, uint32_t distance, const PhysicsArray<Vector>* planes, float extra)>(0x6d5f40);
inline constexpr auto make_shifted = physics<Shape*(addr memory, Shape*, const Vector* by)>(0x6d9660);
inline constexpr auto make_placed = physics<Shape*(addr memory, Shape*, const Matrix*)>(0x6d9060);
inline constexpr auto make_list = physics<Shape*(addr memory, const Ptr<Shape>*, int32_t count)>(0x6dbe60);
inline constexpr auto make_mesh = physics<Shape*(addr memory, float extra, uint32_t material_bits)>(0x6dc580);
inline constexpr auto make_tree = physics<Shape*(addr memory, Shape*, void* code)>(0x6dc710);
inline void add_triangles(Shape* mesh, const void* part) { port::virtual_call<void>(mesh, 12, part); }
inline constexpr auto points_of = physics<void(Shape*, PhysicsArray<Vector>* to)>(0x6d5b20);
inline constexpr auto planes_of = physics<PhysicsArray<Vector>*(Shape*)>(0x6d50b0);
inline constexpr auto open_memory = physics<void(void* stream, const void*, uint32_t bytes, uint32_t mode)>(0x6d4370);
inline constexpr auto close_memory = physics<void(void* stream)>(0x6d4340);
inline constexpr auto open_archive = physics<void(void* archive, void* stream, uint32_t swap)>(0x6d4520);
inline constexpr auto close_archive = physics<void(void* archive)>(0x6d4550);
inline constexpr auto read_tree_code = physics_function<void*(void* archive)>(0x7173b0);
// ---- what the classes of mirrored shapes take over from those of the library ----
inline constexpr auto destruct_list_shape = physics<void(Shape*)>(0x6dbea0);
inline constexpr auto destruct_tree_shape = physics<void(Shape*)>(0x6dc760);
inline constexpr auto destruct_shifted_shape = physics<void(Shape*)>(0x6d96b0);
inline constexpr auto destruct_placed_shape = physics<void(Shape*)>(0x6d8fa0);
inline constexpr auto radius_of_cylinder = physics<float(Shape*)>(0x6da490);
inline constexpr auto child_of_list = physics<Shape*(Shape*, uint32_t key, void* room)>(0x6dbd10);
inline constexpr auto child_of_mesh = physics<Shape*(Shape*, uint32_t key, void* room)>(0x6dc070);
inline constexpr auto query_tree_box = physics<void(Shape*, const Vector* box, void* collector)>(0x6dc7b0);
inline constexpr auto cast_tree_ray = physics<void(Shape*, const void* ray, const void* body, void* collector)>(0x6dc9b0);
using CastRay = void*(Shape*, void* hit, const void* ray, void* output);
inline constexpr auto cast_triangle_ray = physics<CastRay>(0x6d9f60);
inline constexpr auto cast_box_ray = physics<CastRay>(0x6d7740);
inline constexpr auto cast_shifted_ray = physics<CastRay>(0x6d9710);
inline constexpr auto cast_placed_ray = physics<CastRay>(0x6d91a0);
inline constexpr auto cast_sphere_ray = physics<CastRay>(0x6d6780);
inline constexpr auto cast_capsule_ray = physics<CastRay>(0x6d8420);
inline constexpr auto cast_cylinder_ray = physics<CastRay>(0x6daf30);
inline constexpr auto cast_points_ray = physics<CastRay>(0x6d56e0);
inline constexpr auto cast_nearest_tree_ray = physics<CastRay>(0x6dc900); // cast_tree_ray hands every hit to a collector instead
// ---- joints ----
inline constexpr auto start_hinge = physics<void*(addr memory)>(0x6fe270);
inline constexpr auto start_limited_hinge = physics<void*(addr memory)>(0x6fc990);
inline constexpr auto start_ragdoll_joint = physics<void*(addr memory)>(0x6cde30);
inline constexpr auto place_hinge = physics<void(void*, const Vector* at, const Vector* parent_at, const Vector* axis, const Vector* parent_axis)>(0x6fe2c0);
inline constexpr auto place_limited_hinge = physics<void(void*, const Vector* at, const Vector* parent_at, const Vector* axis, const Vector* parent_axis, const Vector* side, const Vector* parent_side)>(0x6fca20);
inline constexpr auto place_ragdoll_joint = physics<void(void*, const Vector* at, const Vector* parent_at, const Vector* plane, const Vector* parent_plane, const Vector* twist, const Vector* parent_twist)>(0x6cdec0);
inline constexpr auto set_joint_friction = physics<void(void*, float)>(0x6cddb0);
// ---- bodies ----
inline Vector& nothing_moves() { return guest::ref<Vector>(0x9b1710); }
inline constexpr auto start_body_info = physics<void(BodyInfo*)>(0x6fbc30);
inline constexpr auto make_body = physics<RigidBody*(addr memory, const BodyInfo*)>(0x6fae20);
inline constexpr auto set_motion = physics<void(RigidBody*, uint32_t motion, uint32_t activation, uint32_t)>(0x6faa70);
inline constexpr auto set_property = physics<void(RigidBody*, uint32_t key, const void*, uint32_t)>(0x6fbab0);
inline constexpr auto remove_property = physics<void(RigidBody*, uint32_t* old, uint32_t key)>(0x6fb9f0);
inline constexpr auto put_body = physics<void(void* world, RigidBody*, uint32_t active)>(0x6f6040);
inline constexpr auto take_body = physics<void(void* world, uint32_t* result, RigidBody*)>(0x6f61e0);
inline constexpr auto set_body_transform = physics<void(RigidBody*, const Matrix*)>(0x6fae00);
inline constexpr auto put_to_sleep = physics<void(RigidBody*)>(0x6f4f00);
inline constexpr auto wake = physics<void(RigidBody*)>(0x6f4ed0);
struct BodyProperty { uint32_t key, unknown_04; AnyPtr value; uint32_t value_second; }; // the value is 8 bytes
struct RigidBodyFields {
    uint32_t unknown_00[2];
    AnyPtr world;                                        // 0: not in it
    uint32_t unknown_0c[9];
    uint32_t layer;                                      // +30
    uint32_t unknown_34[4];
    PhysicsArray<BodyProperty> properties;               // +44
    AnyPtr motion;                                       // +50
    uint32_t unknown_54[15];
    uint8_t unknown_90, fixed;
    uint8_t stays;                                       // +92: after a step its object is not moved to it
};
inline RigidBodyFields& fields(RigidBody* b) { return *reinterpret_cast<RigidBodyFields*>(b); }
constexpr uint32_t kOwner = 1;                           // the property of a body that leads back to its BodyLink
inline void set_owner(RigidBody* b, const void* link) {
    set_property(b, kOwner, link, 0);
    const auto& all = fields(b).properties;
    port::garbage(&all.items.get()[all.count - 1].unknown_04, 4); // what was on the stack of the library
}
inline void* motion_of(RigidBody* b) { return fields(b).motion.get(); }
inline const Vector& motion_vector(RigidBody* b, uint32_t offset) { return guest::ref<Vector>(fields(b).motion.value + offset); }
inline const Vector& centre_of(RigidBody* b) { return motion_vector(b, 0x60); } // of its mass
inline const Vector& centre_within(RigidBody* b) { return motion_vector(b, 0x90); }
inline const Quaternion& turn_of(RigidBody* b) { return guest::ref<Quaternion>(fields(b).motion.value + 0x80); }
inline const Matrix& transform_of(RigidBody* b) { return guest::ref<Matrix>(fields(b).motion.value + 0x10); }
inline bool is_fixed(RigidBody* b) { return port::virtual_call<uint32_t>(motion_of(b), 2) == uint32_t(Motion::Fixed); }
inline void set_speed(RigidBody* b, const Vector* v) { wake(b); port::virtual_call<void>(motion_of(b), 21, v); }
inline void set_spin(RigidBody* b, const Vector* v) { wake(b); port::virtual_call<void>(motion_of(b), 22, v); }
inline constexpr auto take_joint = physics<void(void* world, uint32_t* result, void* joint)>(0x6f63f0);
// ---- ragdolls: a skeleton for the bodies beside the one of the model, and what carries poses from one to the other ----
struct RagdollBodies {                                   // hkaRagdollInstance
    addr table;
    uint16_t bytes, users;
    PhysicsArray<Ptr<RigidBody>> bodies;
    PhysicsArray<AnyPtr> joints;                         // +14
    Ptr<Skeleton> skeleton;                              // +20
};
struct RagdollPull {                                     // hkaRagdollRigidBodyController: how strongly bodies are pulled into a pose
    float hierarchy_gain, damping, acceleration_gain, velocity_gain, position_gain, most_speed, most_spin;
    float snap_gain, snap_most_speed, snap_most_spin, snap_most_distance, snap_most_angle;
    uint32_t unknown_30[6];
};
static_assert(sizeof(RagdollPull) == 0x48);
enum RagdollKind : uint32_t { kRagdolls = 0xd, kSkeletons = 0x37 };
using MakeRagdoll = PhysicsArray<Ptr<RigidBody>>;
inline constexpr auto sort_ragdoll = physics_function<int(MakeRagdoll* bodies, PhysicsArray<AnyPtr>* joints)>(0x7184e0);
inline constexpr auto skeleton_of_ragdoll = physics_function<Skeleton*(MakeRagdoll* bodies, PhysicsArray<AnyPtr>* joints)>(0x7178e0);
inline constexpr auto delete_skeleton = physics_function<void(Skeleton*)>(0x717ac0);
inline constexpr auto make_ragdoll_bodies = physics<RagdollBodies*(addr memory, MakeRagdoll* bodies, PhysicsArray<AnyPtr>* joints, Skeleton*)>(0x7189a0);
inline constexpr auto make_pull = physics<RagdollPull*(addr memory, RagdollBodies*)>(0x718640);
inline constexpr auto end_pull = physics<void(RagdollPull*)>(0x7186c0);
inline constexpr auto restart_pull = physics<void(RagdollPull*)>(0x718520);
inline constexpr auto pull_to_pose = physics<void(RagdollPull*, float seconds, const BonePlace* pose, const BonePlace* root, uint32_t)>(0x718540);
inline constexpr auto set_ragdoll_pose = physics<void(RagdollBodies*, const BonePlace* pose, const BonePlace* root)>(0x718780);
inline constexpr auto ragdoll_pose = physics<void(RagdollBodies*, BonePlace* pose, addr root)>(0x718720);
inline constexpr auto put_ragdoll = physics<void(RagdollBodies*, void* world, uint32_t fix)>(0x718890);
inline constexpr auto take_ragdoll = physics<void(RagdollBodies*)>(0x718920);
inline constexpr addr kNoPlace = 0x85c6b0;               // a BonePlace that changes nothing
inline constexpr auto make_joint = physics<void*(addr memory, RigidBody*, RigidBody*, void* limits, uint32_t)>(0x6fd370);
enum class JointType : uint32_t { LimitedHinge = 2, Ragdoll = 7 };
inline JointType type_of_joint(void* limits) { return JointType(port::virtual_call<uint32_t>(limits, 3)); }
inline void report_missing_bones(uint32_t on) { port::virtual_call<void>(guest::ptr(guest::ref<addr>(0x9b166c)), 3, -1, on); } // hkError
} // namespace original
} // namespace xmn::zge
