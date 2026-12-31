#include "zge/bodies.h"
#include "zge/graphic_object.h"
#include "zge/entity.h"
#include "zge/memory.h"
#include "zge/original.h"
#include "zge/physics_world.h"
#include "zge/shape_file.h"
#include "core/c_library.h"
#include <array>
#include <cstring>

namespace xmn::zge {
using guest::ref;
using namespace original;
namespace {
constexpr addr kSingleBodyTable = 0x7faee4, kBodyLinkTable = 0x7fa1a0;
constexpr float kNoTime = 1e-05f;
void set_axes_only(Matrix* m) { for (Vector& v : m->row) v.w = 0; }
template <class F> void each_child(const GraphicObject* o, F f) {
    if (!o->links) return;
    for (GraphicObject* c = o->links->child.get(); c; c = c->links ? c->links->sibling.get() : nullptr) f(c);
}
BodyDescription* description_of(const GraphicObject* o) {
    BodySet* const set = bodies_of(o->detail.get());
    return set ? set->bodies.items.get() : nullptr;
}
SingleBody* link_of(void* collidable) {
    auto* const b = static_cast<char*>(collidable) + static_cast<const int32_t*>(collidable)[4];
    BodyLink* const l = owner_of_body(reinterpret_cast<RigidBody*>(b));
    return l && !l->is_ragdoll() ? static_cast<SingleBody*>(l) : nullptr;
}
} // namespace

PropertyValue* property_of(RigidBody* b, PropertyValue* to, uint32_t key) {
    const auto& all = fields(b).properties;
    for (int32_t i = 0; i < all.count; ++i) if (all.items.get()[i].key == key) {
        const BodyProperty& p = all.items.get()[i];
        *to = {p.value, p.value_second};
        return to;
    }
    *to = {};
    return to;
}
BodyLink* owner_of_body(RigidBody* b) {
    const auto& all = fields(b).properties;
    for (int32_t i = 0; i < all.count; ++i) if (all.items.get()[i].key == kOwner) {
        PropertyValue value;
        return static_cast<BodyLink*>(property_of(b, &value, kOwner)->first.get());
    }
    return nullptr;
}
RigidBody* body_of_collidable(void* collidable) {
    constexpr uint8_t kBody = 1;                         // hkpWorldObject::BroadPhaseType
    auto* const c = static_cast<char*>(collidable);
    return guest::ref<uint8_t>(guest::to_guest(c) + 0x18) == kBody ? reinterpret_cast<RigidBody*>(c + guest::ref<int32_t>(guest::to_guest(c) + 0x10)) : nullptr;
}
GraphicObject* object_behind_body(RigidBody* b) {
    BodyLink* const l = owner_of_body(b);
    return l ? port::virtual_call<GraphicObject*>(l, BodyLink::Object) : nullptr;
}
GraphicObject* object_behind(void* collidable) {
    RigidBody* const b = body_of_collidable(collidable);
    return b ? object_behind_body(b) : nullptr;
}
Entity* entity_behind(void* collidable) {
    const GraphicObject* const o = object_behind(collidable);
    return o ? o->entity.get() : nullptr;
}
Entity* entity_behind_body(RigidBody* b) {
    const GraphicObject* const o = object_behind_body(b);
    return o ? o->entity.get() : nullptr;
}
void destroy_body_of(GraphicObject* o) {
    if (!o) return;
    if (BodyLink* const l = o->body.get()) port::virtual_call<void>(l, BodyLink::Destroy, 1u);
    o->body = {};
}
void set_data(ShapeUser* of, uint32_t data) { of->data = data; }

void set_body_place(RigidBody* b, const Matrix* place) {
    void* const world = fields(b).world.get();
    if (!is_fixed(b) || !world) { set_body_transform(b, place); return; }
    add_user(b);                                         // the world keeps fixed bodies in another tree: out and in again
    const port::Temporary<uint32_t> result;
    take_body(world, &*result, b);
    set_body_transform(b, place);
    put_body(world, b, 1);
    remove_user(b);
}
void SingleBody::set_place(const Matrix* m) {
    place = *m;
    invert_rigid(&object_place, m);
}
SingleBody* SingleBody::create(GraphicObject* o, RigidBody* b, const Matrix* m) {
    object = ptr_to(o);
    unknown_04 = leads = 1;
    table = kSingleBodyTable;
    o->body = ptr_to(static_cast<BodyLink*>(this));
    set_place(m);
    body = ptr_to(b);
    follow(0, 0);
    set_owner(b, this);
    return this;
}
int32_t part_of_key(addr, int32_t key) { return key == -1 ? -1 : key & 0xfffff; }
addr owner_of_collidable(addr c) { return c + uint32_t(int32_t(ref<int8_t>(c + 5))); }
uint32_t user_data_of_part(Shape* s, int32_t key) {
    constexpr uint32_t kChildShape = 10, kContainerOfTree = 0xc, kUserData = 8, kRoomForChild = 0x200;
    if (!s) return 0;
    if (type_of(s) == ShapeType::Tree) s = guest::ptr<Shape>(ref<addr>(guest::to_guest(s) + kContainerOfTree));
    if (type_of(s) == ShapeType::Mesh) {                 // a number for every part
        const addr all = ref<addr>(guest::to_guest(s) + kUserData);
        return all ? ref<uint32_t>(all + uint32_t(part_of_key(0, key)) * 4) : 0;
    }
    const ShapeType type = type_of(s);
    if (type == ShapeType{2} || type == ShapeType::List || type == ShapeType{13}) { // of many shapes
        const AlignedTemporary<std::array<uint8_t, kRoomForChild>> room;
        const addr child = port::virtual_call<addr>(s, kChildShape, key, room->data());
        return child ? ref<uint32_t>(child + kUserData) : 0;
    }
    return ref<uint32_t>(guest::to_guest(s) + kUserData);
}
void copy_axes_and_place(void* to, const void* from) {
    for (uint32_t row = 0; row < 4; ++row) std::memmove(static_cast<float*>(to) + row * 4, static_cast<const float*>(from) + row * 4, 3 * sizeof(float));
}
void copy_axes_flat(void* to, const void* from) {
    copy_axes_and_place(to, from);
    for (uint32_t row = 0; row < 4; ++row) static_cast<float*>(to)[row * 4 + 3] = 0;
}
void SingleBody::end() {
    port::virtual_call<void>(this, Leave);
    RigidBody* const b = body.get();
    const auto& all = fields(b).properties;
    for (int32_t i = 0; i < all.count; ++i) if (all.items.get()[i].key == kOwner) {
        const port::Temporary<std::array<uint32_t, 2>> old;
        remove_property(b, old->data(), kOwner);
        break;
    }
    remove_user(body.get());
    body = {};
}
SingleBody* SingleBody::destroy(uint32_t release) {
    table = kSingleBodyTable;
    end();
    object->body = {};
    object = {};
    table = kBodyLinkTable;
    if (release & 1) operator_delete(this);
    return this;
}
// Like pull_body, but in single precision, with a largest speed and turn, and only a part of the way from its own speed to the new one.
void drive_body(const Quaternion* turn, RigidBody* b, const Vector* place, float per_second, float move, float turn_part, float most_speed, float most_turn) {
    static const float kOne = 1, kNoTurn = 0.00100000005f, kHalfTurn = 3.14159274f;
    const Quaternion q = *turn;
    const Vector v = centre_within(b), &centre = centre_of(b);
    const x87 square = x87(q.w) * q.w;
    const float cosine2 = float(square + square - kOne);     // 2w² - 1
    const float along = v.z * q.z + (v.y * q.y + v.x * q.x);
    const float twice = along + along, w2 = q.w + q.w;
    const Vector side{q.y * v.z - q.z * v.y, q.z * v.x - q.x * v.z, q.x * v.y - q.y * v.x, q.w * v.w - q.w * v.w};
    const auto way = [&](float within, float part, float across, float to, float from) {
        return per_second * (cosine2 * within + twice * part + w2 * across + to - from);
    };
    const AlignedTemporary<Vector> speed;
    *speed = {way(v.x, q.x, side.x, place->x, centre.x), way(v.y, q.y, side.y, place->y, centre.y),
              way(v.z, q.z, side.z, place->z, centre.z), way(v.w, q.w, side.w, place->w, centre.w)};
    const auto at_most = [](Vector& a, float most) {
        const float length = __builtin_sqrtf(a.z * a.z + (a.y * a.y + a.x * a.x));
        if (!(length > most)) return;
        const float k = most / length;
        a = {k * a.x, k * a.y, k * a.z, k * a.w};
    };
    at_most(*speed, most_speed);

    const Quaternion now = turn_of(b);
    const Quaternion back{-now.x, -now.y, -now.z, now.w};
    Quaternion rest;
    rotations::multiply(&rest, turn, &back);
    rotations::normalize(&rest);
    const float cosine = __builtin_fabsf(rest.w);
    const x87 half = cosine >= kOne ? (cosine > 0 ? x87(0) : x87(kHalfTurn)) : c_library::arc_cosine(cosine);
    const float angle = float(half + half);
    Vector spin = nothing_moves();
    if (kNoTurn < angle) {
        Vector axis;
        rotations::axis_of(&rest, &axis);
        const float k = angle * per_second;
        spin = {k * axis.x, k * axis.y, k * axis.z, k * axis.w};
    }
    at_most(spin, most_turn);

    const auto blend = [](const Vector& from, const Vector& to, float part) {
        return Vector{(kOne - part) * from.x + part * to.x, (kOne - part) * from.y + part * to.y,
                      (kOne - part) * from.z + part * to.z, (kOne - part) * from.w + part * to.w};
    };
    const AlignedTemporary<Vector> turning;
    *speed = blend(motion_vector(b, 0xd0), *speed, move);
    *turning = blend(motion_vector(b, 0xe0), spin, turn_part);
    set_speed(b, speed.get());
    set_spin(b, turning.get());
}
// The body gets the speed with which it is there after one step.
void pull_body(const Vector* place, const Quaternion* turn, float per_second, RigidBody* b) {
    static const float kOne = 1, kNoTurn = 0.00100000005f, kHalfTurn = 3.14159274f;
    const rotations::Turned t = rotations::turned(*turn, centre_within(b));
    const Vector& centre = centre_of(b);
    const float z = float(x87(t.z) + place->z), w = float(x87(t.w) + place->w);
    const float way_x = float(t.x + place->x - centre.x), way_y = float(x87(t.y) + place->y - centre.y), way_z = float(x87(z) - centre.z);
    const x87 way_w = x87(w) - centre.w;
    const AlignedTemporary<Vector> speed;
    *speed = {float(x87(way_x) * per_second), float(x87(way_y) * per_second), float(x87(way_z) * per_second), float(way_w * per_second)};
    set_speed(b, speed.get());

    Quaternion rest;
    rotations::difference(&rest, turn, &turn_of(b));
    rotations::normalize(&rest);
    const x87 cosine = absolute(rest.w);
    const float cosine_ = float(cosine);
    const x87 half = absolute(cosine) >= kOne ? (cosine_ > 0 ? x87(0) : x87(kHalfTurn)) : c_library::arc_cosine(cosine_);
    const float angle = float(half + half);
    if (angle < kNoTurn) *speed = {};
    else {
        Vector axis;
        rotations::axis_of(&rest, &axis);
        const x87 k = x87(angle) * per_second;
        *speed = {float(axis.x * k), float(axis.y * k), float(axis.z * k), float(axis.w * k)};
    }
    set_spin(b, speed.get());
}
void SingleBody::follow(uint32_t as_movement, uint32_t children) {
    const AlignedTemporary<Matrix> to;
    multiply(&*to, place, object->world);
    make_orthogonal(&*to, &*to);
    if (!is_right_handed(&*to)) mirror_x_axis(&*to, &*to);
    set_axes_only(&*to);
    RigidBody* const b = body.get();
    if (as_movement) {
        float& seconds = ref<float>(kFrameTime);
        if (seconds <= 0) seconds = 0;
        if (!(kNoTime > __builtin_fabsf(seconds))) {
            const AlignedTemporary<Quaternion> turn;
            rotations::turn_of(&*turn, &*to);
            pull_body(&to->row[3], &*turn, 1.0f / seconds, b);
        }
    } else {
        set_body_place(b, &*to);
        set_speed(b, &nothing_moves());
        set_spin(b, &nothing_moves());
    }
    if (children) each_child(object.get(), [&](GraphicObject* c) { if (SingleBody* const s = single_body(c)) s->follow(as_movement, children); });
}
void SingleBody::lead() {
    const AlignedTemporary<Matrix> to;
    multiply(&*to, object_place, transform_of(body.get()));
    GraphicObject* const o = object.get();
    if (Entity* const e = o->entity.get()) {
        port::virtual_call<void>(e, 2, &to->row[3]);
        port::virtual_call<void>(e, 3, &*to);
    } else set_matrix(o, &*to);
}
void SingleBody::enter() {
    if (fields(body.get()).world) return;
    follow(0, 0);
    put_body(physics_world(), body.get(), 1);
}
void SingleBody::leave() {
    if (!fields(body.get()).world) return;
    const port::Temporary<uint32_t> result;
    take_body(physics_world(), &*result, body.get());
}
void SingleBody::restart() {
    port::virtual_call<void>(this, Leave);
    follow(0, 0);
    const BodyDescription* const d = description_of(object.get());
    fields(body.get()).layer = d->layer;
    set_motion(body.get(), d->motion, 1, 0);
    if (!(object->flags & GraphicObject::InWorld)) return;
    port::virtual_call<void>(this, Enter);
    if (!d->awake) put_to_sleep(body.get());
}

SingleBody* single_body(GraphicObject* o) {
    BodyLink* const l = o->body.get();
    return l && !l->is_ragdoll() ? static_cast<SingleBody*>(l) : nullptr;
}
RigidBody* body_of(GraphicObject* o) {
    SingleBody* const s = single_body(o);
    return s ? s->body.get() : nullptr;
}
RigidBody* rigid_body(SceneObject* o) { return o->kind() == SceneObject::Model ? body_of(static_cast<ModelInstance*>(o->target.get())->root()) : nullptr; }
SingleBody* create_body(GraphicObject* o) {
    if (o->flags & GraphicObject::WithoutBody || o->body) return nullptr;
    BodyDescription* const d = description_of(o);
    if (!d) return nullptr;
    RigidBody* const b = make_rigid_body(d, !is_right_handed(&o->world));
    const AlignedTemporary<Matrix> place;
    d->place_matrix(&*place);
    SingleBody* const s = static_cast<SingleBody*>(operator_new(0xc0))->create(o, b, &*place);
    for (const Vector& v : s->place.row) port::garbage(&v.w, 4);
    s->follow(0, 0);
    if (o->flags & GraphicObject::InWorld) {
        port::virtual_call<void>(s, BodyLink::Enter);
        if (!d->awake) put_to_sleep(b);
    }
    return s;
}
int create_bodies(GraphicObject* o) {
    create_body(o);
    each_child(o, [](GraphicObject* c) { create_body(c); });
    return 1;
}
void object_follows(GraphicObject* o, uint32_t as_movement, uint32_t children) { if (SingleBody* const s = single_body(o)) s->follow(as_movement, children); }
void bodies_follow(SceneObject* o, uint32_t as_movement, uint32_t children) {
    if (o->kind() == SceneObject::Model) object_follows(static_cast<ModelInstance*>(o->target.get())->root(), as_movement, 1);
    if (!children || !o->family) return;
    for (SceneObject* c = o->family->child.get(); c; c = c->family ? c->family->sibling.get() : nullptr) bodies_follow(c, as_movement, children);
}
void set_in_world(GraphicObject* o, uint32_t in, uint32_t children) {
    if (SingleBody* const s = single_body(o)) port::virtual_call<void>(s, in ? BodyLink::Enter : BodyLink::Leave);
    if (children) each_child(o, [&](GraphicObject* c) { set_in_world(c, in, children); });
}
GraphicObject* object_of(void* collidable) {
    SingleBody* const s = link_of(collidable);
    return s ? s->object.get() : nullptr;
}
Entity* entity_of(void* collidable) {
    GraphicObject* const o = object_of(collidable);
    return o ? o->entity.get() : nullptr;
}
uint32_t SingleBody::in_world() const { return fields(body.get()).world ? 1 : 0; }
} // namespace xmn::zge
