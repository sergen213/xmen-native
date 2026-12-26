#pragma once
// All that this module takes from Havok: its functions, its memory and the fields of its objects. src/physics will take the place of this header.
#include "zge/containers.h"
#include "zge/math.h"
#include <array>
#include <new>

namespace xmn::zge {
struct Shape;                                            // hkShape
struct RigidBody;                                        // hkRigidBody
struct ShapeUser { addr table; uint16_t bytes, users; uint32_t data; }; // how shapes, bodies and joints begin. bytes 0: nobody counts the users
template <class T> struct PhysicsArray {
    Ptr<T> items;
    int32_t count;
    uint32_t room;                                       // the top bit: the memory is not its own
    static constexpr uint32_t kForeign = 0x80000000, kRoom = 0x3fffffff;
    uint32_t size() const { return room & kRoom; }
};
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

// A local variable on a boundary of 16 bytes that the library may read and write.
template <class T> class AlignedTemporary {
    struct alignas(4) Room { char bytes[sizeof(T) + 16]; };
    port::Temporary<Room> room_;
    T* object_ = ::new (guest::ptr((guest::to_guest(&*room_) + 15) & ~15u)) T{};
public:
    T& operator*() const { return *object_; }
    T* operator->() const { return object_; }
};

namespace original {
template <class S> consteval port::Original<S> physics(addr at) { return {"xmen", at, port::Convention::Thiscall}; }
template <class S> consteval port::Original<S> physics_function(addr at) { return {"xmen", at, port::Convention::Cdecl}; }
// ---- memory ----
struct PhysicsMemory { uint32_t unknown_00[8]; addr next; uint32_t unknown_24; addr first, end; }; // the part that serves as a stack
inline PhysicsMemory* physics_memory() { return guest::ref<Ptr<PhysicsMemory>>(0x9b1660).get(); }
enum MemoryKind : uint32_t { kArrays = 0x14, kShapes = 0x24, kJoints = 0x29, kBodies = 0x2a };
inline addr allocate_physics(uint32_t bytes, uint32_t kind) { return port::virtual_call<addr>(physics_memory(), 4, bytes, kind); }
inline void release_physics(addr memory, uint32_t bytes, uint32_t kind) { port::virtual_call<void>(physics_memory(), 5, memory, bytes, kind); }
template <class T> void release_items(PhysicsArray<T>& a) {
    if (int32_t(a.room) >= 0) release_physics(a.items.value, a.size() * sizeof(T), kArrays);
}
inline addr allocate_counted(uint32_t bytes, uint32_t kind) {
    const addr memory = allocate_physics(bytes, kind);
    guest::ref<uint16_t>(memory + 4) = uint16_t(bytes);
    return memory;
}
class WorkMemory {                                       // lives until the end of the block
    addr memory_;
public:
    explicit WorkMemory(uint32_t bytes) {
        PhysicsMemory* const m = physics_memory();
        const uint32_t whole = (bytes + 16) & ~15u;
        if (m->next + whole > m->end) memory_ = port::virtual_call<addr>(m, 12, whole);
        else { memory_ = m->next; m->next += whole; }
    }
    ~WorkMemory() {
        PhysicsMemory* const m = physics_memory();
        m->next = memory_;
        if (!m->first || memory_ == m->first) port::virtual_call<void>(m, 13, memory_);
    }
    WorkMemory(const WorkMemory&) = delete;
    WorkMemory& operator=(const WorkMemory&) = delete;
    addr at() const { return memory_; }
    template <class T> T* as() const { return guest::ptr<T>(memory_); }
};
inline constexpr auto grow_array = physics_function<void(void* array, uint32_t bytes)>(0x6d2430);
inline constexpr auto reserve_array = physics_function<void(void* array, int32_t count, uint32_t bytes)>(0x6d23c0);
template <class T> void append(PhysicsArray<Ptr<T>>& a, T* v) {
    if (a.count == int32_t(a.size())) grow_array(&a, 4);
    a.items.get()[a.count++].value = guest::to_guest(v);
}
inline void add_user(void* o) { auto* const u = static_cast<ShapeUser*>(o); if (u->bytes) ++u->users; }
inline void remove_user(void* o) { auto* const u = static_cast<ShapeUser*>(o); if (u->bytes && !--u->users) port::virtual_call<void>(o, 0, 1u); }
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
// ---- joints ----
inline constexpr auto start_hinge = physics<void*(addr memory)>(0x6fe270);
inline constexpr auto start_limited_hinge = physics<void*(addr memory)>(0x6fc990);
inline constexpr auto start_ragdoll_joint = physics<void*(addr memory)>(0x6cde30);
inline constexpr auto place_hinge = physics<void(void*, const Vector* at, const Vector* parent_at, const Vector* axis, const Vector* parent_axis)>(0x6fe2c0);
using PlaceJoint = void(void*, const Vector* at, const Vector* parent_at, const Vector* axis, const Vector* parent_axis, const Vector* side, const Vector* parent_side);
inline constexpr auto place_limited_hinge = physics<PlaceJoint>(0x6fca20), place_ragdoll_joint = physics<PlaceJoint>(0x6cdec0);
inline constexpr auto set_joint_friction = physics<void(void*, float)>(0x6cddb0);
inline void set_cone(void* joint, float lowest, float highest) { port::OriginalAt<void(void*, float, float), port::At::None, port::At::Esi>{0x4bfe30}(joint, lowest, highest); }
// ---- bodies ----
inline void* physics_world() { return guest::ptr(guest::ref<addr>(0x4aaf3a0)); }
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
inline constexpr auto quaternion_of_transform = physics<void(Quaternion*, const Matrix*)>(0x70c4d0);
inline constexpr auto multiply_transforms = physics<void(Matrix* to, const Matrix*, const Matrix*)>(0x70ce60);
inline constexpr auto pull_body = physics_function<void(const Vector* place, const Quaternion*, float per_second, RigidBody*)>(0x716850);
struct BodyProperty { uint32_t key, unknown_04; AnyPtr value; uint32_t unknown_0c; };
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
};
inline RigidBodyFields& fields(RigidBody* b) { return *reinterpret_cast<RigidBodyFields*>(b); }
inline void* motion_of(RigidBody* b) { return fields(b).motion.get(); }
inline const Matrix& transform_of(RigidBody* b) { return guest::ref<Matrix>(fields(b).motion.value + 0x10); }
inline bool is_fixed(RigidBody* b) { return port::virtual_call<uint32_t>(motion_of(b), 2) == uint32_t(Motion::Fixed); }
inline void set_speed(RigidBody* b, const Vector* v) { wake(b); port::virtual_call<void>(motion_of(b), 21, v); }
inline void set_spin(RigidBody* b, const Vector* v) { wake(b); port::virtual_call<void>(motion_of(b), 22, v); }
} // namespace original
} // namespace xmn::zge
