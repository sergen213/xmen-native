#include "bodies/ragdoll_objects.h"
#include "bodies/shape.h"
#include "core/log.h"
#include "port/port.h"
#include "zge/physics_original.h"
#include <cstdlib>
#include <cstring>

namespace xmn::bodies {
namespace {
using zge::rotations::BonePlace;
constexpr uint32_t kRagdollMemory = 0xd, kSlots = 3;
constexpr float kSamePlace = 0.001f;                       // a pivot nearer to none than this moves nothing

[[noreturn]] void unknown_slot(guest::Call& c) {
    log::error(log::Cat::App, "{} was called, which nobody was known to call", c.name);
    std::abort();
}
void ragdoll_destroy(guest::Call& c) {
    destroy(guest::ptr<RagdollInstance>(c.r.ecx), c.args[0] & 1);
    c.r.eax = c.r.ecx;
}
addr ragdoll_table() {                                     // slot 2 is the copy, which the game never asks for
    static const addr table = [] {
        const std::array<addr, kSlots> methods{guest::make_thunk("bodies::ragdoll, end", &ragdoll_destroy, 4),
            guest::make_thunk("bodies::ragdoll, slot 1", &unknown_slot, 0), guest::make_thunk("bodies::ragdoll, slot 2", &unknown_slot, 0)};
        return guest::make_vtable(methods);
    }();
    return table;
}
void copy_to(Array& to, const Array& from) {
    if (int32_t(to.size()) < from.count) {
        release(to, 4);
        to.items = take_memory(uint32_t(from.count) * 4, kArrayMemory);
        to.room = (to.room & 0x40000000) | uint32_t(from.count);
    }
    to.count = from.count;
    if (from.count) std::memcpy(guest::ptr(to.items), guest::ptr(from.items), uint32_t(from.count) * 4);
}
std::span<const addr> items(const Array& a) { return {guest::ptr<addr>(a.items), size_t(a.count)}; }
// The shape that one of these wraps; null: it wraps none.
Shape* wrapped(const Shape* s) {
    switch (kind_of(s)) {
    case Kind::Shifted: return static_cast<const ShiftedShape*>(s)->inner.get();
    case Kind::Placed: return static_cast<const PlacedShape*>(s)->inner.get();
    case Kind::Transform: return static_cast<const TransformShape*>(s)->inner.get();
    default: return nullptr;
    }
}
} // namespace

Shape* placed_shape(const Matrix& by, Shape* inner, addr (*take)(uint32_t bytes)) {
    alignas(16) static constexpr Matrix kHere{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
    namespace rotations = zge::rotations;
    alignas(16) Matrix place = by;
    for (;;) {
        bool same = false;
        rotations::same(&place, &same, &kHere, kSamePlace);
        if (same) {
            add_user(inner);
            return inner;
        }
        alignas(16) Matrix combined;
        switch (kind_of(inner)) {
        case Kind::Box:
        case Kind::Points:
            rotations::same_axes(&place, &same, &kHere, kSamePlace);
            if (!same) return make_placed(take(0x60), inner, &place);
            [[fallthrough]];
        case Kind::Sphere: return make_shifted(take(0x30), inner, &place.row[3]);
        case Kind::Capsule: {
            const auto& c = *static_cast<const CapsuleShape*>(inner);
            alignas(16) Vector from, to;
            rotations::place(&from, &place, &c.from);
            rotations::place(&to, &place, &c.to);
            return make_capsule(take(0x30), &from, &to, c.radius);
        }
        case Kind::Cylinder: {
            const auto& c = *static_cast<const CylinderShape*>(inner);
            alignas(16) Vector from, to;
            rotations::place(&from, &place, &c.from);
            rotations::place(&to, &place, &c.to);
            return make_cylinder(take(0x60), &from, &to, c.width, c.radius);
        }
        case Kind::Shifted: {
            const auto& s = *static_cast<const ShiftedShape*>(inner);
            alignas(16) Matrix shift;
            alignas(16) static constexpr Quaternion kNoTurn{0, 0, 0, 1};
            rotations::set_turn(&shift, &kNoTurn);
            shift.row[3] = s.by;
            rotations::multiply(&combined, &place, &shift);
            return make_placed(take(0x60), s.inner.get(), &combined);
        }
        case Kind::Placed: {
            const auto& p = *static_cast<const PlacedShape*>(inner);
            rotations::multiply(&combined, &place, &p.place);
            return make_placed(take(0x60), p.inner.get(), &combined);
        }
        case Kind::Transform: {                            // the two places become one, which is looked at again
            const auto& t = *static_cast<const TransformShape*>(inner);
            rotations::multiply(&combined, &place, &t.place);
            place = combined;
            inner = t.inner.get();
            continue;
        }
        default: return make_transform(take(0x60), inner, &place);
        }
    }
}

namespace {
} // namespace

RagdollInstance* make_ragdoll(addr memory, const Array& bodies, const Array& joints, addr skeleton) {
    auto* const r = guest::ptr<RagdollInstance>(memory);
    r->users = 1;
    r->table = ragdoll_table();
    r->bodies = r->joints = kEmptyArray;
    r->skeleton = skeleton;
    copy_to(r->bodies, bodies);
    copy_to(r->joints, joints);
    for (const addr body : items(r->bodies)) add_user(guest::ptr<Body>(body));
    for (const addr joint : items(r->joints)) add_user(guest::ptr<Joint>(joint));
    return r;
}
void add_user(RagdollInstance* r) {
    if (r->bytes) ++r->users;
}
void remove_user(RagdollInstance* r) {
    if (r->bytes && !--r->users) destroy(r, true);
}
void destroy(RagdollInstance* r, bool release_memory) {
    for (const addr body : items(r->bodies)) remove_user(guest::ptr<Body>(body));
    for (const addr joint : items(r->joints)) remove_user(guest::ptr<Joint>(joint));
    release(r->joints, 4);
    release(r->bodies, 4);
    if (release_memory) give_memory(guest::to_guest(r), r->bytes, kRagdollMemory);
}

uint32_t put_ragdoll(RagdollInstance* r, World& world, bool refilter) {
    const std::span<const addr> bodies = items(r->bodies);
    if (const addr first = bodies.empty() ? 0 : bodies.front(); first && guest::ptr<Body>(first)->world) return 1;
    world.add(bodies, true);
    for (const addr joint : items(r->joints)) world.add_joint(guest::ptr<Joint>(joint));
    if (refilter)
        for (int32_t i = 0; i < guest::ptr<zge::Skeleton>(r->skeleton)->count; ++i) world.refilter(guest::ptr<Body>(bodies[size_t(i)]));
    return 0;
}
uint32_t take_ragdoll(RagdollInstance* r) {
    const std::span<const addr> bodies = items(r->bodies);
    const addr first = bodies.empty() ? 0 : bodies.front();
    if (!first || !guest::ptr<Body>(first)->world) return 1;
    World& world = *World::of(guest::ptr<Body>(first)->world);
    for (const addr joint : items(r->joints)) world.remove_joint(guest::ptr<Joint>(joint));
    world.remove(bodies);
    return 0;
}

bool move_frame(Body* b, const BonePlace& pivot, addr (*take)(uint32_t bytes)) {
    alignas(16) static constexpr BonePlace kNone{{0, 0, 0, 0}, {0, 0, 0, 1}, {1, 1, 1, 0}};
    bool same = false;
    pivot.same(&same, &kNone, kSamePlace);
    if (same) return false;
    Motion& m = motion_of(*b);
    alignas(16) BonePlace old_frame, new_frame, back;
    alignas(16) Matrix shift, place;
    old_frame.set(&m.sweep.now);
    new_frame.multiply(&old_frame, &pivot);
    back.invert(&pivot);
    alignas(16) const Vector centre = m.sweep.centre[1];
    back.get(&shift);
    Shape* const old = guest::ptr<Shape>(b->shape);
    Shape* const moved = placed_shape(shift, old, take);
    b->shape = guest::to_guest(moved);
    if (!foreign_objects()) remove_user(old);
    else if (Shape* const held = moved == old ? old : wrapped(moved); held && held->bytes) --held->users; // the original's shapes keep their count
    new_frame.get(&place);
    set_transform_of(b, &place);
    if (b->world) World::of(b->world)->moved(b);
    if (motion_kind(*b) != MotionKind::Fixed) {            // a fixed body keeps no centre
        alignas(16) Vector moved_centre;
        zge::rotations::place_back(&moved_centre, &place, &centre);
        set_centre(b, &moved_centre);
    }
    return true;
}

void delete_skeleton(zge::Skeleton* s) {
    namespace original = zge::original;
    const auto release = [](addr memory) { port::virtual_call<void>(original::physics_memory(), 1, memory); };
    const int32_t count = s->count;
    release(s->parents.value);
    for (int32_t i = 0; i < count; ++i) {
        const addr bone = s->bones.get()[i].value;
        if (const addr name = guest::ref<addr>(bone)) release(name);
        original::release_physics(bone, sizeof(zge::Bone), original::kSkeletons);
    }
    release(s->bones.value);
    release(s->rest.value);
    original::release_physics(guest::to_guest(s), sizeof(zge::Skeleton), original::kSkeletons);
}
} // namespace xmn::bodies
