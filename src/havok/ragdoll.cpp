#include "havok/ragdoll.h"
#include "havok/memory.h"
#include "port/port.h"
#include "zge/math.h"
#include "zge/original.h"
#include "zge/physics_memory.h"
#include "core/c_library.h"
#include <algorithm>
#include <cstring>

namespace xmn::havok {
namespace {
using guest::ptr, guest::to_guest;
using port::virtual_call;
using zge::x87;
namespace rotations = zge::rotations;

// What we still call of the original: bodies in the world and new shapes.
constexpr addr kWakeBody = 0x6f4ed0, kPlaceBody = 0x6fadd0, kSetBodyTransform = 0x6fae00, kSetCentre = 0x6fac20;
constexpr addr kMakeTransformShape = 0x6d6ba0;             // (memory, shape, transform)
constexpr addr kShapeAdded = 0x775520;                     // the game's note of a new shape of a body
constexpr addr kErrorReporter = 0x9b166c, kNoTransform = 0x85c6b0 /* a BonePlace */, kZero = 0x9b1710 /* four zeros */;
constexpr uint32_t kWrapWarning = 0x2ff8c16f;              // the message that a shape is wrapped, off meanwhile

constexpr uint32_t kRagdollTable = 0x7f090c;
constexpr addr kRightAngle = 0x7f0900, kRightAngleDown = 0x7f08fc, kHalfTurn = 0x7b821c;
constexpr uint32_t kOfRagdolls = 0x37, kOfShapes = 0x24, kOfTexts = 0x13, kOfSkeleton = 0xc, kOfArrays = 0x14;

// A four-vector made a unit vector by its first three numbers.
void normalize(Vector& v) {
    const x87 square = x87(v.x) * v.x + x87(v.y) * v.y + x87(v.z) * v.z;
    const x87 inverse = square == 0 ? x87(0) : x87(1.0f) / zge::square_root(square);
    v.x = float(inverse * v.x), v.y = float(inverse * v.y), v.z = float(inverse * v.z), v.w = float(inverse * v.w);
}
float angle_field(addr data, uint32_t at) { return ref<float>(data + at); }

// The angle of a cosine, clamped, as the loader of old data takes it.
float cosine_limit(float cosine) {
    if (!(zge::absolute(cosine) < 1.0f)) return cosine > 0 ? 0.0f : ref<float>(kHalfTurn);
    return float(c_library::arc_cosine(cosine));
}
BodyFields& body_of(addr body) { return ref<BodyFields>(body); }
MotionState& motion_of_body(addr body) { return ref<MotionState>(body_of(body).motion); }
// Where the data of a joint keeps the pivot, by the kind of the data: in the child, and as the parent sees it.
Vector* pivot_in_child(addr data) {
    switch (virtual_call<uint32_t>(ptr(data), 3)) {
    case 0: case 1: case 5: case 7: return ptr<Vector>(data + 0x10);
    case 2: case 4: return ptr<Vector>(data + 0x20);
    default: return nullptr;
    }
}
Vector* pivot_in_parent(addr data) {
    switch (virtual_call<uint32_t>(ptr(data), 3)) {
    case 0: return ptr<Vector>(data + 0x20);
    case 1: case 5: case 7: return ptr<Vector>(data + 0x40);
    case 2: case 4: return ptr<Vector>(data + 0x60);
    default: return nullptr;
    }
}
void wake(addr body) { guest::thiscall(kWakeBody, body); }
void (*g_frames)(addr, const BonePlace&, bool);            // watch_frames
void (*g_mover)(addr, const BonePlace&);                   // use_frame_mover

// The frame of a body moves to `pivot` within it: its shape is wrapped in one that is shifted the other way, so nothing moves in the world.
void move_frame_to(const BonePlace& pivot, addr body) {
    const port::Temporary<uint32_t> same;
    pivot.same(reinterpret_cast<bool*>(&*same), ptr<BonePlace>(kNoTransform), 0.001f);
    if (uint8_t(*same) != 0) return;
    if (g_mover) return g_mover(body, pivot);
    if (g_frames) g_frames(body, pivot, false);
    struct Locals {
        BonePlace old_frame, new_frame, back;
        Vector centre, moved_centre;
        Matrix shift, place;
        uint32_t was_reporting;
    };
    const zge::AlignedTemporary<Locals> l;
    l->old_frame.set(&motion_of_body(body).transform);
    l->new_frame.multiply(&l->old_frame, &pivot);
    l->back.invert(&pivot);
    l->centre = motion_of_body(body).centre;
    virtual_call<void>(ptr(ref<addr>(kErrorReporter)), 4, to_guest(&l->was_reporting), kWrapWarning);
    virtual_call<void>(ptr(ref<addr>(kErrorReporter)), 3, kWrapWarning, 0u);
    const addr old_shape = body_of(body).shape;
    l->back.get(&l->shift);
    const addr memory_for_shape = allocate_chunk(0x60, kOfShapes);
    ref<Counted>(memory_for_shape).bytes = 0x60;
    const addr shape = guest::thiscall(kMakeTransformShape, memory_for_shape, {old_shape, to_guest(&l->shift)});
    drop_user(old_shape);
    body_of(body).shape = shape;
    guest::call(kShapeAdded, {body});
    virtual_call<void>(ptr(ref<addr>(kErrorReporter)), 3, kWrapWarning, l->was_reporting);
    l->new_frame.get(&l->place);
    guest::thiscall(kSetBodyTransform, body, {to_guest(&l->place)});
    if (virtual_call<uint32_t>(ptr(body_of(body).motion), 2) != 7) { // a fixed body keeps no centre
        rotations::place_back(&l->moved_centre, &l->place, &l->centre);
        guest::thiscall(kSetCentre, body, {to_guest(&l->moved_centre)});
    }
    if (g_frames) g_frames(body, pivot, true);
}
} // namespace

void watch_frames(void (*watch)(addr, const BonePlace&, bool)) { g_frames = watch; }

void set_joint_friction(addr data, uint32_t torque) { ref<uint32_t>(data + 0x84) = torque; }
void place_ragdoll_joint(addr data, const Vector* at, const Vector* parent_at, const Vector* plane, const Vector* parent_plane, const Vector* twist,
                         const Vector* parent_twist) {
    ref<Vector>(data + 0x10) = *at;
    ref<Vector>(data + 0x40) = *parent_at;
    const std::pair<const Vector*, uint32_t> axes[]{{plane, 0x20}, {parent_plane, 0x50}, {twist, 0x30}, {parent_twist, 0x60}};
    for (const auto& [from, to] : axes) {
        Vector& v = ref<Vector>(data + to);
        v = *from;
        normalize(v);
    }
}
void place_hinge(addr data, const Vector* at, const Vector* parent_at, const Vector* axis, const Vector* parent_axis, const Vector* side,
                 const Vector* parent_side) {
    ref<Vector>(data + 0x20) = *at;
    ref<Vector>(data + 0x60) = *parent_at;
    Vector &a = ref<Vector>(data + 0x30), &pa = ref<Vector>(data + 0x70), &s = ref<Vector>(data + 0x50), &third = ref<Vector>(data + 0x40);
    a = *axis;
    pa = *parent_axis;
    normalize(a);
    normalize(pa);
    s = *side;
    normalize(s);
    third.w = 0;
    const x87 x = x87(a.z) * s.y - x87(s.z) * a.y, y = x87(a.x) * s.z - x87(a.z) * s.x, z = x87(s.x) * a.y - x87(a.x) * s.y;
    third.x = float(x), third.y = float(y), third.z = float(z);
    Vector& ps = ref<Vector>(data + 0x80);
    ps = *parent_side;
    normalize(ps);
    const port::Temporary<uint32_t> valid;                 // the original asks and drops the answer
    virtual_call<void>(ptr(data), 2, to_guest(&*valid));
}
float sine_limit(float sine) {
    if (!(zge::absolute(sine) < 1.0f)) return sine > 0 ? ref<float>(kRightAngle) : ref<float>(kRightAngleDown);
    return float(c_library::arc_sine(sine));
}
addr finish_ragdoll_joint_data(addr data, uint32_t convert) {
    ref<uint16_t>(data + 6) = 1;
    ref<uint32_t>(data) = kRagdollTable;
    if (convert && !ref<uint8_t>(data + 0xc)) {
        ref<uint8_t>(data + 0xc) = 1;
        ref<float>(data + 0x70) = cosine_limit(angle_field(data, 0x70));
        ref<float>(data + 0x78) = sine_limit(angle_field(data, 0x78));
        ref<float>(data + 0x74) = sine_limit(angle_field(data, 0x74));
    }
    return data;
}

int sort_tree(Array* bodies, Array* joints) {
    const int32_t n = bodies->count, m = joints->count;
    if (m != n - 1) return 1;
    const uint32_t bytes = uint32_t(n) * 4;
    const Scratch parent_memory(bytes), joint_memory(bytes);
    int32_t* const parent = ptr<int32_t>(parent_memory.at);
    int32_t* const joint_of = ptr<int32_t>(joint_memory.at);
    std::fill_n(parent, n, -1);
    std::fill_n(joint_of, n, 0);
    const addr* const body = ptr<addr>(bodies->items);
    const auto index = [&](addr b) {
        const addr* const found = std::find(body, body + n, b);
        return found == body + n ? -1 : int32_t(found - body);
    };
    for (int32_t j = 0; j < m; ++j) {
        const JointFields& joint = ref<JointFields>(ref<addr>(joints->items + 4 * uint32_t(j)));
        const int32_t child = index(joint.child), up = index(joint.parent);
        if (child < 0 || up < 0 || parent[child] != -1 || joint_of[child] != 0) return 1;
        joint_of[child] = j;
        parent[child] = up;
    }
    const Scratch depth_memory(bytes);
    int32_t* const depth = ptr<int32_t>(depth_memory.at);
    std::fill_n(depth, n, 0);
    for (int32_t i = 0; i < n; ++i)
        for (int32_t up = parent[i]; up != -1; up = parent[up]) ++depth[i];
    const Scratch order_memory(bytes);
    int32_t* const order = ptr<int32_t>(order_memory.at);
    for (int32_t i = 0; i < n; ++i) order[i] = i;
    // By depth; the exchanges decide the order of bodies equally deep.
    for (int32_t i = 0; i < n - 1; ++i)
        for (int32_t k = i + 1; k < n; ++k)
            if (depth[k] < depth[i]) std::swap(depth[i], depth[k]), std::swap(order[i], order[k]);
    const Scratch body_memory(bytes), sorted_joint_memory(uint32_t(m) * 4);
    addr* const sorted_bodies = ptr<addr>(body_memory.at);
    addr* const sorted_joints = ptr<addr>(sorted_joint_memory.at);
    for (int32_t i = 0; i < n; ++i) {
        const int32_t from = order[i];
        sorted_bodies[i] = body[from];
        if (i > 0) sorted_joints[i - 1] = ref<addr>(joints->items + 4 * uint32_t(joint_of[from]));
    }
    const auto give = [](Array& a, const addr* items, int32_t count) {
        if (int32_t(a.room & 0x3fffffff) < count) {
            if (!(a.room & 0x80000000)) release_chunk(a.items, a.room * 4, kOfArrays);
            a.items = allocate_chunk(uint32_t(count) * 4, kOfArrays);
            a.room = (a.room & 0x40000000) | uint32_t(count);
        }
        a.count = count;
        std::copy_n(items, count, ptr<addr>(a.items));
    };
    give(*bodies, sorted_bodies, n);
    give(*joints, sorted_joints, m);
    return 0;
}
int centre_joints_on_pivots(Array* joints) {
    const int32_t count = joints->count;
    for (int32_t i = 0; i < count; ++i) {
        const JointFields& joint = ref<JointFields>(ref<addr>(joints->items + 4 * uint32_t(i)));
        const Vector at = *pivot_in_child(joint.data);
        const port::Temporary<BonePlace> frame;
        *frame = {at, {0, 0, 0, 1}, {1, 1, 1, 1}};
        move_frame_to(*frame, joint.child);
    }
    return 0;
}
int set_joint_places(Array* joints) {
    const int32_t count = joints->count;
    for (int32_t i = 0; i < count; ++i) {
        const JointFields& joint = ref<JointFields>(ref<addr>(joints->items + 4 * uint32_t(i)));
        const port::Temporary<Vector> centre;
        *centre = ref<Vector>(body_of(joint.child).motion + 0x40); // the place of the child's frame
        const addr up = joint.parent;
        *pivot_in_child(joint.data) = {0, 0, 0, 0};
        Vector* const seen = pivot_in_parent(joint.data);
        rotations::place_back(seen, &motion_of_body(up).transform, &*centre);
    }
    return 0;
}
int sort_ragdoll(Array* bodies, Array* joints) {
    if (sort_tree(bodies, joints) != 0) return 1;
    if (centre_joints_on_pivots(joints) != 0) return 1;
    return set_joint_places(joints) != 0;
}
addr copy_text(const char* text) {
    const auto bytes = uint32_t(std::strlen(text)) + 1;
    const addr copy = allocate(bytes, kOfTexts);
    std::memcpy(ptr(copy), text, bytes);
    return copy;
}
zge::Skeleton* skeleton_of_bodies(Array* bodies, Array* joints) {
    const addr made = allocate_chunk(sizeof(zge::Skeleton), kOfRagdolls);
    if (made) std::memset(ptr(made), 0, sizeof(zge::Skeleton));
    zge::Skeleton& s = ref<zge::Skeleton>(made);
    const int32_t n = bodies->count;
    s.count = n;
    s.bones.value = allocate(uint32_t(n) * 4, kOfSkeleton);
    s.parent_count = n;
    s.parents.value = allocate(uint32_t(n) * 2, kOfSkeleton);
    s.rest_count = n;
    s.rest.value = allocate(uint32_t(n) * sizeof(BonePlace), kOfSkeleton);
    const port::Temporary<BonePlace> own, above;
    for (int32_t i = 0; i < n; ++i) {
        const addr* const body = ptr<addr>(bodies->items);
        int32_t parent = -1;
        if (i != 0) {
            const addr up = ref<JointFields>(ref<addr>(joints->items + 4 * uint32_t(i - 1))).parent;
            const addr* const found = std::find(body, body + i, up);
            if (found != body + i) parent = int32_t(found - body);
        }
        s.parents.get()[i] = int16_t(parent);
        const addr child = body[i];
        const addr bone_memory = allocate_chunk(sizeof(zge::Bone), kOfRagdolls);
        zge::Bone& bone = ref<zge::Bone>(bone_memory);
        BonePlace& rest = s.rest.get()[i];
        if (parent >= 0) {
            own->set(&motion_of_body(child).transform);
            above->set(&motion_of_body(ref<addr>(bodies->items + 4 * uint32_t(parent))).transform);
            rest.multiply_back(&*above, &*own);
        } else rest.set(&motion_of_body(child).transform);
        const addr name = body_of(child).name;
        bone.name.value = name ? copy_text(ptr<char>(name)) : 0;
        bone.keeps_place = i != 0;
        ref<addr>(s.bones.value + 4 * uint32_t(i)) = bone_memory;
    }
    return &s;
}

void get_pose(const zge::original::RagdollBodies* ragdoll, BonePlace* pose, const BonePlace* root) {
    const int32_t count = ragdoll->skeleton->count;
    const port::Temporary<BonePlace> body;
    for (int32_t i = 0; i < count; ++i) {
        body->set(&motion_of_body(ragdoll->bodies.items.get()[i].value).transform);
        pose[i].multiply_back(root, &*body);
    }
}
void set_pose(const zge::original::RagdollBodies* ragdoll, const BonePlace* pose, const BonePlace* root) {
    const int32_t count = ragdoll->skeleton->count;
    const zge::AlignedTemporary<BonePlace> place;
    for (int32_t i = 0; i < count; ++i) {
        const addr body = ragdoll->bodies.items.get()[i].value;
        place->multiply(root, &pose[i]);
        Quaternion& q = place->turn;
        const x87 square = x87(q.w) * q.w + x87(q.z) * q.z + x87(q.x) * q.x + x87(q.y) * q.y;
        const x87 inverse = square == 0 ? x87(0) : x87(1.0f) / zge::square_root(square);
        q.x = float(inverse * q.x), q.y = float(inverse * q.y), q.z = float(inverse * q.z), q.w = float(inverse * q.w);
        guest::thiscall(kPlaceBody, body, {to_guest(&place->place), to_guest(&place->turn)});
        wake(body);
        virtual_call<void>(ptr(body_of(body).motion), 21, kZero); // its velocity
        wake(body);
        virtual_call<void>(ptr(body_of(body).motion), 22, kZero); // its spin
    }
}
void use_frame_mover(void (*move)(addr body, const BonePlace& pivot)) { g_mover = move; }
} // namespace xmn::havok
